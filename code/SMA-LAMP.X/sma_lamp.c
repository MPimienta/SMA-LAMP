// Main-Control module

// PIC16F886 Configuration Bit Settings

// 'C' source line config statements

// CONFIG1
#pragma config FOSC = HS        // Oscillator Selection bits (HS oscillator: High-speed crystal/resonator on RA6/OSC2/CLKOUT and RA7/OSC1/CLKIN)
#pragma config WDTE = OFF       // Watchdog Timer Enable bit (WDT disabled and can be enabled by SWDTEN bit of the WDTCON register)
#pragma config PWRTE = ON       // Power-up Timer Enable bit (PWRT enabled)
#pragma config MCLRE = ON       // RE3/MCLR pin function select bit (RE3/MCLR pin function is MCLR)
#pragma config CP = OFF         // Code Protection bit (Program memory code protection is disabled)
#pragma config CPD = OFF        // Data Code Protection bit (Data memory code protection is disabled)
#pragma config BOREN = OFF      // Brown Out Reset Selection bits (BOR disabled)
#pragma config IESO = OFF       // Internal External Switchover bit (Internal/External Switchover mode is disabled)
#pragma config FCMEN = OFF      // Fail-Safe Clock Monitor Enabled bit (Fail-Safe Clock Monitor is disabled)
#pragma config LVP = OFF        // Low Voltage Programming Enable bit (RB3 pin has digital I/O, HV on MCLR must be used for programming)

// CONFIG2
#pragma config BOR4V = BOR21V   // Brown-out Reset Selection bit (Brown-out Reset set to 2.1V)
#pragma config WRT = OFF        // Flash Program Memory Self Write Enable bits (Write protection off)

// #pragma config statements should precede project file includes.
// Use project enums instead of #define for ON and OFF

#include "system.h"
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include "usart_manager.h"
#include "adc_manager.h"
#include "sensor_values.h"
#include "i2c_control.h"
#include "i2c_sensors.h"
#include "spi_manager.h"
#include "pwm_manager.h"
#include "eeprom_manager.h"

// Noise categories (Main-Control constraints)
#define NOISE_LOW   0       // 0 <= noise <= 400
#define NOISE_MID   1       // 401 <= noise <= 900
#define NOISE_HIGH  2       // 900 < noise

// TMR0 tick = 10 ms: Fcy = 7.3728 MHz / 4 = 1.8432 MHz, prescaler 1:128 -> 144 counts * 128 = 18432 cycles = 10 ms (exact)
#define TMR0_PRELOAD 112    // 256 - 144

#define TICKS_1S  100       // 100 ticks of 10 ms = 1 s
#define TICKS_5S  500       // 500 ticks of 10 ms = 5 s

// Main-Control attributes (only used inside this module)
static volatile bool flag_10ms = false;
static volatile bool flag_1s = false;
static volatile bool flag_5s = false;
static unsigned int counter_TMR0 = 0;
static volatile bool flag_command_pwm = false;
static volatile bool flag_command_LEDs = false;

static unsigned char temperature = 0;   // ºC
static unsigned int noise = 0;          // ADC reading
static unsigned char max_noise_cat = NOISE_LOW;
static unsigned int humidity = 0;       // %
static unsigned int luminosity = 0;     // lx
static unsigned int co2 = 0;            // ppm

static unsigned char last_pwm = 0;      // 0 - 100 %
static unsigned char last_LED_red = 0;  // 0 - 255
static unsigned char last_LED_green = 0;
static unsigned char last_LED_blue = 0;
static unsigned char last_LED_bright = 0; // 0 - 31

// Inspect these flags in the debugger when checking startup persistence.
volatile bool config_restored;
volatile bool config_saved;
volatile bool leds_applied;

