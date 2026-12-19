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

#include "usart_manager.h"
#include "adc_manager.h"
#include "i2c_control.h"
#include "spi_manager.h"
#include "pwm_manager.h"
#include "eeprom_manager.h"

// ---------------------------------------------------------------------------
// Constants
// ---------------------------------------------------------------------------

// Noise categories (Main-Control constraints, MO-10, PC-30)
#define NOISE_LOW   0u      // 0 <= noise <= 400
#define NOISE_MID   1u      // 401 <= noise <= 900
#define NOISE_HIGH  2u      // 900 < noise

// Marks a reading that is not available; no frame is sent for it
#define VALUE_INVALID 0xFFFFu

// TMR0 tick = 10 ms: Fcy = 7.3728 MHz / 4 = 1.8432 MHz, prescaler 1:128 -> 144 counts * 128 = 18432 cycles = 10 ms (exact)
#define TMR0_PRELOAD 112u   // 256 - 144

#define TICKS_1S  100u      // 100 ticks of 10 ms = 1 s
#define TICKS_5S  500u      // 500 ticks of 10 ms = 5 s

// Communication protocol with SMA-COMP (PC-10, PC-20)
// Frame: header | length | command | data (MSB first) | CRC (low byte first)
// Length and CRC follow the frames captured from SMA-COMP (17/12/2026).
#define FRAME_HEADER     0xAAu
#define CMD_NOISE       0x00u   // 1 byte
#define CMD_LUMINOSITY   0x01u   // 2 bytes
#define CMD_CO2          0x02u   // 2 bytes
#define CMD_HUMIDITY     0x03u   // 2 bytes
#define CMD_FAN          0x04u   // 1 byte  (received)
#define CMD_LEDS         0x05u   // 4 bytes (received)
#define CMD_TEMPERATURE  0x06u   // 1 byte
#define FRAME_MAX_DATA   4u

// What the length byte counts. Select one option in FRAME_LENGTH_MODE.
#define LENGTH_DATA       0u    // Data bytes only:  noise frame AA 01 00 nn 00 00
#define LENGTH_CMD_DATA   1u    // Command + data:   noise frame AA 02 00 nn 00 00
#define LENGTH_FRAME      2u    // Whole frame:      noise frame AA 06 00 nn 00 00
#define FRAME_LENGTH_MODE LENGTH_CMD_DATA     // SMA-COMP: LED frame AA 05 05 ..., fan AA 02 04 ...

#if FRAME_LENGTH_MODE == LENGTH_DATA
#define LENGTH_OFFSET 0u
#elif FRAME_LENGTH_MODE == LENGTH_CMD_DATA
#define LENGTH_OFFSET 1u        // + command byte
#elif FRAME_LENGTH_MODE == LENGTH_FRAME
#define LENGTH_OFFSET 5u        // + header, length, command and 2 CRC bytes
#else
#error FRAME_LENGTH_MODE must be LENGTH_DATA, LENGTH_CMD_DATA or LENGTH_FRAME
#endif

// CRC-16/DNP (as used by SMA-COMP): reflected polynomial 0x3D65 (0xA6BC),
// initial value 0x0000, final XOR 0xFFFF, check value 0xEA82 for "123456789".
// Covers header, length, command and data. Sent low byte first.
#define CRC_INIT    0x0000u
#define CRC_POLY_R  0xA6BCu
#define CRC_XOROUT  0xFFFFu

// Adds one byte to a running CRC. A macro, so the interrupt routine does not
// use another hardware stack level. bit_counter must be an unsigned char.
#define CRC16_UPDATE(crc, byte, bit_counter) do {                   \
    (crc) ^= (unsigned char)(byte);                                  \
    for ((bit_counter) = 0u; (bit_counter) < 8u; ++(bit_counter))    \
    {                                                                \
        if ((crc) & 1u)                                              \
            (crc) = ((crc) >> 1) ^ CRC_POLY_R;                       \
        else                                                         \
            (crc) >>= 1;                                             \
    }                                                                \
} while (0)

