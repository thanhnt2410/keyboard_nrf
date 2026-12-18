#ifndef PAD_PIXELS_H
#define PAD_PIXELS_H
#include <string.h>
#include "protocol.h"
#include "font.h"

static uint16_t pixel_color(const struct pad_state *s, enum pad_effect mode, int x, int y)
{
    if (mode == PAD_EFFECT_FRAME) {
        const uint8_t *p = s->frame + 2 * (y * PAD_WIDTH + x);
        return (p[0] << 8) | p[1];
    }
    if (mode == PAD_EFFECT_FILL) return s->background;
    int count = strlen(s->text);
    int lines = count > 20 ? 2 : 1;
    int scale = count <= 10 ? 2 : 1;
    y -= (PAD_HEIGHT - lines * 14 * scale) / 2;
    if (y < 0 || y >= lines * 14 * scale) return s->background;
    int line = y / (14 * scale);
    int chars = count - line * 20;
    if (chars > 20) chars = 20;
    x -= (PAD_WIDTH - chars * 8 * scale) / 2;
    if (x < 0 || x >= chars * 8 * scale) return s->background;
    int c = s->text[line * 20 + x / (8 * scale)];
    return font[c - 32][y / scale % 14] & (1u << (x / scale % 8))
        ? s->foreground : s->background;
}

#endif