void init_ports(void)
{
    // Keep the fan off; full PWM control is a separate, unfinished module.
    PORTCbits.RC2 = 0;
    TRISCbits.TRISC2 = 0;
}
// 144 * 128 instruction cycles = 10 ms nominal at Fosc = 7.3728 MHz.
// Interrupt entry/reload latency adds a small measured timing error.
#define TMR0_PRELOAD 112u
#define TICKS_PER_SECOND 100u

static volatile bool noise_report_pending;
static volatile bool sensors_report_pending;
static volatile uint8_t noise_report_category;
static volatile bool noise_report_valid;
static uint8_t ticks_in_second;
static uint8_t seconds_in_period;
static uint8_t noise_window_max;
static bool noise_window_valid;

// Inspect these in the debugger; invalid readings are printed as unavailable.
volatile uint16_t last_adc_noise;
volatile uint16_t last_adc_temperature;
volatile uint16_t last_adc_humidity;
volatile uint8_t sensor_valid_mask;
volatile uint16_t noise_adc_errors;
volatile uint16_t noise_windows_merged;
#define VALID_TEMPERATURE 0x01u
#define VALID_HUMIDITY    0x02u
#define VALID_LIGHT       0x04u
#define VALID_AIR         0x08u

static void init_TMR0(void)
{
    OPTION_REGbits.T0CS = 0;
    OPTION_REGbits.PSA = 0;
    OPTION_REGbits.PS = 0b110;
    TMR0 = TMR0_PRELOAD;
    INTCONbits.T0IF = 0;
    INTCONbits.T0IE = 1;
}

static void init_system(void)
{
    INTCONbits.GIE = 0;
    INTCONbits.PEIE = 0;
    init_ports();
    init_USART();
    adc_init();
    i2c_init();
    spi_init();
    pwm_init();
    init_EEPROM();
    // Timer0 starts after EEPROM restoration and the first LED frame.
    init_TMR0();
    INTCONbits.GIE = 1;
    // Timer0 continues sampling noise during the light sensor's integration wait.
    sensors_i2c_init();
}

void __interrupt() INT_TMR0(void)
{
    uint16_t raw;
    uint8_t category;
    if (!INTCONbits.T0IE || !INTCONbits.T0IF)
        return;

    TMR0 = TMR0_PRELOAD;
    INTCONbits.T0IF = 0;

    // Sampling here prevents USART traffic and I2C clock stretching from
    // silently losing 10 ms samples. The main ADC reads protect the shared ADC.
    ADC_READ_NOISE_ISR(raw);
    last_adc_noise = raw;
    if (raw != ADC_READ_ERROR) {
        category = (raw <= 400u) ? 0u : ((raw <= 900u) ? 1u : 2u);
        if (category > noise_window_max)
            noise_window_max = category;
        noise_window_valid = true;
    } else {
        noise_adc_errors++;
    }

    if (++ticks_in_second >= TICKS_PER_SECOND) {
        ticks_in_second = 0;
        if (noise_report_pending) {
            // Should not occur with bounded I2C waits; retain the highest
            // category and expose an overrun instead of silently losing it.
            noise_windows_merged++;
            if (noise_window_max > noise_report_category)
                noise_report_category = noise_window_max;
            noise_report_valid = noise_report_valid || noise_window_valid;
        } else {
            noise_report_category = noise_window_max;
            noise_report_valid = noise_window_valid;
        }
        noise_report_pending = true;
        noise_window_max = 0;
        noise_window_valid = false;
        if (++seconds_in_period >= 5u) {
            seconds_in_period = 0;
            sensors_report_pending = true;
        }
    }
}

/* Format integers before printf. The full numeric formatter in XC8's C99
 * library exceeds this PIC's eight-level stack when interrupts are enabled.
 * Passing only %s keeps the standard printf implementation and fits the stack.
 * Buffers passed here must provide at least 8 bytes (including the terminator).
 */
static void format_unsigned(uint16_t value, char *text)
{
    char reversed[5];
    uint8_t count = 0;
    uint8_t pos = 0;
    do {
        reversed[count++] = (char)('0' + value % 10u);
        value /= 10u;
    } while (value != 0u);
    while (count != 0u)
        text[pos++] = reversed[--count];
    text[pos] = '\0';
}

