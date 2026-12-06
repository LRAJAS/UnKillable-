#include <stdio.h>
#include <string.h>
#include "pico/stdlib.h"
#include "hardware/adc.h"
#include "hardware/watchdog.h"

#include "board_config.h"
#include "blackbox.h"
#include "fft_analyzer.h"
#include "field_logger.h"

typedef enum {
    MODE_IDLE = 0,
    MODE_BLACKBOX,
    MODE_FFT,
    MODE_LOGGER
} op_mode_t;

static op_mode_t g_mode    = MODE_IDLE;
static uint8_t   g_fft_ch  = ADC_CH_VSYS;

static void print_help(void) {
    printf("\n=== PiFusion-IO 'Unkillable' Rev 1.0 Diagnostics & Telemetry ===\n");
    printf("Commands:\n");
    printf("  selftest       - Run hardware power/ADC/LED/button bring-up test\n");
    printf("  status         - Read live V_SYS, VBUS, die temp, and mode\n");
    printf("  blackbox       - Arm 250 kSPS/ch DMA Power-Rail Black Box\n");
    printf("  dump           - Dump captured Black-Box waveform from QSPI Flash\n");
    printf("  fft [0|1|2]    - Stream 512-pt live FFT (0=V_SYS, 1=VBUS, 2=TP_SNIFF)\n");
    printf("  logger         - Start 1 Hz long-term field power logger to Flash\n");
    printf("  logdump        - Dump saved field logger records as CSV\n");
    printf("  wdt_test       - Fault-injection: stall CPU to trigger WDT & .noinit recovery\n");
    printf("  stop           - Return to IDLE mode\n");
    printf("  help           - Show this menu\n\n");
}

static void run_selftest(void) {
    watchdog_update();
    adc_select_input(ADC_CH_VSYS);  float vsys = adc_raw_to_vsys(adc_read());
    adc_select_input(ADC_CH_VBUS);  float vbus = adc_raw_to_vbus(adc_read());
    adc_select_input(ADC_CH_TEMP);  float temp = adc_raw_to_temp_c(adc_read());
    bool btn_pressed = !gpio_get(PIN_BTN_USER);

    bool vsys_ok = (vsys >= VSYS_NOMINAL_MIN_V && vsys <= VSYS_NOMINAL_MAX_V);
    bool temp_ok = (temp > -20.0f && temp < 85.0f);

    printf("\n--- PiFusion-IO Rev 1.0 Self-Test ---\n");
    printf("  V_SYS (ADC0, 6x): %.3f V  [%s]\n", vsys, vsys_ok ? "PASS" : "WARN");
    printf("  VBUS  (ADC1, 2x): %.3f V  [INFO]\n", vbus);
    printf("  RP2350 Die Temp : %.1f C  [%s]\n", temp, temp_ok ? "PASS" : "WARN");
    printf("  SW3 User Button : %s\n", btn_pressed ? "PRESSED" : "RELEASED");
    printf("  D5 Blue LED     : Blinking 3x...\n");
    for (int i = 0; i < 3; ++i) {
        watchdog_update();
        gpio_put(PIN_LED_BLUE, 1); sleep_ms(120);
        gpio_put(PIN_LED_BLUE, 0); sleep_ms(120);
    }
    printf("  Result          : %s\n\n", (vsys_ok && temp_ok) ? "ALL CHECKS PASSED" : "CHECK WARNINGS");
}

