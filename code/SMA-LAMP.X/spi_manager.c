// SPI-Manager module
// Based on spi-master-v1.c (norberto)

#include "system.h"
#include "spi_manager.h"

void spi_init(void)
{
    // Clear RC0 and RC5 in a single read-modify-write while they are still
    // inputs, so a floating pin is not copied back high by a second write.
    PORTC &= 0xDEu;
    TRISCbits.TRISC0 = 0;   // SCK output
    TRISCbits.TRISC5 = 0;   // SDO output
}

char spi_write_read(char one_byte)
{
    unsigned char data = (unsigned char)one_byte;
    unsigned char bit;

    // SK9822 samples data on the rising clock edge, most significant bit first
    for (bit = 0; bit < 8; ++bit)
    {
        spi_dat_out = (data & 0x80u) != 0;
        __delay_us(1);
        spi_clk = 1;
        __delay_us(1);
        spi_clk = 0;
        data <<= 1;
    }

    spi_dat_out = 0;

    // No SDI line on this board: nothing is read back
    return 0;
}
