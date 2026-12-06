#include "blackbox.h"
#include "board_config.h"

#include <stdio.h>
#include <string.h>
#include "pico/stdlib.h"
#include "hardware/adc.h"
#include "hardware/dma.h"
#include "hardware/flash.h"
#include "hardware/sync.h"
#include "hardware/watchdog.h"

// Placed in .uninitialized_data so SRAM survives soft/watchdog resets for post-mortem recovery!
static __attribute__((section(".uninitialized_data"))) blackbox_record_t g_noinit_bb;
static int      g_dma_chan = -1;
static bool     g_armed    = false;
static uint16_t g_trig_raw = 0;

static void blackbox_commit_to_flash(const blackbox_record_t *rec) {
    const uint32_t total_bytes = (uint32_t)sizeof(blackbox_record_t);
    const uint32_t erase_bytes = (total_bytes + FLASH_SECTOR_SIZE - 1u) & ~(FLASH_SECTOR_SIZE - 1u);
    const uint32_t prog_bytes  = (total_bytes + FLASH_PAGE_SIZE - 1u)   & ~(FLASH_PAGE_SIZE - 1u);

    uint32_t ints = save_and_disable_interrupts();
    flash_range_erase(FLASH_BLACKBOX_OFFSET, erase_bytes);
    flash_range_program(FLASH_BLACKBOX_OFFSET, (const uint8_t *)rec, prog_bytes);
    restore_interrupts(ints);
}

void blackbox_init_and_check_crash(void) {
    if (watchdog_caused_reboot() && g_noinit_bb.magic == BLACKBOX_MAGIC) {
        g_noinit_bb.trigger_reason = 2u;  // Watchdog / crash recovery from .noinit SRAM
        blackbox_commit_to_flash(&g_noinit_bb);
        printf("[BLACKBOX] Recovered pre-crash waveform from .noinit SRAM -> saved to Flash!\n");
    }
}

void blackbox_start_arm(float sag_threshold_v) {
    if (g_armed) return;

    float adc_v = sag_threshold_v / VSYS_DIVIDER_GAIN;
    g_trig_raw  = (uint16_t)(adc_v * ADC_MAX_COUNTS / ADC_VREF_V);

    adc_run(false);
    adc_fifo_drain();
    // Round-robin ADC0 (V_SYS) + ADC1 (VBUS) at 500 kSPS total = 250 kSPS per channel
    adc_select_input(ADC_CH_VSYS);
    adc_set_round_robin((1u << ADC_CH_VSYS) | (1u << ADC_CH_VBUS));
    adc_fifo_setup(true, true, 1, false, false);
    adc_set_clkdiv(0.0f);  // Max speed: 48 MHz / 96 cycles = 500 kSPS

    g_noinit_bb.magic          = BLACKBOX_MAGIC;
    g_noinit_bb.trigger_reason = 0;
    g_noinit_bb.vsys_min_v     = 9.9f;

    if (g_dma_chan < 0) {
        g_dma_chan = dma_claim_unused_channel(true);
    }
    dma_channel_config cfg = dma_channel_get_default_config(g_dma_chan);
    channel_config_set_transfer_data_size(&cfg, DMA_SIZE_16);
    channel_config_set_read_increment(&cfg, false);
    channel_config_set_write_increment(&cfg, true);
    channel_config_set_dreq(&cfg, DREQ_ADC);

    dma_channel_configure(
        g_dma_chan, &cfg,
        g_noinit_bb.samples,
        &adc_hw->fifo,
        BLACKBOX_PAIRS * 2u,
        true
    );

    adc_run(true);
    g_armed = true;
    printf("[BLACKBOX] Armed @ 250 kSPS/ch (V_SYS trigger < %.2f V, raw < %u)\n",
           sag_threshold_v, g_trig_raw);
}

void blackbox_stop(void) {
    if (!g_armed) return;
    adc_run(false);
    if (g_dma_chan >= 0) {
        dma_channel_abort(g_dma_chan);
    }
    adc_set_round_robin(0);
    g_armed = false;
}

bool blackbox_is_armed(void) {
    return g_armed;
}

bool blackbox_poll_and_save(void) {
    if (!g_armed) return false;
    if (dma_channel_is_busy(g_dma_chan)) return false;

    // Buffer filled (32.77 ms window): inspect for V_SYS sag below threshold
    uint16_t min_raw = 4095u;
    uint32_t min_idx = 0;
    for (uint32_t i = 0; i < BLACKBOX_PAIRS; ++i) {
        uint16_t raw = g_noinit_bb.samples[i * 2u] & 0x0FFFu;
        if (raw < min_raw) {
            min_raw = raw;
            min_idx = i;
        }
    }

    if (min_raw < g_trig_raw) {
        blackbox_stop();
        g_noinit_bb.trigger_reason = 1u;
        g_noinit_bb.trigger_index  = min_idx;
        g_noinit_bb.uptime_ms      = to_ms_since_boot(get_absolute_time());
        g_noinit_bb.vsys_min_v     = adc_raw_to_vsys(min_raw);
        blackbox_commit_to_flash(&g_noinit_bb);
        printf("[BLACKBOX] SAG TRIGGERED! V_SYS min = %.3f V @ sample %lu -> saved to QSPI Flash.\n",
               g_noinit_bb.vsys_min_v, (unsigned long)min_idx);
        return true;
    }

    // Re-arm immediately for continuous rolling capture
    dma_channel_set_write_addr(g_dma_chan, g_noinit_bb.samples, true);
    return false;
}

void blackbox_dump_flash_csv(void) {
    const blackbox_record_t *rec = (const blackbox_record_t *)(XIP_BASE + FLASH_BLACKBOX_OFFSET);
    if (rec->magic != BLACKBOX_MAGIC) {
        printf("[BLACKBOX] No valid capture found in QSPI Flash.\n");
        return;
    }
    printf("BB_BEGIN,reason=%lu,uptime_ms=%lu,vsys_min=%.3f,fs_hz=250000,pairs=%u\n",
           (unsigned long)rec->trigger_reason, (unsigned long)rec->uptime_ms,
           rec->vsys_min_v, (unsigned)BLACKBOX_PAIRS);
    for (uint32_t i = 0; i < BLACKBOX_PAIRS; ++i) {
        if ((i & 0xFFu) == 0u) watchdog_update();
        float vsys = adc_raw_to_vsys(rec->samples[i * 2u]);
        float vbus = adc_raw_to_vbus(rec->samples[i * 2u + 1u]);
        printf("%lu,%.4f,%.4f\n", (unsigned long)i, vsys, vbus);
    }
    printf("BB_END\n");
}
