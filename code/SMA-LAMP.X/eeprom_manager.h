#ifndef EEPROM_MANAGER_H
#define EEPROM_MANAGER_H

#include <stdbool.h>
#include <stdint.h>

/* ENC-30 defaults as specified in the design report, section 5.8. */
#define EEPROM_DEFAULT_RED        255u
#define EEPROM_DEFAULT_GREEN      255u
#define EEPROM_DEFAULT_BLUE       255u
#define EEPROM_DEFAULT_BRIGHTNESS 16u
#define EEPROM_DEFAULT_PWM        0u

/* Main context only: this module is not reentrant and must not run in an ISR. */
void init_EEPROM(void);

/* Scan both records. On false, output parameters remain unchanged.
 * Call after init_EEPROM(), before save_config() or the update functions.
 * A valid record is restored without writing to EEPROM.
 */
bool load_last_config(unsigned char *pwm,
                      unsigned char *red, unsigned char *green,
                      unsigned char *blue, unsigned char *bright);

/* Save a full configuration after load_last_config() has completed its scan.
 * Brightness must be 0..31 and PWM 0..100. False reports invalid arguments,
 * an incomplete initial scan, timeout, or failed write verification.
 * An unchanged valid configuration succeeds without any EEPROM write.
 */
bool save_config(unsigned char pwm, unsigned char red, unsigned char green,
                 unsigned char blue, unsigned char bright);

/* These functions only persist values; applying SPI/PWM is the caller's job.
 * They require a valid configuration loaded or saved earlier this boot.
 */
bool update_LEDs(unsigned char red, unsigned char green,
                 unsigned char blue, unsigned char bright);
bool update_PWM(unsigned char pwm);

#endif // EEPROM_MANAGER_H
