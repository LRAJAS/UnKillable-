#ifndef PIFUSION_FIELD_LOGGER_H
#define PIFUSION_FIELD_LOGGER_H

#include <stdint.h>

#define LOGGER_MAGIC 0x50464C47u  // "PFLG"

typedef struct __attribute__((packed)) {
    uint32_t magic;
    uint32_t uptime_s;
    float    vsys_min_v;
    float    vsys_max_v;
    float    vsys_avg_v;
    float    vbus_avg_v;
    float    die_temp_c;
    uint32_t flags;   // bit0 = sag event, bit1 = watchdog reboot
} field_log_rec_t;    // 32 bytes exact -> 32,768 records per 1 MB partition

void field_logger_init(void);
void field_logger_tick_1hz(void);
void field_logger_dump_csv(void);
void field_logger_erase(void);

#endif // PIFUSION_FIELD_LOGGER_H
