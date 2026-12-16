// PWM-Manager module
// Fan PWM on CCP1 (RC2, single output) with Timer2 as time base

#include "system.h"
#include "pwm_manager.h"

// PWM period = (PR2 + 1) * 4 * TOSC * prescaler (DS41291F Eq. 11-1)
// 7.3728 MHz, prescaler 1:1, PR2 = 73 -> 7372800 / (4 * 74) = 24.9 kHz
#define PWM_PR2    73u
// Duty value for 100 %: 4 * (PR2 + 1) = 296 steps (about 8.2 bits)
#define PWM_STEPS  (4u * (PWM_PR2 + 1u))

void pwm_init(void)
{
    // RC2 stays an output driven low (init_ports): with a 0 % duty cycle the
    // CCP1 pin is never set, so no glitch reaches the fan during setup.
    PR2 = PWM_PR2;

    CCPR1L = 0;                     // 0 % duty cycle
    CCP1CONbits.DC1B = 0;
    CCP1CONbits.P1M = 0b00;         // Single output on P1A (RC2)
    CCP1CONbits.CCP1M = 0b1100;     // PWM mode, active high

    PIR1bits.TMR2IF = 0;
    PIE1bits.TMR2IE = 0;            // Timer2 only drives the PWM, no interrupt
    T2CONbits.T2CKPS = 0b00;        // Prescaler 1:1
    T2CONbits.TMR2ON = 1;           // Start Timer2
}

void pwm_update_duty_cycle(unsigned char duty_cycle)
{
    unsigned int duty;

    if (duty_cycle > 100u)
        duty_cycle = 100u;

    // 0 - 100 % into the 10-bit CCPR1L:DC1B value, rounded
    duty = ((unsigned int)duty_cycle * PWM_STEPS + 50u) / 100u;

    // Both parts are latched together at the start of the next period
    CCPR1L = (unsigned char)(duty >> 2);
    CCP1CONbits.DC1B = (unsigned char)(duty & 0x03u);
}
