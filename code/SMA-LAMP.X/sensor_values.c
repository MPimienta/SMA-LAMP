#include "sensor_values.h"

/* The 10-bit ADC has 1024 quantization levels: one LSB is Vref/1024.
 * Code 1023 is the top bin, not an exact measurement of Vref. */
#define ADC_LEVELS 1024UL
#define ADC_MAX_CODE 1023u

uint8_t sensor_noise_category(uint16_t raw)
{
    if (raw <= 400u)
        return SENSOR_NOISE_LOW;
    if (raw <= 900u)
        return SENSOR_NOISE_MEDIUM;
    return SENSOR_NOISE_HIGH;
}

uint16_t sensor_temperature_centi_c(uint16_t raw)
{
    uint32_t centi_c;

    if (raw > ADC_MAX_CODE)
        return SENSOR_VALUE_INVALID;

    /* LM35: 10 mV/C, hence 1 mV = 10 centi-C. Round once after scaling. */
    centi_c = ((uint32_t)raw * ADC_REFERENCE_MV * 10UL
               + ADC_LEVELS / 2UL) / ADC_LEVELS;
    return centi_c > LM35_MAX_CENTI_C ? SENSOR_VALUE_INVALID : (uint16_t)centi_c;
}

uint8_t sensor_temperature_degrees(uint16_t centi_c)
{
    uint32_t rounded = ((uint32_t)centi_c + 50UL) / 100UL;
    return (uint8_t)(rounded > 255UL ? 255UL : rounded);
}

uint16_t sensor_humidity_percent(uint16_t raw, uint16_t temp_centi_c)
{
    int32_t numerator;
    uint32_t sensor_rh_centi;
    uint32_t correction;
    uint32_t result;

    if (raw > ADC_MAX_CODE || temp_centi_c > 8500u)
        return SENSOR_VALUE_INVALID;

    /* HIH-4000 typical 25 C equation:
     * sensor_RH = (Vout/Vsupply - 0.16) / 0.0062.
     * With Vsupply == Vref and 1024 ADC levels this is exactly
     * (raw*10000 - 1638400)/63488 percent before quantization rounding. */
    numerator = (int32_t)((uint32_t)raw * 10000UL) - 1638400L;
    if (numerator <= 0L)
        return 0u;
    sensor_rh_centi = ((uint32_t)numerator * 100UL + 31744UL) / 63488UL;

    /* true_RH = sensor_RH / (1.0546 - 0.00216*T_C).
     * correction is the denominator scaled by 10000, rounded from centi-C.
     * This remains positive over the accepted 0..85 C range. */
    correction = 10546UL - ((uint32_t)temp_centi_c * 216UL + 500UL) / 1000UL;
    result = (sensor_rh_centi * 100UL + correction / 2UL) / correction;
    return (uint16_t)(result > 100UL ? 100UL : result);
}
