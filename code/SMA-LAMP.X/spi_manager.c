// Software SPI for the SK9822 strip; the MSSP peripheral remains assigned to I2C.

#include "system.h"
#include "spi_manager.h"

void spi_init(void)
{
    // Clear BOTH latches in one read-modify-write while pins are inputs.
    // Two separate bit clears could copy a floating RC0 input back high.
    PORTC &= 0xDEu;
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

bool spi_set_all_leds(uint8_t red, uint8_t green, uint8_t blue, uint8_t bright)
{
    uint8_t index;
    uint8_t header;
    if (bright > 31u)
        return false;
    header = 0xE0u | bright;

    /* Start frame: 32 zero bits. No per-pixel RAM buffer is needed. */
    for (index = 0u; index < 4u; ++index)
        spi_write_read(0);

    for (index = 0u; index < SPI_LED_FRAME_COUNT; ++index) {
        spi_write_read((char)header);
        spi_write_read((char)blue);
        spi_write_read((char)green);
        spi_write_read((char)red);
    }

    /* SK9822 latches on a zero reset frame. Follow it with at least N/2
     * extra clocks so the reset propagates through the entire chain. Zero
     * flush bytes also work with APA102 and cannot become a white LED frame.
     * This makes a one-shot startup update visible without a second update.
     */
    for (index = 0u; index < (4u + (SPI_LED_FRAME_COUNT + 15u) / 16u); ++index)
        spi_write_read(0);
    return true;
}
