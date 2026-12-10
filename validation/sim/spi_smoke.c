// Standalone simulator test. Do not add this file to the production project.
// Build with spi_manager.c, i2c_control.c and adc_manager.c, without sma_lamp.c.

#pragma config FOSC = HS
#pragma config WDTE = OFF
#pragma config PWRTE = ON
#pragma config MCLRE = ON
#pragma config CP = OFF
#pragma config CPD = OFF
#pragma config BOREN = OFF
#pragma config IESO = OFF
#pragma config FCMEN = OFF
#pragma config LVP = OFF
#pragma config BOR4V = BOR21V
#pragma config WRT = OFF

#include "system.h"
#include "spi_manager.h"
#include "i2c_control.h"
#include "adc_manager.h"

// Fixed shared-RAM address allows inspection when loading a plain HEX file.
// 0 = running, 1 = passed, other values identify a failed check below.
volatile unsigned char test_result __at(0x70);

static const unsigned char patterns[] = {
    0x00, 0xFF, 0x80, 0x01, 0xAA, 0x55, 0x3C, 0xA5
};

void main(void)
{
    unsigned char index;
    unsigned char saved_trisc;
    unsigned char saved_ansel;
    unsigned char saved_sspcon;
    unsigned char saved_sspadd;

    test_result = 0;
    adc_init();
    i2c_init();
    saved_trisc = TRISC;
    saved_ansel = ANSEL;
    saved_sspcon = SSPCON;
    saved_sspadd = SSPADD;

    spi_init();
    if ((TRISC & 0x21u) != 0 || (PORTC & 0x21u) != 0)
        test_result = 2;

    // Enable GIE with every interrupt source disabled. SPI must preserve GIE.
    INTCONbits.GIE = 1;
    for (index = 0; index < sizeof(patterns); ++index)
    {
        if (spi_write_read((char)patterns[index]) != 0)
            test_result = 3;
    }

    if (!INTCONbits.GIE || (PORTC & 0x21u) != 0)
        test_result = 4;
    if ((TRISC & 0xDEu) != (saved_trisc & 0xDEu))
        test_result = 5;
    if (ANSEL != saved_ansel || SSPCON != saved_sspcon || SSPADD != saved_sspadd)
        test_result = 6;

    if (test_result == 0)
        test_result = 1;
    while (1)
        ;
}
