#ifndef EEPROM_MANAGER_H
#define EEPROM_MANAGER_H

#include <stdbool.h>
#include <stdint.h>

/* ENC-30 initial configuration: intermediate white light, fan off. */
#define EEPROM_DEFAULT_RED        255u
#define EEPROM_DEFAULT_GREEN      255u
#define EEPROM_DEFAULT_BLUE       255u
#define EEPROM_DEFAULT_BRIGHTNESS 16u
#define EEPROM_DEFAULT_PWM        0u

/* Main context only: this module is not reentrant and must not run in an ISR. */
void init_EEPROM(void);

/* Scan both records. On false, output parameters remain unchanged.
 * Call after init_EEPROM() and before the update functions.
 * A valid record is restored without writing to EEPROM.
 */
bool load_last_config(unsigned char *pwm,
                      unsigned char *red, unsigned char *green,
                      unsigned char *blue, unsigned char *bright);

/* Persist the values only; applying them to SPI/PWM is the caller's job.
 * The values not passed are kept from the last loaded or saved configuration,
 * or the defaults above if none exists. Brightness 0..31, PWM 0..100.
 * False reports invalid arguments, no completed scan, timeout or a failed
 * write verification. An unchanged configuration is not written again.
 */
bool update_LEDs(unsigned char red, unsigned char green,
                 unsigned char blue, unsigned char bright);
bool update_PWM(unsigned char pwm);

#endif // EEPROM_MANAGER_H
