#include <assert.h>
#include <string.h>
#include "protocol.h"
static struct pad_state s;
static enum pad_effect effect;
#define SEND(...) pad_apply(&s,(uint8_t[]){__VA_ARGS__},sizeof((uint8_t[]){__VA_ARGS__}),&effect)
int main(void) {
    pad_state_init(&s);
    assert(!s.macros_enabled);
    assert(pad_crc32((const uint8_t *)"123456789",9)==0xcbf43926);
    assert(SEND(1,7,1,0,0,2,1,6,5,5)==0);
    assert(s.macros[0].count==1 && s.macros[0].step[0].key==62);
    assert(SEND(1,7,1,0,1,2,1,25,5,5)==0 && s.macros[0].count==2);
    assert(SEND(1,7,1,7,0,1,1,25,5,5)==PAD_BAD_VALUE);
    assert(SEND(1,3,1,0,100,0,0,0,0,0,0)==0);
    assert(SEND(1,4,2,1,0,0,0,42)==PAD_BAD_OFFSET);
    assert(SEND(1,5,3)==PAD_BAD_VALUE);
    uint8_t p[244]={1,4,4};
    for(int i=0;i<PAD_FRAME_BYTES;i+=237){
        p[3]=i; p[4]=i>>8;
        int n=PAD_FRAME_BYTES-i;
        assert(pad_apply(&s,p,7+(n>237?237:n),&effect)==0);
    }
    assert(SEND(1,5,5)==PAD_BAD_CRC && effect==PAD_EFFECT_NONE);
    s.frame_crc=pad_crc32(s.frame,PAD_FRAME_BYTES);
    s.uploading=true;
    assert(SEND(1,5,6)==PAD_OK && effect==PAD_EFFECT_FRAME);
    assert(SEND(1,5,7)==PAD_BAD_VALUE);
    assert(SEND(1,1,8,255,255,0,0,'A')==PAD_OK && !strcmp(s.text,"A"));
    assert(SEND(1,1,8,255,255,0,0,0)==PAD_BAD_VALUE);
}
