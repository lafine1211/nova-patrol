/* ゲームバランスの測定。性格の違う打ち手を多数の種で遊ばせて、勝率や余った日数などを比べる。
 * 使い方: ./balance [種の数] [名前=値 ...]    例: ./balance 300 days=28 hit_far=30
 * 名前は game.h の Tune の項目。値を変えて、数値の影響を測る。 */
#include "../src/game.h"
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    const char *name;
    int scout;          /* 1: 未調査の宙域へ入る前に、隣の調べ済みの宙域から様子を見る */
    int base_energy;    /* エネルギーがこれを切ったら基地へ */
    int base_hull;
    int rescue;         /* 1: 包囲された基地を救う */
    int ev_mode;        /* 0: 断る 1: いつも受ける 2: 状況で選ぶ */
    int shield_charge;  /* 1: ボスの溜めに合わせてシールド */
    int shield_pre;     /* 1: 敵が複数近いとき、先にシールド */
    int dc_hull;        /* 船体がこれ未満ならダメコン(0: 使わない) */
    float power_mult;   /* 1.0: ちょうど倒せる出力 */
    int range_aware;    /* 1: 距離による威力の低下を考えて出力を決める */
    int use_torp;       /* 1: ボスに魚雷 */
    int retreat_hull;   /* 船体がこれ未満なら撤退(0: しない) */
} Policy;

static const Policy POLICIES[] = {
    /* name      scout base_e base_h rescue ev  sh_ch sh_pre dc  pow  rng torp ret */
    {"rusher",     0,  110,   40,    1,    1,   0,    0,    0,  1.0f, 1,  1,   0},
    {"balanced",   1,  130,   60,    1,    2,   1,    0,   45,  1.0f, 1,  1,   0},
    {"guarded",    1,  130,   60,    1,    2,   1,    1,   60,  1.0f, 1,  1,   0},   /* balanced に、戦闘中の守りだけを足したもの */
    {"steady",     1,  130,   60,    1,    2,   1,    1,   50,  0.75f, 1, 1,   0},   /* 人間の速さの戦闘: ちょうどでは倒しきらず、1〜2 発かけて戦う */
    {"turtle",     1,  170,   75,    1,    2,   1,    1,   70,  1.0f, 1,  1,  35},
    {"novice",     0,   60,   30,    0,    0,   0,    0,    0,  1.5f, 0,  0,   0},
};
#define NPOL ((int)(sizeof POLICIES / sizeof POLICIES[0]))

static int cheb(int ax, int ay, int bx, int by) {
    int dx = ax > bx ? ax - bx : bx - ax, dy = ay > by ? ay - by : by - ay;
    return dx > dy ? dx : dy;
}
static int cost_days_of(int d) { return 1 + d / 3; }

static void type(Input *in, const char *s) {
    for (; *s && in->ntext < 8; s++) in->text[in->ntext++] = *s;
    in->pressed |= IN_OK;
}

/* ---- 銀河マップでの行き先 ---- */
static int unknown_around(const Game *g, int x, int y) {
    int n = 0;
    for (int dy = -1; dy <= 1; dy++)
        for (int dx = -1; dx <= 1; dx++) {
            int xx = x + dx, yy = y + dy;
            if (xx >= 0 && yy >= 0 && xx < GN && yy < GN && !g->gal_known[yy * GN + xx] && !(g->gal_fvis[yy * GN + xx] && g->gal_feat[yy * GN + xx] == FT_NEBULA)) n++;   /* 星雲は、スキャンでは調べられない */
        }
    return n;
}

