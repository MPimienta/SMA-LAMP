/* EEPROM-Manager module
 * Two-slot EEPROM journal matching the design report, section 5.8.
 * Records: A 0x00..0x09, B 0x10..0x19.
 * 0 marker A5; 1 version; 2/3 sequence LE; 4/5/6 RGB; 7 brightness;
 * 8 PWM percentage; 9 negative sum of bytes 1..8.
 */
#include "system.h"
#include "eeprom_manager.h"

#define RECORD_SIZE 10u
#define SLOT_B       0x10u
#define VALID_MARKER 0xA5u
#define FORMAT_VERSION 1u
#define EEPROM_WAIT_POLLS 2000u

static bool cache_scanned;
static bool cache_valid;
static uint8_t active_slot;
static uint16_t active_sequence;
/* RGB, brightness, PWM, in the same order as record bytes 4..8. */
static uint8_t cached_values[5];

/* Inline polling saves a hardware-stack level. The 20 ms delay budget has
 * additional loop/interrupt overhead. Interrupts retain their caller state.
 */
#define WAIT_EEPROM_IDLE() do {                 \
    uint16_t polls = EEPROM_WAIT_POLLS;         \
    while (EECON1bits.WR) {                     \
        if (--polls == 0u)                      \
            return false;                      \
        __delay_us(10);                         \
    }                                          \
} while (0)

/* Caller has already waited for WR=0. Only this module accesses EEPROM. */
static uint8_t read_byte(uint8_t address)
{
    EEADR = address;
    EECON1bits.EEPGD = 0;
    EECON1bits.RD = 1;
    return EEDAT;
}

static bool write_byte_verified(uint8_t address, uint8_t value)
{
    uint8_t previous_gie;
    WAIT_EEPROM_IDLE();
    if (read_byte(address) == value)
        return true;

    EEADR = address;
    EEDAT = value;
    EECON1bits.EEPGD = 0;
    EECON1bits.WRERR = 0;
    PIR2bits.EEIF = 0;
    previous_gie = INTCONbits.GIE;
    INTCONbits.GIE = 0;
    EECON1bits.WREN = 1;
    EECON2 = 0x55;
    EECON2 = 0xAA;
    EECON1bits.WR = 1;
    /* Clearing WREN does not cancel the write already started (DS41291F 10.1.3). */
    EECON1bits.WREN = 0;
    INTCONbits.GIE = previous_gie;

    WAIT_EEPROM_IDLE();
    PIR2bits.EEIF = 0;
    if (EECON1bits.WRERR)
        return false;
    return read_byte(address) == value;
}

static bool read_record(uint8_t base, uint8_t *record)
{
    uint8_t i;
    uint8_t sum = 0;
    for (i = 0; i < RECORD_SIZE; ++i)
        record[i] = read_byte((uint8_t)(base + i));
    if (record[0] != VALID_MARKER || record[1] != FORMAT_VERSION
        || record[7] > 31u || record[8] > 100u)
        return false;
    for (i = 1; i < RECORD_SIZE; ++i)
        sum = (uint8_t)(sum + record[i]);
    return sum == 0u;
}

void init_EEPROM(void)
{
    PIE2bits.EEIE = 0;
    EECON1bits.WREN = 0;
    cache_scanned = false;
    cache_valid = false;
    active_slot = 0;
    active_sequence = 0;
    /* Defaults complete the first record when only LEDs or PWM is updated. */
    cached_values[0] = EEPROM_DEFAULT_RED;
    cached_values[1] = EEPROM_DEFAULT_GREEN;
    cached_values[2] = EEPROM_DEFAULT_BLUE;
    cached_values[3] = EEPROM_DEFAULT_BRIGHTNESS;
    cached_values[4] = EEPROM_DEFAULT_PWM;
}

