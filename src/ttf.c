/* アウトラインフォントの描画。stb_truetype(パブリックドメイン / MIT)を使う。
   注意: stb_truetype は、信頼できないフォントファイルを読むと危ない。ここでは、端末の root 所有のシステムフォントだけを読む */
#define STB_TRUETYPE_IMPLEMENTATION
#include "vendor/stb_truetype.h"
#include "ttf.h"
#include "gfx.h"
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

static stbtt_fontinfo FI;
static int ready;

typedef struct { int cp, px, w, h, xo, yo, adv; unsigned char *a; } Glyph;   /* 描いた文字の濃さ(0..255)の絵 */
#define GN_SLOTS 4096
static Glyph cache[GN_SLOTS];

static const Glyph *glyph_of(int cp, int px) {
    unsigned h = ((unsigned)cp * 2654435761u + (unsigned)px * 40503u) % GN_SLOTS;
    for (int probe = 0; probe < GN_SLOTS; probe++, h = (h + 1) % GN_SLOTS) {
        Glyph *g = &cache[h];
        if (g->cp == cp && g->px == px) return g;
        if (g->px == 0) {   /* 空き: ここに描いて置く */
            float sc = stbtt_ScaleForPixelHeight(&FI, (float)px);
            int adv, lsb, x0, y0, x1, y1;
            stbtt_GetCodepointHMetrics(&FI, cp, &adv, &lsb);
            stbtt_GetCodepointBitmapBox(&FI, cp, sc, sc, &x0, &y0, &x1, &y1);
            g->cp = cp; g->px = px; g->xo = x0; g->yo = y0; g->w = x1 - x0; g->h = y1 - y0;
            g->adv = (int)(adv * sc * 256.0f + 0.5f);   /* 1/256 ピクセル */
            g->a = 0;
            if (g->w > 0 && g->h > 0 && g->w < 64 && g->h < 64) {
                g->a = calloc((size_t)g->w * (size_t)g->h, 1);
                if (g->a) stbtt_MakeCodepointBitmap(&FI, g->a, g->w, g->h, g->w, sc, sc, cp);
            } else { g->w = g->h = 0; }
            return g;
        }
    }
    return 0;
}

static int u8(const char **s) {
    unsigned char c = (unsigned char)**s;
    if (c < 0x80) { (*s)++; return c; }
    if ((c & 0xE0) == 0xC0 && ((*s)[1] & 0xC0) == 0x80) { int v = ((c & 0x1F) << 6) | ((*s)[1] & 0x3F); *s += 2; return v; }
    if ((c & 0xF0) == 0xE0 && ((*s)[1] & 0xC0) == 0x80 && ((*s)[2] & 0xC0) == 0x80) { int v = ((c & 0x0F) << 12) | (((*s)[1] & 0x3F) << 6) | ((*s)[2] & 0x3F); *s += 3; return v; }
    (*s)++;
    return '?';
}

static int tt_width(const char *s, int px) {
    long w = 0;
    while (*s) { const Glyph *g = glyph_of(u8(&s), px); if (g) w += g->adv; }
    return (int)((w + 128) >> 8);
}

static void blend(Frame *f, int x, int y, int a, int r, int g, int b) {
    if (x < 0 || y < 0 || x >= SCR_W || y >= SCR_H || a <= 0) return;
    unsigned short p = f->px[y][x];
    int pr = (p >> 11) & 31, pg = (p >> 5) & 63, pb = p & 31;
    pr += (((r >> 3) - pr) * a) >> 8; pg += (((g >> 2) - pg) * a) >> 8; pb += (((b >> 3) - pb) * a) >> 8;
    f->px[y][x] = (unsigned short)((pr << 11) | (pg << 5) | pb);
}

static void tt_draw(Frame *f, const char *s, int x, int y_top, int px, uint16_t col) {
    int asc, desc, gap;
    stbtt_GetFontVMetrics(&FI, &asc, &desc, &gap);
    float sc = stbtt_ScaleForPixelHeight(&FI, (float)px);
    int base = y_top + (int)(asc * sc + 0.5f);
    int cr = ((col >> 11) & 31) << 3, cg = ((col >> 5) & 63) << 2, cb = (col & 31) << 3;
    for (int pass = 0; pass < 2; pass++) {   /* 0: 黒い縁取り(右下に 1 ピクセル)、1: 本体 */
        const char *p = s;
        long xf = (long)x << 8;
        while (*p) {
            const Glyph *g = glyph_of(u8(&p), px);
            if (!g) continue;
            if (g->a) {
                int gx = (int)((xf + 128) >> 8) + g->xo + (pass == 0 ? 1 : 0), gy = base + g->yo + (pass == 0 ? 1 : 0);
                for (int j = 0; j < g->h; j++)
                    for (int i = 0; i < g->w; i++) {
                        int a = g->a[j * g->w + i];
                        if (!a) continue;
                        if (pass == 0) blend(f, gx + i, gy + j, a * 3 / 4, 0, 0, 0);
                        else blend(f, gx + i, gy + j, a, cr, cg, cb);
                    }
            }
            xf += g->adv;
        }
    }
}

static const GfxTtf TT = {tt_width, tt_draw};

int ttf_init(void) {
    static const char *const PATHS[] = {
        "/usr/share/fonts/opentype/noto/NotoSansCJK-Medium.ttc",
        "/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc",
        "/usr/share/fonts/truetype/noto/NotoSansCJK-Regular.ttc",
        "/usr/share/fonts/noto-cjk/NotoSansCJK-Regular.ttc",
        0};
    const char *env = getenv("NOVA_FONT");   /* 試遊用: 別のフォントを指す */
    for (int i = -1; i < 4; i++) {
        const char *path = i < 0 ? env : PATHS[i];
        if (!path || !*path) continue;
        int fd = open(path, O_RDONLY);
        if (fd < 0) continue;
        struct stat st;
        if (fstat(fd, &st) != 0 || st.st_size < 1024) { close(fd); continue; }
        void *m = mmap(0, (size_t)st.st_size, PROT_READ, MAP_PRIVATE, fd, 0);
        close(fd);
        if (m == MAP_FAILED) continue;
        /* TTC には、日本語(JP)・韓国語・簡体字・繁体字・香港の字体が入っている。名前に JP を含む面を選ぶ(中国語の字形を混ぜない) */
        int pick = -1;
        for (int k = 0; k < 8 && pick < 0; k++) {
            int off = stbtt_GetFontOffsetForIndex((const unsigned char *)m, k);
            stbtt_fontinfo fi;
            if (off < 0) break;
            if (!stbtt_InitFont(&fi, (const unsigned char *)m, off)) continue;
            int len = 0;
            const char *nm = stbtt_GetFontNameString(&fi, &len, STBTT_PLATFORM_ID_MICROSOFT, STBTT_MS_EID_UNICODE_BMP, STBTT_MS_LANG_ENGLISH, 1);   /* ファミリー名(UTF-16BE) */
            for (int q = 0; nm && q + 3 < len; q += 2)
                if (nm[q] == 0 && nm[q + 1] == 'J' && nm[q + 2] == 0 && nm[q + 3] == 'P') { pick = k; break; }
        }
        if (pick < 0) pick = 0;   /* 日本語の面が見つからなければ、先頭(単独のフォントファイルなど) */
        int off = stbtt_GetFontOffsetForIndex((const unsigned char *)m, pick);
        if (off >= 0 && stbtt_InitFont(&FI, (const unsigned char *)m, off)) { ready = 1; break; }
        munmap(m, (size_t)st.st_size);
    }
    if (ready) gfx_set_ttf(&TT);
    return ready;
}