static int choose_target(const Game *g, const Policy *p) {
    int here = g->gy * GN + g->gx, best = -1, bd = 99;
    if (p->rescue)
        for (int i = 0; i < GN * GN; i++)
            if (g->gal_siege[i] && g->gal_known[i]) {
                int d = cheb(g->gx, g->gy, i % GN, i / GN);
                if (cost_days_of(d) < g->gal_siege[i] && g->hull > 40 && g->energy >= game_tune.warp_energy * d) return i;
            }
    int need_base = g->energy < p->base_energy || g->hull < p->base_hull;
    int can_refuel = g->energy < MAX_ENERGY || g->hull < 100 || g->torps < MAX_TORPS || g->shield < 100;
    if (need_base)
        for (int i = 0; i < GN * GN; i++) {
            if (!g->gal_known[i] || !g->gal_base[i] || g->gal_stock[i] == 0) continue;
            int d = cheb(g->gx, g->gy, i % GN, i / GN);
            if (d == 0 && !can_refuel) continue;
            if (d < bd) { bd = d; best = i; }
        }
    if (best < 0)
        for (int i = 0; i < GN * GN; i++) {
            if (!g->gal_known[i] || g->gal_n[i] == 0) continue;
            int d = cheb(g->gx, g->gy, i % GN, i / GN);
            if (d == 0) { best = i; bd = 0; break; }
            if (d < bd) { bd = d; best = i; }
        }
    if (best < 0) {   /* 敵が見つからない: 調べに行く */
        if (p->scout) {   /* 調べ済みの静かな宙域のうち、周りの未調査が多い所へ(奇襲を避ける) */
            int bs = -1, bscore = -1;
            for (int i = 0; i < GN * GN; i++) {
                if (!g->gal_known[i] || g->gal_n[i]) continue;
                int u = unknown_around(g, i % GN, i / GN);
                if (!u) continue;
                int d = cheb(g->gx, g->gy, i % GN, i / GN);
                int score = u * 10 - d;
                if (score > bscore) { bscore = score; bs = i; }
            }
            if (bs >= 0) { best = bs; bd = cheb(g->gx, g->gy, bs % GN, bs / GN); }
        }
        if (best < 0)
            for (int i = 0; i < GN * GN; i++) {
                int d = cheb(g->gx, g->gy, i % GN, i / GN);
                if (!g->gal_known[i] && d < bd) { bd = d; best = i; }
            }
    }
    if (best < 0) return here;
    if (bd > 0 && g->energy < game_tune.warp_energy * bd) {   /* 足りなければ 1 歩ずつ(非常用の低速航行) */
        int tx = best % GN, ty = best / GN;
        return (g->gy + (ty > g->gy) - (ty < g->gy)) * GN + g->gx + (tx > g->gx) - (tx < g->gx);
    }
    return best;
}

static int event_yes(const Game *g, const Policy *p) {
    if (p->ev_mode == 0) return 0;
    if (p->ev_mode == 1) return 1;
    switch (g->ev_kind) {
    case 0: return g->hull > 40;
    case 1: return g->hull > 35;
    case 2: return g->energy >= 110 && g->torps <= 6;
    default: return g->energy >= 70;
    }
}

/* ---- 戦闘のコマンド ---- */
static float eff_of(float r) { float e = 1.4f - r / 100.0f; return e < 0.4f ? 0.4f : e > 1.0f ? 1.0f : e; }

static int g_lock = 0;   /* lock=1: シールドで対応、2: 回避で対応 */
static int g_medic = 0;  /* medic=1: 衛生艦を先に倒す */

