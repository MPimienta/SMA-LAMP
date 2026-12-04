#ifndef I2C_CONTROL_H
#define I2C_CONTROL_H

// Based on i2c-v2.h (norberto)

#define i2c_ack  1
#define i2c_nack 0

void i2c_init(void);

void i2c_start(void);

void i2c_stop(void);

void i2c_rstart(void);

// Returns 1 if the byte is acknowledged by the slave
unsigned char i2c_write(unsigned char I2C_data);

// master_ack = i2c_ack => acknowledge. master_ack = i2c_nack => not acknowledge
// Master must start (or restart) comunications first and send
// address with the lower bit set.
unsigned char i2c_read(char master_ack);

#endif // I2C_CONTROL_H