static void format_temperature(uint16_t centi_c, char *text)
{
    uint8_t pos = 0;
    uint8_t fraction = (uint8_t)(centi_c % 100u);
    format_unsigned(centi_c / 100u, text);
    while (text[pos] != '\0')
        ++pos;
    text[pos++] = '.';
    text[pos++] = (char)('0' + fraction / 10u);
    text[pos++] = (char)('0' + fraction % 10u);
    text[pos] = '\0';
}

static void format_hex_byte(uint8_t value, char *text)
{
    uint8_t high = value >> 4;
    uint8_t low = value & 15u;
    text[0] = (char)(high < 10u ? '0' + high : 'A' + high - 10u);
    text[1] = (char)(low < 10u ? '0' + low : 'A' + low - 10u);
    text[2] = '\0';
}

/* Print immediately after the failed sensor, before another START clears the
 * snapshot. Keep printf on %s so its stack usage remains bounded. */
static void print_i2c_fault(void)
{
    char text[8];
    const char *name;
    switch (i2c_get_error()) {
    case I2C_ERROR_NACK:      name = "NACK"; break;
    case I2C_ERROR_TIMEOUT:   name = "TIMEOUT"; break;
    case I2C_ERROR_COLLISION: name = "COLLISION"; break;
    case I2C_ERROR_OVERFLOW:  name = "OVERFLOW"; break;
    default:                 name = "ARGUMENT"; break;
    }
    printf("  I2C error=%s", name);
    switch (i2c_fault_operation) {
    case I2C_OP_START:   name = "START"; break;
    case I2C_OP_RESTART: name = "RESTART"; break;
    case I2C_OP_WRITE:   name = "WRITE"; break;
    case I2C_OP_RECEIVE: name = "READ"; break;
    case I2C_OP_ACK:     name = "ACK"; break;
    default:            name = "STOP"; break;
    }
    printf(" op=%s", name);
    switch (i2c_fault_phase) {
    case I2C_PHASE_IDLE:  name = "IDLE"; break;
    case I2C_PHASE_LINES: name = "LINES"; break;
    case I2C_PHASE_EVENT: name = "EVENT"; break;
    default:             name = "ACK"; break;
    }
    printf(" phase=%s", name);
    format_hex_byte(i2c_fault_tx, text);
    printf(" tx=0x%s", text);
    printf(" SCL=%s", (i2c_fault_portc & 8u) ? "1" : "0");
    printf(" SDA=%s", (i2c_fault_portc & 16u) ? "1" : "0");
    format_hex_byte(i2c_fault_sspstat, text);
    printf(" SSPSTAT=0x%s", text);
    format_hex_byte(i2c_fault_sspcon2, text);
    printf(" SSPCON2=0x%s\r\n", text);
}

