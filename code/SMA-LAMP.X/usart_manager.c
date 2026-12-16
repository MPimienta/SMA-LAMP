#include "system.h"
#include "usart_manager.h"

void init_USART(void)
{
    // Keep the existing serial console as the backend for printf.
    TRISCbits.TRISC6 = 1; // EUSART controls TX when SPEN/TXEN are enabled.
    TRISCbits.TRISC7 = 1;
    TXSTAbits.BRGH = 1;
    BAUDCTLbits.BRG16 = 1;
    BAUDCTLbits.ABDEN = 0;
    BAUDCTLbits.WUE = 0;
    BAUDCTLbits.SCKP = 0;

    // SPBRGH:SPBRG = 191 -> FOSC / (4 * (191 + 1)) = 7372800 / 768 = 9600 baud (0 % error)
    SPBRGH = 0x00;
    SPBRG = 0xBF;           // 9600 baud rate with 7.3728 MHz Clock

    TXSTAbits.SYNC = 0;     // Asynchronous
    TXSTAbits.TX9 = 0;      // TX 8 data bit

    PIE1bits.TXIE = 0;      // Disable TX interrupt
    PIE1bits.RCIE = 0;
    RCSTAbits.CREN = 0;     // Console output only.

    RCSTAbits.SPEN = 1;     // Serial port enable

    TXSTAbits.TXEN = 0;     // Reset transmitter
    TXSTAbits.TXEN = 1;     // Enable transmitter
}

void send_data(unsigned char data)
{
    while(!PIR1bits.TXIF);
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
    // Leaf function: printf and the ISR share the PIC's eight-level stack.
    // Waiting for TXREG space leaves Timer0 interrupts enabled.
    while(!PIR1bits.TXIF);
    TXREG = (unsigned char)c;
}
