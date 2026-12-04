// Main-Control module

// PIC16F886 Configuration Bit Settings

// 'C' source line config statements

// CONFIG1
#pragma config FOSC = HS        // Oscillator Selection bits (HS oscillator: High-speed crystal/resonator on RA6/OSC2/CLKOUT and RA7/OSC1/CLKIN)
#pragma config WDTE = OFF       // Watchdog Timer Enable bit (WDT disabled and can be enabled by SWDTEN bit of the WDTCON register)
#pragma config PWRTE = ON       // Power-up Timer Enable bit (PWRT enabled)
#pragma config MCLRE = ON       // RE3/MCLR pin function select bit (RE3/MCLR pin function is MCLR)
#pragma config CP = OFF         // Code Protection bit (Program memory code protection is disabled)
#pragma config CPD = OFF        // Data Code Protection bit (Data memory code protection is disabled)
#pragma config BOREN = OFF      // Brown Out Reset Selection bits (BOR disabled)
#pragma config IESO = OFF       // Internal External Switchover bit (Internal/External Switchover mode is disabled)
#pragma config FCMEN = OFF      // Fail-Safe Clock Monitor Enabled bit (Fail-Safe Clock Monitor is disabled)
#pragma config LVP = OFF        // Low Voltage Programming Enable bit (RB3 pin has digital I/O, HV on MCLR must be used for programming)

// CONFIG2
#pragma config BOR4V = BOR21V   // Brown-out Reset Selection bit (Brown-out Reset set to 2.1V)
#pragma config WRT = OFF        // Flash Program Memory Self Write Enable bits (Write protection off)

// #pragma config statements should precede project file includes.
// Use project enums instead of #define for ON and OFF

#include "system.h"
#include <stdbool.h>
#include <stdio.h>

#include "usart_manager.h"
#include "adc_manager.h"
#include "i2c_control.h"
#include "spi_manager.h"
#include "pwm_manager.h"
#include "eeprom_manager.h"

// Noise categories (Main-Control constraints)
#define NOISE_LOW   0       // 0 <= noise <= 400
#define NOISE_MID   1       // 401 <= noise <= 900
#define NOISE_HIGH  2       // 900 < noise

// TMR0 tick = 10 ms: Fcy = 7.3728 MHz / 4 = 1.8432 MHz, prescaler 1:128 -> 144 counts * 128 = 18432 cycles = 10 ms (exact)
#define TMR0_PRELOAD 112    // 256 - 144

#define TICKS_1S  100       // 100 ticks of 10 ms = 1 s
#define TICKS_5S  500       // 500 ticks of 10 ms = 5 s

// Main-Control attributes (only used inside this module)
static volatile bool flag_10ms = false;
static volatile bool flag_1s = false;
static volatile bool flag_5s = false;
static unsigned int counter_TMR0 = 0;
static volatile bool flag_command_pwm = false;
static volatile bool flag_command_LEDs = false;

static unsigned char temperature = 0;   // ºC
static unsigned int noise = 0;          // ADC reading
static unsigned char max_noise_cat = NOISE_LOW;
static unsigned int humidity = 0;       // %
static unsigned int luminosity = 0;     // lx
static unsigned int co2 = 0;            // ppm

static unsigned char last_pwm = 0;      // 0 - 100 %
static unsigned char last_LED_red = 0;  // 0 - 255
static unsigned char last_LED_green = 0;
static unsigned char last_LED_blue = 0;
static unsigned char last_LED_bright = 0; // 0 - 31

void init_ports(void)
{
}

void init_TMR0(void)
{
    OPTION_REGbits.T0CS = 0;        // Timer mode (FOSC/4)
    OPTION_REGbits.PSA = 0;         // Prescaler assigned to TMR0
    OPTION_REGbits.PS = 0b110;      // Prescaler 1:128
    TMR0 = TMR0_PRELOAD;
    INTCONbits.T0IF = 0;
    INTCONbits.T0IE = 1;
}

void init_system(void)
{
    init_ports();
    init_USART();
    adc_init();
    i2c_init();
    spi_init();
    pwm_init();
    init_EEPROM();
    init_TMR0();
}

// Returns the noise category (NOISE_LOW, NOISE_MID, NOISE_HIGH)
unsigned char convert_noise(unsigned int adc_value)
{
    // TODO
    return NOISE_LOW;
}

// Returns the relative humidity in %
unsigned int convert_humidity(unsigned int adc_value)
{
    // TODO
    return 0;
}

// Returns the temperature in ºC with no decimals
unsigned char convert_temp(unsigned int adc_value)
{
    // TODO
    return 0;
}

void __interrupt() INT_TMR0(void)
{
    TMR0 = TMR0_PRELOAD;

    flag_10ms = true;
    counter_TMR0++;

    if (counter_TMR0 % TICKS_1S == 0)
    {
        flag_1s = true;
    }

    if (counter_TMR0 >= TICKS_5S)
    {
        flag_5s = true;
        counter_TMR0 = 0;
    }

    INTCONbits.T0IF = 0;
}

void main(void)
{
    init_system();

    INTCONbits.GIE = 1;

    // TODO: CargandoConfiguracion -> load_last_config(), apply it or use the initial configuration

    while(1)
    {
        // TODO: Comandos -> flag_command_pwm / flag_command_LEDs

        // TODO: MedirRuido -> on flag_10ms

        if (flag_1s == true)
        {
            printf("Hola_1s\r\n");
            flag_1s = false;
        }

        if(flag_5s == true)
        {
            printf("HOLA_5S\r\n");
            flag_5s = false;
        }
    }
}