static void battle_cmd(Game *g, Input *in, const Policy *p) {
    if (g->bphase) return;
    if (game_enemies_left(g) == 0) { type(in, "RET"); return; }
    int chg = 0, lock = 0, heavy = -1, tgt = -1, near_n = 0;
    float br = 1e9f;
    for (int i = 0; i < MAX_EN; i++) {
        const Enemy *e = &g->en[i];
        if (!e->alive) continue;
        if (e->chg == 1) chg = 1;
        if (e->chg == 2) lock = 1;
        if (e->heavy) heavy = i;
        if (e->rng <= 72) near_n++;
        if (e->rng < br) { br = e->rng; tgt = i; }
    }
    if (g_medic)
        for (int i = 0; i < MAX_EN; i++)
            if (g->en[i].alive && !g->en[i].heavy && g->en[i].var == 2 && game_enemies_left(g) > 1) { tgt = i; break; }
    char b[24];
    if (p->retreat_hull && g->hull < p->retreat_hull) { type(in, "RET"); return; }
    if (g_lock == 2 && lock && !chg && g->energy >= 5) { type(in, "EVA"); return; }              /* lock=2: 回避で対応 */
    if (g_lock == 1 && lock && g->shield < (game_shield_cap(g) < 80 ? game_shield_cap(g) - 10 : 60) && g->energy >= 70) { type(in, "SHD 60"); return; }   /* lock=1: シールドで対応(ターンを使わない) */
    if (p->dc_hull && !chg && g->hull < p->dc_hull && g->energy >= game_tune.dc_cost + 20) { type(in, "DC"); return; }
    if (p->shield_charge && chg && g->shield < (game_shield_cap(g) < 80 ? game_shield_cap(g) - 10 : 70) && g->energy >= 40) { type(in, "SHD 40"); return; }
    if (p->shield_pre && g->shield < (game_shield_cap(g) < 80 ? game_shield_cap(g) - 10 : 60) && near_n >= 2 && g->energy > 100) { type(in, "SHD 40"); return; }
    if (p->use_torp && heavy >= 0 && g->torps > 0 && g->en[heavy].rng <= 60) { snprintf(b, sizeof b, "TOR %d", heavy + 1); type(in, b); return; }
    const Enemy *e = &g->en[tgt];
    float eff = p->range_aware ? eff_of(e->rng) : 1.0f;
    int power = (int)(e->hp / (game_tune.phaser_x10 / 10.0f * eff) * p->power_mult) + 1;
    if (power < 5) power = 5;
    if (power > 60) power = 60;
    if (g->energy < power) {
        if (g->hull < 30 || g->energy < 5) { type(in, "RET"); return; }
        power = g->energy;
    }
    snprintf(b, sizeof b, "PHA %d %d", power, tgt + 1);
    type(in, b);
}

typedef struct {
    int win, lose_time, ticks;
    double score, rank[4], medal[5], locks, bdone, btotal, kdone[CH_KINDS], ktotal[CH_KINDS];
    double days_left, min_hull, ships_lost, retreats, events, sieges_started, bases_lost, kills, resupplies;
} Stats;

static int g_lvl = 1, g_refit = 0, g_scan = 0;   /* scan=1: 行き先が未調査で、余裕があれば先に長距離スキャン */