static void handle_command(const char *cmd) {
    watchdog_update();
    if (strcmp(cmd, "help") == 0) {
        print_help();
    } else if (strcmp(cmd, "selftest") == 0) {
        blackbox_stop(); g_mode = MODE_IDLE;
        run_selftest();
    } else if (strcmp(cmd, "status") == 0) {
        adc_select_input(ADC_CH_VSYS); float vsys = adc_raw_to_vsys(adc_read());
        adc_select_input(ADC_CH_VBUS); float vbus = adc_raw_to_vbus(adc_read());
        adc_select_input(ADC_CH_TEMP); float temp = adc_raw_to_temp_c(adc_read());
        printf("STATUS,vsys=%.3f,vbus=%.3f,temp=%.1f,mode=%d\n", vsys, vbus, temp, (int)g_mode);
    } else if (strcmp(cmd, "blackbox") == 0) {
        g_mode = MODE_BLACKBOX;
        blackbox_start_arm(VSYS_SAG_TRIG_V);
    } else if (strcmp(cmd, "dump") == 0) {
        blackbox_stop(); g_mode = MODE_IDLE;
        blackbox_dump_flash_csv();
    } else if (strncmp(cmd, "fft", 3) == 0) {
        blackbox_stop();
        g_fft_ch = ADC_CH_VSYS;
        if (cmd[3] == ' ' && cmd[4] >= '0' && cmd[4] <= '2') {
            g_fft_ch = (uint8_t)(cmd[4] - '0');
        }
        g_mode = MODE_FFT;
        printf("[FFT] Streaming 512-pt FFT @ 500 kSPS on ADC%u (0..200 kHz clean band)\n", (unsigned)g_fft_ch);
    } else if (strcmp(cmd, "logger") == 0) {
        blackbox_stop();
        g_mode = MODE_LOGGER;
        printf("[LOGGER] Started 1 Hz Field Power Quality Logger.\n");
    } else if (strcmp(cmd, "logdump") == 0) {
        blackbox_stop(); g_mode = MODE_IDLE;
        field_logger_dump_csv();
    } else if (strcmp(cmd, "wdt_test") == 0) {
        printf("[FAULT-INJECT] Stalling CPU to test 4 s hardware watchdog & .noinit Black-Box recovery...\n");
        while (true) {
            tight_loop_contents();
        }
    } else if (strcmp(cmd, "stop") == 0) {
        blackbox_stop(); g_mode = MODE_IDLE;
        printf("[SYS] Mode -> IDLE\n");
    } else if (cmd[0] != '\0') {
        printf("Unknown command '%s'. Type 'help'.\n", cmd);
    }
}

int main(void) {
    stdio_init_all();

    gpio_init(PIN_LED_BLUE);
    gpio_set_dir(PIN_LED_BLUE, GPIO_OUT);
    gpio_put(PIN_LED_BLUE, 1);

    gpio_init(PIN_BTN_USER);
    gpio_set_dir(PIN_BTN_USER, GPIO_IN);
    gpio_pull_up(PIN_BTN_USER);

    adc_init();
    adc_gpio_init(PIN_ADC_VSYS);
    adc_gpio_init(PIN_ADC_VBUS);
    adc_gpio_init(PIN_ADC_SNIFF);
    adc_set_temp_sensor_enabled(true);

    blackbox_init_and_check_crash();
    field_logger_init();

    // Wait briefly for USB-C CDC host connection, then enable 4 s hardware watchdog (pauses on SWD halt)
    sleep_ms(1200);
    gpio_put(PIN_LED_BLUE, 0);
    watchdog_enable(4000, true);
    print_help();

    char line[64];
    size_t pos = 0;
    absolute_time_t next_log = make_timeout_time_ms(1000);

    while (true) {
        watchdog_update();
        int ch = getchar_timeout_us(0);
        while (ch != PICO_ERROR_TIMEOUT) {
            if (ch == '\r' || ch == '\n') {
                line[pos] = '\0';
                handle_command(line);
                pos = 0;
            } else if (pos < sizeof(line) - 1u) {
                line[pos++] = (char)ch;
            }
            ch = getchar_timeout_us(0);
        }

        if (g_mode == MODE_BLACKBOX) {
            if (blackbox_poll_and_save()) {
                gpio_put(PIN_LED_BLUE, 1);
                g_mode = MODE_IDLE;
            }
        } else if (g_mode == MODE_FFT) {
            fft_capture_and_stream_frame(g_fft_ch);
            gpio_put(PIN_LED_BLUE, !gpio_get(PIN_LED_BLUE));
            sleep_ms(40);  // ~20 FPS live waterfall over USB-C
        } else if (g_mode == MODE_LOGGER) {
            if (absolute_time_diff_us(get_absolute_time(), next_log) <= 0) {
                field_logger_tick_1hz();
                gpio_put(PIN_LED_BLUE, !gpio_get(PIN_LED_BLUE));
                next_log = make_timeout_time_ms(1000);
            }
        } else {
            sleep_ms(10);
        }
    }
    return 0;
}
