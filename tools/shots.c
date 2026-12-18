/* 画面なしで各場面を描き、PPM(P6) で書き出す。PNG 変換は tools/ppm2png.py */
#include "../src/game.h"
#include <stdio.h>
#include <string.h>

static void dump(const Game *g, const char *dir, const char *name) {
    static Frame f;
    char path[256];
    snprintf(path, sizeof path, "%s/%s.ppm", dir, name);
    game_render(g, &f);
    FILE *fp = fopen(path, "wb");
    if (!fp) return;
    fprintf(fp, "P6\n%d %d\n255\n", SCR_W, SCR_H);
    for (int y = 0; y < SCR_H; y++)
        for (int x = 0; x < SCR_W; x++) {
            unsigned short p = f.px[y][x];
            unsigned char rgb[3] = {(unsigned char)(((p >> 11) & 31) * 255 / 31),
                                    (unsigned char)(((p >> 5) & 63) * 255 / 63),
                                    (unsigned char)((p & 31) * 255 / 31)};
            fwrite(rgb, 1, 3, fp);
        }
    fclose(fp);
}

static void step(Game *g, int n, const char *text, unsigned pressed) {
    for (int i = 0; i < n; i++) {
        Input in;
        memset(&in, 0, sizeof in);
        if (i == 0) {
            in.pressed = pressed;
            for (const char *p = text; p && *p && in.ntext < 8; p++) in.text[in.ntext++] = *p;
        }
        game_update(g, &in);
    }
}

int main(int argc, char **argv) {
    const char *dir = argc > 1 ? argv[1] : ".";
    static Game g;
    game_init(&g, 3);
    g.tick = 40;
    dump(&g, dir, "title");

    step(&g, 1, "", IN_OK);                 /* ミッションの説明 */
    step(&g, 20, "", 0);
    dump(&g, dir, "brief");
    step(&g, 1, "", IN_OK);                 /* 銀河マップへ */
    step(&g, 40, "", 0);
    dump(&g, dir, "map1");

    /* 最寄りの敵のいる宙域へ向かう(未調査なら近い未調査へ) */
    int best = -1, bd = 99;
    for (int i = 0; i < GN * GN; i++) {
        int dx = i % GN - g.gx, dy = i / GN - g.gy;
        int d = (dx < 0 ? -dx : dx) > (dy < 0 ? -dy : dy) ? (dx < 0 ? -dx : dx) : (dy < 0 ? -dy : dy);
        if (d > 0 && g.gal_known[i] && g.gal_n[i] && d < bd) { bd = d; best = i; }
    }
    if (best < 0)
        for (int i = 0; i < GN * GN; i++) {
            int dx = i % GN - g.gx, dy = i / GN - g.gy;
            int d = (dx < 0 ? -dx : dx) > (dy < 0 ? -dy : dy) ? (dx < 0 ? -dx : dx) : (dy < 0 ? -dy : dy);
            if (d > 0 && d < bd) { bd = d; best = i; }
        }
    g.cx = best % GN; g.cy = best / GN;
    dump(&g, dir, "map2");
    step(&g, 1, "", IN_OK);
    step(&g, 20, "", 0);
    dump(&g, dir, "warp");
    step(&g, 40, "", 0);
    for (int t = 0; t < 200 && g.state == ST_MAP; t++) {   /* 敵がいなければ次の宙域へ */
        for (int i = 0; i < GN * GN; i++)
            if (g.gal_n[i] && i != g.gy * GN + g.gx) { g.cx = i % GN; g.cy = i / GN; break; }
        step(&g, 1, "", IN_OK);
        step(&g, 60, "", 0);
    }
    if (g.state == ST_PLAY) {
        step(&g, 10, "", 0);
        dump(&g, dir, "battle1");
        step(&g, 1, "PHA 25 1", IN_OK);
        step(&g, 6, "", 0);
        dump(&g, dir, "battle2");
        step(&g, 80, "", 0);
        step(&g, 1, "TOR", IN_OK);
        step(&g, 8, "", 0);
        dump(&g, dir, "battle3");
        step(&g, 100, "", 0);
        step(&g, 1, "SHD 30", IN_OK);
        step(&g, 90, "", 0);
        dump(&g, dir, "battle4");
    }
    /* 3 色の艦が並ぶ場面 */
    {
        static Game h;
        game_init(&h, 11);
        step(&h, 1, "", IN_OK);
        step(&h, 1, "", IN_OK);
        int nx = h.gx > 0 ? h.gx - 1 : h.gx + 1;
        int idx = h.gy * GN + nx;
        h.gal_n[idx] = 3; h.gal_heavy[idx] = 0; h.gal_base[idx] = 0;
        h.cx = nx; h.cy = h.gy;
        step(&h, 1, "", IN_OK);
        step(&h, 120, "", 0);
        for (int i = 0; i < MAX_EN; i++) if (h.en[i].alive) { h.en[i].rng = h.en[i].goal = 62; }
        step(&h, 50, "", 0);
        dump(&h, dir, "fleet");
    }
    {
        static Game w;
        game_init(&w, 21);
        step(&w, 1, "", IN_OK);
        step(&w, 1, "", IN_OK);
        int nx = w.gx > 0 ? w.gx - 1 : w.gx + 1;
        int idx = w.gy * GN + nx;
        w.gal_n[idx] = 3; w.gal_heavy[idx] = 1; w.gal_base[idx] = 0;
        w.cx = nx; w.cy = w.gy;
        step(&w, 1, "", IN_OK);
        step(&w, 120, "", 0);
        for (int i = 0; i < MAX_EN; i++) if (w.en[i].alive) { w.en[i].rng = w.en[i].goal = 70; }
        step(&w, 50, "", 0);
        dump(&w, dir, "boss");
    }
    {   /* 勝ったときの画面(最後の敵を倒した状態から) */
        static Game r;
        game_init(&r, 8);
        step(&r, 2, "", IN_OK);
        memset(r.gal_n, 0, sizeof r.gal_n); memset(r.en, 0, sizeof r.en);
        r.state = ST_PLAY; r.win_t = 100; r.days = 9; r.hull = 74; r.kills = 13; r.wrecks = 1; r.saved = 1; r.min_hull = 55; r.energy = 180;
        step(&r, 22, "", 0);
        dump(&r, dir, "result");
    }
    {   /* チュートリアル: カーソルを下の段に置いても、案内に隠れないこと */
        static Game u;
        game_init(&u, 5);
        step(&u, 1, "", IN_DOWN);
        step(&u, 1, "", IN_DOWN);
        step(&u, 1, "", IN_OK);
        step(&u, 1, "", IN_OK);
        step(&u, 1, "", IN_OK);
        u.cx = u.gx; u.cy = GN - 1;
        step(&u, 2, "", 0);
        dump(&u, dir, "tutorial_map");
    }
    return 0;
}
