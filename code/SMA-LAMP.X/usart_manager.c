#include "system.h"
#include "usart_manager.h"

void init_USART(void)
{
    TXSTAbits.BRGH = 1;
    BAUDCTLbits.BRG16 = 1;

    // SPBRGH:SPBRG = 520 -> FOSC / (4 * (520 + 1)) = 9597 baud (-0.03 % error)
    SPBRGH = 0x02;
    SPBRG = 0x08;           // 9600 baud rate with 20MHz Clock

    TXSTAbits.SYNC = 0;     // Asynchronous
    TXSTAbits.TX9 = 0;      // TX 8 data bit

    PIE1bits.TXIE = 0;      // Disable TX interrupt

    RCSTAbits.SPEN = 1;     // Serial port enable

    TXSTAbits.TXEN = 0;     // Reset transmitter
    TXSTAbits.TXEN = 1;     // Enable transmitter
}

void send_data(unsigned char data)
{
    while(!TXSTAbits.TRMT);
    TXREG = data;
}

unsigned char read_data(void)
{
    // TODO: receiving part
    return 0;
}

/* It is needed for printf */
void putch(char c)
{
    send_data(c);
}