static void play(unsigned seed, const Policy *p, Stats *st) {
    static Game g;
    g.lvl = g_lvl; g.lvl_set = 1;
    game_init(&g, seed * 2654435761u + 7u);
    Input go = {IN_OK, IN_OK, {0}, 0};
    game_update(&g, &go);   /* START GAME */
    game_update(&g, &go);   /* ブリーフィングを閉じる */
    int bases0 = 0;
    for (int i = 0; i < GN * GN; i++) bases0 += g.gal_base[i];
    int locks = 0, prev_lk = 0, prev_cs = 0;
    double kd[CH_KINDS] = {0}, kt[CH_KINDS] = {0};
    int min_hull = 100, lost = 0, ev = 0, sieges = 0, prev_state = g.state, prev_siege = 0, resup = 0, prev_stock = 0;
    for (int i = 0; i < GN * GN; i++) prev_stock += g.gal_stock[i];
    int ticks = 0;
    for (; ticks < 30 * 1500 && g.state != ST_WIN && g.state != ST_LOSE; ticks++) {
        Input in;
        memset(&in, 0, sizeof in);
        if (ticks % 3 == 0) {
            if (g.state == ST_REFIT) {
                static const int ORDER[5] = {1, 0, 2, 3, 4};
                int want = 0;
                for (int k = 0; k < 5; k++) if (!(g.upg & (1 << ORDER[k]))) { want = ORDER[k]; break; }
                if (g.ref_sel != want) in.pressed |= IN_DOWN; else in.pressed |= IN_OK;
            } else if (g.state == ST_MAP && g_refit && g.gal_base[g.gy * GN + g.gx] && g.gal_stock[g.gy * GN + g.gx] >= game_tune.upg_stock + 1 && g.upg != UP_ALL && g.days >= 9 + game_tune.upg_days) {
                in.text[in.ntext++] = 'U';
            } else if (g.state == ST_MAP) {
                int t = choose_target(&g, p);
                g.cx = t % GN; g.cy = t / GN;
                int sc = game_tune.lscan_base + game_tune.lscan_per * (abs(g.gx - g.cx) > abs(g.gy - g.cy) ? abs(g.gx - g.cx) : abs(g.gy - g.cy));
                if (g_scan && !g.gal_known[t] && !(g.gal_fvis[t] && g.gal_feat[t] == FT_NEBULA) && g.energy >= sc + 150) in.text[in.ntext++] = 'L';
                else in.pressed |= IN_OK;
            } else if (g.state == ST_EVENT) in.text[in.ntext++] = event_yes(&g, p) ? 'Y' : 'N';
        }
        if (g.state == ST_PLAY && ticks % 2 == 0) battle_cmd(&g, &in, p);
        in.held = in.pressed;
        game_update(&g, &in);
        while (game_take_sfx(&g)) {}
        if (g.ch_state == CS_ACTIVE && prev_cs != CS_ACTIVE) kt[g.ch_kind]++;
        if (g.ch_state == CS_DONE && prev_cs != CS_DONE) kd[g.ch_kind]++;
        prev_cs = g.ch_state;
        if (g.state == ST_PLAY && g.hull < min_hull) min_hull = g.hull;
        if (g.state == ST_EVENT && prev_state != ST_EVENT) ev++;
        { int lk_now = 0; for (int k = 0; k < MAX_EN; k++) if (g.state == ST_PLAY && g.en[k].alive && g.en[k].chg == 2) lk_now++;
          if (lk_now > prev_lk) locks += lk_now - prev_lk;
          prev_lk = lk_now; }
        if (g.state == ST_MAP && prev_state == ST_PLAY && strstr(g.msg, "SHIP DAMAGED")) lost++;
        int sg = 0, stock = 0;
        for (int i = 0; i < GN * GN; i++) { sg += g.gal_siege[i] ? 1 : 0; stock += g.gal_stock[i]; }
        if (sg > prev_siege) sieges++;
        if (stock < prev_stock) resup++;
        prev_siege = sg; prev_stock = stock; prev_state = g.state;
    }
    int bases1 = 0;
    for (int i = 0; i < GN * GN; i++) bases1 += g.gal_base[i];
    st->ticks += ticks;
    if (g.state == ST_WIN) {
        st->win++; st->days_left += g.days; st->score += g.score; st->rank[g.rank]++;
        for (int m = 0; m < 5; m++) st->medal[m] += (g.medals >> m) & 1;
    }
    else st->lose_time++;
    st->min_hull += min_hull; st->ships_lost += lost; st->events += ev; st->sieges_started += sieges;
    for (int k = 0; k < CH_KINDS; k++) { st->kdone[k] += kd[k]; st->ktotal[k] += kt[k]; }
    st->locks += locks; st->bdone += g.bonus_done; st->btotal += g.bonus_total;
    st->bases_lost += bases0 - bases1; st->kills += g.kills; st->resupplies += resup;
}

static void set_tune(const char *kv) {
    char k[40]; int v;
    if (!strncmp(kv, "lvl=", 4)) { g_lvl = atoi(kv + 4); return; }
    if (!strncmp(kv, "refit=", 6)) { g_refit = atoi(kv + 6); return; }
    if (!strncmp(kv, "scan=", 5)) { g_scan = atoi(kv + 5); return; }
    if (!strncmp(kv, "lock=", 5)) { g_lock = atoi(kv + 5); return; }
    if (!strncmp(kv, "medic=", 6)) { g_medic = atoi(kv + 6); return; }
    if (sscanf(kv, "%39[^=]=%d", k, &v) != 2) { fprintf(stderr, "bad arg: %s\n", kv); exit(2); }
#define T(name) if (!strcmp(k, #name)) { game_tune.name = v; return; }
    T(days) T(raider_dmg) T(heavy_dmg) T(charge_dmg) T(hit_near) T(hit_far) T(hit_near_evade) T(hit_far_evade)
    T(phaser_x10) T(shield_cost_x10) T(dc_cost) T(dc_heal) T(stock_base) T(stock_start) T(stock_max)
    T(event_unknown_pct) T(event_known_pct) T(siege_pct) T(siege_days) T(reinforce_every) T(raider_hp) T(heavy_hp) T(warp_energy) T(wreck_days) T(wreck_hull) T(shield_absorb_x10) T(shield_regen) T(shield_free) T(feat_mask) T(feat_pct) T(ast_hit_pen) T(ast_torp_pen) T(storm_cap) T(medic_heal) T(lock_x10) T(lock_after) T(upg_stock) T(upg_days)
#undef T
    fprintf(stderr, "unknown tune: %s\n", k);
    exit(2);
}