// Receiver states (Recibiendo: LeerTrama)
#define RX_HEADER    0u
#define RX_LENGTH    1u
#define RX_COMMAND   2u
#define RX_DATA      3u
#define RX_CRC_LOW   4u
#define RX_CRC_HIGH  5u
// A frame interrupted for 50 ms is discarded (one byte takes about 1 ms at 9600 baud)
#define RX_TIMEOUT_TICKS 5u

// Analog sensors. Vref = Vdd: set the measured supply voltage of the board.
#define ADC_REFERENCE_MV 5000UL
#define ADC_MAX_CODE     1023u
#define LM35_MAX_C       150u    // LM35 family maximum
#define HIH_MAX_C        85u     // HIH-4000 temperature compensation limit

// VEML7700 luminosity sensor (7-bit address 0x10)
#define VEML_WRITE_ADDRESS 0x20u
#define VEML_READ_ADDRESS  0x21u
#define VEML_REG_CONFIG    0x00u
#define VEML_REG_PSM       0x03u
#define VEML_REG_ALS       0x04u
#define VEML_CONFIG_HIGH   0x10u   // Gain 1/8, integration 100 ms
#define LUX_MAX            65534u  // Highest value sent; 0xFFFF marks invalid

// iAQ-Core CO2 sensor (7-bit address 0x5A, read only)
#define IAQ_READ_ADDRESS   0xB5u
#define IAQ_STATUS_OK      0x00u

// SK9822 LED strip: number of LEDs written with the same color (1..255)
#define LED_COUNT 255u

// ---------------------------------------------------------------------------
// Main-Control attributes
// ---------------------------------------------------------------------------

static volatile bool flag_10ms = false;
static volatile bool flag_1s = false;
static volatile bool flag_5s = false;
static unsigned int counter_TMR0 = 0;
static volatile bool flag_command_pwm = false;
static volatile bool flag_command_LEDs = false;

static unsigned int temperature = VALUE_INVALID;   // ºC
static unsigned int noise = 0;                     // Last ADC reading
static unsigned char max_noise_cat = NOISE_LOW;
static unsigned int humidity = VALUE_INVALID;      // %
static unsigned int luminosity = VALUE_INVALID;    // lx
static unsigned int co2 = VALUE_INVALID;           // ppm

static unsigned char last_pwm = 0;          // 0 - 100 %
static unsigned char last_LED_red = 0;      // 0 - 255
static unsigned char last_LED_green = 0;
static unsigned char last_LED_blue = 0;
static unsigned char last_LED_bright = 0;   // 0 - 31

// Data of the last received command frames, valid while their flag is set
static volatile unsigned char command_pwm;
static volatile unsigned char command_LEDs[FRAME_MAX_DATA];    // R, G, B, brightness

// Frame receiver (only used by the interrupt routine)
static unsigned char rx_state = RX_HEADER;
static unsigned char rx_length;
static unsigned char rx_command;
static unsigned char rx_index;
static unsigned char rx_data[FRAME_MAX_DATA];
static bool rx_error;
static unsigned char rx_idle_ticks;
static uint16_t rx_crc;         // Running CRC of the frame being received
static unsigned char rx_crc_low;

static bool light_configured = false;
static unsigned char iaq_status = 0xFFu;    // Last iAQ-Core status (0x10 warming up, 0x01 busy)

// ---------------------------------------------------------------------------
// Initialization
// ---------------------------------------------------------------------------

void init_ports(void)
{
    // Fan output off until the PWM module takes over RC2
    PORTCbits.RC2 = 0;
    TRISCbits.TRISC2 = 0;
}

void init_TMR0(void)
{
    OPTION_REGbits.T0CS = 0;        // Timer mode (FOSC/4)
    OPTION_REGbits.PSA = 0;         // Prescaler assigned to TMR0
    OPTION_REGbits.PS = 0b110;      // Prescaler 1:128
    TMR0 = TMR0_PRELOAD;
    INTCONbits.T0IF = 0;
    INTCONbits.T0IE = 1;            // Starts counting once GIE is set
}

// ---------------------------------------------------------------------------
// Conversions
// ---------------------------------------------------------------------------

