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

#define _XTAL_FREQ 20000000 // necessary for __delay_us

#include <xc.h>
#include <stdbool.h>
#include <stdio.h>

// TMR0 tick = 10 ms: Fcy = 20 MHz / 4 = 5 MHz, prescaler 1:256 -> 195 counts * 256 = 49920 cycles = 9.984 ms
#define TMR0_PRELOAD 61     // 256 - 195

#define TICKS_1S  100       // 100 ticks of 10 ms = 1 s
#define TICKS_5S  500       // 500 ticks of 10 ms = 5 s

// ADC channels (according to the internal block diagram)
#define ADC_CH_NOISE        0   // AN0 / RA0 - Noise sensor
#define ADC_CH_TEMPERATURE  1   // AN1 / RA1 - LM35
#define ADC_CH_HUMIDITY     2   // AN2 / RA2 - HIH4000

// Acquisition time after selecting a channel: datasheet min TACQ = 11.5 us (AD132)
#define ADC_TACQ_US 12

volatile bool flag_10ms = false;
volatile bool flag_1s = false;
volatile bool flag_5s = false;
unsigned int counter_TMR0 = 0;

void init_ports(void)
{
}

void init_USART(void)
{
    TXSTAbits.BRGH = 1;
    BAUDCTLbits.BRG16 = 1;

    // SPBRGH:SPBRG = 520 -> FOSC / (4 * (520 + 1)) = 9597 baud (-0.03 % error)
    SPBRGH = 0x02;
    SPBRG = 0x08;           // 9600 baud rate with 20MHz Clock

    TXSTAbits.SYNC = 0;     // Asynchronous
    TXSTAbits.TX9 = 0;      // TX 8 data bit

    PIE1bits.TXIE = 0;      // Disable TX interrupt

    RCSTAbits.SPEN = 1;     // Serial port enable

    TXSTAbits.TXEN = 0;     // Reset transmitter
    TXSTAbits.TXEN = 1;     // Enable transmitter
}

void send_data(unsigned char data)
{
    while(!TXSTAbits.TRMT);
    TXREG = data;
}

/* It is needed for printf */
void putch(char c)
{
    send_data(c);
}

void adc_init(void)
{
    TRISAbits.TRISA0 = 1;   // RA0 input
    TRISAbits.TRISA1 = 1;   // RA1 input
    TRISAbits.TRISA2 = 1;   // RA2 input
    ANSELbits.ANS0 = 1;     // RA0 analog
    ANSELbits.ANS1 = 1;     // RA1 analog
    ANSELbits.ANS2 = 1;     // RA2 analog

    ADCON0bits.ADCS = 0b10; // FOSC/32 -> TAD = 1.6 us (datasheet min 1.6 us)

    ADCON1bits.VCFG1 = 0;   // Vref- = Vss
    ADCON1bits.VCFG0 = 0;   // Vref+ = Vdd

    ADCON1bits.ADFM = 1;    // Result right justified

    PIE1bits.ADIE = 0;      // Conversion end is polled, no ADC interrupt
    PIR1bits.ADIF = 0;

    ADCON0bits.CHS = ADC_CH_NOISE;
    ADCON0bits.ADON = 1;    // Turn on the A/D module
}

static unsigned int adc_read(unsigned char channel)
{
    ADCON0bits.CHS = channel;
    __delay_us(ADC_TACQ_US);        // Wait acquisition time before converting

    ADCON0bits.GO = 1;              // Start conversion (11 TAD = 17.6 us)
    while (ADCON0bits.GO);          // Wait until conversion ends
    PIR1bits.ADIF = 0;

    return ((unsigned int)ADRESH << 8) | ADRESL;
}

unsigned int adc_read_noise(void)
{
    return adc_read(ADC_CH_NOISE);
}

unsigned int adc_read_temperature(void)
{
    return adc_read(ADC_CH_TEMPERATURE);
}

unsigned int adc_read_humidity(void)
{
    return adc_read(ADC_CH_HUMIDITY);
}

void init_TMR0(void)
{
    OPTION_REGbits.T0CS = 0;        // Timer mode (FOSC/4)
    OPTION_REGbits.PSA = 0;         // Prescaler assigned to TMR0
    OPTION_REGbits.PS = 0b111;      // Prescaler 1:256
    TMR0 = TMR0_PRELOAD;
    INTCONbits.T0IF = 0;
    INTCONbits.T0IE = 1;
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
    init_ports();
    init_USART();
    adc_init();
    init_TMR0();

    INTCONbits.GIE = 1;

    while(1)
    {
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