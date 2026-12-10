#ifndef I2C_SENSORS_H
#define I2C_SENSORS_H

#include <stdbool.h>
#include <stdint.h>

#define SENSOR_OK          0u
#define SENSOR_BUS_ERROR   1u
#define SENSOR_NOT_READY   2u
#define SENSOR_DATA_ERROR  3u
#define SENSOR_SATURATED   4u
#define SENSOR_CLIPPED     5u

/* Debugger diagnostics; raw values are retained after a failed transaction. */
extern uint8_t light_status;
extern uint8_t air_status;
extern uint8_t iaq_status;
extern uint16_t light_raw;
extern uint16_t air_raw;

/* Call after i2c_init(). Does not alter interrupt enable state. */
void sensors_i2c_init(void);

/* Outputs are unchanged unless a fresh, valid measurement was obtained.
 * A true light result may be clipped to the protocol's 65535 lux maximum;
 * light_status distinguishes this from an unclipped measurement.
 */
bool sensor_light_read(uint16_t *lux);
bool sensor_air_read(uint16_t *co2);

#endif
