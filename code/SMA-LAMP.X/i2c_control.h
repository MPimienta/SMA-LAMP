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

#define I2C_OP_START     1u
#define I2C_OP_RESTART   2u
#define I2C_OP_WRITE     3u
#define I2C_OP_RECEIVE   4u
#define I2C_OP_ACK      5u
#define I2C_OP_STOP      6u

#define I2C_PHASE_IDLE   1u
#define I2C_PHASE_LINES  2u
#define I2C_PHASE_EVENT  3u
#define I2C_PHASE_ACK    4u

/* First failure since START, captured before MSSP recovery/STOP can overwrite
 * the cause. PORTC bits 3/4 are digital SCL/SDA observations, not voltages. */
extern uint8_t i2c_fault_operation;
extern uint8_t i2c_fault_phase;
extern uint8_t i2c_fault_tx;
extern uint8_t i2c_fault_portc;
extern uint8_t i2c_fault_sspstat;
extern uint8_t i2c_fault_sspcon2;

void i2c_init(void);

/* A new START clears diagnostics. STOP/recovery retain the first failure. */
uint8_t i2c_get_error(void);
bool i2c_start(void);
bool i2c_stop(void);
bool i2c_rstart(void);
bool i2c_write(uint8_t data);

/* ACK intermediate bytes; NACK the last byte. Output is unchanged on failure. */
bool i2c_read(uint8_t master_ack, uint8_t *data);

#endif // I2C_CONTROL_H
