#ifndef SENSOR_VALUES_H
#define SENSOR_VALUES_H

#include <stdint.h>

/* Set to the measured PIC supply/reference voltage in millivolts.
 * ADCON1 selects VDD/VSS as reference; the fitted board is nominally 5 V. */
#ifndef ADC_REFERENCE_MV
#define ADC_REFERENCE_MV 5000UL
#endif

/* Select the installed LM35 grade: family maximum is 150 C; LM35C is 110 C
 * and LM35D is 100 C. Values above this limit are not sent as temperatures. */
#ifndef LM35_MAX_CENTI_C
#define LM35_MAX_CENTI_C 15000u
#endif

#if ADC_REFERENCE_MV < 1 || ADC_REFERENCE_MV > 5500
#error ADC_REFERENCE_MV must be a positive reference voltage no greater than 5500 mV
#endif

#if LM35_MAX_CENTI_C > 15000 || LM35_MAX_CENTI_C < 1
#error LM35_MAX_CENTI_C must be between 1 and 15000
#endif

#define SENSOR_VALUE_INVALID 0xFFFFu
#define SENSOR_NOISE_LOW 0u
#define SENSOR_NOISE_MEDIUM 1u
#define SENSOR_NOISE_HIGH 2u

/* All raw parameters must be valid 10-bit samples (not ADC_READ_ERROR).
 * Noise conversion is only called for valid ADC samples by the scheduler. */
uint8_t sensor_noise_category(uint16_t raw);

/* Returns 0.01 degree C units, or SENSOR_VALUE_INVALID for invalid raw data
 * or a value above the configured LM35 grade's temperature range. */
uint16_t sensor_temperature_centi_c(uint16_t raw);

/* Valid centi-C input is rounded to integer Celsius and saturated to 255.
 * Check SENSOR_VALUE_INVALID before calling this one-byte formatter. */
uint8_t sensor_temperature_degrees(uint16_t centi_c);

/* Typical HIH-4000 transfer plus temperature compensation, rounded to %RH.
 * Assumes HIH supply == ADC Vref. No individual calibration is assumed.
 * Returns SENSOR_VALUE_INVALID for invalid raw data or temperature >85 C;
 * this positive-supply LM35 path does not represent negative temperatures. */
uint16_t sensor_humidity_percent(uint16_t raw, uint16_t temp_centi_c);

#endif