static void report_sensors(void)
{
    uint16_t temp_centi;
    uint16_t value;
    char value_text[8];
    sensor_valid_mask = 0;

    last_adc_temperature = adc_read_temperature();
    temp_centi = sensor_temperature_centi_c(last_adc_temperature);
    if (temp_centi != SENSOR_VALUE_INVALID) {
        format_temperature(temp_centi, value_text);
        printf("temperature: %s C\r\n", value_text);
        sensor_valid_mask |= VALID_TEMPERATURE;
    } else {
        printf("temperature: unavailable\r\n");
    }

    last_adc_humidity = adc_read_humidity();
    value = SENSOR_VALUE_INVALID;
    if (temp_centi != SENSOR_VALUE_INVALID)
        value = sensor_humidity_percent(last_adc_humidity, temp_centi);
    if (value != SENSOR_VALUE_INVALID) {
        format_unsigned(value, value_text);
        printf("humidity: %s %%RH\r\n", value_text);
        sensor_valid_mask |= VALID_HUMIDITY;
    } else {
        printf("humidity: unavailable\r\n");
    }

    if (sensor_light_read(&value)) {
        format_unsigned(value, value_text);
        if (light_status == SENSOR_CLIPPED)
            printf("luminosity: %s lx (clipped)\r\n", value_text);
        else
            printf("luminosity: %s lx\r\n", value_text);
        sensor_valid_mask |= VALID_LIGHT;
    } else {
        format_unsigned(light_status, value_text);
        printf("luminosity: unavailable (status=%s)\r\n", value_text);
        if (light_status == SENSOR_BUS_ERROR)
            print_i2c_fault();
    }

    if (sensor_air_read(&value)) {
        format_unsigned(value, value_text);
        printf("co2_eq: %s ppm\r\n", value_text);
        sensor_valid_mask |= VALID_AIR;
    } else if (air_status == SENSOR_NOT_READY && iaq_status == 0x10u) {
        printf("co2_eq: warming up\r\n");
    } else if (air_status == SENSOR_NOT_READY && iaq_status == 0x01u) {
        printf("co2_eq: busy\r\n");
    } else {
        format_unsigned(air_status, value_text);
        printf("co2_eq: unavailable (status=%s)\r\n", value_text);
        if (air_status == SENSOR_BUS_ERROR)
            print_i2c_fault();
    }
}

void main(void)
{
    init_system();

    config_restored = load_last_config(&last_pwm, &last_LED_red,
                                      &last_LED_green, &last_LED_blue,
                                      &last_LED_bright);
    config_saved = false;
    if (!config_restored) {
        last_pwm = EEPROM_DEFAULT_PWM;
        last_LED_red = EEPROM_DEFAULT_RED;
        last_LED_green = EEPROM_DEFAULT_GREEN;
        last_LED_blue = EEPROM_DEFAULT_BLUE;
        last_LED_bright = EEPROM_DEFAULT_BRIGHTNESS;
        config_saved = save_config(last_pwm, last_LED_red, last_LED_green,
                                   last_LED_blue, last_LED_bright);
    }
    leds_applied = spi_set_all_leds(last_LED_red, last_LED_green,
                                   last_LED_blue, last_LED_bright);
    // Strings only: avoid deep numeric printf calls on the eight-level stack.
    if (config_restored)
        printf("LEDs: restored EEPROM configuration\r\n");
    else if (config_saved)
        printf("LEDs: default white, brightness 16; saved to EEPROM\r\n");
    else
        printf("LEDs: default white, brightness 16; EEPROM save failed\r\n");
    if (!leds_applied)
        printf("LEDs: invalid brightness, frame not sent\r\n");

    init_TMR0();
    INTCONbits.GIE = 1;

    while(1)
    {
        // TODO: Comandos -> flag_command_pwm / flag_command_LEDs

        // TODO: MedirRuido -> on flag_10ms
    bool report_noise;
    bool noise_valid;
    bool report_slow;
    uint8_t noise_category;
    char noise_text[8];

    init_system();
    report_sensors(); // Report available readings at startup, then every 5 s.
    while (1) {
        // Atomically consume ISR-produced flags; never clear a newly arrived
        // timer event after a potentially slow I2C/UART operation.
        INTCONbits.GIE = 0;
        report_noise = noise_report_pending;
        noise_valid = noise_report_valid;
        noise_category = noise_report_category;
        report_slow = sensors_report_pending;
        noise_report_pending = false;
        sensors_report_pending = false;
        INTCONbits.GIE = 1;

        if (report_noise) {
            if (noise_valid) {
                format_unsigned(noise_category, noise_text);
                printf("noise: %s (category, max 1 s)\r\n", noise_text);
            } else
                printf("noise: unavailable\r\n");
        }
        if (report_slow)
            report_sensors();

        // This branch prints readings for the serial monitor only.
        // Actuator control and EEPROM remain outside this acquisition task.
    }
}