int main(int argc, char **argv) {
    int n = argc > 1 && isdigit((unsigned char)argv[1][0]) ? atoi(argv[1]) : 200;
    for (int i = 1; i < argc; i++) if (strchr(argv[i], '=')) set_tune(argv[i]);
    printf("seeds=%d  days=%d  raider_dmg=%d hit_far=%d phaser_x10=%d shield_cost_x10=%d dc=%d/%d stock=%d/%d/%d event=%d/%d siege=%d%%/%dd reinforce=%dd\n",
           n, game_tune.days, game_tune.raider_dmg, game_tune.hit_far, game_tune.phaser_x10, game_tune.shield_cost_x10, game_tune.dc_cost,
           game_tune.dc_heal, game_tune.stock_start, game_tune.stock_base, game_tune.stock_max, game_tune.event_unknown_pct,
           game_tune.event_known_pct, game_tune.siege_pct, game_tune.siege_days, game_tune.reinforce_every);
    printf("%-9s %5s %9s %8s %9s %8s %7s %6s %7s %6s\n", "policy", "win%", "days_left", "min_hull", "ship_lost", "resupply", "events", "siege", "base_lost", "kills");
    for (int pi = 0; pi < NPOL; pi++) {
        Stats st;
        memset(&st, 0, sizeof st);
        for (int s = 1; s <= n; s++) play((unsigned)s, &POLICIES[pi], &st);
        double pw = (double)st.win / n;   /* 勝率と、95% 信頼区間の半幅(百分率の点) */
        printf("%-9s %3.0f±%-2.0f%% %7.1f %8.0f %9.2f %8.1f %7.2f %6.2f %7.2f %6.1f\n", POLICIES[pi].name, 100.0 * pw, 196.0 * sqrt(pw * (1 - pw) / n),
               st.win ? st.days_left / st.win : 0.0, st.min_hull / n, st.ships_lost / n, st.resupplies / n, st.events / n,
               st.sieges_started / n, st.bases_lost / n, st.kills / n);
        printf("          challenge success quick %.0f%% unhurt %.0f%% notorp %.0f%% thrifty %.0f%%\n", 100 * st.kdone[1] / (st.ktotal[1] + 1e-9), 100 * st.kdone[2] / (st.ktotal[2] + 1e-9), 100 * st.kdone[3] / (st.ktotal[3] + 1e-9), 100 * st.kdone[4] / (st.ktotal[4] + 1e-9));
        if (st.win) printf("          bonus %.1f/%.1f   locks/game %.2f   avg score %.0f   rank S/A/B/C %.0f/%.0f/%.0f/%.0f%%   medals swift/unbroken/guard/iron/frugal %.0f/%.0f/%.0f/%.0f/%.0f%%\n",
                           st.bdone / n, st.btotal / n, st.locks / n, st.score / st.win, 100 * st.rank[3] / st.win, 100 * st.rank[2] / st.win, 100 * st.rank[1] / st.win, 100 * st.rank[0] / st.win,
                           100 * st.medal[0] / st.win, 100 * st.medal[1] / st.win, 100 * st.medal[2] / st.win, 100 * st.medal[3] / st.win, 100 * st.medal[4] / st.win);
    }
    return 0;
}
