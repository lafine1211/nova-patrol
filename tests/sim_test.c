/* 画面なしの動作試験。コマンドを打つ自動操縦で、最後まで遊べるか・難しすぎないかを見る */
#include "../src/game.h"
#include <stdio.h>
#include <string.h>

typedef struct { int careful; } Bot;

static int cheb(int ax, int ay, int bx, int by) {
    int dx = ax > bx ? ax - bx : bx - ax, dy = ay > by ? ay - by : by - ay;
    return dx > dy ? dx : dy;
}

static void type(Input *in, const char *s) {
    for (; *s && in->ntext < 8; s++) in->text[in->ntext++] = *s;
    in->pressed |= IN_OK;
}

/* 銀河マップでの行き先を決めて OK を押す */
static void map_bot(Game *g, Input *in) {
    int need_base = g->energy < 120 || g->hull < 50;
    int best = -1, bd = 99;
    for (int i = 0; i < GN * GN; i++) {
        int x = i % GN, y = i / GN, d = cheb(g->gx, g->gy, x, y);
        int ok = need_base ? (g->gal_known[i] && g->gal_base[i]) : (g->gal_known[i] && g->gal_n[i] > 0);
        if (!ok || (d == 0 && !need_base && !g->gal_n[i])) continue;
        if (d == 0 && need_base && g->energy >= MAX_ENERGY && g->hull >= 100) continue;
        if (d < bd) { bd = d; best = i; }
    }
    if (best < 0) {   /* 敵が見つからない: 未調査の宙域へ */
        for (int i = 0; i < GN * GN; i++) {
            int d = cheb(g->gx, g->gy, i % GN, i / GN);
            if (!g->gal_known[i] && d < bd) { bd = d; best = i; }
        }
    }
    if (best < 0) return;
    g->cx = best % GN; g->cy = best / GN;
    if (bd > 0 && g->energy < 5 * bd) {   /* 足りなければ基地の方向へ 1 歩ずつ(非常用の低速航行) */
        int bb = -1, bbd = 99;
        for (int i = 0; i < GN * GN; i++) {
            int d = cheb(g->gx, g->gy, i % GN, i / GN);
            if (g->gal_base[i] && g->gal_known[i] && d > 0 && d < bbd) { bbd = d; bb = i; }
        }
        if (bb >= 0) {
            int tx = bb % GN, ty = bb / GN;
            g->cx = g->gx + (tx > g->gx) - (tx < g->gx);
            g->cy = g->gy + (ty > g->gy) - (ty < g->gy);
            if (bbd * 5 <= g->energy) { g->cx = tx; g->cy = ty; }
        }
    }
    in->pressed |= IN_OK;
}

static void battle_bot(Game *g, Input *in, const Bot *bot) {
    if (g->bphase) return;
    if (game_enemies_left(g) == 0) { type(in, "RET"); return; }
    int chg = 0, heavy = -1, tgt = -1;
    float br = 1e9f;
    for (int i = 0; i < MAX_EN; i++) {
        const Enemy *e = &g->en[i];
        if (!e->alive) continue;
        if (e->chg) chg = 1;
        if (e->heavy) heavy = i;
        if (e->rng < br) { br = e->rng; tgt = i; }
    }
    char b[16];
    if (bot->careful && chg && g->shield < 60 && g->energy >= 40) { type(in, "SHD 40"); return; }
    if (bot->careful && g->shield < 25 && g->energy > 120) { type(in, "SHD 30"); return; }
    if (heavy >= 0 && g->torps > 0 && g->en[heavy].rng < 70) { snprintf(b, sizeof b, "TOR %d", heavy + 1); type(in, b); return; }
    const Enemy *e = &g->en[tgt];
    float eff = 1.4f - e->rng / 100.0f;
    if (eff > 1) eff = 1;
    if (eff < 0.4f) eff = 0.4f;
    int power = (int)(e->hp / (2.0f * eff)) + 1;
    if (power < 5) power = 5;
    if (power > 60) power = 60;
    if (g->energy < power) {
        if (g->hull < 30 || g->energy < 5) { type(in, "RET"); return; }
        power = g->energy;
    }
    snprintf(b, sizeof b, "PHA %d %d", power, tgt + 1);
    type(in, b);
}

static int run(unsigned seed, int careful, int max_ticks, int verbose) {
    static Game g;
    static Frame f;
    Bot bot = {careful};
    game_init(&g, seed);
    int ticks = 0, minhull = 100;
    for (; ticks < max_ticks && g.state != ST_WIN && g.state != ST_LOSE; ticks++) {
        Input in;
        memset(&in, 0, sizeof in);
        if (ticks % 3 == 0) {
            if (g.state == ST_TITLE) in.pressed |= IN_OK;
            else if (g.state == ST_MAP) map_bot(&g, &in);
        }
        if (g.state == ST_PLAY && ticks % 2 == 0) battle_bot(&g, &in, &bot);
        in.held = in.pressed;
        game_update(&g, &in);
        if (g.state == ST_PLAY && g.hull < minhull) minhull = g.hull;
        if (ticks % 40 == 0) game_render(&g, &f);  /* 描画が落ちないか */
    }
    if (verbose)
        printf("minhull=%3d %-9s seed=%-3u %-4s days=%2d energy=%3d hull=%3d left=%d kills=%d ticks=%d\n", minhull, careful ? "careful" : "careless", seed,
               g.state == ST_WIN ? "WIN" : g.state == ST_LOSE ? "LOSE" : "??", g.days, g.energy, g.hull, game_enemies_total(&g), g.kills, ticks);
    return g.state == ST_WIN;
}

int main(void) {
    int n = 30, careful = 0, careless = 0;
    for (unsigned s = 1; s <= (unsigned)n; s++) careful += run(s, 1, 30 * 900, s <= 12);
    for (unsigned s = 1; s <= (unsigned)n; s++) careless += run(s, 0, 30 * 900, s <= 4);
    printf("careful bot clears: %d/%d   careless bot clears: %d/%d\n", careful, n, careless, n);

    /* 何もしないとクリアできない */
    static Game g;
    int idle = 0;
    game_init(&g, 5);
    Input go = {IN_OK, IN_OK, {0}, 0};
    game_update(&g, &go);
    for (int t = 0; t < 30 * 300; t++) { Input z = {0, 0, {0}, 0}; game_update(&g, &z); }
    idle = g.state == ST_WIN;
    printf("idle clear (expect 0): %d\n", idle);
    return (careful >= n * 8 / 10 && !idle) ? 0 : 1;
}
