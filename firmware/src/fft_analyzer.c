#include "fft_analyzer.h"
#include "board_config.h"

#include <math.h>
#include <stdio.h>
#include "pico/stdlib.h"
#include "hardware/adc.h"
#include "hardware/dma.h"

#ifndef M_PI
#define M_PI 3.14159265358979323846f
#endif

static uint16_t g_adc_buf[FFT_N];
static float    g_re[FFT_N];
static float    g_im[FFT_N];
static float    g_hann[FFT_N];
static bool     g_hann_init = false;
static int      g_fft_dma   = -1;

static void init_hann_window(void) {
    if (g_hann_init) return;
    for (uint32_t i = 0; i < FFT_N; ++i) {
        g_hann[i] = 0.5f * (1.0f - cosf((2.0f * (float)M_PI * (float)i) / (float)(FFT_N - 1u)));
    }
    g_hann_init = true;
}

// Self-contained Radix-2 Cooley-Tukey FFT (runs in < 0.5 ms on RP2350B Cortex-M33 FPU)
static void radix2_fft(float *re, float *im, uint32_t n) {
    // Bit-reversal permutation
    for (uint32_t i = 1, j = 0; i < n; ++i) {
        uint32_t bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) {
            float tr = re[i]; re[i] = re[j]; re[j] = tr;
            float ti = im[i]; im[i] = im[j]; im[j] = ti;
        }
    }
    // Butterfly stages
    for (uint32_t len = 2; len <= n; len <<= 1) {
        float ang = -2.0f * (float)M_PI / (float)len;
        float wlen_r = cosf(ang), wlen_i = sinf(ang);
        for (uint32_t i = 0; i < n; i += len) {
            float wr = 1.0f, wi = 0.0f;
            uint32_t half = len >> 1;
            for (uint32_t j = 0; j < half; ++j) {
                uint32_t u = i + j;
                uint32_t v = i + j + half;
                float tr = re[v] * wr - im[v] * wi;
                float ti = re[v] * wi + im[v] * wr;
                re[v] = re[u] - tr;
                im[v] = im[u] - ti;
                re[u] += tr;
                im[u] += ti;
                float nwr = wr * wlen_r - wi * wlen_i;
                wi = wr * wlen_i + wi * wlen_r;
                wr = nwr;
            }
        }
    }
}

void fft_capture_and_stream_frame(uint8_t adc_ch) {
    init_hann_window();

    adc_run(false);
    adc_fifo_drain();
    adc_set_round_robin(0);
    adc_select_input(adc_ch);
    adc_fifo_setup(true, true, 1, false, false);
    adc_set_clkdiv(0.0f);  // 500 kSPS single-channel

    if (g_fft_dma < 0) {
        g_fft_dma = dma_claim_unused_channel(true);
    }
    dma_channel_config cfg = dma_channel_get_default_config(g_fft_dma);
    channel_config_set_transfer_data_size(&cfg, DMA_SIZE_16);
    channel_config_set_read_increment(&cfg, false);
    channel_config_set_write_increment(&cfg, true);
    channel_config_set_dreq(&cfg, DREQ_ADC);

    dma_channel_configure(g_fft_dma, &cfg, g_adc_buf, &adc_hw->fifo, FFT_N, true);
    adc_run(true);
    dma_channel_wait_for_finish_blocking(g_fft_dma);
    adc_run(false);

    float scale = (adc_ch == ADC_CH_VSYS) ? VSYS_DIVIDER_GAIN :
                  (adc_ch == ADC_CH_VBUS) ? VBUS_DIVIDER_GAIN : 1.0f;

    // Convert to volts, compute DC mean & peak-to-peak
    float mean = 0.0f, vmin = 100.0f, vmax = -100.0f;
    for (uint32_t i = 0; i < FFT_N; ++i) {
        float v = ((float)(g_adc_buf[i] & 0x0FFFu) * ADC_VREF_V / ADC_MAX_COUNTS) * scale;
        g_re[i] = v;
        mean += v;
        if (v < vmin) vmin = v;
        if (v > vmax) vmax = v;
    }
    mean /= (float)FFT_N;
    float vpp_mv = (vmax - vmin) * 1000.0f;

    // Remove DC and apply Hanning window
    for (uint32_t i = 0; i < FFT_N; ++i) {
        g_re[i] = (g_re[i] - mean) * g_hann[i];
        g_im[i] = 0.0f;
    }

    radix2_fft(g_re, g_im, FFT_N);

    // Stream frame: FFT,ch,fs_hz,v_dc,vpp_mv,bin0_mv,bin1_mv,... (205 bins = 0..200 kHz clean band)
    // Coherent gain of Hanning window = 0.5 -> single-sided amplitude = 4 * mag / N
    const float norm_mv = (4.0f * 1000.0f) / (float)FFT_N;
    printf("FFT,%u,500000,%.4f,%.2f", (unsigned)adc_ch, mean, vpp_mv);
    for (uint32_t k = 1; k <= 205; ++k) {
        float mag_mv = sqrtf(g_re[k] * g_re[k] + g_im[k] * g_im[k]) * norm_mv;
        printf(",%.2f", mag_mv);
    }
    printf("\n");
}
