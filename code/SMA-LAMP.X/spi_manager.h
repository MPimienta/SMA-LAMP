#ifndef SPI_MANAGER_H
#define SPI_MANAGER_H

// Based on spi-master-v1.h (norberto)
// Software (bit-banged) SPI: the MSSP hardware is already used by I2C

#define spi_clk     PORTCbits.RC0   // U1 pin 11 -> J5 pin 2 -> SK9822 CI (clock)
#define spi_dat_out PORTCbits.RC5   // U1 pin 16 -> J5 pin 1 -> SK9822 DI (data)
#define spi_dat_in  PORTAbits.RA5   // SDI (not connected: SK9822 does not send data back)

void spi_init(void);
// Transmit one byte to SK9822. Returns zero: the strip has no receive line.
char spi_write_read(char one_byte);

#endif // SPI_MANAGER_H
