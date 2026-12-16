// USART-Manager module

#include "system.h"
#include "usart_manager.h"

void init_USART(void)
{
    TRISCbits.TRISC6 = 1;   // EUSART takes over TX when SPEN/TXEN are set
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

    RCSTAbits.RX9 = 0;      // RX 8 data bit

    PIE1bits.TXIE = 0;      // Disable TX interrupt
    PIE1bits.RCIE = 0;      // RX interrupt is enabled by Main-Control (configurarPIE)
    RCSTAbits.CREN = 1;     // Enable receiver

    RCSTAbits.SPEN = 1;     // Serial port enable

    TXSTAbits.TXEN = 0;     // Reset transmitter
    TXSTAbits.TXEN = 1;     // Enable transmitter
}

// Returns the oldest received byte. Reading RCREG clears RCIF.
unsigned char read_data(void)
{
    if (RCSTAbits.OERR)
    {
        // Overrun: the receiver stops until CREN is toggled (DS41291F 12.1.2.5).
        // The bytes still in the FIFO remain readable.
        RCSTAbits.CREN = 0;
        RCSTAbits.CREN = 1;
    }
    return RCREG;
}

void send_data(unsigned char data)
{
    while(!PIR1bits.TXIF);  // Wait until TXREG is empty
    TXREG = data;
}