unsigned char convert_noise(unsigned int adc_value)
{
    if (adc_value <= 400u)
        return NOISE_LOW;
    if (adc_value <= 900u)
        return NOISE_MID;
    return NOISE_HIGH;
}

// Returns ºC with no decimals, or VALUE_INVALID
unsigned int convert_temp(unsigned int adc_value)
{
    uint32_t celsius;

    if (adc_value > ADC_MAX_CODE)
        return VALUE_INVALID;

    // LM35: 10 mV/ºC -> ºC = raw * Vref_mV / (1024 * 10), rounded
    celsius = ((uint32_t)adc_value * ADC_REFERENCE_MV + 5120UL) / 10240UL;
    return celsius > LM35_MAX_C ? VALUE_INVALID : (unsigned int)celsius;
}

// Returns %RH compensated with the temperature in ºC, or VALUE_INVALID
unsigned int convert_humidity(unsigned int adc_value, unsigned int temp_c)
{
    int32_t numerator;
    uint32_t sensor_rh_centi;
    uint32_t correction;
    uint32_t result;

    if (adc_value > ADC_MAX_CODE || temp_c > HIH_MAX_C)
        return VALUE_INVALID;

    // HIH-4000 (supplied from Vref): sensor_RH = (Vout/Vsupply - 0.16) / 0.0062
    // In ADC codes: (raw * 10000 - 1638400) / 63488, here in 0.01 % units
    numerator = (int32_t)((uint32_t)adc_value * 10000UL) - 1638400L;
    if (numerator <= 0L)
        return 0u;
    sensor_rh_centi = ((uint32_t)numerator * 100UL + 31744UL) / 63488UL;

    // true_RH = sensor_RH / (1.0546 - 0.00216 * T), denominator scaled by 10000
    correction = 10546UL - ((uint32_t)temp_c * 216UL) / 10UL;
    result = (sensor_rh_centi * 100UL + correction / 2UL) / correction;
    return (unsigned int)(result > 100UL ? 100UL : result);
}

// ---------------------------------------------------------------------------
// I2C sensors (VEML7700 application note 2019, iAQ-Core datasheet)
// ---------------------------------------------------------------------------

static bool configure_light(void)
{
    uint8_t step;
    bool success;
    bool stopped;

    light_configured = false;
    // 0: shutdown 0x1001; 1: power saving off 0x0000; 2: active 0x1000.
    // Register data is sent low byte first.
    for (step = 0u; step < 3u; ++step)
    {
        if (!i2c_start())
            return false;
        success = i2c_write(VEML_WRITE_ADDRESS)
               && i2c_write(step == 1u ? VEML_REG_PSM : VEML_REG_CONFIG)
               && i2c_write(step == 0u ? 1u : 0u)
               && i2c_write(step == 1u ? 0u : VEML_CONFIG_HIGH);
        stopped = i2c_stop();       // STOP even after a NACK
        if (!success || !stopped)
            return false;
    }
    // Start-up (2.5 ms) plus one full integration time
    __delay_ms(3);
    __delay_ms(100);
    light_configured = true;
    return true;
}

static bool read_luminosity(uint16_t *lux)
{
    uint8_t low;
    uint8_t high;
    uint16_t raw;
    bool success;
    bool stopped;
    float converted;

    if (!light_configured && !configure_light())
        return false;
    if (!i2c_start())
    {
        light_configured = false;
        return false;
    }
    success = i2c_write(VEML_WRITE_ADDRESS) && i2c_write(VEML_REG_ALS)
           && i2c_rstart() && i2c_write(VEML_READ_ADDRESS)
           && i2c_read(i2c_ack, &low) && i2c_read(i2c_nack, &high);
    stopped = i2c_stop();
    if (!success || !stopped)
    {
        light_configured = false;   // Reconfigure on the next attempt
        return false;
    }
    raw = (uint16_t)low | ((uint16_t)high << 8);
    if (raw == 0xFFFFu)
        return false;               // Saturated

    // Gain 1/8 and 100 ms -> 0.4608 lx/count; correction above 1000 lx
    converted = (float)raw * 0.4608f;
    if (converted > 1000.0f)
    {
        converted = converted * (1.0023f + converted * (8.1488e-5f
                  + converted * (-9.3924e-9f + converted * 6.0135e-13f)));
    }
    *lux = (converted >= (float)LUX_MAX) ? LUX_MAX : (uint16_t)(converted + 0.5f);
    return true;
}

