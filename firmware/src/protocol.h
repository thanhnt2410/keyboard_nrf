#ifndef PAD_PROTOCOL_H
#define PAD_PROTOCOL_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define PAD_VERSION 1
#define PAD_WIDTH 160
#define PAD_HEIGHT 80
#define PAD_FRAME_BYTES (PAD_WIDTH * PAD_HEIGHT * 2)
#define PAD_PACKET_MAX 244
#define PAD_MACRO_SLOTS 7
#define PAD_MACRO_STEPS 8

enum pad_opcode {
    PAD_TEXT = 1, PAD_FILL = 2, PAD_FRAME_BEGIN = 3,
    PAD_FRAME_CHUNK = 4, PAD_FRAME_COMMIT = 5,
    PAD_BACKLIGHT = 6, PAD_MACRO_STEP = 7, PAD_MACRO_ENABLE = 8,
    PAD_PING = 9, PAD_FRAME_ABORT = 10, PAD_KEY_LEDS = 12,
};
enum pad_status {
    PAD_OK, PAD_BAD_PACKET, PAD_BAD_VALUE, PAD_BUSY,
    PAD_BAD_OFFSET, PAD_BAD_CRC, PAD_NOT_SUPPORTED,
};
enum pad_effect { PAD_EFFECT_NONE, PAD_EFFECT_TEXT, PAD_EFFECT_FILL,
                  PAD_EFFECT_FRAME, PAD_EFFECT_BACKLIGHT };
enum pad_event { PAD_ACK = 0x80, PAD_BUTTON_EVENT = 0x81,
                 PAD_ENCODER_EVENT = 0x82 };

struct pad_macro_step { uint8_t modifier, key, hold, gap; };
struct pad_macro { uint8_t count; struct pad_macro_step step[PAD_MACRO_STEPS]; };
struct pad_state {
    uint8_t frame[PAD_FRAME_BYTES]; /* RGB565, big-endian byte order */
    uint32_t frame_crc;
    size_t received;
    bool uploading, macros_enabled;
    uint8_t backlight;
    char text[33];
    uint16_t foreground, background;
    struct pad_macro macros[PAD_MACRO_SLOTS];
    struct pad_macro editing[PAD_MACRO_SLOTS];
    uint8_t edit_target[PAD_MACRO_SLOTS];
};
void pad_state_init(struct pad_state *state);
uint32_t pad_crc32(const uint8_t *data, size_t len);
enum pad_status pad_apply(struct pad_state *state, const uint8_t *packet,
                          size_t len, enum pad_effect *effect);
#endif
