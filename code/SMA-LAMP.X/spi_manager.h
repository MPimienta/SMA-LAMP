#ifndef SPI_MANAGER_H
#define SPI_MANAGER_H

// Based on spi-master-v1.h (norberto)
// Software (bit-banged) SPI: the MSSP hardware is already used by I2C

#define spi_clk     PORTCbits.RC5   // SCK -> SK9822 CI
#define spi_dat_out PORTCbits.RC0   // SDO -> SK9822 DI
#define spi_dat_in  PORTAbits.RA5   // SDI (not connected: SK9822 does not send data back)

void spi_init(void);
char spi_write_read(char one_byte);

#endif // SPI_MANAGER_H