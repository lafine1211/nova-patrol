#ifndef PLATFORM_H
#define PLATFORM_H
#include "game.h"

typedef struct {
    unsigned held;    /* 押されているキーの IN_* ビット(本物の矢印・Enter・Esc・Backspace・4〜8) */
    char text[8];     /* このフレームに打たれた文字(英数字と空白) */
    int ntext;
} PfIn;

int pf_init(void);
void pf_shutdown(void);
int pf_poll(PfIn *in);     /* 終了要求なら 1 */
void pf_present(const Frame *f);
void pf_sound(const char *name, int pct);    /* 効果音を鳴らす(待たない。失敗しても無視)。pct は音量 0〜100 */
void pf_music(const char *name, int pct);    /* 曲をくり返し鳴らす。空の名前で止める。同じ曲・同じ音量なら何もしない */
void pf_sleep_ms(unsigned ms);
unsigned pf_ms(void);
#endif
