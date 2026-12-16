#ifndef SPI_MANAGER_H
#define SPI_MANAGER_H

// Based on spi-master-v1.h (norberto)
// Software (bit-banged) SPI: the MSSP hardware is already used by I2C

#define spi_clk     PORTCbits.RC0   // SCK: U1 pin 11 -> J5 pin 2 -> SK9822 CI
#define spi_dat_out PORTCbits.RC5   // SDO: U1 pin 16 -> J5 pin 1 -> SK9822 DI

void spi_init(void);

// Sends one byte, MSB first. Returns 0: the SK9822 strip has no data line back.
char spi_write_read(char one_byte);

#endif // SPI_MANAGER_H