bool load_last_config(unsigned char *pwm,
                      unsigned char *red, unsigned char *green,
                      unsigned char *blue, unsigned char *bright)
{
    uint8_t record_a[RECORD_SIZE];
    uint8_t record_b[RECORD_SIZE];
    uint8_t *selected;
    bool valid_a;
    bool valid_b;
    uint16_t sequence_a;
    uint16_t sequence_b;
    uint16_t difference;
    uint8_t i;
    if (pwm == 0 || red == 0 || green == 0 || blue == 0 || bright == 0)
        return false;
    cache_scanned = false;
    cache_valid = false;
    WAIT_EEPROM_IDLE();
    valid_a = read_record(0u, record_a);
    valid_b = read_record(SLOT_B, record_b);
    cache_scanned = true;
    if (!valid_a && !valid_b)
        return false;

    sequence_a = (uint16_t)record_a[2] | ((uint16_t)record_a[3] << 8);
    sequence_b = (uint16_t)record_b[2] | ((uint16_t)record_b[3] << 8);
    difference = (uint16_t)(sequence_b - sequence_a);
    /* A wins ties and the ambiguous half-range distance. A newly written B
     * is newer across 0xFFFF -> 0x0000; consecutive records differ by one.
     */
    if (valid_b && (!valid_a || (difference != 0u && difference < 0x8000u))) {
        selected = record_b;
        active_slot = SLOT_B;
        active_sequence = sequence_b;
    } else {
        selected = record_a;
        active_slot = 0;
        active_sequence = sequence_a;
    }
    for (i = 0; i < 5u; ++i)
        cached_values[i] = selected[4u + i];
    cache_valid = true;
    *red = cached_values[0];
    *green = cached_values[1];
    *blue = cached_values[2];
    *bright = cached_values[3];
    *pwm = cached_values[4];
    return true;
}

/* GuardarEEPROM: writes a full record into the slot that is not active. */
static bool save_config(unsigned char pwm, unsigned char red, unsigned char green,
                        unsigned char blue, unsigned char bright)
{
    uint8_t record[RECORD_SIZE];
    uint8_t target;
    uint8_t sum = 0;
    uint8_t i;
    uint16_t sequence;
    if (!cache_scanned || bright > 31u || pwm > 100u)
        return false;
    if (cache_valid && cached_values[0] == red && cached_values[1] == green
        && cached_values[2] == blue && cached_values[3] == bright
        && cached_values[4] == pwm)
        return true;

    target = cache_valid ? (active_slot ^ SLOT_B) : 0u;
    sequence = cache_valid ? (uint16_t)(active_sequence + 1u) : 0u;
    record[0] = VALID_MARKER;
    record[1] = FORMAT_VERSION;
    record[2] = (uint8_t)sequence;
    record[3] = (uint8_t)(sequence >> 8);
    record[4] = red;
    record[5] = green;
    record[6] = blue;
    record[7] = bright;
    record[8] = pwm;
    for (i = 1; i < 9u; ++i)
        sum = (uint8_t)(sum + record[i]);
    record[9] = (uint8_t)(0u - sum);

    /* The previously valid slot stays untouched. The new record is committed
     * only after every payload byte has been written and read back correctly.
     */
    if (!write_byte_verified(target, 0u))
        return false;
    for (i = 1; i < RECORD_SIZE; ++i) {
        if (!write_byte_verified((uint8_t)(target + i), record[i]))
            return false;
    }
    if (!write_byte_verified(target, VALID_MARKER))
        return false;

    for (i = 0; i < 5u; ++i)
        cached_values[i] = record[4u + i];
    active_slot = target;
    active_sequence = sequence;
    cache_valid = true;
    return true;
}

bool update_LEDs(unsigned char red, unsigned char green,
                 unsigned char blue, unsigned char bright)
{
    return save_config(cached_values[4], red, green, blue, bright);
}

bool update_PWM(unsigned char pwm)
{
    return save_config(pwm, cached_values[0], cached_values[1],
                       cached_values[2], cached_values[3]);
}
