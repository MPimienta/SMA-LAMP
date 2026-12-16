#ifndef PWM_MANAGER_H
#define PWM_MANAGER_H

void pwm_init(void);

// duty_cycle: 0 - 100 % (values above 100 are treated as 100)
void pwm_update_duty_cycle(unsigned char duty_cycle);

#endif // PWM_MANAGER_H