static bool read_co2(uint16_t *ppm)
{
    uint8_t high;
    uint8_t low;
    uint8_t status;
    bool success;
    bool stopped;

    if (!i2c_start())
        return false;
    // Direct read: CO2 prediction (MSB first) and status
    success = i2c_write(IAQ_READ_ADDRESS)
           && i2c_read(i2c_ack, &high)
           && i2c_read(i2c_ack, &low)
           && i2c_read(i2c_nack, &status);
    stopped = i2c_stop();
    if (!success || !stopped)
        return false;

    iaq_status = status;
    if (status != IAQ_STATUS_OK)
        return false;               // Warming up, busy or error
    *ppm = ((uint16_t)high << 8) | low;
    return true;
}

// ---------------------------------------------------------------------------
// Actuators
// ---------------------------------------------------------------------------

// configurarLED(R, G, B, brillo): same color for the whole SK9822 strip
static bool configure_LEDs(uint8_t red, uint8_t green, uint8_t blue, uint8_t bright)
{
    uint8_t index;
    uint8_t header;

    if (bright > 31u)
        return false;
    header = 0xE0u | bright;

    for (index = 0u; index < 4u; ++index)       // Start frame: 32 zero bits
        spi_write_read(0);

    for (index = 0u; index < LED_COUNT; ++index)
    {
        spi_write_read((char)header);
        spi_write_read((char)blue);
        spi_write_read((char)green);
        spi_write_read((char)red);
    }

    // Reset frame plus at least LED_COUNT/2 extra clocks to latch the whole strip
    for (index = 0u; index < (4u + (LED_COUNT + 15u) / 16u); ++index)
        spi_write_read(0);
    return true;
}

// ---------------------------------------------------------------------------
// USART frames
// ---------------------------------------------------------------------------

static void send_frame(uint8_t command, uint16_t value, uint8_t length)
{
    uint8_t frame[7];           // Longest frame sent: 2 data bytes + 5
    uint8_t count = 0u;
    uint8_t i;
    uint8_t bit;
    uint16_t crc = CRC_INIT;

    frame[count++] = FRAME_HEADER;
    frame[count++] = (uint8_t)(length + LENGTH_OFFSET);
    frame[count++] = command;
    if (length == 2u)
        frame[count++] = (uint8_t)(value >> 8);
    frame[count++] = (uint8_t)value;

    for (i = 0u; i < count; ++i)
        CRC16_UPDATE(crc, frame[i], bit);
    crc ^= CRC_XOROUT;
    frame[count++] = (uint8_t)crc;          // CRC low byte first
    frame[count++] = (uint8_t)(crc >> 8);

    for (i = 0u; i < count; ++i)
        send_data(frame[i]);
}

// ---------------------------------------------------------------------------
// State diagram behaviors
// ---------------------------------------------------------------------------

void init_system(void)
{
    INTCONbits.GIE = 0;
    init_ports();
    init_USART();           // establecerUSART()
    init_TMR0();            // configurarTMR0_reg()
    adc_init();             // inicializarHardware()
    i2c_init();
    spi_init();
    pwm_init();
    init_EEPROM();
    (void)configure_light();
}

// MedirRuido: leerRuidoYActualizarMaximo()
static void read_noise_and_update_max(void)
{
    unsigned char category;

    noise = adc_read_noise();
    if (noise == ADC_READ_ERROR)
        return;
    category = convert_noise(noise);
    if (category > max_noise_cat)
        max_noise_cat = category;
}

// MedirSensores: LeerCO2-Humedad-Temperatura-Iluminacion()
static void read_sensors(void)
{
    uint16_t value;

    co2 = read_co2(&value) ? value : VALUE_INVALID;

    temperature = convert_temp(adc_read_temperature());
    if (temperature != VALUE_INVALID)
        humidity = convert_humidity(adc_read_humidity(), temperature);
    else
        humidity = VALUE_INVALID;   // Compensation needs the temperature

    luminosity = read_luminosity(&value) ? value : VALUE_INVALID;
}

