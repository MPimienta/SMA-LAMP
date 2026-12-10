#ifndef ADC_MANAGER_H
#define ADC_MANAGER_H

#define ADC_READ_ERROR 0xFFFFu

/* Valid samples are 0..1023; ADC_READ_ERROR indicates a conversion timeout.
 * Reads preserve GIE and serialize access with the Timer0 noise sampler.
 * adc_read_noise is a leaf function to limit ISR hardware-stack use. */
void adc_init(void);
unsigned int adc_read_noise(void);
unsigned int adc_read_temperature(void);
unsigned int adc_read_humidity(void);

#endif // ADC_MANAGER_H
