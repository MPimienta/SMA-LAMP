// Software SPI for the SK9822 strip; the MSSP peripheral remains assigned to I2C.

#include "system.h"
#include "spi_manager.h"

void spi_init(void)
{
    // Load the idle levels before enabling the output drivers.
    spi_clk = 0;
    spi_dat_out = 0;
    TRISCbits.TRISC0 = 0;
    TRISCbits.TRISC5 = 0;
}

char spi_write_read(char one_byte)
{
    unsigned char data = (unsigned char)one_byte;
    unsigned char bit;

    // SK9822 samples data on rising clock edges, most significant bit first.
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

    // This board has no MISO connection. Keep the existing API, but do not
    // sample the unconnected RA5 pin or present its level as received data.
    return 0;
}
