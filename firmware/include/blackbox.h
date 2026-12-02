#ifndef PIFUSION_BLACKBOX_H
#define PIFUSION_BLACKBOX_H

#include <stdbool.h>
#include <stdint.h>

#define BLACKBOX_PAIRS       8192u  // 8192 (V_SYS, VBUS) pairs @ 250 kSPS/ch = 32.77 ms window
#define BLACKBOX_MAGIC       0x50464242u  // "PFBB"

typedef struct {
    uint32_t magic;
    uint32_t trigger_reason;   // 1 = V_SYS sag, 2 = Watchdog/Reset recovery, 3 = Manual
    uint32_t trigger_index;    // Ring write index at trigger
    uint32_t uptime_ms;
    float    vsys_min_v;
    uint16_t samples[BLACKBOX_PAIRS * 2u];  // Interleaved: [2*i]=ADC0 (V_SYS), [2*i+1]=ADC1 (VBUS)
} blackbox_record_t;

void blackbox_init_and_check_crash(void);
void blackbox_start_arm(float sag_threshold_v);
void blackbox_stop(void);
bool blackbox_poll_and_save(void);
void blackbox_dump_flash_csv(void);
bool blackbox_is_armed(void);

#endif // PIFUSION_BLACKBOX_H
