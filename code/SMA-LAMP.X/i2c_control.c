/* MSSP I2C master. All waits are bounded; Timer0 interrupts remain enabled. */
#include "system.h"
#include "i2c_control.h"

/* 7.3728 MHz / (4 * 19) = 97.011 kHz, below the 100 kHz iAQ limit. */
#define I2C_SSPADD 18u

/* About 20 ms of delay budget per wait, plus polling and ISR overhead.
 * This is a bounded recovery budget, not a sensor conversion timer. Clock
 * stretching is handled by MSSP; a stuck line cannot stop the main loop forever.
 */
#define I2C_WAIT_POLLS 2000u

static uint8_t last_error;

/* These internal operations intentionally expand inline even with XC8 -O0.
 * PIC16F886 has only eight hardware stack levels, shared with the ISR. Nested
 * wait -> fault -> recovery helper calls would exceed that limit in a sensor
 * transaction. Each public I2C function below is therefore a leaf function.
 */
#define MSSP_RESET() do {                       \
    volatile uint8_t discarded;                 \
    SSPCONbits.SSPEN = 0;                       \
    TRISCbits.TRISC3 = 1;                       \
    TRISCbits.TRISC4 = 1;                       \
    SSPCON2 = 0;                               \
    discarded = SSPBUF;                        \
    (void)discarded;                           \
    SSPSTATbits.SMP = 1;                        \
    SSPSTATbits.CKE = 0;                        \
    SSPADD = I2C_SSPADD;                        \
    SSPCON = 0x28;                             \
    PIR1bits.SSPIF = 0;                         \
    PIR2bits.BCLIF = 0;                         \
} while (0)

/* Used only inside checked bool functions with an i2c_failed exit label. */
#define I2C_WAIT_UNTIL(condition) do {          \
    uint16_t remaining = I2C_WAIT_POLLS;        \
    for (;;) {                                 \
        if (PIR2bits.BCLIF || SSPCONbits.WCOL) { \
            last_error = I2C_ERROR_COLLISION;   \
            goto i2c_failed;                   \
        }                                      \
        if (SSPCONbits.SSPOV) {                 \
            last_error = I2C_ERROR_OVERFLOW;    \
            goto i2c_failed;                   \
        }                                      \
        if (condition)                         \
            break;                             \
        if (--remaining == 0u) {               \
            last_error = I2C_ERROR_TIMEOUT;     \
            goto i2c_failed;                   \
        }                                      \
        __delay_us(10);                        \
    }                                          \
} while (0)

#define I2C_WAIT_IDLE() \
    I2C_WAIT_UNTIL((SSPCON2 & 0x1Fu) == 0u && !SSPSTATbits.R_nW)

#define I2C_WAIT_EVENT() do {                   \
    I2C_WAIT_UNTIL(PIR1bits.SSPIF);              \
    PIR1bits.SSPIF = 0;                         \
} while (0)

/* Release the master without transmitting arbitrary bytes. An external device
 * that holds a line low still needs its electrical fault corrected.
 */
#define I2C_FAILURE_EXIT()                      \
    i2c_failed:                                \
    MSSP_RESET();                              \
    return false

void i2c_init(void)
{
    PIE1bits.SSPIE = 0;
    PIE2bits.BCLIE = 0;
    MSSP_RESET();
    last_error = I2C_ERROR_NONE;
}

uint8_t i2c_get_error(void)
{
    return last_error;
}

bool i2c_start(void)
{
    last_error = I2C_ERROR_NONE;
    I2C_WAIT_IDLE();
    /* A fresh transaction starts only after both physical lines are released. */
    I2C_WAIT_UNTIL(PORTCbits.RC3 && PORTCbits.RC4);
    PIR1bits.SSPIF = 0;
    SSPCON2bits.SEN = 1;
    I2C_WAIT_EVENT();
    return true;
    I2C_FAILURE_EXIT();
}

bool i2c_stop(void)
{
    I2C_WAIT_IDLE();
    PIR1bits.SSPIF = 0;
    SSPCON2bits.PEN = 1;
    I2C_WAIT_EVENT();
    return true;
    I2C_FAILURE_EXIT();
}

bool i2c_rstart(void)
{
    I2C_WAIT_IDLE();
    PIR1bits.SSPIF = 0;
    SSPCON2bits.RSEN = 1;
    I2C_WAIT_EVENT();
    return true;
    I2C_FAILURE_EXIT();
}

bool i2c_write(uint8_t data)
{
    I2C_WAIT_IDLE();
    PIR1bits.SSPIF = 0;
    SSPBUF = data;
    I2C_WAIT_EVENT();
    if (SSPCON2bits.ACKSTAT) {
        last_error = I2C_ERROR_NACK;
        return false;
    }
    return true;
    I2C_FAILURE_EXIT();
}

bool i2c_read(uint8_t master_ack, uint8_t *data)
{
    uint8_t received;
    if (data == 0) {
        last_error = I2C_ERROR_ARGUMENT;
        return false;
    }
    I2C_WAIT_IDLE();
    PIR1bits.SSPIF = 0;
    SSPCON2bits.RCEN = 1;
    I2C_WAIT_EVENT();
    received = SSPBUF;
    SSPCON2bits.ACKDT = master_ack ? 0 : 1;
    PIR1bits.SSPIF = 0;
    SSPCON2bits.ACKEN = 1;
    I2C_WAIT_EVENT();
    *data = received;
    return true;
    I2C_FAILURE_EXIT();
}
