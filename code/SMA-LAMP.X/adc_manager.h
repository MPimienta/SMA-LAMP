#ifndef ADC_MANAGER_H
#define ADC_MANAGER_H

// Valid samples are 0..1023; this value means the conversion did not finish
#define ADC_READ_ERROR 0xFFFFu

void adc_init(void);
unsigned int adc_read_noise(void);
unsigned int adc_read_temperature(void);
unsigned int adc_read_humidity(void);

#endif // ADC_MANAGER_H
