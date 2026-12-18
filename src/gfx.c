#include "gfx.h"
#include <string.h>

void gfx_clear(Frame *f, uint16_t c) {
    for (int y = 0; y < SCR_H; y++)
        for (int x = 0; x < SCR_W; x++) f->px[y][x] = c;
}

void gfx_pixel(Frame *f, int x, int y, uint16_t c) {
    if (x < 0 || y < 0 || x >= SCR_W || y >= SCR_H) return;
    f->px[y][x] = c;
}

void gfx_rect(Frame *f, int x, int y, int w, int h, uint16_t c) {
    int x0 = x < 0 ? 0 : x, y0 = y < 0 ? 0 : y;
    int x1 = x + w > SCR_W ? SCR_W : x + w, y1 = y + h > SCR_H ? SCR_H : y + h;
    for (int j = y0; j < y1; j++)
        for (int i = x0; i < x1; i++) f->px[j][i] = c;
}

void gfx_frame_rect(Frame *f, int x, int y, int w, int h, uint16_t c) {
    gfx_rect(f, x, y, w, 1, c);
    gfx_rect(f, x, y + h - 1, w, 1, c);
    gfx_rect(f, x, y, 1, h, c);
    gfx_rect(f, x + w - 1, y, 1, h, c);
}

static uint16_t art_color(char ch) {
    switch (ch) {
    case 'k': return RGB(24, 20, 40);
    case 'w': return RGB(240, 240, 240);
    case 'b': return RGB(50, 110, 220);
    case 'B': return RGB(110, 170, 255);
    case 'r': return RGB(220, 50, 50);
    case 'R': return RGB(140, 30, 40);
    case 'y': return RGB(250, 210, 60);
    case 'o': return RGB(240, 140, 40);
    case 's': return RGB(245, 200, 160);
    case 'g': return RGB(50, 160, 70);
    case 'G': return RGB(30, 110, 50);
    case 'n': return RGB(130, 80, 40);
    case 'e': return RGB(140, 140, 150);
    case 'E': return RGB(200, 205, 215);
    case 'p': return RGB(120, 60, 160);
    case 'm': return RGB(170, 50, 140);
    default: return 0;
    }
}

void gfx_sprite(Frame *f, const char *const art[8], int x, int y, int scale, int flash) {
    for (int j = 0; j < 8; j++)
        for (int i = 0; i < 8; i++) {
            char ch = art[j][i];
            if (ch == '.') continue;
            uint16_t c = flash ? RGB(255, 255, 255) : art_color(ch);
            gfx_rect(f, x + i * scale, y + j * scale, scale, scale, c);
        }
}

/* 各行 5bit。bit4 が左端 */
static const uint8_t FONT_AZ[26][7] = {
    {0x0E, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11}, {0x1E, 0x11, 0x11, 0x1E, 0x11, 0x11, 0x1E},
    {0x0E, 0x11, 0x10, 0x10, 0x10, 0x11, 0x0E}, {0x1E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x1E},
    {0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x1F}, {0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x10},
    {0x0E, 0x11, 0x10, 0x17, 0x11, 0x11, 0x0F}, {0x11, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11},
    {0x0E, 0x04, 0x04, 0x04, 0x04, 0x04, 0x0E}, {0x07, 0x02, 0x02, 0x02, 0x02, 0x12, 0x0C},
    {0x11, 0x12, 0x14, 0x18, 0x14, 0x12, 0x11}, {0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x1F},
    {0x11, 0x1B, 0x15, 0x15, 0x11, 0x11, 0x11}, {0x11, 0x19, 0x15, 0x13, 0x11, 0x11, 0x11},
    {0x0E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E}, {0x1E, 0x11, 0x11, 0x1E, 0x10, 0x10, 0x10},
    {0x0E, 0x11, 0x11, 0x11, 0x15, 0x12, 0x0D}, {0x1E, 0x11, 0x11, 0x1E, 0x14, 0x12, 0x11},
    {0x0F, 0x10, 0x10, 0x0E, 0x01, 0x01, 0x1E}, {0x1F, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04},
    {0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E}, {0x11, 0x11, 0x11, 0x11, 0x11, 0x0A, 0x04},
    {0x11, 0x11, 0x11, 0x15, 0x15, 0x1B, 0x11}, {0x11, 0x11, 0x0A, 0x04, 0x0A, 0x11, 0x11},
    {0x11, 0x11, 0x0A, 0x04, 0x04, 0x04, 0x04}, {0x1F, 0x01, 0x02, 0x04, 0x08, 0x10, 0x1F},
};
static const uint8_t FONT_09[10][7] = {
    {0x0E, 0x11, 0x13, 0x15, 0x19, 0x11, 0x0E}, {0x04, 0x0C, 0x04, 0x04, 0x04, 0x04, 0x0E},
    {0x0E, 0x11, 0x01, 0x02, 0x04, 0x08, 0x1F}, {0x1E, 0x01, 0x01, 0x0E, 0x01, 0x01, 0x1E},
    {0x02, 0x06, 0x0A, 0x12, 0x1F, 0x02, 0x02}, {0x1F, 0x10, 0x1E, 0x01, 0x01, 0x11, 0x0E},
    {0x06, 0x08, 0x10, 0x1E, 0x11, 0x11, 0x0E}, {0x1F, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08},
    {0x0E, 0x11, 0x11, 0x0E, 0x11, 0x11, 0x0E}, {0x0E, 0x11, 0x11, 0x0F, 0x01, 0x02, 0x0C},
};

