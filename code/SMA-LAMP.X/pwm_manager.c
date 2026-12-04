// PWM-Manager module

#include "system.h"
#include "pwm_manager.h"

void pwm_init(void)
{
    // TODO: configure CCP1 (RC2) in PWM mode with Timer2
}

void pwm_update_duty_cycle(unsigned char duty_cycle)
{
    // TODO: convert 0 - 100 % into the CCPR1L:DC1B value
}