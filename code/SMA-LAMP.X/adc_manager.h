#ifndef ADC_MANAGER_H
#define ADC_MANAGER_H

void adc_init(void);
unsigned int adc_read_noise(void);
unsigned int adc_read_temperature(void);
unsigned int adc_read_humidity(void);

#endif // ADC_MANAGER_H