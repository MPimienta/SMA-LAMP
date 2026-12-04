#ifndef EEPROM_MANAGER_H
#define EEPROM_MANAGER_H

#include <stdbool.h>

void init_EEPROM(void);

// Returns true if a saved configuration exists, and fills the parameters with it
bool load_last_config(unsigned char *pwm,
                      unsigned char *red, unsigned char *green,
                      unsigned char *blue, unsigned char *bright);

void update_LEDs(unsigned char red, unsigned char green,
                 unsigned char blue, unsigned char bright);

void update_PWM(unsigned char pwm);

#endif // EEPROM_MANAGER_H