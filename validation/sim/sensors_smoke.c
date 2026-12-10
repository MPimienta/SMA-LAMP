/* Standalone PIC16F886 unit harness, never part of the production project.
 * Link sensor_values.c, i2c_sensors.c and sma_protocol.c only.
 * I2C and USART are mocked: this validates software transactions and payloads,
 * not MSSP electrical behaviour, real sensors or the SMA-COMP application. */

#pragma config FOSC = HS
#pragma config WDTE = OFF
#pragma config PWRTE = ON
#pragma config MCLRE = ON
#pragma config CP = OFF
#pragma config CPD = OFF
#pragma config BOREN = OFF
#pragma config IESO = OFF
#pragma config FCMEN = OFF
#pragma config LVP = OFF
#pragma config BOR4V = BOR21V
#pragma config WRT = OFF

#include "system.h"
#include <stdbool.h>
#include <stdint.h>
#include "sensor_values.h"
#include "i2c_sensors.h"
#include "i2c_control.h"
#include "sma_protocol.h"

/* Fixed addresses allow inspection of a plain HEX without debug symbols.
 * test_result: 0 running, 1 passed, 2 failed. test_check: first failing check. */
volatile uint8_t test_result __at(0x70);
volatile uint8_t test_check __at(0x71);

static uint8_t tx_bytes[8];
static uint8_t tx_count;

static void check(bool passed, uint8_t id)
{
    if (!passed && test_result == 0u)
    {
        test_check = id;
        test_result = 2u;
    }
}

void send_data(unsigned char value)
{
    if (tx_count < sizeof(tx_bytes))
        tx_bytes[tx_count] = value;
    ++tx_count;
}

static void test_analogue(void)
{
    check(sensor_noise_category(0u) == 0u, 2u);
    check(sensor_noise_category(400u) == 0u, 3u);
    check(sensor_noise_category(401u) == 1u, 4u);
    check(sensor_noise_category(900u) == 1u, 5u);
    check(sensor_noise_category(901u) == 2u, 6u);
    check(sensor_noise_category(1023u) == 2u, 7u);
    check(sensor_temperature_centi_c(0u) == 0u, 8u);
    check(sensor_temperature_centi_c(51u) == 2490u, 9u);
    check(sensor_temperature_centi_c(102u) == 4980u, 10u);
    check(sensor_temperature_centi_c(1024u) == SENSOR_VALUE_INVALID, 11u);
    check(sensor_temperature_centi_c(1023u) == SENSOR_VALUE_INVALID, 12u);
    check(sensor_temperature_degrees(2490u) == 25u, 13u);
    check(sensor_temperature_degrees(2549u) == 25u, 14u);
    check(sensor_temperature_degrees(2550u) == 26u, 15u);
    check(sensor_temperature_degrees(65500u) == 255u, 16u);
    check(sensor_humidity_percent(481u, 2500u) == 50u, 17u);
    check(sensor_humidity_percent(0u, 2500u) == 0u, 18u);
    check(sensor_humidity_percent(1023u, 2500u) == 100u, 19u);
    check(sensor_humidity_percent(481u, 8501u) == SENSOR_VALUE_INVALID, 20u);
    check(sensor_humidity_percent(1024u, 2500u) == SENSOR_VALUE_INVALID, 21u);
    check(sensor_temperature_centi_c(307u) == 14990u, 22u);
    check(sensor_temperature_centi_c(308u) == SENSOR_VALUE_INVALID, 23u);
    check(sensor_humidity_percent(481u, 4000u) == 52u, 24u);
    check(sensor_humidity_percent(481u, 8500u) == 57u, 25u);
}

static void test_protocol(void)
{
    tx_count = 0u;
    sma_send_u8(0x06u, 25u);
    check(tx_count == 6u && tx_bytes[0] == 0xAAu && tx_bytes[1] == 6u
          && tx_bytes[2] == 0x06u && tx_bytes[3] == 25u
          && tx_bytes[4] == 0u && tx_bytes[5] == 0u, 30u);

    tx_count = 0u;
    sma_send_u8(0x00u, 2u);
    check(tx_count == 6u && tx_bytes[1] == 6u && tx_bytes[2] == 0u
          && tx_bytes[3] == 2u && tx_bytes[4] == 0u
          && tx_bytes[5] == 0u, 31u);

    tx_count = 0u;
    sma_send_u16(0x01u, 0x1234u);
    check(tx_count == 7u && tx_bytes[0] == 0xAAu && tx_bytes[1] == 7u
          && tx_bytes[2] == 1u && tx_bytes[3] == 0x12u
          && tx_bytes[4] == 0x34u && tx_bytes[5] == 0u
          && tx_bytes[6] == 0u, 32u);

    tx_count = 0u;
    sma_send_u16(0x02u, 450u);
    check(tx_count == 7u && tx_bytes[2] == 2u && tx_bytes[3] == 1u
          && tx_bytes[4] == 0xC2u, 33u);

    tx_count = 0u;
    sma_send_u16(0x03u, 50u);
    check(tx_count == 7u && tx_bytes[2] == 3u && tx_bytes[3] == 0u
          && tx_bytes[4] == 50u, 34u);

    tx_count = 0u;
    sma_send_u16(0x01u, 0xAA00u);
    check(tx_count == 7u && tx_bytes[3] == 0xAAu
          && tx_bytes[4] == 0u, 35u);
}

