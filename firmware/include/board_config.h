#ifndef PIFUSION_BOARD_CONFIG_H
#define PIFUSION_BOARD_CONFIG_H

#include <stdint.h>

// ============================================================================
// PiFusion-IO "Unkillable" Rev 1.0 Hardware Pinout (RP2350B QFN-80)
// ============================================================================
#define PIN_ADC_VSYS        40   // RP2350B ADC0: R11=100k, R12=20k -> 6.0x divider
#define PIN_ADC_VBUS        41   // RP2350B ADC1: R13=100k, R14=100k -> 2.0x divider
#define PIN_ADC_SNIFF       42   // RP2350B ADC2: C17=100pF AC-coupled EMI tap
#define PIN_BTN_USER        24   // SW3 (active LOW with internal pull-up)
#define PIN_LED_BLUE        25   // D5 Blue Status LED (active HIGH, Rev 1.0 fixed 270 deg)
#define PIN_I2C_SDA         4    // J_I2C header SDA (optional external DS3231 RTC)
#define PIN_I2C_SCL         5    // J_I2C header SCL

// RP2350B ADC Channel Indices (GPIO40..47 -> ADC0..ADC7, Die Temp -> ADC8)
#define ADC_CH_VSYS         0
#define ADC_CH_VBUS         1
#define ADC_CH_SNIFF        2
#define ADC_CH_TEMP         8

// Calibration & Scaling Constants
#define ADC_VREF_V          3.300f
#define ADC_MAX_COUNTS      4095.0f
#define VSYS_DIVIDER_GAIN   6.000f  // (100k + 20k) / 20k = 6.0 -> 4.83 mV/LSB
#define VBUS_DIVIDER_GAIN   2.000f  // (100k + 100k) / 100k = 2.0 -> 1.61 mV/LSB

// Voltage Thresholds (Strict 5.0 V Input Spec: 4.5 - 5.5 V)
#define VSYS_SAG_TRIG_V     4.550f  // Early sag trigger before U3 dropout
#define VSYS_NOMINAL_MIN_V  4.650f
#define VSYS_NOMINAL_MAX_V  5.400f

// 16 MB W25Q128JVE QSPI Flash Storage Partitions (top 3 MB reserved for telemetry)
#define FLASH_LOGGER_OFFSET     (13u * 1024u * 1024u)  // 1 MB Field Logger ring (0x00D00000)
#define FLASH_LOGGER_SIZE       (1u  * 1024u * 1024u)
#define FLASH_BLACKBOX_OFFSET   (14u * 1024u * 1024u)  // 2 MB Black-Box capture (0x00E00000)
#define FLASH_BLACKBOX_SIZE     (2u  * 1024u * 1024u)

static inline float adc_raw_to_vsys(uint16_t raw) {
    return ((float)(raw & 0x0FFFu) * ADC_VREF_V / ADC_MAX_COUNTS) * VSYS_DIVIDER_GAIN;
}

static inline float adc_raw_to_vbus(uint16_t raw) {
    return ((float)(raw & 0x0FFFu) * ADC_VREF_V / ADC_MAX_COUNTS) * VBUS_DIVIDER_GAIN;
}

static inline float adc_raw_to_temp_c(uint16_t raw) {
    float v = (float)(raw & 0x0FFFu) * ADC_VREF_V / ADC_MAX_COUNTS;
    return 27.0f - (v - 0.706f) / 0.001721f;
}

#endif // PIFUSION_BOARD_CONFIG_H
