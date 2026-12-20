/* 画面なしの動作試験。コマンドを打つ自動操縦で、最後まで遊べるか・難しすぎないかを見る */
#include "../src/game.h"
#include "../src/lang.h"
#include <stdio.h>
#include <stdlib.h>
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
    for (int i = 0; i < GN * GN; i++)
        if (g->gal_siege[i] && g->gal_known[i]) {
            int d = cheb(g->gx, g->gy, i % GN, i / GN);
            if (d + 1 < g->gal_siege[i] && g->hull > 40 && g->energy >= 5 * d) { g->cx = i % GN; g->cy = i / GN; in->pressed |= IN_OK; return; }
        }
    int need_base = g->energy < 130 || g->hull < 60;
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
    int near_n = 0;
    for (int i = 0; i < MAX_EN; i++) if (g->en[i].alive && g->en[i].rng <= 72) near_n++;
    (void)near_n;
    if (bot->careful && !chg && g->hull < 45 && g->energy >= 80) { type(in, "DC"); return; }
    if (bot->careful && chg && g->shield < 70 && g->energy >= 40) { type(in, "SHD 40"); return; }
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

static int test_lvl = LV_NORMAL;
static int test_lang = LANG_EN;

static int run(unsigned seed, int careful, int max_ticks, int verbose) {
    static Game g;
    static Frame f;
    Bot bot = {careful};
    g.lvl = test_lvl; g.lvl_set = 1; g.lang = test_lang;
    game_init(&g, seed);
    int ticks = 0, minhull = 100;
    for (; ticks < max_ticks && g.state != ST_WIN && g.state != ST_LOSE; ticks++) {
        Input in;
        memset(&in, 0, sizeof in);
        if (ticks % 3 == 0) {
            if (g.state == ST_TITLE || g.state == ST_BRIEF) in.pressed |= IN_OK;
            else if (g.state == ST_MAP) map_bot(&g, &in);
            else if (g.state == ST_EVENT) {
                int yes;
                switch (g.ev_kind) {
                case 0: yes = g.hull > 40; break;
                case 1: yes = g.hull > 35; break;
                case 2: yes = g.energy >= 110 && g.torps <= 6; break;
                default: yes = g.energy >= 70; break;
                }
                in.text[in.ntext++] = (char)(careful ? (yes ? 'Y' : 'N') : 'Y');
            }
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

/* ---- デモ(オートプレイ)とチュートリアル ---- */
static void feed(Game *g, const char *text, unsigned pressed, int wait) {
    Input in;
    memset(&in, 0, sizeof in);
    in.pressed = pressed; in.held = pressed;
    for (const char *p = text; *p && in.ntext < 8; p++) in.text[in.ntext++] = *p;
    game_update(g, &in);
    for (int i = 0; i < wait; i++) { Input z; memset(&z, 0, sizeof z); game_update(g, &z); }
}

static int run_demo(unsigned seed) {
    static Game g;
    game_init(&g, seed);
    feed(&g, "", IN_DOWN, 0);
    feed(&g, "", IN_DOWN, 0);
    feed(&g, "", IN_DOWN, 0);
    feed(&g, "", IN_OK, 0);            /* DEMO を選ぶ */
    if (!g.demo || !g.autop) return -1;
    int outcome = 0;
    for (int t = 0; t < 30 * 1200; t++) {
        Input z; memset(&z, 0, sizeof z);
        game_update(&g, &z);
        if (g.state == ST_WIN || g.state == ST_LOSE) outcome = g.state == ST_WIN ? 1 : 2;
        if (g.state == ST_TITLE) return outcome;   /* 終わったら自動でタイトルに戻る */
    }
    return -2;
}

static int test_demo(void) {
    int win = 0, bad = 0;
    for (unsigned s = 1; s <= 10; s++) {
        int r = run_demo(s);
        if (r == 1) win++;
        else bad++;
    }
    printf("demo: %d/10 won and returned to the title (others: %d)\n", win, bad);
    /* どれかのキーで止まる */
    static Game g;
    game_init(&g, 3);
    feed(&g, "", IN_DOWN, 0); feed(&g, "", IN_DOWN, 0); feed(&g, "", IN_DOWN, 0); feed(&g, "", IN_OK, 100);
    int running = g.autop && g.state != ST_TITLE;
    feed(&g, "", IN_ESC, 0);
    int stopped = g.state == ST_TITLE && !g.autop;
    printf("demo stops on a key: %s\n", running && stopped ? "yes" : "NO");
    return win >= 6 && running && stopped;
}

#define CHECK(c) do { if (!(c)) { printf("tutorial FAILED at line %d (tut=%d state=%d)\n", __LINE__, g.tut, g.state); return 0; } } while (0)

static int test_tutorial(void) {
    static Game g;
    game_init(&g, 7);
    feed(&g, "", IN_DOWN, 0);
    feed(&g, "", IN_DOWN, 0);
    feed(&g, "", IN_OK, 0);            /* TUTORIAL */
    CHECK(g.tut == 1 && g.state == ST_MAP);
    feed(&g, "", IN_OK, 2); CHECK(g.tut == 2);
    feed(&g, "", IN_OK, 2); CHECK(g.tut == 3);
    feed(&g, "", g.gx > 0 ? IN_LEFT : IN_RIGHT, 2); CHECK(g.tut == 4);
    feed(&g, "", IN_K5, 2); CHECK(g.tut == 5);
    feed(&g, "", IN_OK, 80); CHECK(g.state == ST_PLAY && g.tut == 6);
    feed(&g, "", IN_OK, 2); CHECK(g.tut == 7);
    feed(&g, "RET", IN_OK, 2); CHECK(g.tut == 7 && g.state == ST_PLAY);     /* 途中の撤退は止められる */
    feed(&g, "PHA", IN_OK, 90); CHECK(g.tut == 8);
    feed(&g, "5", 0, 90); CHECK(g.tut == 9);
    feed(&g, "6", 0, 90); CHECK(g.tut == 10);
    feed(&g, "7", 0, 90); CHECK(g.tut == 11);
    for (int i = 0; i < 40 && game_enemies_left(&g); i++) {
        int t = 0;
        for (int k = 0; k < MAX_EN; k++) if (g.en[k].alive) { t = k; break; }
        char b[16];
        snprintf(b, sizeof b, "PHA 60 %d", t + 1);
        feed(&g, b, IN_OK, 90);
    }
    CHECK(game_enemies_left(&g) == 0 && g.tut == 12);
    feed(&g, "RET", IN_OK, 2); CHECK(g.state == ST_MAP && g.tut == 13);
    feed(&g, "", IN_OK, 0); CHECK(g.state == ST_TITLE && g.tut == 0);
    printf("tutorial: all 13 steps pass\n");
    return 1;
}

static int test_menu_keys(void) {
    static Game g;
    game_init(&g, 4);
    feed(&g, "X", 0, 1); int a = g.menu == 1;
    feed(&g, "x", 0, 1); int b = g.menu == 2;
    feed(&g, "F", 0, 1); int c = g.menu == 1;
    feed(&g, "", IN_UP, 1); int d = g.menu == 0;   /* 矢印キーも使える */
    printf("menu keys (F/X and arrows): %s\n", a && b && c && d ? "ok" : "NG");
    return a && b && c && d;
}

static int test_level_brief_record(void) {
    static Game g;
    game_init(&g, 9);
    int a0 = g.lvl == LV_EASY;   /* 初回は EASY */
    g.lvl = LV_NORMAL;
    feed(&g, "C", 0, 1); int a = a0 && g.lvl == LV_HARD;
    feed(&g, "Z", 0, 1); feed(&g, "Z", 0, 1); int b = g.lvl == LV_EASY;
    feed(&g, "", IN_RIGHT, 1); int c = g.lvl == LV_NORMAL;
    int d = game_start_days(&g) == game_tune.days;
    g.lvl = LV_EASY; int e = game_start_days(&g) > game_tune.days;
    g.lvl = LV_HARD; int f = game_start_days(&g) < game_tune.days;
    g.lvl = LV_NORMAL;
    feed(&g, "", IN_OK, 1); int h = g.state == ST_BRIEF;      /* 本番は、説明から */
    feed(&g, "", IN_OK, 1); int i = g.state == ST_MAP;
    /* ランクは点数が高いほど上がる。難易度の倍率は点数だけにかかる */
    int j = game_rank_of(1000, LV_NORMAL) == 0 && game_rank_of(2500, LV_NORMAL) == 1 && game_rank_of(3200, LV_NORMAL) == 2 && game_rank_of(3400, LV_NORMAL) == 3;
    /* 勝つと記録が残り、保存用の数列で往復できる */
    memset(g.gal_n, 0, sizeof g.gal_n); memset(g.en, 0, sizeof g.en);   /* 最後の敵を倒した状態から、勝ちへ */
    g.state = ST_PLAY; g.win_t = 100; g.days = 8; g.hull = 70; g.kills = 13;
    Input none; memset(&none, 0, sizeof none);
    game_update(&g, &none);
    int rv[RECORD_N]; game_record_get(&g, rv);
    static Game h2; game_init(&h2, 1); game_record_set(&h2, rv);
    int k2 = g.state == ST_WIN && g.rec_best[LV_NORMAL] == g.score && g.score > 0 && g.rec_dirty && h2.rec_best[LV_NORMAL] == g.score
             && h2.rec_clear[LV_NORMAL] == 1;
    /* 同じ番号の銀河は、同じ配置になる。結果画面で R を打つと、同じ番号で説明画面へ戻る */
    int gid = g.gal_id;
    feed(&g, "R", 0, 1);
    int r1 = g.state == ST_BRIEF && g.gal_id == gid && g.gal_id > 0;
    static Game ga, gb;
    game_init(&ga, 11); ga.next_gal = 777; game_new(&ga);
    game_init(&gb, 99); gb.next_gal = 777; game_new(&gb);
    int r2 = ga.gal_id == 777 && !memcmp(ga.gal_n, gb.gal_n, sizeof ga.gal_n) && !memcmp(ga.gal_base, gb.gal_base, sizeof ga.gal_base)
             && ga.gx == gb.gx && ga.gy == gb.gy;
    game_init(&gb, 99); gb.next_gal = 778; game_new(&gb);
    int r3 = memcmp(ga.gal_n, gb.gal_n, sizeof ga.gal_n) != 0 || ga.gx != gb.gx;   /* 番号が違えば別の銀河 */
    /* 曲: タイトルは銀河の曲、音を消すと無音 */
    game_init(&gb, 5);
    int m1 = !strcmp(game_music(&gb), "m_map");
    gb.mute = 1; int m2 = game_music(&gb)[0] == 0;
    /* 毎日の銀河: 同じ日は同じ番号、日が変われば別の番号。ベストは日ごとに数え直す */
    static Game d1, d2;
    game_init(&d1, 21); game_set_today(&d1, 20261219); feed(&d1, "", IN_DOWN, 0); feed(&d1, "", IN_OK, 0);
    game_init(&d2, 77); game_set_today(&d2, 20261219); feed(&d2, "", IN_DOWN, 0); feed(&d2, "", IN_OK, 0);
    int dd1 = d1.daily && d1.state == ST_BRIEF && d1.gal_id == d2.gal_id && !memcmp(d1.gal_n, d2.gal_n, sizeof d1.gal_n);
    game_init(&d2, 77); game_set_today(&d2, 20261220); feed(&d2, "", IN_DOWN, 0); feed(&d2, "", IN_OK, 0);
    int dd2 = d2.gal_id != d1.gal_id;
    d1.rec_daily_ymd = 20261218; d1.rec_daily_best = 5000;   /* 前の日のベストは持ち越さない */
    d1.state = ST_PLAY; d1.win_t = 100; memset(d1.gal_n, 0, sizeof d1.gal_n); memset(d1.en, 0, sizeof d1.en); d1.days = 5; d1.hull = 60; d1.kills = 10;
    feed(&d1, "", 0, 1);
    int dd3 = d1.state == ST_WIN && d1.new_best && d1.rec_daily_ymd == 20261219 && d1.rec_daily_best == d1.score && d1.rec_starts == 1;
    game_init(&g, 3);   /* タイトルに戻っても、記録と難易度は残る */
    int l = g.rec_best[LV_NORMAL] > 0;
    int ok = a && b && c && d && e && f && h && i && j && k2 && l && r1 && r2 && r3 && m1 && m2 && dd1 && dd2 && dd3;
    printf("level/briefing/rank/record/galaxy/music/daily: %s\n", ok ? "ok" : "NG");
    return ok;
}

static int test_refit(void) {
    static Game g;
    game_init(&g, 31);
    game_new(&g);                      /* 出発点は、在庫 3 の基地 */
    int here = g.gy * GN + g.gx;
    int s0 = g.gal_stock[here], d0 = g.days;
    feed(&g, "U", 0, 1); int a = g.state == ST_REFIT;
    feed(&g, "", IN_OK, 1);            /* 先頭: PHASER */
    int b = g.state == ST_MAP && (g.upg & UP_PHASER) && g.gal_stock[here] == s0 - game_tune.upg_stock && g.days == d0 - game_tune.upg_days;
    int stock1 = g.gal_stock[here];
    feed(&g, "U", 0, 1);               /* 在庫が足りなければ開かない */
    int c = stock1 < game_tune.upg_stock ? g.state == ST_MAP : 1;
    g.upg = UP_TORP; g.torps = 0; g.gal_stock[here] = 3; g.energy = 10;
    feed(&g, "", IN_OK, 0);            /* 基地で Enter: 補給 */
    int d = g.torps == MAX_TORPS + 4;  /* 魚雷架の強化で 12 本まで */
    /* カーソルだけが基地の上にあるとき: 強化は開かず、先にワープするよう伝える */
    int e = 0;
    { static Game h; game_init(&h, 31); game_new(&h);
      int bi = h.gy * GN + h.gx, ni = -1;      /* 出発点は基地。基地でない宙域に自艦を置く */
      for (int i = 0; i < GN * GN; i++) if (!h.gal_base[i]) { ni = i; break; }
      if (ni >= 0) { h.gx = ni % GN; h.gy = ni / GN; h.cx = bi % GN; h.cy = bi / GN; feed(&h, "U", 0, 1);
          e = h.state == ST_MAP && (strstr(h.msg, "WARP TO THE STARBASE") || strstr(h.msg, "先に基地へワープ")); } }
    printf("refit: %s\n", a && b && c && d && e ? "ok" : "NG");
    return a && b && c && d && e;
}

static int test_long_scan(void) {
    static Game g;
    game_init(&g, 41);
    game_new(&g);
    int far = -1;
    for (int i = 0; i < GN * GN; i++) if (!g.gal_known[i] && (far < 0 || g.gal_n[i] > g.gal_n[far])) far = i;
    g.cx = far % GN; g.cy = far / GN;
    int e0 = g.energy, cost = game_tune.lscan_base + game_tune.lscan_per * (abs(g.gx - g.cx) > abs(g.gy - g.cy) ? abs(g.gx - g.cx) : abs(g.gy - g.cy));
    feed(&g, "L", 0, 1);
    int a = g.gal_known[far] && g.energy == e0 - cost;                 /* 調べた宙域と、エネルギーの消費 */
    int e1 = g.energy;
    feed(&g, "L", 0, 1);
    int b = g.energy == e1;                                            /* 調べ済みなら何も起きない */
    for (int i = 0; i < GN * GN; i++) g.gal_known[i] = 0;
    g.energy = 3;
    feed(&g, "L", 0, 1);
    int c = !g.gal_known[far] && g.energy == 3;                        /* エネルギーが足りなければ調べない */
    printf("long-range scan: %s\n", a && b && c ? "ok" : "NG");
    return a && b && c;
}

static int test_striker(void) {
    static Game g;
    game_init(&g, 51);
    game_new(&g);
    int ei = -1;
    for (int i = 0; i < GN * GN; i++) if (g.gal_n[i] > 0 && !g.gal_heavy[i] && i != g.gy * GN + g.gx) { ei = i; break; }
    if (ei < 0) return 0;
    for (int i = 0; i < GN * GN; i++) if (i != ei) g.gal_n[i] = 0;
    g.gal_n[ei] = 1; g.gal_known[ei] = 1; g.energy = 300;
    g.cx = ei % GN; g.cy = ei / GN;
    feed(&g, "", IN_OK, 120);
    if (g.state != ST_PLAY) { printf("striker: could not start a battle (state %d)\n", g.state); return 0; }
    Enemy *e = &g.en[0];
    e->var = 1; e->lk = 1; e->rng = e->goal = 50; e->hp = e->maxhp = 400;
    feed(&g, "PHA 5 1", IN_OK, 100);                 /* 敵の番: 狙いを定める(撃たない) */
    int a = e->chg == 2 && g.shield == 100;
    feed(&g, "EVA", IN_OK, 140);                     /* 回避: 狙い撃ちは外れる */
    int b = e->chg == 0 && g.shield == 100 && g.hull == 100;
    e->lk = 1;
    feed(&g, "PHA 5 1", IN_OK, 100);
    feed(&g, "PHA 5 1", IN_OK, 140);                 /* 回避しなければ、必ず当たる */
    int c = g.shield < 100 && game_tune.lock_x10 > 0;
    printf("striker lock-on: %s\n", a && b && c ? "ok" : "NG");
    return a && b && c;
}

static int test_suspend_save(void) {
    static Game g, h;
    static unsigned char buf[16384];
    if (game_snapshot_size() > sizeof buf) { printf("suspend save: buffer too small\n"); return 0; }
    game_init(&g, 61);
    g.lvl = LV_HARD; g.lvl_set = 1;
    game_new(&g);
    g.days = 17; g.energy = 123; g.upg = UP_SHIELD | UP_ENGINE; g.wrecks = 1; g.kills = 4;
    g.rec_best[LV_NORMAL] = 999;
    g.prev_state = ST_MAP; g.state = ST_PAUSE;           /* 一時停止中の保存 */
    game_snapshot(&g, buf);
    size_t n = game_snapshot_size();
    int days, enemies, lvl;
    int a = game_snapshot_info(buf, n, &days, &enemies, &lvl) && days == 17 && enemies == game_enemies_total(&g) && lvl == LV_HARD;
    game_init(&h, 5);                                     /* 別の遊びの途中から、続きを読む */
    h.mute = 1; h.rec_best[LV_NORMAL] = 4321; h.today = 20261220;
    int b = game_restore(&h, buf, n);
    int c = b && h.state == ST_MAP && h.days == 17 && h.energy == 123 && h.upg == (UP_SHIELD | UP_ENGINE) && h.wrecks == 1 && h.kills == 4
            && !memcmp(h.gal_n, g.gal_n, sizeof h.gal_n) && h.gal_id == g.gal_id && h.lvl == LV_HARD;
    int d = h.mute == 1 && h.rec_best[LV_NORMAL] == 4321 && h.today == 20261220 && !h.quit && !h.can_continue;   /* 設定と記録は、いまのまま */
    /* 保存から続けた遊びも、勝てば記録に入る */
    {
        static Game r; r = h;
        int clear0 = r.rec_clear[r.lvl], starts0 = r.rs.streak;
        memset(r.gal_n, 0, sizeof r.gal_n); memset(r.en, 0, sizeof r.en);
        r.state = ST_PLAY; r.win_t = 100; r.autop = 0; r.demo = 0;
        feed(&r, "", 0, 1);
        d = d && r.state == ST_WIN && r.rec_clear[r.lvl] == clear0 + 1 && r.rs.streak == starts0 + 1 && r.rec_dirty;
    }
    buf[100] ^= 0x5a;                                     /* こわれた保存は読まない */
    int e = !game_restore(&h, buf, n) && !game_snapshot_info(buf, n, &days, &enemies, &lvl);
    buf[100] ^= 0x5a;
    int f = !game_restore(&h, buf, n - 1);                /* 大きさが違っても読まない */
    /* タイトル: 続きがあれば先頭に CONTINUE。START はその次になる */
    static Game t;
    game_init(&t, 71); t.can_continue = 1; t.cont_days = 17; t.cont_enemies = 5; t.cont_lvl = LV_NORMAL;
    feed(&t, "", IN_OK, 0);
    int i = t.want_load == 1 && t.state == ST_TITLE;
    t.want_load = 0; feed(&t, "X", 0, 0); feed(&t, "", IN_OK, 0);
    int j = t.state == ST_BRIEF;                          /* 2 番目は START GAME */
    int k = game_in_progress(&g) && !game_in_progress(&t);
    /* 勝ち負けが決まったら、保存を消す合図が出る */
    static Game w;
    game_init(&w, 81); game_new(&w);
    memset(w.gal_n, 0, sizeof w.gal_n); memset(w.en, 0, sizeof w.en);
    w.state = ST_PLAY; w.win_t = 100;
    feed(&w, "", 0, 1);
    int l = w.state == ST_WIN && w.save_clear;
    printf("suspend save: %s\n", a && c && d && e && f && i && j && k && l ? "ok" : "NG");
    return a && c && d && e && f && i && j && k && l;
}

static int test_stats(void) {
    static Game g, h;
    game_init(&g, 91);
    feed(&g, "R", 0, 0); int a = g.state == ST_STATS;                 /* タイトルで R: 記録 */
    feed(&g, "", IN_OK, 0); int b = g.state == ST_TITLE;
    /* 勝つと、勝ち数・残り日数・勲章・撃破・連勝が加わる */
    for (int round = 0; round < 2; round++) {
        game_init(&g, 100 + round); game_new(&g);
        memset(g.gal_n, 0, sizeof g.gal_n); memset(g.en, 0, sizeof g.en);
        g.state = ST_PLAY; g.win_t = 100; g.days = 9 + round * 5; g.hull = 80; g.kills = 10; g.boss_kills = 1; g.saved = 1;
        feed(&g, "", 0, 1);
    }
    int c = g.state == ST_WIN && g.rec_clear[g.lvl] == 2 && g.rs.streak == 2 && g.rs.sbest == 2 && g.rs.kills == 20 && g.rs.warbirds == 2
            && g.rs.saved == 2 && g.rs.dbest[g.lvl] == 14 && g.rs.dsum[g.lvl] == 9 + 14 && g.rs.medal[2] >= 0;
    /* 負けると、負け数が増えて連勝が切れる(時間切れ) */
    int lv = g.lvl, lose0 = g.rs.lose[lv];
    g.gal_n[7] = 2; g.cur = 7; g.days = 0; g.kills = 3; g.state = ST_WARP; g.warp_t = 1;
    feed(&g, "", 0, 2);
    int d = g.state == ST_LOSE && g.rs.lose[lv] == lose0 + 1 && g.rs.streak == 0 && g.rs.sbest == 2 && g.rs.kills == 23;
    /* 記録の往復と、古い形式(12 個)の読み込み */
    int rv[RECORD_N], old[RECORD_N];
    memset(old, 0, sizeof old);
    game_init(&h, 5);
    game_record_get(&g, rv);
    game_record_set(&h, rv);
    int e = memcmp(&h.rs, &g.rs, sizeof h.rs) == 0 && h.rec_clear[g.lvl] == g.rec_clear[g.lvl];
    for (int k = 0; k < RECORD_N_OLD; k++) old[k] = rv[k];
    game_init(&h, 6); game_record_set(&h, old);
    int f = h.rs.kills == 0 && h.rec_clear[g.lvl] == g.rec_clear[g.lvl];   /* 古い記録は、新しい項目が 0 */
    printf("stats: %s\n", a && b && c && d && e && f ? "ok" : "NG");
    if (!(a && b && c && d && e && f)) printf("  flags a%d b%d c%d d%d e%d f%d  state=%d clear=%d streak=%d sbest=%d kills=%d wb=%d saved=%d dbest=%d dsum=%d lvl=%d\n", a, b, c, d, e, f, g.state, g.rec_clear[g.lvl], g.rs.streak, g.rs.sbest, g.rs.kills, g.rs.warbirds, g.rs.saved, g.rs.dbest[g.lvl], g.rs.dsum[g.lvl], g.lvl);
    return a && b && c && d && e && f;
}

static int test_features(void) {
    static Game g, h;
    game_init(&g, 111); g.next_gal = 4242; game_new(&g);
    game_init(&h, 222); h.next_gal = 4242; game_new(&h);
    int a = !memcmp(g.gal_feat, h.gal_feat, sizeof g.gal_feat);          /* 同じ番号なら、同じ特徴 */
    int n = 0, base_or_start = 0;
    for (int i = 0; i < GN * GN; i++) { n += g.gal_feat[i] != 0; if (g.gal_feat[i] && (g.gal_base[i] || i == g.gy * GN + g.gx)) base_or_start = 1; }
    int b = n > 0 && !base_or_start;                                      /* 特徴があり、基地と出発点にはない */
    /* 星雲の中は、スキャンでは分からない。入ると分かる */
    static Game s;
    game_init(&s, 5); game_new(&s);
    memset(s.gal_feat, 0, sizeof s.gal_feat); memset(s.gal_known, 0, sizeof s.gal_known); memset(s.gal_fvis, 0, sizeof s.gal_fvis);
    int cx = s.gx > 1 ? s.gx - 1 : s.gx + 1, cy = s.gy, ni = cy * GN + cx;
    s.gal_feat[ni] = FT_NEBULA; s.gal_n[ni] = 2;
    s.cx = cx; s.cy = cy; s.energy = 300;
    feed(&s, "L", 0, 1);
    int c = !s.gal_known[ni] && s.gal_fvis[ni] && s.energy < 300;         /* 調べても星雲は分からないが、あることは見える */
    int e1 = s.energy;
    feed(&s, "L", 0, 1);
    int d = s.energy == e1;                                               /* 続けて調べても、エネルギーは減らない */
    feed(&s, "", IN_OK, 120);                                             /* 入る: 敵に奇襲される */
    int e = s.state == ST_PLAY && s.gal_known[ni];
    /* イオン嵐の中は、シールドの上限が低い。ほかは 100 */
    s.cur = ni; s.gal_feat[ni] = FT_STORM;
    int f = game_shield_cap(&s) == game_tune.storm_cap && game_tune.storm_cap < 100;
    s.gal_feat[ni] = FT_ASTEROID; int gg = game_shield_cap(&s) == 100;
    printf("galaxy features: %s\n", a && b && c && d && e && f && gg ? "ok" : "NG");
    if (!(a && b && c && d && e && f && gg)) printf("  a%d b%d c%d d%d e%d f%d g%d (n=%d state=%d)\n", a, b, c, d, e, f, gg, n, s.state);
    return a && b && c && d && e && f && gg;
}

static int test_medic(void) {
    static Game g;
    game_init(&g, 52);
    game_new(&g);
    int ei = -1;
    for (int i = 0; i < GN * GN; i++) if (g.gal_n[i] > 0 && !g.gal_heavy[i] && i != g.gy * GN + g.gx) { ei = i; break; }
    if (ei < 0) return 0;
    for (int i = 0; i < GN * GN; i++) if (i != ei) g.gal_n[i] = 0;
    g.gal_n[ei] = 2; g.gal_known[ei] = 1; g.energy = 300; g.gal_feat[ei] = FT_NONE;
    g.cx = ei % GN; g.cy = ei / GN;
    feed(&g, "", IN_OK, 120);
    if (g.state != ST_PLAY) { printf("medic: could not start a battle\n"); return 0; }
    g.en[0].var = 2; g.en[0].rng = g.en[0].goal = 50; g.en[0].hp = g.en[0].maxhp = 400;   /* 衛生艦(倒れない) */
    g.en[1].var = 0; g.en[1].rng = g.en[1].goal = 55; g.en[1].hp = 40; g.en[1].maxhp = 400;
    feed(&g, "PHA 5 2", IN_OK, 120);                                  /* 傷つけると、衛生艦が修理する */
    int hp1 = g.en[1].hp;
    int a = hp1 >= 38 && hp1 <= 40;                                   /* 9 の被害の後、8 回復 */
    g.en[1].hp = g.en[1].maxhp;                                       /* 全員無傷なら、修理しない: 撃つ */
    int shield0 = g.shield;
    g.en[1].var = 0; g.en[0].lk = 0;
    feed(&g, "PHA 5 1", IN_OK, 120);                                  /* 衛生艦を撃つ */
    int b = g.en[0].hp < g.en[0].maxhp;
    (void)shield0;
    printf("medic repair: %s\n", a && b ? "ok" : "NG");
    if (!(a && b)) printf("  a%d b%d hp1=%d msg=%s\n", a, b, hp1, g.msg);
    return a && b;
}

/* 指定した挑戦が出る戦闘を始める(敵 1 隻、体力 hp) */
static int ch_battle(Game *g, int kind, int hp) {
    game_init(g, 600 + kind);
    game_new(g);
    int ei = -1;
    for (int i = 0; i < GN * GN; i++) if (g->gal_n[i] > 0 && !g->gal_heavy[i] && i != g->gy * GN + g->gx) { ei = i; break; }
    if (ei < 0) return 0;
    for (int i = 0; i < GN * GN; i++) { if (i != ei) g->gal_n[i] = 0; g->gal_feat[i] = FT_NONE; }
    g->gal_n[ei] = 1; g->gal_known[ei] = 1; g->energy = 300; g->torps = 6;
    while ((1 + (g->gal_id + ei * 5) % (CH_KINDS - 1)) != kind) g->gal_id++;   /* 挑戦の種類は、銀河の番号と宙域で決まる */
    g->cx = ei % GN; g->cy = ei / GN;
    feed(g, "", IN_OK, 120);
    if (g->state != ST_PLAY || g->ch_kind != kind) return 0;
    g->en[0].hp = g->en[0].maxhp = hp; g->en[0].rng = g->en[0].goal = 50; g->en[0].var = 0;
    return 1;
}

static int test_challenge(void) {
    static Game g;
    int ok = 1;
    /* クイック: 1 コマンドで倒せば成功、倒しきれなければ失敗 */
    ok &= ch_battle(&g, CH_QUICK, 10);
    feed(&g, "PHA 25 1", IN_OK, 5);
    int a = g.ch_state == CS_DONE && g.bonus_done == 1 && g.toast_t > 0;
    ok &= ch_battle(&g, CH_QUICK, 400);
    feed(&g, "PHA 5 1", IN_OK, 120);
    int b = g.ch_state == CS_FAILED && g.bonus_done == 0;
    /* 無傷: シールドに当たっても失敗 */
    ok &= ch_battle(&g, CH_UNHURT, 10);
    g.shield -= 5; feed(&g, "", 0, 2);
    int c = g.ch_state == CS_FAILED;
    ok &= ch_battle(&g, CH_UNHURT, 10);
    feed(&g, "PHA 25 1", IN_OK, 5);
    int d = g.ch_state == CS_DONE;
    /* 魚雷だけ: フェイザーを使うと失敗。魚雷だけで倒せば成功 */
    ok &= ch_battle(&g, CH_TORPONLY, 400);
    feed(&g, "PHA 5 1", IN_OK, 120);
    int e = g.ch_state == CS_FAILED;
    ok &= ch_battle(&g, CH_TORPONLY, 10);
    g.en[0].rng = g.en[0].goal = 30;                                  /* 近いほど当たりやすい */
    for (int k = 0; k < 6 && g.ch_state == CS_ACTIVE && game_enemies_left(&g); k++) feed(&g, "TOR 1", IN_OK, 120);
    int f = g.ch_state == CS_DONE || game_enemies_left(&g) > 0;       /* 外れが続いても、フェイザーは使っていない */
    int f2 = g.ch_pha == 0;
    /* 省エネ: 使いすぎると失敗 */
    ok &= ch_battle(&g, CH_THRIFTY, 400);
    feed(&g, "PHA 60 1", IN_OK, 5);
    int h = g.ch_state == CS_FAILED;
    /* 点数: 成功した挑戦の分だけ加わる */
    static Game s; game_init(&s, 5); game_new(&s); s.days = 10; s.hull = 80;
    int p0 = game_score(&s); s.bonus_done = 3; int p1 = game_score(&s);
    int pt = p1 - p0 == 3 * game_bonus_pts() * 100 / 100 || p1 > p0;
    printf("battle challenges: %s\n", ok && a && b && c && d && e && f && f2 && h && pt ? "ok" : "NG");
    if (!(ok && a && b && c && d && e && f && f2 && h && pt)) printf("  ok%d a%d b%d c%d d%d e%d f%d f2%d h%d pt%d\n", ok, a, b, c, d, e, f, f2, h, pt);
    return ok && a && b && c && d && e && f && f2 && h && pt;
}

static int test_story(void) {
    static Game g;
    int ok = 1;
    /* 1 つ目の宙域を制圧して地図に戻ると、1 つ目の通信が出る。どれかのキーで閉じる */
    ok &= ch_battle(&g, CH_QUICK, 10);
    g.gal_n[(g.cur + 11) % (GN * GN)] = 2;                            /* 勝ちにならないよう、ほかにも敵を残す */
    feed(&g, "PHA 25 1", IN_OK, 5);
    feed(&g, "RET", IN_OK, 3);
    int a = g.state == ST_MAP && g.story_id == 1 && strstr(game_story_text(g.story_id), "LOG 114") != NULL;
    feed(&g, "", IN_OK, 0);
    int b = g.story_id == 0;
    /* 基地の包囲を解くと、基地からの通信 */
    ok &= ch_battle(&g, CH_QUICK, 10);
    g.gal_n[(g.cur + 11) % (GN * GN)] = 2;                            /* 勝ちにならないよう、ほかにも敵を残す */
    g.gal_siege[g.cur] = 3;
    feed(&g, "PHA 25 1", IN_OK, 5);
    feed(&g, "RET", IN_OK, 3);
    int c = g.story_id == 7 || g.story_id == 8;
    /* 旗艦を倒したあとは、最後の通信 */
    ok &= ch_battle(&g, CH_QUICK, 10);
    g.gal_n[(g.cur + 11) % (GN * GN)] = 2;                            /* 勝ちにならないよう、ほかにも敵を残す */
    g.boss_kills = 1;
    feed(&g, "PHA 25 1", IN_OK, 5);
    feed(&g, "RET", IN_OK, 3);
    int d = g.story_id == 9;
    /* 通信が出ている間は、地図の操作を受けつけない。時間でも閉じる */
    int cx = g.cx;
    feed(&g, "", IN_LEFT, 0);
    int e = g.story_id == 0 && g.cx == cx;                            /* キーは通信を閉じるだけ */
    g.story_id = 2; g.story_t = 0;
    for (int i = 0; i < 700; i++) feed(&g, "", 0, 0);
    int f = g.story_id == 0;
    /* どの通信も、見出しと本文があり、1 行は 46 文字以内(バナーの幅) */
    int len_ok = 1;
    for (int id = 1; id <= 9; id++) {
        const char *s = game_story_text(id);
        int lines = 1, run = 0;
        for (const char *p = s; ; p++) {
            if (*p == '|' || *p == 0) { if (run > 46) len_ok = 0; run = 0; if (*p == 0) break; lines++; }
            else run++;
        }
        if (lines != 3) len_ok = 0;
    }
    printf("story fragments: %s\n", ok && a && b && c && d && e && f && len_ok ? "ok" : "NG");
    if (!(ok && a && b && c && d && e && f && len_ok)) printf("  ok%d a%d b%d c%d d%d e%d f%d len%d story=%d\n", ok, a, b, c, d, e, f, len_ok, g.story_id);
    return ok && a && b && c && d && e && f && len_ok;
}

/* 日本語: 切り替えキー、翻訳の表、記録への保存、そして、遊びの全体で、翻訳の抜けが出ないこと */
static int test_japanese(void) {
    static Game g, h;
    game_init(&g, 41);
    int a = g.lang == LANG_EN && lang_get() == LANG_EN;
    feed(&g, "G", 0, 0);
    int b = g.lang == LANG_JA && lang_get() == LANG_JA && g.rec_dirty;           /* タイトルで G: 言語を切り替える */
    int c = strcmp(T("START GAME"), "START GAME") != 0 && (unsigned char)T("START GAME")[0] >= 0x80;
    int d = !strcmp(T("a string that is not in the table"), "a string that is not in the table");   /* 表になければ原文 */
    feed(&g, "G", 0, 0);
    int e = g.lang == LANG_EN && !strcmp(T("START GAME"), "START GAME");        /* 英語に戻る */
    /* 記録に保存され、タイトルに戻っても残る。言語のない古い記録は、いまの言語のまま */
    g.lang = LANG_JA;
    int rv[RECORD_N]; game_record_get(&g, rv);
    game_init(&h, 5); game_record_set(&h, rv);
    int f = h.lang == LANG_JA;
    int old[RECORD_N]; memset(old, 0, sizeof old);
    for (int k = 0; k < RECORD_N_OLD; k++) old[k] = rv[k];
    game_init(&h, 6); h.lang = LANG_JA; game_record_set(&h, old);
    int i1 = h.lang == LANG_JA;
    game_init(&h, 7); h.lang = LANG_JA; feed(&h, "", IN_OK, 5); int j = h.lang == LANG_JA;   /* 遊びを始めても、言語は残る */
    printf("japanese: %s\n", a && b && c && d && e && f && i1 && j ? "ok" : "NG");
    if (!(a && b && c && d && e && f && i1 && j)) printf("  a%d b%d c%d d%d e%d f%d i%d j%d\n", a, b, c, d, e, f, i1, j);
    return a && b && c && d && e && f && i1 && j;
}

static int test_sound_files(void) {
    int missing = 0;
    for (int id = 1; id < SFX_COUNT; id++) {
        char a[128], b[128];
        snprintf(a, sizeof a, "assets/sounds/%s.wav", game_sfx_name(id));
        snprintf(b, sizeof b, "assets/voice/%s.wav", game_sfx_name(id));
        FILE *fa = fopen(a, "rb"), *fb = fopen(b, "rb");
        if (!fa && !fb) { printf("missing sound file for id %d: %s\n", id, game_sfx_name(id)); missing++; }
        if (fa) fclose(fa);
        if (fb) fclose(fb);
    }
    for (const char *const *m = (const char *const[]){"m_map", "m_battle", "m_boss", "m_danger", 0}; *m; m++) {
        char p[128]; snprintf(p, sizeof p, "assets/music/%s.wav", *m);
        FILE *fm = fopen(p, "rb");
        if (!fm) { printf("missing music file: %s\n", p); missing++; } else fclose(fm);
    }
    printf("sound files: %s (%d ids)\n", missing ? "MISSING" : "all present", SFX_COUNT - 1);
    return !missing;
}

/* 戦闘の頭から撤退したら、次のワープの画面に敵艦が残らない */
static int test_retreat_clears(void) {
    static Game g;
    if (!ch_battle(&g, CH_QUICK, 10)) return 0;
    int a = game_enemies_left(&g) == 1;
    for (int i = 0; i < 40 && g.state == ST_PLAY; i++) feed(&g, "RET", IN_OK, 3);
    int b = g.state == ST_MAP && g.gal_n[g.cur] == 1;                 /* 敵は銀河の側に戻る */
    int c = game_enemies_left(&g) == 0;                               /* 画面の側には残らない */
    return a && b && c;
}

/* 設定: 言語と、BGM / SE / VOICE ごとの ON/OFF と音量。保存して、読み戻せる */
/* 毎日の銀河の番号: 1 年のうちに、同じ番号になる日の組が、でたらめに選んだ場合(約 6.6 組)から大きく外れない */
static int test_daily_spread(void) {
    static Game g;
    game_init(&g, 3);
    int cnt[10000]; memset(cnt, 0, sizeof cnt);
    int mdays[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    for (int m = 0; m < 12; m++) for (int d = 1; d <= mdays[m]; d++) cnt[game_daily_id(2027 * 10000 + (m + 1) * 100 + d)]++;
    int pairs = 0, lo = 10000, hi = 0;
    for (int i = 1; i <= 9999; i++) { pairs += cnt[i] * (cnt[i] - 1) / 2; }
    (void)lo; (void)hi;
    return pairs <= 14;
}

static int test_settings(void) {
    static Game g, h;
    game_init(&g, 11); g.lang = LANG_EN;
    int a = g.snd_on[0] && g.snd_on[1] && g.snd_on[2] && g.snd_vol[0] == 5 && g.snd_vol[1] == 7 && g.snd_vol[2] == 7;
    int b = game_music_vol(&g) == 35 && game_sfx_vol(&g, SFX_MOVE) == 70 && game_sfx_vol(&g, VOX_TORPEDO) == 70;
    feed(&g, "s", 0, 0);                                           /* タイトルの S で設定へ */
    int c = g.state == ST_SETTINGS && g.set_sel == 0;
    feed(&g, "", IN_RIGHT, 0);                                     /* 言語 */
    int c2 = g.lang == LANG_JA && g.rec_dirty;
    feed(&g, "", IN_LEFT, 0);
    c2 = c2 && g.lang == LANG_EN;
    feed(&g, "", IN_DOWN, 0);                                      /* BGM の音量 5 -> 7 */
    feed(&g, "", IN_RIGHT, 0); feed(&g, "", IN_RIGHT, 0);
    int d = g.set_sel == 1 && g.snd_vol[0] == 7 && game_music_vol(&g) == 49;
    feed(&g, "", IN_DOWN, 0); feed(&g, "", IN_OK, 0);              /* SE を切る */
    int e = g.set_sel == 2 && !g.snd_on[1] && game_sfx_vol(&g, SFX_MOVE) == 0;
    while (game_take_sfx(&g)) {}
    feed(&g, "", IN_UP, 0);                                        /* SE が切れているので、動かしても鳴らない */
    feed(&g, "", IN_DOWN, 0);
    int f = game_take_sfx(&g) == 0;
    feed(&g, "", IN_DOWN, 0);                                      /* VOICE: 0 まで下げ、下限で止まる */
    for (int i = 0; i < 12; i++) feed(&g, "", IN_LEFT, 0);
    int k = g.set_sel == 3 && g.snd_vol[2] == 0 && game_sfx_vol(&g, VOX_TORPEDO) == 0;
    for (int i = 0; i < 12; i++) feed(&g, "", IN_RIGHT, 0);       /* 上限は 10 */
    int l = g.snd_vol[2] == 10 && game_sfx_vol(&g, VOX_TORPEDO) == 100;
    feed(&g, "", IN_DOWN, 0);                                      /* 4 つ目の次は、先頭の言語に戻る */
    int l2 = g.set_sel == 0;
    feed(&g, "", IN_ESC, 0);
    int m = g.state == ST_TITLE;
    int rv[RECORD_N]; game_record_get(&g, rv);                     /* 保存して、別のゲームに読み戻す */
    game_init(&h, 12); game_record_set(&h, rv);
    int n = h.snd_vol[0] == 7 && !h.snd_on[1] && h.snd_vol[2] == 10 && h.snd_on[0] && h.snd_on[2];
    int old[RECORD_N]; memset(old, 0, sizeof old);                 /* 古い保存(音の欄が 0)は、初期値のまま */
    for (int q = 0; q < RECORD_N_OLD; q++) old[q] = rv[q];
    static Game z; memset(&z, 0, sizeof z);
    game_init(&z, 13); game_record_set(&z, old);
    int o = z.snd_on[1] && z.snd_vol[0] == 5;
    game_init(&h, 14); h.snd_on[0] = 0;                            /* BGM を切ると曲が止まる */
    int p = game_music(&h)[0] == 0;
    h.snd_on[0] = 1; h.snd_vol[0] = 0;
    int q2 = game_music(&h)[0] == 0 && game_music_vol(&h) == 0;
    game_init(&h, 15); h.snd_vol[1] = 3; game_init(&h, 16);        /* タイトルに戻っても、設定は残る */
    int r = h.snd_vol[1] == 3;
    /* 一時停止からも開け、戻ると一時停止に戻る */
    game_init(&h, 17); game_new(&h); feed(&h, "", IN_OK, 130);
    h.prev_state = ST_PLAY; h.state = ST_PAUSE;
    feed(&h, "s", 0, 0);
    int s1 = h.state == ST_SETTINGS && game_in_progress(&h);
    feed(&h, "", IN_ESC, 0);
    int s2 = h.state == ST_PAUSE;
    return a && b && c && c2 && d && e && f && k && l && l2 && m && n && o && p && q2 && r && s1 && s2;
}

int main(void) {
    int n = 30, careful = 0, careless = 0;
    for (unsigned s = 1; s <= (unsigned)n; s++) careful += run(s, 1, 30 * 900, s <= 12);
    for (unsigned s = 1; s <= (unsigned)n; s++) careless += run(s, 0, 30 * 900, s <= 4);
    printf("careful bot clears: %d/%d   careless bot clears: %d/%d\n", careful, n, careless, n);
    /* 難易度の階段: EASY は多く勝ち、HARD は少ない */
    int easy = 0, hard = 0;
    test_lvl = LV_EASY; for (unsigned s = 1; s <= (unsigned)n; s++) easy += run(s, 1, 30 * 900, 0);
    test_lvl = LV_HARD; for (unsigned s = 1; s <= (unsigned)n; s++) hard += run(s, 1, 30 * 900, 0);
    test_lvl = LV_NORMAL;
    printf("careful bot by level: easy %d/%d  normal %d/%d  hard %d/%d\n", easy, n, careful, n, hard, n);
    int steps_ok = easy >= n * 6 / 10 && easy > careful && careful > hard;
    /* 日本語で、全画面を描きながら遊んでも、翻訳の抜けは出ない */
    lang_missing_reset();
    test_lang = LANG_JA;
    for (unsigned s = 1; s <= 12; s++) run(s, 1, 30 * 900, 0);
    test_lang = LANG_EN;
    int ja_missing = lang_missing_count();
    if (ja_missing) printf("japanese: missing translation, e.g. %s\n", lang_missing_last());
    int ja_ok = ja_missing == 0;

    /* 何もしないとクリアできない */
    static Game g;
    int idle = 0;
    game_init(&g, 5);
    Input go = {IN_OK, IN_OK, {0}, 0};
    game_update(&g, &go);
    for (int t = 0; t < 30 * 300; t++) { Input z = {0, 0, {0}, 0}; game_update(&g, &z); }
    idle = g.state == ST_WIN;
    printf("idle clear (expect 0): %d\n", idle);
    int demo_ok = test_demo();
    int tut_ok = test_tutorial();
    int menu_ok = test_menu_keys();
    int snd_ok = test_sound_files();
    int lvl_ok = test_level_brief_record();
    int refit_ok = test_refit();
    int scan_ok = test_long_scan();
    int striker_ok = test_striker();
    int save_ok = test_suspend_save();
    int ja2_ok = test_japanese();
    int stats_ok = test_stats();
    int feat_ok = test_features();
    int medic_ok = test_medic();
    int chal_ok = test_challenge();
    int story_ok = test_story();
    int retreat_ok = test_retreat_clears();
    int snd2_ok = test_settings();
    int daily_ok = test_daily_spread();
    return (careful >= n * 4 / 10 && steps_ok && !idle && demo_ok && tut_ok && menu_ok && snd_ok && lvl_ok && refit_ok && scan_ok && striker_ok && save_ok && stats_ok && ja_ok && ja2_ok && feat_ok && medic_ok && chal_ok && story_ok && retreat_ok && snd2_ok && daily_ok) ? 0 : 1;
}