/* Bus event encoding used only by this harness. Actual write data is logged
 * verbatim; these fixtures never write values F0..F4. */
#define EVENT_START 0xF0u
#define EVENT_STOP 0xF1u
#define EVENT_RESTART 0xF2u
#define EVENT_READ_ACK 0xF3u
#define EVENT_READ_NACK 0xF4u

static uint8_t bus_events[32];
static uint8_t event_count;
static uint8_t response[3];
static uint8_t read_count;
static uint8_t write_count;
static uint8_t fail_write_at;
static uint8_t fail_read_at;
static bool fail_start;
static bool fail_stop;
static bool fail_restart;
static uint8_t bus_error;

static void event(uint8_t value)
{
    if (event_count < sizeof(bus_events))
        bus_events[event_count] = value;
    ++event_count;
}

static void mock_reset(uint8_t b0, uint8_t b1, uint8_t b2)
{
    response[0] = b0;
    response[1] = b1;
    response[2] = b2;
    event_count = 0u;
    read_count = 0u;
    write_count = 0u;
    fail_write_at = 0u;
    fail_read_at = 0u;
    fail_start = false;
    fail_stop = false;
    fail_restart = false;
    bus_error = I2C_ERROR_NONE;
}

void i2c_init(void)
{
    mock_reset(0u, 0u, 0u);
}

uint8_t i2c_get_error(void)
{
    return bus_error;
}

bool i2c_start(void)
{
    event(EVENT_START);
    bus_error = fail_start ? I2C_ERROR_TIMEOUT : I2C_ERROR_NONE;
    return !fail_start;
}

bool i2c_stop(void)
{
    event(EVENT_STOP);
    if (fail_stop)
        bus_error = I2C_ERROR_TIMEOUT;
    return !fail_stop;
}

bool i2c_rstart(void)
{
    event(EVENT_RESTART);
    if (fail_restart)
        bus_error = I2C_ERROR_TIMEOUT;
    return !fail_restart;
}

bool i2c_write(uint8_t value)
{
    event(value);
    ++write_count;
    if (fail_write_at == write_count)
    {
        bus_error = I2C_ERROR_NACK;
        return false;
    }
    return true;
}

bool i2c_read(uint8_t ack, uint8_t *value)
{
    event(ack ? EVENT_READ_ACK : EVENT_READ_NACK);
    ++read_count;
    if (fail_read_at == read_count || read_count > sizeof(response))
    {
        bus_error = I2C_ERROR_TIMEOUT;
        return false;
    }
    *value = response[read_count - 1u];
    return true;
}

static const uint8_t light_init_events[] = {
    EVENT_START, 0x20, 0x00, 0x01, 0x10, EVENT_STOP,
    EVENT_START, 0x20, 0x03, 0x00, 0x00, EVENT_STOP,
    EVENT_START, 0x20, 0x00, 0x00, 0x10, EVENT_STOP
};

static const uint8_t light_read_events[] = {
    EVENT_START, 0x20, 0x04, EVENT_RESTART, 0x21,
    EVENT_READ_ACK, EVENT_READ_NACK, EVENT_STOP
};

static const uint8_t air_read_events[] = {
    EVENT_START, 0xB5, EVENT_READ_ACK, EVENT_READ_ACK,
    EVENT_READ_NACK, EVENT_STOP
};

static void check_events(const uint8_t *expected, uint8_t count, uint8_t id)
{
    uint8_t i;
    check(event_count == count, id);
    for (i = 0u; i < count; ++i)
        check(bus_events[i] == expected[i], id);
}

