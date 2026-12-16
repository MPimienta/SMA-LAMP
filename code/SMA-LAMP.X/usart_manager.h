#ifndef USART_MANAGER_H
#define USART_MANAGER_H

void init_USART(void);
unsigned char read_data(void);
void send_data(unsigned char data);

#endif // USART_MANAGER_H
