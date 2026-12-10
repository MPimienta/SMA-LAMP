#include "sma_protocol.h"
#include "usart_manager.h"

static void frame_start(uint8_t command, uint8_t data_length)
{
    send_data(0xAAu);
#if SMA_LENGTH_INCLUDES_ENVELOPE
    send_data((uint8_t)(data_length + 5u));
#else
    send_data(data_length);
#endif
    send_data(command);
}

static void frame_end(void)
{
    // PC-10 requires a fixed zero CRC in this protocol revision.
    send_data(0x00u);
    send_data(0x00u);
}

void sma_send_u8(uint8_t command, uint8_t value)
{
    frame_start(command, 1u);
    send_data(value);
    frame_end();
}

void sma_send_u16(uint8_t command, uint16_t value)
{
    frame_start(command, 2u);
    send_data((uint8_t)(value >> 8));
    send_data((uint8_t)value);
    frame_end();
}
