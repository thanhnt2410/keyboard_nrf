#include "protocol.h"
#include <string.h>

static uint16_t le16(const uint8_t *p) { return p[0] | ((uint16_t)p[1] << 8); }
static uint32_t le32(const uint8_t *p)
{
    return (uint32_t)le16(p) | ((uint32_t)le16(p + 2) << 16);
}

uint32_t pad_crc32(const uint8_t *data, size_t len)
{
    uint32_t crc = UINT32_MAX;
    for (size_t i = 0; i < len; ++i) {
        crc ^= data[i];
        for (int j = 0; j < 8; ++j) {
            crc = (crc >> 1) ^ ((crc & 1) ? 0xEDB88320U : 0);
        }
    }
    return ~crc;
}

void pad_state_init(struct pad_state *s)
{
    memset(s, 0, sizeof(*s));
    s->foreground = 0xFFFF;
    s->backlight = 1;
    strcpy(s->text, "hello");
    for (int i = 0; i < PAD_MACRO_SLOTS; ++i) {
        s->macros[i].count = 1;
        s->macros[i].step[0] = (struct pad_macro_step){0, 0x3E + i, 5, 5};
    }
    /* Explicitly arm in the companion app before sending keys to a laptop. */
    s->macros_enabled = false;
}

enum pad_status pad_apply(struct pad_state *s, const uint8_t *p,
                          size_t len, enum pad_effect *effect)
{
    *effect = PAD_EFFECT_NONE;
    if (len < 3 || len > PAD_PACKET_MAX || p[0] != PAD_VERSION) {
        return PAD_BAD_PACKET;
    }
    const uint8_t *v = p + 3;
    size_t n = len - 3;
    switch (p[1]) {
    case PAD_TEXT:
        if (n < 5 || n > 36) { return PAD_BAD_PACKET; }
        for (size_t i = 4; i < n; ++i) {
            if (v[i] < 32 || v[i] > 126) { return PAD_BAD_VALUE; }
        }
        s->foreground = le16(v);
        s->background = le16(v + 2);
        memcpy(s->text, v + 4, n - 4);
        s->text[n - 4] = 0;
        *effect = PAD_EFFECT_TEXT;
        return PAD_OK;
    case PAD_FILL:
        if (n != 2) { return PAD_BAD_PACKET; }
        s->background = le16(v);
        *effect = PAD_EFFECT_FILL;
        return PAD_OK;
    case PAD_FRAME_BEGIN:
        if (n != 8) { return PAD_BAD_PACKET; }
        if (le32(v) != PAD_FRAME_BYTES) { return PAD_BAD_VALUE; }
        s->received = 0;
        s->uploading = true;
        s->frame_crc = le32(v + 4);
        return PAD_OK;
    case PAD_FRAME_CHUNK:
        if (n < 5) { return PAD_BAD_PACKET; }
        if (!s->uploading) { return PAD_BAD_VALUE; }
        if (le32(v) != s->received) { return PAD_BAD_OFFSET; }
        if (n - 4 > PAD_FRAME_BYTES - s->received) { return PAD_BAD_VALUE; }
        memcpy(s->frame + s->received, v + 4, n - 4);
        s->received += n - 4;
        return PAD_OK;
    case PAD_FRAME_COMMIT:
        if (n != 0) { return PAD_BAD_PACKET; }
        if (!s->uploading || s->received != PAD_FRAME_BYTES) { return PAD_BAD_VALUE; }
        s->uploading = false;
        if (pad_crc32(s->frame, PAD_FRAME_BYTES) != s->frame_crc) { return PAD_BAD_CRC; }
        *effect = PAD_EFFECT_FRAME;
        return PAD_OK;
    case PAD_BACKLIGHT:
    case PAD_MACRO_ENABLE:
        if (n != 1) { return PAD_BAD_PACKET; }
        if (v[0] > 1) { return PAD_BAD_VALUE; }
        if (p[1] == PAD_BACKLIGHT) {
            s->backlight = v[0];
            *effect = PAD_EFFECT_BACKLIGHT;
        } else { s->macros_enabled = v[0]; }
        return PAD_OK;
    case PAD_MACRO_STEP:
        if (n != 7) { return PAD_BAD_PACKET; }
        if (v[0] >= PAD_MACRO_SLOTS || v[2] < 1 || v[2] > PAD_MACRO_STEPS ||
            v[1] >= v[2] || v[4] == 0 || v[4] > 0x65 || v[5] < 1 || v[5] > 100 ||
            v[6] > 100) { return PAD_BAD_VALUE; }
        /* Commit a complete edit atomically; a partial transfer leaves the
         * previous macro usable. Steps must arrive in order. */
        if (v[1] == 0) {
            s->editing[v[0]].count = 0;
            s->edit_target[v[0]] = v[2];
        }
        if (s->editing[v[0]].count != v[1] || s->edit_target[v[0]] != v[2]) {
            return PAD_BAD_OFFSET;
        }
        s->editing[v[0]].step[v[1]] = (struct pad_macro_step){v[3], v[4], v[5], v[6]};
        s->editing[v[0]].count++;
        if (s->editing[v[0]].count == v[2]) {
            s->macros[v[0]] = s->editing[v[0]];
            s->edit_target[v[0]] = 0;
        }
        return PAD_OK;
    case PAD_PING:
        return n == 0 ? PAD_OK : PAD_BAD_PACKET;
    case PAD_FRAME_ABORT:
        if (n != 0) { return PAD_BAD_PACKET; }
        s->uploading = false;
        s->received = 0;
        return PAD_OK;
    default:
        return PAD_NOT_SUPPORTED;
    }
}