// EnviarMedicionesUSART(): only valid readings are sent
static void send_measurements_USART(void)
{
    if (co2 != VALUE_INVALID)
        send_frame(CMD_CO2, co2, 2u);
    if (humidity != VALUE_INVALID)
        send_frame(CMD_HUMIDITY, humidity, 2u);
    if (temperature != VALUE_INVALID)
        send_frame(CMD_TEMPERATURE, temperature, 1u);
    if (luminosity != VALUE_INVALID)
        send_frame(CMD_LUMINOSITY, luminosity, 2u);
}

// ---------------------------------------------------------------------------
// Interrupts: USART reception (EsperandoSeña / Recibiendo) and
// Timer0 (Contador / ActualizandoFlags)
// ---------------------------------------------------------------------------

void __interrupt() INT_SMA_LAMP(void)
{
    unsigned char data;
    unsigned char i;
    bool framing_error;

    // evUSART_RX
    if (PIE1bits.RCIE && PIR1bits.RCIF)
    {
        // LeerTrama: one byte per interrupt. FERR belongs to the byte at the
        // top of the FIFO, so it is read before read_data() takes that byte.
        framing_error = RCSTAbits.FERR;
        data = read_data();     // exit: reading RCREG clears RCIF (ResetInterruptFlag)
        rx_idle_ticks = 0;

        if (rx_state == RX_HEADER)
            rx_error = false;   // A new frame starts clean
        if (framing_error)
            rx_error = true;    // The whole frame is rejected at its end

        switch (rx_state)
        {
        case RX_HEADER:
            if (data == FRAME_HEADER)
            {
                rx_crc = CRC_INIT;
                CRC16_UPDATE(rx_crc, data, i);
                rx_state = RX_LENGTH;
            }
            break;

        case RX_LENGTH:
            if (data >= (1u + LENGTH_OFFSET) && data <= (FRAME_MAX_DATA + LENGTH_OFFSET))
            {
                CRC16_UPDATE(rx_crc, data, i);
                rx_length = data - LENGTH_OFFSET;   // Number of data bytes
                rx_state = RX_COMMAND;
            }
            else
                rx_state = RX_HEADER;
            break;

        case RX_COMMAND:
            CRC16_UPDATE(rx_crc, data, i);
            rx_command = data;
            rx_index = 0;
            rx_state = RX_DATA;
            break;

        case RX_DATA:
            CRC16_UPDATE(rx_crc, data, i);
            rx_data[rx_index++] = data;
            if (rx_index >= rx_length)
                rx_state = RX_CRC_LOW;
            break;

        case RX_CRC_LOW:
            rx_crc_low = data;                      // CRC arrives low byte first
            rx_state = RX_CRC_HIGH;
            break;

        default:    // RX_CRC_HIGH: frame complete
            rx_crc ^= CRC_XOROUT;
            // ActualizarFlagCMD: only well-formed commands for the lamp (PC-20)
            if (!rx_error && rx_crc_low == (unsigned char)rx_crc
                && data == (unsigned char)(rx_crc >> 8))
            {
                if (rx_command == CMD_FAN && rx_length == 1u)
                {
                    command_pwm = rx_data[0];
                    flag_command_pwm = true;
                }
                else if (rx_command == CMD_LEDS && rx_length == 4u)
                {
                    for (i = 0u; i < 4u; ++i)
                        command_LEDs[i] = rx_data[i];
                    flag_command_LEDs = true;
                }
            }
            rx_state = RX_HEADER;
            break;
        }
    }

    // TMR0_Overflow
    if (INTCONbits.T0IE && INTCONbits.T0IF)
    {
        // Discard a frame that stopped arriving halfway
        if (rx_state != RX_HEADER && ++rx_idle_ticks >= RX_TIMEOUT_TICKS)
            rx_state = RX_HEADER;

        TMR0 = TMR0_PRELOAD;        // entry: ResetTMR0

        // do: ActualizarFlagsSensores
        flag_10ms = true;
        counter_TMR0++;

        if (counter_TMR0 % TICKS_1S == 0u)
        {
            flag_1s = true;
        }

        if (counter_TMR0 >= TICKS_5S)
        {
            flag_5s = true;
            counter_TMR0 = 0;
        }

        INTCONbits.T0IF = 0;        // exit: T0IF = 0
    }
}

