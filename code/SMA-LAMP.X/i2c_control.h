#ifndef I2C_CONTROL_H
#define I2C_CONTROL_H

#include <stdbool.h>
#include <stdint.h>

#define i2c_ack  1u
#define i2c_nack 0u

#define I2C_ERROR_NONE       0u
#define I2C_ERROR_NACK       1u
#define I2C_ERROR_TIMEOUT    2u
#define I2C_ERROR_COLLISION  3u
#define I2C_ERROR_OVERFLOW   4u
#define I2C_ERROR_ARGUMENT   5u

void i2c_init(void);

/* A new START clears the previous diagnostic. STOP preserves it on success. */
uint8_t i2c_get_error(void);
bool i2c_start(void);
bool i2c_stop(void);
bool i2c_rstart(void);
bool i2c_write(uint8_t data);

/* ACK intermediate bytes; NACK the last byte. Output is unchanged on failure. */
bool i2c_read(uint8_t master_ack, uint8_t *data);

#endif // I2C_CONTROL_H
