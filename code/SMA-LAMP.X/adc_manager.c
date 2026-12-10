#include "system.h"
#include "adc_manager.h"

// ADC channels (according to the internal block diagram)
#define ADC_CH_NOISE        0   // AN0 / RA0 - Noise sensor
#define ADC_CH_TEMPERATURE  1   // AN1 / RA1 - LM35
#define ADC_CH_HUMIDITY     2   // AN2 / RA2 - HIH4000

// Acquisition time after selecting a channel: datasheet min TACQ = 11.5 us (AD132)
#define ADC_TACQ_US 12

/* A conversion normally finishes in about 48 us. The bounded wait prevents
 * a disabled/stalled ADC from holding global interrupts off indefinitely.
 * Loop overhead makes the fault-only limit somewhat longer than 200 us. */
#define ADC_WAIT_POLLS 100u

void adc_init(void)
{
    TRISAbits.TRISA0 = 1;   // RA0 input
    TRISAbits.TRISA1 = 1;   // RA1 input
    TRISAbits.TRISA2 = 1;   // RA2 input
    ANSEL = 0x07;          // Only AN0, AN1 and AN2 are analog inputs
    ANSELH = 0x00;
    CM1CON0bits.C1ON = 0;  // Comparators must not take over sensor pins
    CM2CON0bits.C2ON = 0;

    ADCON0bits.ADCS = 0b10; // FOSC/32 -> TAD = 4.34 us (datasheet range 1.6 - 9 us)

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
    unsigned char remaining = ADC_WAIT_POLLS;

    ADCON0bits.CHS = channel;
    __delay_us(ADC_TACQ_US);        // Wait acquisition time before converting

    ADCON0bits.GO = 1;              // Start conversion (11 TAD = 47.7 us)
    while (ADCON0bits.GO && remaining != 0u)
    {
        __delay_us(2);
        --remaining;
    }
    if (ADCON0bits.GO)
    {
        ADCON0bits.GO = 0;         // Abort a stalled conversion
        PIR1bits.ADIF = 0;
        return ADC_READ_ERROR;
    }
    PIR1bits.ADIF = 0;

    return ((unsigned int)ADRESH << 8) | ADRESL;
}

unsigned int adc_read_noise(void)
{
    unsigned char interrupts_enabled = INTCONbits.GIE;
    unsigned char remaining = ADC_WAIT_POLLS;
    unsigned int result;

    INTCONbits.GIE = 0;
    /* Keep this ISR-facing path leaf-only: PIC16F886 has just eight hardware
     * return-stack entries. Do not call adc_read() here, even at -O0. */
    ADCON0bits.CHS = ADC_CH_NOISE;
    __delay_us(ADC_TACQ_US);
    ADCON0bits.GO = 1;
    while (ADCON0bits.GO && remaining != 0u)
    {
        __delay_us(2);
        --remaining;
    }
    if (ADCON0bits.GO)
    {
        ADCON0bits.GO = 0;
        result = ADC_READ_ERROR;
    }
    else
    {
        result = ((unsigned int)ADRESH << 8) | ADRESL;
    }
    PIR1bits.ADIF = 0;
    INTCONbits.GIE = interrupts_enabled;
    return result;
}

unsigned int adc_read_temperature(void)
{
    unsigned char interrupts_enabled = INTCONbits.GIE;
    unsigned int result;

    /* Protect channel selection, acquisition and conversion from the 10 ms
     * noise ISR. Restore the caller's state, including calls with GIE=0. */
    INTCONbits.GIE = 0;
    result = adc_read(ADC_CH_TEMPERATURE);
    INTCONbits.GIE = interrupts_enabled;
    return result;
}

unsigned int adc_read_humidity(void)
{
    unsigned char interrupts_enabled = INTCONbits.GIE;
    unsigned int result;

    INTCONbits.GIE = 0;
    result = adc_read(ADC_CH_HUMIDITY);
    INTCONbits.GIE = interrupts_enabled;
    return result;
}
