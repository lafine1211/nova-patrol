#ifndef GFX_H
#define GFX_H
#include <stdint.h>

#define SCR_W 320
#define SCR_H 170

#define RGB(r, g, b) ((uint16_t)((((r) >> 3) << 11) | (((g) >> 2) << 5) | ((b) >> 3)))

typedef struct {
    uint16_t px[SCR_H][SCR_W];
} Frame;

void gfx_clear(Frame *f, uint16_t c);
void gfx_pixel(Frame *f, int x, int y, uint16_t c);
void gfx_rect(Frame *f, int x, int y, int w, int h, uint16_t c);
void gfx_frame_rect(Frame *f, int x, int y, int w, int h, uint16_t c);
/* 8x8 のスプライトを scale 倍で描く。flash が真なら白一色 */
void gfx_sprite(Frame *f, const char *const art[8], int x, int y, int scale, int flash);
/* 5x7 フォント。大文字・数字・記号のみ。小文字は大文字として描く */
void gfx_text(Frame *f, const char *s, int x, int y, int scale, uint16_t c);
int gfx_text_width(const char *s, int scale);
void gfx_text_center(Frame *f, const char *s, int cx, int y, int scale, uint16_t c);


/* アウトラインフォント(端末の Noto Sans CJK など)の入れ口。src/ttf.c が、起動時に gfx_set_ttf で渡す。
   なければ、読む文章はビットマップ(5x7 / 8x8)で描く */
typedef struct {
    int (*width)(const char *s, int px);
    void (*draw)(Frame *f, const char *s, int x, int y_top, int px, uint16_t c);
} GfxTtf;
void gfx_set_ttf(const GfxTtf *t);
int gfx_ttf_ready(void);
/* 読む文章: px はおよその文字の高さ(11〜20)。TTF があればそれで、なければビットマップで描く。y は文字の上端 */
int gfx_read_width(const char *s, int px);
void gfx_read(Frame *f, const char *s, int x, int y, int px, uint16_t c);
void gfx_read_center(Frame *f, const char *s, int cx, int y, int px, uint16_t c);
int gfx_read_line_h(int px);   /* 行の送り(px) */

#endif