static const uint8_t *glyph(char ch) {
    static const uint8_t dot[7] = {0, 0, 0, 0, 0, 0x0C, 0x0C};
    static const uint8_t colon[7] = {0, 0x0C, 0x0C, 0, 0x0C, 0x0C, 0};
    static const uint8_t dash[7] = {0, 0, 0, 0x1F, 0, 0, 0};
    static const uint8_t bang[7] = {4, 4, 4, 4, 4, 0, 4};
    static const uint8_t ques[7] = {0x0E, 0x11, 0x01, 0x02, 0x04, 0, 0x04};
    static const uint8_t slash[7] = {0x01, 0x02, 0x02, 0x04, 0x08, 0x08, 0x10};
    static const uint8_t plus[7] = {0, 4, 4, 0x1F, 4, 4, 0};
    static const uint8_t percent[7] = {0x19, 0x19, 0x02, 0x04, 0x08, 0x13, 0x13};
    static const uint8_t gt[7] = {0x10, 0x08, 0x04, 0x02, 0x04, 0x08, 0x10};
    static const uint8_t lt[7] = {0x01, 0x02, 0x04, 0x08, 0x04, 0x02, 0x01};
    static const uint8_t comma[7] = {0, 0, 0, 0, 0x0C, 0x04, 0x08};
    static const uint8_t equal[7] = {0, 0, 0x1F, 0, 0x1F, 0, 0};
    static const uint8_t star[7] = {0, 0x0A, 0x04, 0x1F, 0x04, 0x0A, 0};
    static const uint8_t up[7] = {0x04, 0x0E, 0x15, 0x04, 0x04, 0x04, 0x04};
    if (ch >= 'a' && ch <= 'z') ch -= 32;
    if (ch >= 'A' && ch <= 'Z') return FONT_AZ[ch - 'A'];
    if (ch >= '0' && ch <= '9') return FONT_09[ch - '0'];
    switch (ch) {
    case '.': return dot;
    case ':': return colon;
    case '-': return dash;
    case '!': return bang;
    case '?': return ques;
    case '/': return slash;
    case '+': return plus;
    case '%': return percent;
    case '>': return gt;
    case '<': return lt;
    case ',': return comma;
    case '=': return equal;
    case '*': return star;
    case '^': return up;
    default: return 0;
    }
}

/* 日本語: 美咲フォント(8x8)のうち、使う文字だけを font_ja.h に持つ。半角の英数字は、5x7 のまま */
#include "font_ja.h"   /* FJ_N, FJ_CP[], FJ_BM[][8](tools/make_lang.py が作る) */