// ---------------------------------------------------------------------------
// Main state machine
// ---------------------------------------------------------------------------

void main(void)
{
    bool config;
    unsigned char power;
    unsigned char leds[4];
    unsigned char i;

    // Inicializando
    init_system();

    // configurarGIE(); configurarPIE()
    PIE1bits.RCIE = 1;      // USARTRX_enable: EsperandoSeña
    INTCONbits.PEIE = 1;
    INTCONbits.GIE = 1;

    // CargandoConfiguracion: leerConfiguracion()
    config = load_last_config(&last_pwm, &last_LED_red, &last_LED_green,
                              &last_LED_blue, &last_LED_bright);
    if (!config)
    {
        // configuracionInicial() (ENC-30): white light, fan off; saved for the next start
        last_pwm = EEPROM_DEFAULT_PWM;
        last_LED_red = EEPROM_DEFAULT_RED;
        last_LED_green = EEPROM_DEFAULT_GREEN;
        last_LED_blue = EEPROM_DEFAULT_BLUE;
        last_LED_bright = EEPROM_DEFAULT_BRIGHTNESS;
        (void)update_LEDs(last_LED_red, last_LED_green, last_LED_blue, last_LED_bright);
        (void)update_PWM(last_pwm);
    }
    // aplicarConfiguracion() (or the initial one)
    (void)configure_LEDs(last_LED_red, last_LED_green, last_LED_blue, last_LED_bright);
    pwm_update_duty_cycle(last_pwm);

    // EnEjecucion
    while (1)
    {
        // Comandos region (EsperandoComandos)
        if (flag_command_pwm)
        {
            // DecodificandoComando: decodificarTrama(). The RX interrupt is held
            // off while copying, so a new frame cannot change the data halfway.
            PIE1bits.RCIE = 0;
            power = command_pwm;
            flag_command_pwm = false;               // exit: flag_cmd = false
            PIE1bits.RCIE = 1;

            if (power <= 100u)
            {
                // configurarVentilador(potencia)
                last_pwm = power;
                pwm_update_duty_cycle(last_pwm);
                // GuardarEEPROM
                (void)update_PWM(last_pwm);
            }
            // else: cmd_invalido, back to EsperandoComandos
        }

        if (flag_command_LEDs)
        {
            // DecodificandoComando: decodificarTrama()
            PIE1bits.RCIE = 0;
            for (i = 0u; i < 4u; ++i)
                leds[i] = command_LEDs[i];
            flag_command_LEDs = false;              // exit: flag_cmd = false
            PIE1bits.RCIE = 1;

            // R, G and B always fit 0..255 in one byte; only brightness is checked
            if (leds[3] <= 31u)
            {
                // configurarLED(R, G, B, brillo)
                last_LED_red = leds[0];
                last_LED_green = leds[1];
                last_LED_blue = leds[2];
                last_LED_bright = leds[3];
                (void)configure_LEDs(last_LED_red, last_LED_green,
                                     last_LED_blue, last_LED_bright);
                // GuardarEEPROM
                (void)update_LEDs(last_LED_red, last_LED_green,
                                  last_LED_blue, last_LED_bright);
            }
            // else: cmd_invalido, back to EsperandoComandos
        }

        // Muestreo region
        if (flag_10ms)
        {
            // MedirRuido
            read_noise_and_update_max();
            flag_10ms = false;

            if (flag_1s)
            {
                // EnviarRuido
                send_frame(CMD_NOISE, max_noise_cat, 1u);   // EnviarMaxRuidoUSART()
                max_noise_cat = NOISE_LOW;
                flag_1s = false;

                if (flag_5s)
                {
                    // MedirSensores
                    read_sensors();
                    flag_5s = false;
                    send_measurements_USART();
                }
            }
        }
    }
}
