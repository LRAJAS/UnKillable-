#include "field_logger.h"
#include "board_config.h"

#include <stdio.h>
#include <string.h>
#include "pico/stdlib.h"
#include "hardware/adc.h"
#include "hardware/flash.h"
#include "hardware/sync.h"
#include "hardware/watchdog.h"

#define LOGGER_MAX_RECS  (FLASH_LOGGER_SIZE / sizeof(field_log_rec_t))
#define RECS_PER_PAGE    (FLASH_PAGE_SIZE / sizeof(field_log_rec_t))  // 256 / 32 = 8 recs/page

static field_log_rec_t g_page_buf[RECS_PER_PAGE];
static uint32_t        g_page_idx    = 0;
static uint32_t        g_write_rec   = 0;
static uint32_t        g_boot_flags  = 0;

void field_logger_init(void) {
    g_boot_flags = watchdog_caused_reboot() ? 0x02u : 0x00u;
    const field_log_rec_t *base = (const field_log_rec_t *)(XIP_BASE + FLASH_LOGGER_OFFSET);
    g_write_rec = 0;
    while (g_write_rec < LOGGER_MAX_RECS && base[g_write_rec].magic == LOGGER_MAGIC) {
        g_write_rec += RECS_PER_PAGE;
    }
    if (g_write_rec >= LOGGER_MAX_RECS) {
        g_write_rec = 0;
    }
    g_page_idx = 0;
}

static void flush_page(void) {
    uint32_t offset = FLASH_LOGGER_OFFSET + g_write_rec * (uint32_t)sizeof(field_log_rec_t);
    uint32_t ints = save_and_disable_interrupts();
    if ((offset % FLASH_SECTOR_SIZE) == 0u) {
        flash_range_erase(offset, FLASH_SECTOR_SIZE);
    }
    flash_range_program(offset, (const uint8_t *)g_page_buf, FLASH_PAGE_SIZE);
    restore_interrupts(ints);

    g_write_rec = (g_write_rec + RECS_PER_PAGE) % LOGGER_MAX_RECS;
    g_page_idx  = 0;
}

void field_logger_tick_1hz(void) {
    float vmin = 99.0f, vmax = 0.0f, vsum = 0.0f, bsum = 0.0f;
    const int N = 32;
    for (int i = 0; i < N; ++i) {
        adc_select_input(ADC_CH_VSYS);
        float vs = adc_raw_to_vsys(adc_read());
        if (vs < vmin) vmin = vs;
        if (vs > vmax) vmax = vs;
        vsum += vs;

        adc_select_input(ADC_CH_VBUS);
        bsum += adc_raw_to_vbus(adc_read());
    }
    adc_select_input(ADC_CH_TEMP);
    float temp_c = adc_raw_to_temp_c(adc_read());

    field_log_rec_t rec;
    rec.magic      = LOGGER_MAGIC;
    rec.uptime_s   = to_ms_since_boot(get_absolute_time()) / 1000u;
    rec.vsys_min_v = vmin;
    rec.vsys_max_v = vmax;
    rec.vsys_avg_v = vsum / (float)N;
    rec.vbus_avg_v = bsum / (float)N;
    rec.die_temp_c = temp_c;
    rec.flags      = g_boot_flags | ((vmin < VSYS_SAG_TRIG_V) ? 0x01u : 0x00u);
    g_boot_flags   = 0;

    printf("LOG,%lu,%.3f,%.3f,%.3f,%.3f,%.1f,0x%02lX\n",
           (unsigned long)rec.uptime_s, rec.vsys_min_v, rec.vsys_max_v,
           rec.vsys_avg_v, rec.vbus_avg_v, rec.die_temp_c, (unsigned long)rec.flags);

    g_page_buf[g_page_idx++] = rec;
    if (g_page_idx >= RECS_PER_PAGE) {
        flush_page();
    }
}

void field_logger_dump_csv(void) {
    const field_log_rec_t *base = (const field_log_rec_t *)(XIP_BASE + FLASH_LOGGER_OFFSET);
    printf("LOG_DUMP_BEGIN\nuptime_s,vsys_min_v,vsys_max_v,vsys_avg_v,vbus_avg_v,die_temp_c,flags\n");
    for (uint32_t i = 0; i < LOGGER_MAX_RECS; ++i) {
        if ((i & 0xFFu) == 0u) watchdog_update();
        if (base[i].magic != LOGGER_MAGIC) break;
        printf("%lu,%.3f,%.3f,%.3f,%.3f,%.1f,0x%02lX\n",
               (unsigned long)base[i].uptime_s, base[i].vsys_min_v, base[i].vsys_max_v,
               base[i].vsys_avg_v, base[i].vbus_avg_v, base[i].die_temp_c,
               (unsigned long)base[i].flags);
    }
    printf("LOG_DUMP_END\n");
}

void field_logger_erase(void) {
    uint32_t ints = save_and_disable_interrupts();
    flash_range_erase(FLASH_LOGGER_OFFSET, FLASH_SECTOR_SIZE * 4u);
    restore_interrupts(ints);
    g_write_rec = 0;
    g_page_idx  = 0;
    printf("[LOGGER] Erased field log partition.\n");
}