/* UTF-8 を 1 文字読む。読んだバイト数を返す */
static int utf8_next(const char *s, unsigned *cp) {
    unsigned char c = (unsigned char)s[0];
    if (c < 0x80) { *cp = c; return 1; }
    if ((c & 0xE0) == 0xC0 && (s[1] & 0xC0) == 0x80) { *cp = ((c & 0x1Fu) << 6) | (s[1] & 0x3Fu); return 2; }
    if ((c & 0xF0) == 0xE0 && (s[1] & 0xC0) == 0x80 && (s[2] & 0xC0) == 0x80) {
        *cp = ((c & 0x0Fu) << 12) | ((s[1] & 0x3Fu) << 6) | (s[2] & 0x3Fu);
        return 3;
    }
    *cp = '?';
    return 1;
}

static const uint8_t *ja_glyph(unsigned cp) {
    int lo = 0, hi = FJ_N - 1;
    while (lo <= hi) {
        int mid = (lo + hi) / 2;
        if (FJ_CP[mid] == cp) return FJ_BM[mid];
        if (FJ_CP[mid] < cp) lo = mid + 1; else hi = mid - 1;
    }
    return 0;
}

static void text_pass(Frame *f, const char *s, int x, int y, int scale, uint16_t c) {
    while (*s) {
        unsigned cp;
        s += utf8_next(s, &cp);
        if (cp < 0x80) {
            const uint8_t *g = glyph((char)cp);
            if (g)
                for (int j = 0; j < 7; j++)
                    for (int i = 0; i < 5; i++)
                        if (g[j] & (0x10 >> i)) gfx_rect(f, x + i * scale, y + j * scale, scale, scale, c);
            x += 6 * scale;
        } else {
            const uint8_t *g = ja_glyph(cp);
            if (g)
                for (int j = 0; j < 8; j++)
                    for (int i = 0; i < 8; i++)
                        if (g[j] & (0x80 >> i)) gfx_rect(f, x + i * scale, y + j * scale, scale, scale, c);
            x += 8 * scale;
        }
    }
}

#define SMALL_PX 11   /* 最小サイズの文字を、アウトラインフォントで描くときの大きさ */
static const GfxTtf *ttf_if;
void gfx_text(Frame *f, const char *s, int x, int y, int scale, uint16_t c) {
    if (scale == 1 && ttf_if) { ttf_if->draw(f, s, x, y - 1, SMALL_PX, c); return; }   /* 縦の位置は、ビットマップの上端にそろえる */
    if (scale == 1) {   /* 小さい文字は、黒い縁取りを付けて、背景から浮かせる */
        text_pass(f, s, x + 1, y + 1, 1, 0);
        text_pass(f, s, x + 1, y, 1, 0);
    }
    text_pass(f, s, x, y, scale, c);
}

int gfx_text_width(const char *s, int scale) {
    if (scale == 1 && ttf_if) return ttf_if->width(s, SMALL_PX);
    int w = 0;
    while (*s) {
        unsigned cp;
        s += utf8_next(s, &cp);
        w += cp < 0x80 ? 6 : 8;
    }
    return w ? (w - 1) * scale : 0;
}

void gfx_text_center(Frame *f, const char *s, int cx, int y, int scale, uint16_t c) {
    gfx_text(f, s, cx - gfx_text_width(s, scale) / 2, y, scale, c);
}

/* ---------- 読む文章(アウトラインフォントがあれば、それで) ---------- */
void gfx_set_ttf(const GfxTtf *t) { ttf_if = t; }
int gfx_ttf_ready(void) { return ttf_if != 0; }

int gfx_read_width(const char *s, int px) {
    if (ttf_if) return ttf_if->width(s, px);
    return gfx_text_width(s, px >= 16 ? 2 : 1);
}
void gfx_read(Frame *f, const char *s, int x, int y, int px, uint16_t c) {
    if (ttf_if) ttf_if->draw(f, s, x, y, px, c);
    else gfx_text(f, s, x, y, px >= 16 ? 2 : 1, c);
}
void gfx_read_center(Frame *f, const char *s, int cx, int y, int px, uint16_t c) {
    gfx_read(f, s, cx - gfx_read_width(s, px) / 2, y, px, c);
}
int gfx_read_line_h(int px) {
    if (ttf_if) return px + 3;
    return px >= 16 ? 17 : 10;
}
