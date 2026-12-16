#ifndef ADC_MANAGER_H
#define ADC_MANAGER_H

#define ADC_READ_ERROR 0xFFFFu
#define ADC_TACQ_US 12
#define ADC_WAIT_POLLS 100u

/* Requires system.h and GIE=0. Expand in the ISR to avoid consuming another
 * hardware return-stack level while the foreground is inside printf.
 * result must be an unsigned-int lvalue without side effects. */
#define ADC_READ_NOISE_ISR(result) do {                       \
    unsigned char adc_polls = ADC_WAIT_POLLS;                 \
    ADCON0bits.CHS = 0;                                      \
    __delay_us(ADC_TACQ_US);                                  \
    ADCON0bits.GO = 1;                                       \
    while (ADCON0bits.GO && adc_polls != 0u) {                \
        __delay_us(2);                                       \
        --adc_polls;                                        \
    }                                                       \
    if (ADCON0bits.GO) {                                     \
        ADCON0bits.GO = 0;                                   \
        (result) = ADC_READ_ERROR;                           \
    } else {                                                \
        (result) = ((unsigned int)ADRESH << 8) | ADRESL;       \
    }                                                       \
    PIR1bits.ADIF = 0;                                       \
} while (0)

/* Valid samples are 0..1023; ADC_READ_ERROR indicates a conversion timeout.
 * Reads preserve GIE and serialize access with the Timer0 noise sampler.
 * The Timer0 ISR uses ADC_READ_NOISE_ISR directly instead of a function call. */
void adc_init(void);
unsigned int adc_read_noise(void);
unsigned int adc_read_temperature(void);
unsigned int adc_read_humidity(void);

#endif // ADC_MANAGER_H
