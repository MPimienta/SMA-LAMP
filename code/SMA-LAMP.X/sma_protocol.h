#ifndef SMA_PROTOCOL_H
#define SMA_PROTOCOL_H

#include <stdint.h>

#define SMA_COMMAND_NOISE       0x00u
#define SMA_COMMAND_LIGHT       0x01u
#define SMA_COMMAND_CO2         0x02u
#define SMA_COMMAND_HUMIDITY    0x03u
#define SMA_COMMAND_TEMPERATURE 0x06u

/* PC-10 calls this field "Longitud mensaje" without defining its extent.
 * Default: complete frame length (6/7 bytes). If the installed SMA-COMP
 * parser counts only data bytes, build with this option set to 0 (1/2 bytes).
 * Multi-byte data is MSB first, as confirmed by the project team.
 */
#ifndef SMA_LENGTH_INCLUDES_ENVELOPE
#define SMA_LENGTH_INCLUDES_ENVELOPE 1
#endif
#if SMA_LENGTH_INCLUDES_ENVELOPE != 0 && SMA_LENGTH_INCLUDES_ENVELOPE != 1
#error SMA_LENGTH_INCLUDES_ENVELOPE_must_be_0_or_1
#endif

void sma_send_u8(uint8_t command, uint8_t value);
void sma_send_u16(uint8_t command, uint16_t value);

#endif
