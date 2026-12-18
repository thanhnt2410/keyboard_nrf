/* Host adapter. The protocol, bitmap font and RGB565 rasterizer are shared
 * with the Zephyr build. The caller owns one state and screen per tab. */
#include "pixels.h"

struct board {
    struct pad_state pad;
    uint8_t screen[PAD_FRAME_BYTES];
};

size_t board_size(void) { return sizeof(struct board); }

static void draw(struct board *b, enum pad_effect mode)
{
    uint8_t *p = b->screen;
    for (int y = 0; y < PAD_HEIGHT; ++y) {
        for (int x = 0; x < PAD_WIDTH; ++x) {
            uint16_t c = pixel_color(&b->pad, mode, x, y);
            *p++ = c >> 8;
            *p++ = c & 255;
        }
    }
}

void board_reset(struct board *b, bool keep_mapping)
{
    struct pad_macro saved[PAD_MACRO_SLOTS];
    if (keep_mapping) memcpy(saved, b->pad.macros, sizeof(saved));
    pad_state_init(&b->pad);
    if (keep_mapping) memcpy(b->pad.macros, saved, sizeof(saved));
    draw(b, PAD_EFFECT_TEXT);
}

/* A new connection: main.c drops a half-sent picture and half-sent macros. */
void board_session(struct board *b)
{
    b->pad.uploading = false;
    memset(b->pad.edit_target, 0, sizeof(b->pad.edit_target));
}

int board_apply(struct board *b, const uint8_t *packet, size_t n)
{
    enum pad_effect effect;
    int error = pad_apply(&b->pad, packet, n, &effect);
    if (error) return error;
    if (effect != PAD_EFFECT_NONE && effect != PAD_EFFECT_BACKLIGHT) draw(b, effect);
    return PAD_OK;
}

const uint8_t *board_screen(struct board *b) { return b->screen; }

/* Compact snapshot of committed mappings only. */
void board_info(struct board *b, uint8_t *out)
{
    *out++ = b->pad.macros_enabled;
    *out++ = b->pad.backlight;
    for (int i = 0; i < PAD_MACRO_SLOTS; ++i) {
        const struct pad_macro *m = &b->pad.macros[i];
        *out++ = m->count;
        for (int j = 0; j < m->count; ++j) {
            *out++ = m->step[j].modifier;
            *out++ = m->step[j].key;
        }
    }
}