static void test_light(void)
{
    uint16_t value;
    uint8_t i;

    mock_reset(0u, 0u, 0u);
    sensors_i2c_init();
    check_events(light_init_events, sizeof(light_init_events), 40u);
    check(light_status == SENSOR_NOT_READY, 41u);

    mock_reset(0xE8u, 0x03u, 0u); /* raw 1000, low byte first -> 460.8 lux */
    value = 0x7777u;
    check(sensor_light_read(&value), 42u);
    check(value == 461u && light_raw == 1000u && light_status == SENSOR_OK, 43u);
    check_events(light_read_events, sizeof(light_read_events), 44u);

    mock_reset(0u, 0u, 0u);
    value = 0x7777u;
    check(sensor_light_read(&value) && value == 0u && light_status == SENSOR_OK, 45u);

    mock_reset(0xFFu, 0xFFu, 0u);
    value = 0x7777u;
    check(!sensor_light_read(&value) && value == 0x7777u
          && light_status == SENSOR_SATURATED, 46u);

    mock_reset(0xA0u, 0x0Fu, 0u); /* raw 4000 -> 2072.4107 corrected lux */
    check(sensor_light_read(&value) && value == 2072u
          && light_status == SENSOR_OK, 58u);

    mock_reset(0x60u, 0xEAu, 0u); /* raw 60000: corrected lux exceeds uint16 */
    check(sensor_light_read(&value) && value == 65535u
          && light_status == SENSOR_CLIPPED, 47u);

    mock_reset(0xE8u, 0x03u, 0u);
    fail_write_at = 1u;
    value = 0x7777u;
    check(!sensor_light_read(&value) && value == 0x7777u
          && light_status == SENSOR_BUS_ERROR, 48u);
    check(event_count == 3u && bus_events[0] == EVENT_START
          && bus_events[1] == 0x20u && bus_events[2] == EVENT_STOP
          && read_count == 0u, 49u);

    /* A failed transaction invalidates configuration. The next valid read
     * must configure the sensor again before attempting the result read. */
    mock_reset(0xE8u, 0x03u, 0u);
    check(sensor_light_read(&value) && value == 461u, 50u);
    check(event_count == 26u, 51u);
    for (i = 0u; i < sizeof(light_init_events); ++i)
        check(bus_events[i] == light_init_events[i], 52u);
    for (i = 0u; i < sizeof(light_read_events); ++i)
        check(bus_events[18u + i] == light_read_events[i], 53u);

    mock_reset(0xE8u, 0x03u, 0u);
    fail_read_at = 2u;
    value = 0x7777u;
    check(!sensor_light_read(&value) && value == 0x7777u
          && light_status == SENSOR_BUS_ERROR, 54u);

    mock_reset(0xE8u, 0x03u, 0u);
    check(sensor_light_read(&value) && value == 461u, 55u);
    mock_reset(0xE8u, 0x03u, 0u);
    fail_stop = true;
    value = 0x7777u;
    check(!sensor_light_read(&value) && value == 0x7777u
          && light_status == SENSOR_BUS_ERROR, 56u);

    mock_reset(0u, 0u, 0u);
    check(!sensor_light_read(0) && light_status == SENSOR_DATA_ERROR
          && event_count == 0u, 57u);
}

static void test_air(void)
{
    uint16_t value;

    mock_reset(0x01u, 0xC2u, 0u); /* high byte first -> 450 ppm equivalent */
    value = 0x7777u;
    check(sensor_air_read(&value) && value == 450u
          && air_status == SENSOR_OK && iaq_status == 0u, 60u);
    check_events(air_read_events, sizeof(air_read_events), 61u);

    mock_reset(0x01u, 0xC2u, 0x10u);
    value = 0x7777u;
    check(!sensor_air_read(&value) && value == 0x7777u
          && air_status == SENSOR_NOT_READY && iaq_status == 0x10u, 62u);
    check_events(air_read_events, sizeof(air_read_events), 63u);

    mock_reset(0x01u, 0xC2u, 0x01u);
    check(!sensor_air_read(&value) && value == 0x7777u
          && air_status == SENSOR_NOT_READY, 64u);

    mock_reset(0x01u, 0xC2u, 0x80u);
    check(!sensor_air_read(&value) && value == 0x7777u
          && air_status == SENSOR_DATA_ERROR, 65u);

    mock_reset(0x01u, 0xC2u, 0x02u);
    check(!sensor_air_read(&value) && value == 0x7777u
          && air_status == SENSOR_DATA_ERROR, 66u);

    mock_reset(0x01u, 0xC2u, 0u);
    fail_write_at = 1u;
    check(!sensor_air_read(&value) && value == 0x7777u
          && air_status == SENSOR_BUS_ERROR && read_count == 0u, 67u);
    check(event_count == 3u && bus_events[0] == EVENT_START
          && bus_events[1] == 0xB5u && bus_events[2] == EVENT_STOP, 68u);

    mock_reset(0x01u, 0xC2u, 0u);
    fail_read_at = 3u;
    check(!sensor_air_read(&value) && value == 0x7777u
          && air_status == SENSOR_BUS_ERROR, 69u);

    mock_reset(0x01u, 0xC2u, 0u);
    fail_stop = true;
    check(!sensor_air_read(&value) && value == 0x7777u
          && air_status == SENSOR_BUS_ERROR, 70u);

    mock_reset(0x01u, 0xC2u, 0u);
    fail_start = true;
    check(!sensor_air_read(&value) && value == 0x7777u
          && air_status == SENSOR_BUS_ERROR && event_count == 1u, 71u);

    mock_reset(0x01u, 0xC2u, 0u);
    check(!sensor_air_read(0) && air_status == SENSOR_DATA_ERROR
          && event_count == 0u, 72u);
}

void main(void)
{
    test_result = 0u;
    test_check = 0u;
    INTCON = 0u;
    test_analogue();
    test_protocol();
    test_light();
    test_air();
    if (test_result == 0u)
        test_result = 1u;
    while (1)
        ;
}
