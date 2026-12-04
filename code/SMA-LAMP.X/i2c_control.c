// I2C-Control module
// General routines for i2c comunications, based on i2c-v2.c (norberto)

#include "system.h"
#include "i2c_control.h"

// Standard speed (max 100 kHz): FOSC / (4 * (SSPADD + 1)) = 7.3728 MHz / (4 * 19) = 97 kHz
// (SSPADD = 17 would give 102.4 kHz, above the 100 kHz standard-mode limit)
#define I2C_SSPADD 18

void i2c_init(void)
{
    TRISCbits.TRISC3 = 1;       // SCL as input (driven by MSSP, open drain)
    TRISCbits.TRISC4 = 1;       // SDA as input (driven by MSSP, open drain)

    SSPSTATbits.SMP = 1;        // Slew rate control disabled for 100 kHz
    SSPSTATbits.CKE = 0;        // I2C levels

    SSPADD = I2C_SSPADD;

    SSPCONbits.SSPM = 0b1000;   // I2C Master mode, clock = FOSC / (4 * (SSPADD + 1))
    SSPCONbits.SSPEN = 1;       // Enable MSSP

    PIE1bits.SSPIE = 0;         // End of each event is polled
    PIR1bits.SSPIF = 0;
}

static void wait_MSSP(void)
{
    while(!PIR1bits.SSPIF);

    PIR1bits.SSPIF = 0;
    return;
}

void i2c_start(void)
{
    SSPCON2bits.SEN = 1;
    wait_MSSP(); //Wait to complete
    return;
}

void i2c_stop(void)
{
    SSPCON2bits.PEN = 1;
    wait_MSSP(); //Wait to complete
    return;
}

void i2c_rstart(void)
{
    SSPCON2bits.RSEN = 1;
    wait_MSSP(); //Wait to complete
    return;
}

unsigned char i2c_write(unsigned char I2C_data)
{
    SSPBUF = I2C_data;
    wait_MSSP(); //Wait to complete
    return((unsigned char)!SSPCON2bits.ACKSTAT);  //Returns 1 if byte is acknowledge
}

// master_ack = 1 => acknowledge. master_ack = 0 => not acknowledge
// Master must start (or restart) comunications first and send
// address with the lower bit set.
unsigned char i2c_read(char master_ack)
{
    unsigned char I2C_data;

    SSPCON2bits.RCEN = 1;
    wait_MSSP(); // Wait for data

    I2C_data = SSPBUF; // It is necessary to read the buffer for SCL progress

    if(master_ack)
        SSPCON2bits.ACKDT = 0;
    else
        SSPCON2bits.ACKDT = 1;

    SSPCON2bits.ACKEN = 1;
    wait_MSSP();
    return(I2C_data);
}