#ifndef SPI_MANAGER_H
#define SPI_MANAGER_H

#include <stdbool.h>
#include <stdint.h>

/* Uniform-color coverage, not an assertion about the installed strip length.
 * Extra identical pixel frames pass beyond the last LED of a shorter strip.
 * Set this to the actual count to shorten updates (1..255 LEDs supported).
 */
#ifndef SPI_LED_FRAME_COUNT
#define SPI_LED_FRAME_COUNT 255u
#endif
#if SPI_LED_FRAME_COUNT < 1 || SPI_LED_FRAME_COUNT > 255
#error SPI_LED_FRAME_COUNT_must_be_between_1_and_255
#endif

// Based on spi-master-v1.h (norberto)
// Software (bit-banged) SPI: the MSSP hardware is already used by I2C

#define spi_clk     PORTCbits.RC0   // U1 pin 11 -> J5 pin 2 -> SK9822 CI (clock)
#define spi_dat_out PORTCbits.RC5   // U1 pin 16 -> J5 pin 1 -> SK9822 DI (data)
#define spi_dat_in  PORTAbits.RA5   // SDI (not connected: SK9822 does not send data back)

void spi_init(void);
// Transmit one byte to SK9822. Returns zero: the strip has no receive line.
char spi_write_read(char one_byte);

/* Send one uniform color to the whole covered strip; brightness is 0..31.
 * Returns false for invalid brightness. Success means sent, not acknowledged:
 * the strip has no feedback wire. Main-loop only; no EEPROM write here.
 */
bool spi_set_all_leds(uint8_t red, uint8_t green, uint8_t blue, uint8_t bright);

#endif // SPI_MANAGER_H
