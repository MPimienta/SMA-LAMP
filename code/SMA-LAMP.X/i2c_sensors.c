/* Sensor protocols follow the supplied VEML7700 AN (2019) and iAQ-Core v1-00.
 * Both devices require their own appropriate 3.3 V supply and bus levels.
 */
#include "system.h"
#include "i2c_control.h"
#include "i2c_sensors.h"

#define VEML_WRITE_ADDRESS 0x20u /* 7-bit 0x10 */
#define VEML_READ_ADDRESS  0x21u
#define IAQ_READ_ADDRESS   0xB5u /* 7-bit 0x5A; NEVER address it for writing. */
#define VEML_CONFIG       0x1000u /* gain 1/8, integration 100 ms, active. */
#define VEML_REG_CONFIG   0x00u
#define VEML_REG_PSM      0x03u
#define VEML_REG_ALS      0x04u

uint8_t light_status = SENSOR_NOT_READY;
uint8_t air_status = SENSOR_NOT_READY;
uint8_t iaq_status = 0xFFu;
uint16_t light_raw;
uint16_t air_raw;
static bool light_configured;

static bool configure_light(void)
{
    uint8_t step;
    bool success;
    bool stopped;
    light_configured = false;
    /* No transaction helper nesting: the PIC hardware stack is only 8 deep.
     * 0: shutdown config 0x1001; 1: PSM off 0x0000; 2: active 0x1000.
     * Register data bytes are low first, high second.
     */
    for (step = 0u; step < 3u; ++step) {
        if (!i2c_start()) {
            light_status = SENSOR_BUS_ERROR;
            return false;
        }
        success = i2c_write(VEML_WRITE_ADDRESS)
               && i2c_write(step == 1u ? VEML_REG_PSM : VEML_REG_CONFIG)
               && i2c_write(step == 0u ? 1u : 0u)
               && i2c_write(step == 1u ? 0u : (uint8_t)(VEML_CONFIG >> 8));
        /* Attempt STOP even after an address/data NACK. */
        stopped = i2c_stop();
        if (!success || !stopped) {
            light_status = SENSOR_BUS_ERROR;
            return false;
        }
    }
    /* Startup (2.5 ms) plus one full integration interval. No IRQ masking. */
    __delay_ms(3);
    __delay_ms(100);
    light_configured = true;
    light_status = SENSOR_NOT_READY;
    return true;
}

void sensors_i2c_init(void)
{
    light_raw = 0u;
    air_raw = 0u;
    iaq_status = 0xFFu;
    air_status = SENSOR_NOT_READY;
    (void)configure_light();
}

bool sensor_light_read(uint16_t *lux)
{
    uint16_t raw;
    uint8_t low;
    uint8_t high;
    bool success;
    bool stopped;
    float converted;
    if (lux == 0) {
        light_status = SENSOR_DATA_ERROR;
        return false;
    }
    if (!light_configured && !configure_light())
        return false;
    if (!i2c_start()) {
        light_configured = false;
        light_status = SENSOR_BUS_ERROR;
        return false;
    }
    success = i2c_write(VEML_WRITE_ADDRESS) && i2c_write(VEML_REG_ALS)
           && i2c_rstart() && i2c_write(VEML_READ_ADDRESS)
           && i2c_read(i2c_ack, &low) && i2c_read(i2c_nack, &high);
    stopped = i2c_stop();
    if (!success || !stopped) {
        light_configured = false; /* Reconfigure on the next scheduled attempt. */
        light_status = SENSOR_BUS_ERROR;
        return false;
    }
    raw = (uint16_t)low | ((uint16_t)high << 8);
    light_raw = raw;
    if (raw == 0xFFFFu) {
        light_status = SENSOR_SATURATED;
        return false;
    }
    /* AN 84323 (2019), table on p.5: gain 1/8 and 100 ms -> 0.4608 lx/count.
     * Do not mix this with the different scale in the older 2016 datasheet.
     */
    converted = (float)raw * 0.4608f;
    if (converted > 1000.0f) {
        /* AN p.10: apply to converted lux, not raw counts. Horner form. */
        converted = converted * (1.0023f + converted * (8.1488e-5f
                  + converted * (-9.3924e-9f + converted * 6.0135e-13f)));
    }
    if (converted >= 65535.0f) {
        *lux = 65535u;
        light_status = SENSOR_CLIPPED;
    } else {
        *lux = (uint16_t)(converted + 0.5f);
        light_status = SENSOR_OK;
    }
    return true;
}

bool sensor_air_read(uint16_t *co2)
{
    uint8_t high;
    uint8_t low;
    uint8_t status;
    bool success;
    bool stopped;
    if (co2 == 0) {
        air_status = SENSOR_DATA_ERROR;
        return false;
    }
    if (!i2c_start()) {
        air_status = SENSOR_BUS_ERROR;
        return false;
    }
    /* Direct read, no register pointer write and no write-address probe.
     * Three bytes give CO2-equivalent (MSB first) plus sensor status.
     */
    success = i2c_write(IAQ_READ_ADDRESS)
           && i2c_read(i2c_ack, &high)
           && i2c_read(i2c_ack, &low)
           && i2c_read(i2c_nack, &status);
    stopped = i2c_stop();
    if (!success || !stopped) {
        air_status = SENSOR_BUS_ERROR;
        return false;
    }
    iaq_status = status;
    air_raw = ((uint16_t)high << 8) | low;
    if (status == 0x10u || status == 0x01u) {
        /* RUNIN (about 5 min warmup) or BUSY: do not publish invalid data. */
        air_status = SENSOR_NOT_READY;
        return false;
    }
    if (status != 0x00u) {
        air_status = SENSOR_DATA_ERROR;
        return false;
    }
    *co2 = air_raw;
    air_status = SENSOR_OK;
    return true;
}
