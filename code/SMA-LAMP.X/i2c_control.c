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
static uint8_t active_operation;
static uint8_t active_phase;
static uint8_t active_tx;
uint8_t i2c_fault_operation;
uint8_t i2c_fault_phase;
uint8_t i2c_fault_tx;
uint8_t i2c_fault_portc;
uint8_t i2c_fault_sspstat;
uint8_t i2c_fault_sspcon2;

/* A single leaf helper avoids duplicating the snapshot in every polling path.
 * It is never called from the ISR or from printf. */
static void record_error(uint8_t code)
{
    if (last_error == I2C_ERROR_NONE) {
        last_error = code;
        i2c_fault_operation = active_operation;
        i2c_fault_phase = active_phase;
        i2c_fault_tx = active_tx;
        i2c_fault_portc = PORTC;
        i2c_fault_sspstat = SSPSTAT;
        i2c_fault_sspcon2 = SSPCON2;
    }
}
#define I2C_RECORD_ERROR(code) record_error(code)

/* These internal operations intentionally expand inline even with XC8 -O0.
 * PIC16F886 has only eight hardware stack levels, shared with the ISR. Nested
 * wait -> fault -> recovery helper calls would exceed that limit in a sensor
 * transaction. Only the leaf diagnostic helper is called on failure.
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
            I2C_RECORD_ERROR(I2C_ERROR_COLLISION); \
            goto i2c_failed;                   \
        }                                      \
        if (SSPCONbits.SSPOV) {                 \
            I2C_RECORD_ERROR(I2C_ERROR_OVERFLOW); \
            goto i2c_failed;                   \
        }                                      \
        if (condition)                         \
            break;                             \
        if (--remaining == 0u) {               \
            I2C_RECORD_ERROR(I2C_ERROR_TIMEOUT); \
            goto i2c_failed;                   \
        }                                      \
        __delay_us(10);                        \
    }                                          \
} while (0)

#define I2C_WAIT_IDLE() do {                    \
    active_phase = I2C_PHASE_IDLE;             \
    I2C_WAIT_UNTIL((SSPCON2 & 0x1Fu) == 0u && !SSPSTATbits.R_nW); \
} while (0)

#define I2C_WAIT_EVENT() do {                   \
    active_phase = I2C_PHASE_EVENT;            \
    I2C_WAIT_UNTIL(PIR1bits.SSPIF);              \
    PIR1bits.SSPIF = 0;                         \
} while (0)

/* Release the master without transmitting arbitrary bytes. This does not
 * clear a slave holding the bus or correct an electrical level mismatch.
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
    active_operation = I2C_OP_START;
    active_tx = 0;
    i2c_fault_operation = 0;
    i2c_fault_phase = 0;
    i2c_fault_tx = 0;
    i2c_fault_portc = 0;
    i2c_fault_sspstat = 0;
    i2c_fault_sspcon2 = 0;
    I2C_WAIT_IDLE();
    /* A fresh transaction starts only after both digital inputs read high. */
    active_phase = I2C_PHASE_LINES;
    I2C_WAIT_UNTIL(PORTCbits.RC3 && PORTCbits.RC4);
    PIR1bits.SSPIF = 0;
    SSPCON2bits.SEN = 1;
    I2C_WAIT_EVENT();
    return true;
    I2C_FAILURE_EXIT();
}

bool i2c_stop(void)
{
    active_operation = I2C_OP_STOP;
    I2C_WAIT_IDLE();
    PIR1bits.SSPIF = 0;
    SSPCON2bits.PEN = 1;
    I2C_WAIT_EVENT();
    return true;
    I2C_FAILURE_EXIT();
}

bool i2c_rstart(void)
{
    active_operation = I2C_OP_RESTART;
    I2C_WAIT_IDLE();
    PIR1bits.SSPIF = 0;
    SSPCON2bits.RSEN = 1;
    I2C_WAIT_EVENT();
    return true;
    I2C_FAILURE_EXIT();
}

bool i2c_write(uint8_t data)
{
    active_operation = I2C_OP_WRITE;
    active_tx = data;
    I2C_WAIT_IDLE();
    PIR1bits.SSPIF = 0;
    SSPBUF = data;
    I2C_WAIT_EVENT();
    active_phase = I2C_PHASE_ACK;
    if (SSPCON2bits.ACKSTAT) {
        I2C_RECORD_ERROR(I2C_ERROR_NACK);
        return false;
    }
    return true;
    I2C_FAILURE_EXIT();
}

bool i2c_read(uint8_t master_ack, uint8_t *data)
{
    uint8_t received;
    active_operation = I2C_OP_RECEIVE;
    if (data == 0) {
        I2C_RECORD_ERROR(I2C_ERROR_ARGUMENT);
        return false;
    }
    I2C_WAIT_IDLE();
    PIR1bits.SSPIF = 0;
    SSPCON2bits.RCEN = 1;
    I2C_WAIT_EVENT();
    received = SSPBUF;
    active_operation = I2C_OP_ACK;
    SSPCON2bits.ACKDT = master_ack ? 0 : 1;
    PIR1bits.SSPIF = 0;
    SSPCON2bits.ACKEN = 1;
    I2C_WAIT_EVENT();
    *data = received;
    return true;
    I2C_FAILURE_EXIT();
}
