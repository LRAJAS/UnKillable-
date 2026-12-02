#ifndef PIFUSION_FFT_ANALYZER_H
#define PIFUSION_FFT_ANALYZER_H

#include <stdint.h>

#define FFT_N            512u
#define FFT_BINS         (FFT_N / 2u)   // 256 bins: 0..250 kHz @ 500 kSPS (976.56 Hz/bin)
#define FFT_FS_HZ        500000.0f

void fft_capture_and_stream_frame(uint8_t adc_ch);

#endif // PIFUSION_FFT_ANALYZER_H
