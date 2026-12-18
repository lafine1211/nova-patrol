#include "game.h"
#include <math.h>
#include <stdio.h>
#include <ctype.h>
#include <stdlib.h>
#include <string.h>

#define FOCAL 150.0f
#define CX 160
#define CY 70
#define ARENA 260.0f

/* ---------- 数学 ---------- */
static V3 v3(float x, float y, float z) { V3 v = {x, y, z}; return v; }
static V3 add(V3 a, V3 b) { return v3(a.x + b.x, a.y + b.y, a.z + b.z); }
static V3 sub(V3 a, V3 b) { return v3(a.x - b.x, a.y - b.y, a.z - b.z); }
static V3 mul(V3 a, float s) { return v3(a.x * s, a.y * s, a.z * s); }
static float dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static float len(V3 a) { return sqrtf(dot(a, a)); }
static V3 norm(V3 a) { float l = len(a); return l > 1e-6f ? mul(a, 1 / l) : v3(0, 0, 1); }
static V3 cross(V3 a, V3 b) { return v3(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x); }
static V3 forward(float yaw, float pitch) {
    return v3(cosf(pitch) * sinf(yaw), sinf(pitch), cosf(pitch) * cosf(yaw));
}
static float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }

static unsigned rnd(Game *g) {
    g->rng = g->rng * 1664525u + 1013904223u;
    return (g->rng >> 16) & 0x7fff;
}
static float frnd(Game *g) { return (float)rnd(g) / 32767.0f; }  /* 0..1 */
static float frs(Game *g) { return frnd(g) * 2 - 1; }            /* -1..1 */

/* ワールド座標 → カメラ座標(x 右, y 上, z 前) */
typedef struct { V3 pos; float cy, sy, cp, sp; } Cam;
static Cam make_cam(const Game *g) {
    Cam c = {g->pos, cosf(g->yaw), sinf(g->yaw), cosf(g->pitch), sinf(g->pitch)};
    return c;
}
static V3 to_cam(const Cam *c, V3 w) {
    V3 d = sub(w, c->pos);
    float x1 = d.x * c->cy - d.z * c->sy;
    float z1 = d.x * c->sy + d.z * c->cy;
    return v3(x1, d.y * c->cp - z1 * c->sp, d.y * c->sp + z1 * c->cp);
}
static int project(V3 c, float *sx, float *sy) {
    if (c.z < 0.3f) return 0;
    *sx = CX + c.x * FOCAL / c.z;
    *sy = CY - c.y * FOCAL / c.z;
    return 1;
}

/* ---------- 銀河 ---------- */
static const struct { int pr, pg, pb; } PCOL[3] = {{70, 130, 210}, {200, 130, 70}, {120, 190, 110}};

static void say(Game *g, const char *m, int t) {
    snprintf(g->msg, sizeof g->msg, "%s", m);
    g->msg_t = t;
}

static void burst(Game *g, V3 p, int n, unsigned short c1, unsigned short c2) {
    for (int i = 0; i < MAX_PART && n > 0; i++)
        if (g->part[i].life <= 0) {
            V3 d = norm(v3(frs(g), frs(g), frs(g)));
            g->part[i].p = p;
            g->part[i].v = mul(d, 0.3f + frnd(g) * 0.9f);
            g->part[i].life = 14 + (int)(rnd(g) % 14);
            g->part[i].col = (rnd(g) & 1) ? c1 : c2;
            n--;
        }
}

int game_enemies_total(const Game *g) {
    int n = 0;
    for (int i = 0; i < GN * GN; i++) n += g->gal_n[i];
    return n;
}

static int cheb(int ax, int ay, int bx, int by) {
    int dx = ax > bx ? ax - bx : bx - ax, dy = ay > by ? ay - by : by - ay;
    return dx > dy ? dx : dy;
}
static int cost_energy(int d) { return 5 * d; }
static int cost_days(int d) { return 1 + d / 3; }

static void scan_around(Game *g) {
    for (int dy = -1; dy <= 1; dy++)
        for (int dx = -1; dx <= 1; dx++) {
            int x = g->gx + dx, y = g->gy + dy;
            if (x >= 0 && y >= 0 && x < GN && y < GN) g->gal_known[y * GN + x] = 1;
        }
}

static void enemy_pos(Enemy *e, float t) {
    V3 d = forward(e->ay, e->ap);
    float bob = sinf(t * 0.05f + e->ay * 7) * 1.2f;
    e->p = add(mul(d, e->rng), v3(0, bob, 0));
}

static void start_battle(Game *g, int idx) {
    g->cur = idx;
    int n = g->gal_n[idx], heavy = g->gal_heavy[idx];
    g->diff = heavy ? 2 : n >= 2 ? 1 : 0;
    g->pcol = (idx * 7 + 3) % 3;
    g->pos = v3(0, 0, 0);
    g->yaw = 0; g->pitch = 0;
    memset(g->en, 0, sizeof g->en);
    memset(g->bolt, 0, sizeof g->bolt);
    memset(g->part, 0, sizeof g->part);
    if (n > MAX_EN) n = MAX_EN;
    for (int i = 0; i < n; i++) {
        Enemy *e = &g->en[i];
        int is_heavy = heavy && i == n - 1;
        e->ay = (i - (n - 1) * 0.5f) * 0.42f + frs(g) * 0.06f;
        e->ap = frs(g) * 0.10f;
        e->rng = e->goal = 74 + frnd(g) * 24;
        e->heavy = is_heavy;
        e->hp = e->maxhp = is_heavy ? 150 : 40;
        e->alive = 1;
        e->dir = (rnd(g) & 1) ? 1 : -1;
        e->var = is_heavy ? 1 : (idx + i) % 3;   /* 艦の色: 緑系 / えんじ / 紺 */
        enemy_pos(e, 0);
    }
    g->has_base = 0;
    g->planet_dir = forward(0.5f + idx * 0.37f, 0.12f);
    g->planet_r = 150;
    g->win_t = 0; g->beam_t = 0;
    g->bphase = 0; g->anim_t = 0; g->sel = 0; g->pwr = 20; g->turn = 1; g->evading = 0;
    g->cmdlen = 0; g->cmd[0] = 0;
    g->last_hit = g->tick;
    g->state = ST_PLAY;
    char m[40];
    if (heavy) snprintf(m, sizeof m, "WARBIRD AHEAD. TYPE HELP");
    else snprintf(m, sizeof m, "%d RAIDER%s AHEAD. TYPE HELP", n, n > 1 ? "S" : "");
    say(g, m, 150);
}

void game_init(Game *g, unsigned seed) {
    memset(g, 0, sizeof *g);
    g->rng = seed ? seed : 1;
    g->state = ST_TITLE;
    g->speed = 2; g->assist = 1; g->hull = 100;
    for (int i = 0; i < N_STARS; i++) g->star[i] = norm(v3(frs(g), frs(g), frs(g)));
    g->planet_dir = forward(0.8f, 0.12f);
    g->planet_r = 150;
}

void game_new(Game *g) {
    memset(g->gal_n, 0, sizeof g->gal_n);
    memset(g->gal_heavy, 0, sizeof g->gal_heavy);
    memset(g->gal_base, 0, sizeof g->gal_base);
    memset(g->gal_known, 0, sizeof g->gal_known);
    g->gx = (int)(rnd(g) % GN); g->gy = (int)(rnd(g) % GN);
    int start = g->gy * GN + g->gx;
    /* 旗艦は出発点から遠い隅に置く */
    int fx = g->gx < GN / 2 ? GN - 1 - (int)(rnd(g) % 2) : (int)(rnd(g) % 2);
    int fy = g->gy < GN / 2 ? GN - 1 - (int)(rnd(g) % 2) : (int)(rnd(g) % 2);
    int flag = fy * GN + fx;
    g->gal_n[flag] = 3; g->gal_heavy[flag] = 1;
    for (int placed = 0; placed < 6;) {
        int i = (int)(rnd(g) % (GN * GN));
        if (i == start || g->gal_n[i]) continue;
        g->gal_n[i] = (unsigned char)(1 + rnd(g) % 2);
        placed++;
    }
    g->gal_base[start] = 1;
    for (int placed = 0; placed < 3;) {
        int i = (int)(rnd(g) % (GN * GN));
        if (g->gal_n[i] || g->gal_base[i]) continue;
        g->gal_base[i] = 1;
        placed++;
    }
    g->days = START_DAYS; g->energy = MAX_ENERGY; g->hull = 100; g->shield = 100; g->torps = 6;
    g->cx = g->gx; g->cy = g->gy; g->cur = start;
    g->kills = 0;
    scan_around(g);
    g->state = ST_MAP;
    say(g, "PICK A SECTOR. ENTER TO WARP", 150);
}

int game_enemies_left(const Game *g) {
    int n = 0;
    for (int i = 0; i < MAX_EN; i++) n += g->en[i].alive;
    return n;
}

/* ---------- 更新 ---------- */
static void check_time(Game *g) {
    if (g->days <= 0 && game_enemies_total(g) > 0) g->state = ST_LOSE;
}

static void back_to_map(Game *g, const char *m) {
    g->state = ST_MAP;
    g->cx = g->gx; g->cy = g->gy;
    check_time(g);
    say(g, m, 120);
}

/* 戦闘を離れるとき、生きている敵を銀河の側に書き戻す */
static void save_battle(Game *g) {
    int n = 0, h = 0;
    for (int i = 0; i < MAX_EN; i++)
        if (g->en[i].alive) { n++; h += g->en[i].heavy; }
    g->gal_n[g->cur] = (unsigned char)n;
    g->gal_heavy[g->cur] = h ? 1 : 0;
}

/* シールドが先に減り、足りない分が船体に通る */
static void hurt(Game *g, int dmg) {
    g->last_hit = g->tick;
    if (g->shield >= dmg) g->shield -= dmg;
    else { g->hull -= dmg - g->shield; g->shield = 0; }
    if (g->hull < 0) g->hull = 0;
}

/* フェイザーは遠いほど弱くなる */
static float range_eff(float r) { return clampf(1.4f - r / 100.0f, 0.4f, 1.0f); }

static int slot_ok(const Game *g, int i) { return i >= 0 && i < MAX_EN && g->en[i].alive; }

static void pick_target(Game *g) {
    if (slot_ok(g, g->sel)) return;
    for (int i = 0; i < MAX_EN; i++)
        if (g->en[i].alive) { g->sel = i; return; }
}

static void step_sel(Game *g, int dir) {
    for (int k = 1; k <= MAX_EN; k++) {
        int i = ((g->sel + dir * k) % MAX_EN + MAX_EN) % MAX_EN;
        if (g->en[i].alive) { g->sel = i; return; }
    }
}

static void apply_hit(Game *g, int idx, int dmg, int kind) {
    Enemy *e = &g->en[idx];
    e->hp -= dmg; e->flash = 6;
    Cam c = make_cam(g);
    float sx, sy;
    if (project(to_cam(&c, e->p), &sx, &sy)) { g->beam_x = sx; g->beam_y = sy; }
    g->beam_t = 12; g->beam_kind = kind;
    burst(g, e->p, 6, RGB(255, 255, 160), RGB(255, 160, 60));
    char m[40];
    if (e->hp <= 0) {
        e->alive = 0; g->kills++;
        burst(g, e->p, e->heavy ? 60 : 30, RGB(255, 220, 90), RGB(255, 90, 40));
        snprintf(m, sizeof m, "%s %d DESTROYED", e->heavy ? "WARBIRD" : "RAIDER", idx + 1);
    } else snprintf(m, sizeof m, "HIT %d FOR %d. HP LEFT %d", idx + 1, dmg, e->hp);
    say(g, m, 90);
}

static void enemy_fire(Game *g, Enemy *e, int dmg) {
    int hit = (int)(rnd(g) % 100) < (g->evading ? 35 : 85);
    for (int b = 0; b < MAX_BOLT; b++)
        if (g->bolt[b].life <= 0) {
            V3 aim = hit ? g->pos : add(g->pos, v3((rnd(g) & 1 ? 1 : -1) * (9 + frnd(g) * 6), frs(g) * 5, 0));
            g->bolt[b].p = e->p;
            g->bolt[b].v = mul(sub(aim, e->p), 1.0f / 24.0f);   /* 24 tick で届く */
            g->bolt[b].life = 40;
            g->bolt[b].dmg = hit ? dmg : 0;
            return;
        }
}

/* 敵の番: 遠ければ近づく。ボスは「溜め」を挟んで強く撃つ */
static void enemy_phase(Game *g) {
    g->bphase = 1; g->anim_t = 50;
    for (int i = 0; i < MAX_EN; i++) {
        Enemy *e = &g->en[i];
        if (!e->alive) continue;
        if (e->chg) { enemy_fire(g, e, 50); e->chg = 0; }
        else if (e->rng > 72) e->goal = e->rng - 24;
        else if (e->heavy && g->turn % 2 == 0) { e->chg = 1; say(g, "WARBIRD CHARGING! RAISE SHIELDS", 100); }
        else enemy_fire(g, e, e->heavy ? 24 : 20);
    }
    g->evading = 0;
    g->turn++;
}

static void exec_command(Game *g, const char *line) {
    char b[32];
    int n = 0;
    for (; line[n] && n < 31; n++) b[n] = (char)toupper((unsigned char)line[n]);
    b[n] = 0;
    char *tok[3] = {0, 0, 0};
    int nt = 0;
    for (char *p = strtok(b, " "); p && nt < 3; p = strtok(0, " ")) tok[nt++] = p;
    if (!nt) return;
    int a1 = nt > 1 ? atoi(tok[1]) : 0, a2 = nt > 2 ? atoi(tok[2]) : 0;
    const char *c = tok[0];
    int left = game_enemies_left(g);
    char m[40];

    if (!strncmp(c, "HEL", 3) || !strcmp(c, "?")) { say(g, "PHA N T  TOR T  SHD N  EVA  RET", 160); return; }
    if (!strncmp(c, "RET", 3)) {
        if (!left && game_enemies_total(g) == 0) { g->state = ST_WIN; return; }
        if (left) { save_battle(g); g->days -= 1; back_to_map(g, "RETREATED. ENEMIES REMAIN"); }
        else back_to_map(g, "BACK TO THE GALAXY MAP");
        return;
    }
    if (!left) { say(g, "NO ENEMIES. TYPE RET", 70); return; }

    if (!strncmp(c, "PHA", 3)) {
        int power = a1 > 0 ? a1 : g->pwr, t = a2 > 0 ? a2 - 1 : g->sel;
        if (power < 5) power = 5;
        if (power > 60) power = 60;
        if (!slot_ok(g, t)) { say(g, "NO SUCH TARGET", 60); return; }
        if (g->energy < power) { snprintf(m, sizeof m, "NEED %d ENERGY", power); say(g, m, 70); return; }
        g->energy -= power; g->sel = t;
        apply_hit(g, t, (int)(power * 2.0f * range_eff(g->en[t].rng)), 0);
        if (game_enemies_left(g)) enemy_phase(g);
    } else if (!strncmp(c, "TOR", 3)) {
        int t = a1 > 0 ? a1 - 1 : g->sel;
        if (!slot_ok(g, t)) { say(g, "NO SUCH TARGET", 60); return; }
        if (g->torps <= 0) { say(g, "NO TORPEDOES LEFT", 70); return; }
        g->torps--; g->sel = t;
        if ((int)(rnd(g) % 100) < (g->en[t].rng <= 60 ? 90 : 70)) apply_hit(g, t, 60, 1);
        else say(g, "TORPEDO MISSED", 70);
        if (game_enemies_left(g)) enemy_phase(g);
    } else if (!strncmp(c, "SHD", 3)) {
        int add_s = a1 > 0 ? a1 : 20;
        if (add_s > 100 - g->shield) add_s = 100 - g->shield;
        if (add_s <= 0) { say(g, "SHIELDS ALREADY FULL", 60); return; }
        if (g->energy < add_s) { snprintf(m, sizeof m, "NEED %d ENERGY", add_s); say(g, m, 70); return; }
        g->energy -= add_s; g->shield += add_s;
        snprintf(m, sizeof m, "SHIELDS UP TO %d", g->shield);
        say(g, m, 70);
        enemy_phase(g);
    } else if (!strncmp(c, "EVA", 3)) {
        if (g->energy < 5) { say(g, "NEED 5 ENERGY", 70); return; }
        g->energy -= 5; g->evading = 1;
        for (int i = 0; i < MAX_EN; i++)
            if (g->en[i].alive) g->en[i].goal = fminf(g->en[i].rng + 22, 120);
        say(g, "EVADING. ENEMIES MISS MORE", 70);
        enemy_phase(g);
    } else say(g, "UNKNOWN COMMAND. TYPE HELP", 80);
}

static void battle_tick(Game *g, const Input *in) {
    g->tick++;
    g->base_spin += 0.01f;
    if (g->msg_t > 0) g->msg_t--;
    if (g->beam_t > 0) g->beam_t--;
    for (int i = 0; i < MAX_EN; i++) {
        Enemy *e = &g->en[i];
        if (!e->alive) continue;
        if (e->flash > 0) e->flash--;
        e->rng += clampf(e->goal - e->rng, -0.7f, 0.7f);
        enemy_pos(e, (float)g->tick);
        V3 d = sub(g->pos, e->p);
        e->yaw = atan2f(d.x, d.z) + e->dir * 0.9f;
        e->pitch = atan2f(d.y, sqrtf(d.x * d.x + d.z * d.z));
    }
    int bolts = 0;
    for (int b = 0; b < MAX_BOLT; b++) {
        Bolt *bo = &g->bolt[b];
        if (bo->life <= 0) continue;
        bo->life--;
        bo->p = add(bo->p, bo->v);
        if (bo->dmg > 0 && len(sub(bo->p, g->pos)) < 3.5f) {
            int sh_before = g->shield;
            hurt(g, bo->dmg);
            bo->life = 0;
            burst(g, add(g->pos, v3(0, 0, 4)), 8, RGB(255, 120, 60), RGB(255, 255, 255));
            say(g, sh_before >= bo->dmg ? "SHIELDS HIT" : "HULL HIT!", 50);
        }
        if (bo->life > 0) bolts++;
    }
    for (int i = 0; i < MAX_PART; i++)
        if (g->part[i].life > 0) { g->part[i].life--; g->part[i].p = add(g->part[i].p, g->part[i].v); }

    if (g->bphase) {
        if (--g->anim_t <= 0 && bolts == 0) g->bphase = 0;
    } else {
        if (in->pressed & IN_LEFT) step_sel(g, -1);
        if (in->pressed & IN_RIGHT) step_sel(g, 1);
        if ((in->pressed & IN_UP) && g->pwr < 60) g->pwr += 5;
        if ((in->pressed & IN_DOWN) && g->pwr > 5) g->pwr -= 5;
        if ((in->pressed & IN_BACK) && g->cmdlen > 0) g->cmd[--g->cmdlen] = 0;
        for (int i = 0; i < in->ntext && !g->bphase; i++) {
            char ch = in->text[i];
            if (g->cmdlen == 0 && ch >= '4' && ch <= '8') {
                static const char *shortcut[5] = {"PHA", "TOR", "SHD 20", "EVA", "RET"};
                exec_command(g, shortcut[ch - '4']);
            } else if ((ch == ' ' && g->cmdlen > 0) || isalnum((unsigned char)ch)) {
                if (g->cmdlen < 24) { g->cmd[g->cmdlen++] = (char)toupper((unsigned char)ch); g->cmd[g->cmdlen] = 0; }
            }
        }
        if ((in->pressed & IN_OK) && g->cmdlen > 0 && g->state == ST_PLAY) {
            char line[28];
            snprintf(line, sizeof line, "%s", g->cmd);
            g->cmdlen = 0; g->cmd[0] = 0;
            exec_command(g, line);
        }
    }
    if (g->state != ST_PLAY) return;
    pick_target(g);

    if (g->shield < 0) g->shield = 0;
    if (g->hull <= 0) {   /* 撃破されたら銀河マップへ退避し、敵は残ったまま */
        save_battle(g);
        g->hull = 50; g->days -= 3;
        back_to_map(g, "SHIP DAMAGED. RETREATED");
        return;
    }
    if (game_enemies_left(g) == 0 && g->bphase == 0) {
        g->gal_n[g->cur] = 0; g->gal_heavy[g->cur] = 0;
        if (game_enemies_total(g) == 0) { if (++g->win_t > 45) g->state = ST_WIN; }
        else if (g->msg_t == 0) say(g, "SECTOR CLEAR. TYPE RET OR PRESS 8", 40);
    }
}

static void jump_cursor(Game *g, int want_base) {
    int here = g->gy * GN + g->gx, best = -1, bd = 99;
    for (int pass = 0; pass < 2 && best < 0; pass++)
        for (int i = 0; i < GN * GN; i++) {
            if (i == here) continue;
            int ok;
            if (pass == 0) ok = g->gal_known[i] && (want_base ? g->gal_base[i] : g->gal_n[i] > 0);
            else ok = !want_base && !g->gal_known[i];   /* 敵が見つからなければ未調査へ */
            if (!ok) continue;
            int d = cheb(g->gx, g->gy, i % GN, i / GN);
            if (d < bd) { bd = d; best = i; }
        }
    if (best < 0) { say(g, want_base ? "NO STARBASE KNOWN" : "NOTHING LEFT TO FIND", 60); return; }
    g->cx = best % GN; g->cy = best / GN;
    if (!want_base && !g->gal_known[best]) say(g, "UNSCANNED. GO LOOK", 60);
}

static void map_go(Game *g) {
    int idx = g->cy * GN + g->cx, here = g->gy * GN + g->gx;
    if (idx == here) {
        if (g->gal_n[idx] > 0) { g->cur = idx; g->warp_t = 30; g->state = ST_WARP; return; }
        if (g->gal_base[idx]) {
            if (g->energy < MAX_ENERGY || g->hull < 100 || g->torps < MAX_TORPS) {
                g->energy = MAX_ENERGY; g->hull = 100; g->shield = 100; g->torps = MAX_TORPS; g->days -= 1;
                say(g, "REFUELED AND REPAIRED. -1 DAY", 90);
                check_time(g);
            } else say(g, "ALREADY FULL", 40);
            return;
        }
        say(g, "YOU ARE HERE", 40);
        return;
    }
    int d = cheb(g->gx, g->gy, g->cx, g->cy);
    int ec = cost_energy(d), dc = cost_days(d);
    if (g->energy < ec) {
        if (d > 1) { say(g, "NOT ENOUGH ENERGY. MOVE 1 STEP", 90); return; }
        ec = g->energy; dc += 1;   /* 非常用の低速航行: 隣へだけ、1 日余分にかかる */
        say(g, "LOW POWER DRIVE. +1 DAY", 90);
    }
    g->energy -= ec;
    g->days -= dc;
    g->hull += 4 * dc;
    if (g->hull > 100) g->hull = 100;
    g->gx = g->cx; g->gy = g->cy; g->cur = idx;
    scan_around(g);
    if (g->gal_base[idx]) { g->energy = MAX_ENERGY; g->hull = 100; g->shield = 100; g->torps = MAX_TORPS; }
    g->pcol = (idx * 7 + 3) % 3;
    g->warp_t = 45; g->state = ST_WARP;
}

void game_update(Game *g, const Input *in) {
    switch (g->state) {
    case ST_TITLE:
        g->tick++;
        if (in->pressed & IN_OK) {
            unsigned s = g->rng + (unsigned)g->tick * 7919u;
            game_init(g, s);
            game_new(g);
        } else if (in->pressed & IN_ESC) g->quit = 1;
        break;
    case ST_MAP:
        g->tick++;
        if (g->msg_t > 0) g->msg_t--;
        if (in->pressed & (IN_ESC | IN_K6)) { g->prev_state = ST_MAP; g->state = ST_PAUSE; break; }
        if ((in->pressed & IN_LEFT) && g->cx > 0) g->cx--;
        if ((in->pressed & IN_RIGHT) && g->cx < GN - 1) g->cx++;
        if ((in->pressed & IN_UP) && g->cy > 0) g->cy--;
        if ((in->pressed & IN_DOWN) && g->cy < GN - 1) g->cy++;
        for (int i = 0; i < in->ntext; i++) {   /* 文字キーでも動かせる(F Z X C / W A S D) */
            int ch = toupper((unsigned char)in->text[i]);
            if ((ch == 'F' || ch == 'W') && g->cy > 0) g->cy--;
            if ((ch == 'X' || ch == 'S') && g->cy < GN - 1) g->cy++;
            if ((ch == 'Z' || ch == 'A') && g->cx > 0) g->cx--;
            if ((ch == 'C' || ch == 'D') && g->cx < GN - 1) g->cx++;
        }
        if (in->pressed & IN_K7) { g->cx = g->gx; g->cy = g->gy; }
        if (in->pressed & IN_K4) jump_cursor(g, 1);
        if (in->pressed & IN_K5) jump_cursor(g, 0);
        if (in->pressed & (IN_OK | IN_K8)) map_go(g);
        break;
    case ST_PLAY:
        if (in->pressed & IN_ESC) { g->prev_state = ST_PLAY; g->state = ST_PAUSE; break; }
        battle_tick(g, in);
        break;
    case ST_PAUSE:
        if (in->pressed & (IN_OK | IN_K6)) g->state = g->prev_state;
        else if (in->pressed & IN_ESC) g->quit = 1;
        break;
    case ST_WARP:
        g->tick++;
        if (--g->warp_t <= 0) {
            check_time(g);
            if (g->state == ST_LOSE) break;
            if (g->gal_n[g->cur] > 0) start_battle(g, g->cur);
            else {
                g->state = ST_MAP; g->cx = g->gx; g->cy = g->gy;
                say(g, g->gal_base[g->cur] ? "STARBASE. FULLY REPAIRED" : "SECTOR IS QUIET", 90);
            }
        }
        break;
    case ST_WIN:
    case ST_LOSE:
        g->tick++;
        if (in->pressed & IN_OK) { unsigned s = g->rng + (unsigned)g->tick; game_init(g, s); }
        break;
    }
}

int game_wants_quit(const Game *g) { return g->quit; }

/* ---------- 3D 描画 ---------- */
static float zbuf[VIEW_H][SCR_W];

static const float OCT_V[6][3] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
static const int OCT_F[8][3] = {{0, 2, 4}, {4, 2, 1}, {1, 2, 5}, {5, 2, 0}, {0, 4, 3}, {4, 1, 3}, {1, 5, 3}, {5, 0, 3}};

static const float BOX_V[8][3] = {{-1, -1, -1}, {1, -1, -1}, {1, 1, -1}, {-1, 1, -1}, {-1, -1, 1}, {1, -1, 1}, {1, 1, 1}, {-1, 1, 1}};
static const int BOX_F[12][3] = {{0, 1, 2}, {0, 2, 3}, {4, 6, 5}, {4, 7, 6}, {0, 4, 5}, {0, 5, 1},
                                 {3, 2, 6}, {3, 6, 7}, {0, 3, 7}, {0, 7, 4}, {1, 5, 6}, {1, 6, 2}};
static const float WEDGE_V[5][3] = {{-1, -1, 0}, {1, -1, 0}, {1, 1, 0}, {-1, 1, 0}, {0, 0, 1}};
static const int WEDGE_F[6][3] = {{0, 1, 4}, {1, 2, 4}, {2, 3, 4}, {3, 0, 4}, {0, 2, 1}, {0, 3, 2}};

static void fill_tri(Frame *f, float x0, float y0, float z0, float x1, float y1, float z1,
                     float x2, float y2, float z2, uint16_t col) {
    float minx = fminf(x0, fminf(x1, x2)), maxx = fmaxf(x0, fmaxf(x1, x2));
    float miny = fminf(y0, fminf(y1, y2)), maxy = fmaxf(y0, fmaxf(y1, y2));
    int ix0 = (int)floorf(minx), ix1 = (int)ceilf(maxx), iy0 = (int)floorf(miny), iy1 = (int)ceilf(maxy);
    if (ix0 < 0) ix0 = 0;
    if (iy0 < 0) iy0 = 0;
    if (ix1 > SCR_W - 1) ix1 = SCR_W - 1;
    if (iy1 > VIEW_H - 1) iy1 = VIEW_H - 1;
    float area = (x1 - x0) * (y2 - y0) - (x2 - x0) * (y1 - y0);
    if (fabsf(area) < 0.01f) return;
    float inv = 1.0f / area;
    for (int y = iy0; y <= iy1; y++)
        for (int x = ix0; x <= ix1; x++) {
            float px = x + 0.5f, py = y + 0.5f;
            float w1 = ((px - x0) * (y2 - y0) - (x2 - x0) * (py - y0)) * inv;
            float w2 = ((x1 - x0) * (py - y0) - (px - x0) * (y1 - y0)) * inv;
            float w0 = 1 - w1 - w2;
            if (w0 < -0.001f || w1 < -0.001f || w2 < -0.001f) continue;
            float z = w0 * z0 + w1 * z1 + w2 * z2;
            if (z < zbuf[y][x]) { zbuf[y][x] = z; f->px[y][x] = col; }
        }
}

static void draw_mesh(Frame *f, const Cam *cam, const float (*vs)[3], int nv, const int (*fs)[3], int nf,
                      V3 pos, float yaw, float pitch, V3 off, V3 scale, int r, int gc, int b, int flash, int emit) {
    V3 w[8], c[8];
    float cy = cosf(yaw), sy = sinf(yaw), cp = cosf(pitch), sp = sinf(pitch);
    for (int i = 0; i < nv; i++) {
        V3 l = v3(off.x + vs[i][0] * scale.x, off.y + vs[i][1] * scale.y, off.z + vs[i][2] * scale.z);
        float y2 = l.y * cp + l.z * sp, z1 = -l.y * sp + l.z * cp;
        V3 r3 = v3(l.x * cy + z1 * sy, y2, -l.x * sy + z1 * cy);
        w[i] = add(pos, r3);
        c[i] = to_cam(cam, w[i]);
    }
    static const V3 L = {0.45f, 0.55f, -0.7f};
    V3 light = norm(L);
    for (int i = 0; i < nf; i++) {
        int a = fs[i][0], bb = fs[i][1], cc = fs[i][2];
        if (c[a].z < 0.5f || c[bb].z < 0.5f || c[cc].z < 0.5f) continue;
        V3 n = norm(cross(sub(w[bb], w[a]), sub(w[cc], w[a])));
        if (dot(n, sub(cam->pos, w[a])) < 0) n = mul(n, -1);
        float sh = emit ? 1.0f : 0.45f + 0.60f * fmaxf(0, dot(n, light));
        if (!emit && (i & 1)) sh *= 0.92f;
        int rr = (int)(r * sh), gg = (int)(gc * sh), bl = (int)(b * sh);
        uint16_t col = flash ? RGB(255, 255, 255) : RGB(rr > 255 ? 255 : rr, gg > 255 ? 255 : gg, bl > 255 ? 255 : bl);
        float sx[3], sy2[3];
        int ok = project(c[a], &sx[0], &sy2[0]) && project(c[bb], &sx[1], &sy2[1]) && project(c[cc], &sx[2], &sy2[2]);
        if (!ok) continue;
        fill_tri(f, sx[0], sy2[0], c[a].z, sx[1], sy2[1], c[bb].z, sx[2], sy2[2], c[cc].z, col);
    }
}

/* 敵の戦艦(オリジナル設計): 細長い船体を上下で塗り分け、背中に小さな出っ張り、舷側に琥珀色の灯りと通気口、
 * 後ろに 2 基のエンジン。色は 3 種類(緑系 / えんじ / 紺)。ボスは大型 */
static const int HULL_PAL[3][2][3] = {
    {{80, 160, 115}, {50, 85, 105}},    /* 緑系: 上 / 下 */
    {{165, 55, 72}, {85, 40, 58}},      /* えんじ */
    {{62, 84, 168}, {34, 46, 96}},      /* 紺 */
};

static void draw_warship(Frame *f, const Cam *cam, const Enemy *e) {
    float k = e->heavy ? 3.0f : 1.6f;
    int fl = e->flash;
    const int *top = HULL_PAL[e->var % 3][0], *bot = HULL_PAL[e->var % 3][1];
    V3 P = e->p;
    float Y = e->yaw, Pt = e->pitch;
#define PART(M, NV, MF, NF, ox, oy, oz, sx, sy, sz, r, g_, b, em) \
    draw_mesh(f, cam, M, NV, MF, NF, P, Y, Pt, v3((ox) * k, (oy) * k, (oz) * k), v3((sx) * k, (sy) * k, (sz) * k), r, g_, b, fl, em)
    /* 船体: 下半分と上半分、そして先細りの船首 */
    PART(BOX_V, 8, BOX_F, 12, 0, -0.38f, 0, 1.0f, 0.5f, 4.2f, bot[0], bot[1], bot[2], 0);
    PART(BOX_V, 8, BOX_F, 12, 0, 0.30f, -0.2f, 1.15f, 0.45f, 3.9f, top[0], top[1], top[2], 0);
    PART(WEDGE_V, 5, WEDGE_F, 6, 0, 0.30f, 3.7f, 1.15f, 0.45f, 2.6f, top[0] + 20, top[1] + 20, top[2] + 20, 0);
    PART(WEDGE_V, 5, WEDGE_F, 6, 0, -0.38f, 4.2f, 1.0f, 0.5f, 2.2f, bot[0] + 15, bot[1] + 15, bot[2] + 15, 0);
    /* 背中の出っ張りと尾びれ */
    PART(BOX_V, 8, BOX_F, 12, 0, 0.82f, 1.7f, 0.55f, 0.16f, 0.8f, top[0] + 35, top[1] + 35, top[2] + 35, 0);
    PART(BOX_V, 8, BOX_F, 12, 0, 0.82f, -0.4f, 0.5f, 0.16f, 1.1f, top[0] + 35, top[1] + 35, top[2] + 35, 0);
    PART(BOX_V, 8, BOX_F, 12, 0, 1.05f, -3.2f, 0.07f, 0.55f, 0.9f, top[0], top[1], top[2], 0);
    for (float t = -1; t <= 1; t += 2) {
        /* 舷側: 琥珀色の灯りと、白っぽい通気口 */
        static const float LZ[4] = {2.6f, 1.6f, -1.6f, -2.6f};
        for (int i = 0; i < 4; i++)
            PART(BOX_V, 8, BOX_F, 12, t * 1.17f, 0.02f, LZ[i], 0.05f, 0.12f, 0.28f, 255, 190, 50, 1);
        PART(BOX_V, 8, BOX_F, 12, t * 1.17f, 0.02f, 0.0f, 0.05f, 0.14f, 0.75f, 220, 225, 235, 0);
        /* 小さな安定翼 */
        PART(BOX_V, 8, BOX_F, 12, t * 1.9f, -0.55f, -2.4f, 0.85f, 0.05f, 0.9f, bot[0] + 30, bot[1] + 30, bot[2] + 30, 0);
        /* エンジン */
        PART(BOX_V, 8, BOX_F, 12, t * 0.55f, -0.05f, -4.4f, 0.36f, 0.32f, 0.35f, bot[0] / 2, bot[1] / 2, bot[2] / 2, 0);
        PART(BOX_V, 8, BOX_F, 12, t * 0.55f, -0.05f, -4.85f, 0.28f, 0.25f, 0.08f, 255, 170, 80, 1);
    }
#undef PART
}

static void draw_disc(Frame *f, int cx, int cy, int r, int z_test, float z, uint16_t col) {
    for (int y = -r; y <= r; y++)
        for (int x = -r; x <= r; x++) {
            if (x * x + y * y > r * r) continue;
            int px = cx + x, py = cy + y;
            if (px < 0 || py < 0 || px >= SCR_W || py >= VIEW_H) continue;
            if (z_test && z >= zbuf[py][px]) continue;
            f->px[py][px] = col;
        }
}

static void draw_planet(const Game *g, Frame *f, const Cam *cam) {
    V3 c = to_cam(cam, add(g->pos, mul(g->planet_dir, 800)));
    float sx, sy;
    if (!project(c, &sx, &sy)) return;
    float rr = g->planet_r * FOCAL / c.z;
    int R = (int)rr;
    if (R < 2 || sx + R < 0 || sx - R > SCR_W || sy + R < 0 || sy - R > VIEW_H) return;
    int pr = PCOL[g->pcol].pr, pg = PCOL[g->pcol].pg, pb = PCOL[g->pcol].pb;
    int y0 = (int)sy - R, y1 = (int)sy + R, x0 = (int)sx - R, x1 = (int)sx + R;
    for (int y = y0; y <= y1; y++)
        for (int x = x0; x <= x1; x++) {
            if (x < 0 || y < 0 || x >= SCR_W || y >= VIEW_H) continue;
            float nx = (x - sx) / rr, ny = (y - sy) / rr, d2 = nx * nx + ny * ny;
            if (d2 > 1) continue;
            float nz = sqrtf(1 - d2);
            float lit = clampf(0.12f + 0.9f * (-0.55f * nx - 0.45f * ny + 0.7f * nz), 0.08f, 1.0f);
            float band = 1.0f + 0.12f * sinf(ny * 9 + g->pcol);
            float k = lit * band;
            int rr2 = (int)(pr * k), gg = (int)(pg * k), bb = (int)(pb * k);
            f->px[y][x] = RGB(rr2 > 255 ? 255 : rr2, gg > 255 ? 255 : gg, bb > 255 ? 255 : bb);
        }
}

static void bar(Frame *f, int x, int y, int w, int v, uint16_t col, const char *label) {
    gfx_text(f, label, x, y - 1, 1, RGB(200, 210, 220));
    gfx_frame_rect(f, x + 20, y - 1, w + 2, 8, RGB(120, 130, 150));
    gfx_rect(f, x + 21, y, w, 6, RGB(10, 14, 24));
    gfx_rect(f, x + 21, y, w * v / 100, 6, col);
}

static void buttons(const Game *g, Frame *f) {
    static const int cx[5] = {49, 105, 161, 217, 273};
    static const char *lab_play[5] = {"PHA", "TOR", "SHD", "EVA", "RET"};
    static const char *lab_map[5] = {"BAS", "ENM", "PSE", "HOM", "GO"};
    static const char *num[5] = {"4", "5", "6", "7", "8"};
    int map = g->state == ST_MAP;
    const char *const *lab = map ? lab_map : lab_play;
    gfx_rect(f, 0, VIEW_H, SCR_W, SCR_H - VIEW_H, RGB(14, 16, 26));
    gfx_rect(f, 0, VIEW_H, SCR_W, 1, RGB(70, 90, 140));
    for (int i = 0; i < 5; i++) {
        int on = 0;
        if (!map) on = (i == 4 && game_enemies_left(g) == 0) || (i == 1 && g->torps == 0 && 0);
        uint16_t bg = on ? RGB(40, 90, 70) : RGB(28, 34, 54);
        gfx_rect(f, cx[i] - 11, 142, 22, 22, bg);
        gfx_frame_rect(f, cx[i] - 11, 142, 22, 22, on ? RGB(120, 255, 190) : RGB(90, 110, 160));
        gfx_text_center(f, lab[i], cx[i], 146, 1, RGB(240, 240, 255));
        gfx_text_center(f, num[i], cx[i], 155, 1, RGB(255, 190, 90));
        gfx_rect(f, cx[i], 165, 1, 4, RGB(90, 110, 160));
    }
}

static void stars(const Game *g, Frame *f, const Cam *cam, float streak) {
    for (int i = 0; i < N_STARS; i++) {
        V3 d = g->star[i];
        float x1 = d.x * cam->cy - d.z * cam->sy;
        float z1 = d.x * cam->sy + d.z * cam->cy;
        V3 c = v3(x1, d.y * cam->cp - z1 * cam->sp, d.y * cam->sp + z1 * cam->cp);
        float sx, sy;
        if (c.z < 0.05f) continue;
        sx = CX + c.x * FOCAL / c.z; sy = CY - c.y * FOCAL / c.z;
        int shade = 120 + (i * 37) % 136;
        uint16_t col = RGB(shade, shade, shade < 200 ? shade + 40 : 255);
        if (streak > 0) {
            float dx = sx - CX, dy = sy - CY;
            int steps = (int)(streak * 10);
            for (int s = 0; s < steps; s++)
                gfx_pixel(f, (int)(sx + dx * s * 0.03f * streak), (int)(sy + dy * s * 0.03f * streak), col);
        }
        if (sx >= 0 && sx < SCR_W && sy >= 0 && sy < VIEW_H) gfx_pixel(f, (int)sx, (int)sy, col);
        if ((i % 9) == 0) gfx_pixel(f, (int)sx + 1, (int)sy, col);
    }
}

static void draw_world(const Game *g, Frame *f, float streak) {
    Cam cam = make_cam(g);
    gfx_rect(f, 0, 0, SCR_W, VIEW_H, RGB(2, 3, 10));
    stars(g, f, &cam, streak);
    if (streak <= 0) draw_planet(g, f, &cam);
    for (int y = 0; y < VIEW_H; y++)
        for (int x = 0; x < SCR_W; x++) zbuf[y][x] = 1e9f;
    if (g->has_base)
        draw_mesh(f, &cam, OCT_V, 6, OCT_F, 8, g->base_pos, g->base_spin, 0.3f, v3(0, 0, 0), v3(9, 3.5f, 9), 120, 220, 150, 0, 0);
    for (int i = 0; i < MAX_EN; i++) {
        const Enemy *e = &g->en[i];
        if (!e->alive) continue;
        draw_warship(f, &cam, e);
    }
    for (int b = 0; b < MAX_BOLT; b++) {
        if (g->bolt[b].life <= 0) continue;
        V3 c = to_cam(&cam, g->bolt[b].p);
        float sx, sy;
        if (!project(c, &sx, &sy)) continue;
        int r = (int)(1.3f * FOCAL / c.z);
        if (r < 2) r = 2;
        if (r > 14) r = 14;
        draw_disc(f, (int)sx, (int)sy, r, 1, c.z, RGB(255, 110, 40));
        draw_disc(f, (int)sx, (int)sy, r * 2 / 3, 1, c.z - 0.01f, RGB(255, 230, 120));
    }
    for (int i = 0; i < MAX_PART; i++) {
        if (g->part[i].life <= 0) continue;
        V3 c = to_cam(&cam, g->part[i].p);
        float sx, sy;
        if (!project(c, &sx, &sy)) continue;
        int r = c.z < 30 ? 2 : 1;
        draw_disc(f, (int)sx, (int)sy, r, 1, c.z, g->part[i].col);
    }
}

static void hud(const Game *g, Frame *f) {
    Cam cam = make_cam(g);
    char buf[48];
    /* 敵ごとの番号、狙いの枠、溜めの警告 */
    for (int i = 0; i < MAX_EN; i++) {
        const Enemy *e = &g->en[i];
        if (!e->alive) continue;
        float sx, sy;
        V3 c = to_cam(&cam, e->p);
        if (!project(c, &sx, &sy)) continue;
        int h = (int)clampf((e->heavy ? 16.0f : 8.0f) * FOCAL / c.z, 6, 44);
        int x = (int)sx, y = (int)sy;
        char t[2] = {(char)('1' + i), 0};
        uint16_t nc = e->chg ? RGB(255, 80, 70) : RGB(255, 255, 255);
        gfx_text(f, t, x - 2, y - h - 10, 1, nc);
        if (e->chg && (g->tick / 4) % 2) gfx_frame_rect(f, x - h - 2, y - h - 2, h * 2 + 5, h * 2 + 5, RGB(255, 70, 60));
        if (i == g->sel) {
            uint16_t rc = RGB(255, 225, 90);
            gfx_rect(f, x - h, y - h, 4, 1, rc); gfx_rect(f, x - h, y - h, 1, 4, rc);
            gfx_rect(f, x + h - 3, y - h, 4, 1, rc); gfx_rect(f, x + h, y - h, 1, 4, rc);
            gfx_rect(f, x - h, y + h, 4, 1, rc); gfx_rect(f, x - h, y + h - 3, 1, 4, rc);
            gfx_rect(f, x + h - 3, y + h, 4, 1, rc); gfx_rect(f, x + h, y + h - 3, 1, 4, rc);
        }
    }
    if (g->beam_t > 0) {
        float bx = g->beam_x, by = g->beam_y;
        int tor = g->beam_kind == 1;
        for (int i = 0; i < 24; i++) {
            float k = i / 23.0f;
            int x = (int)(CX + (bx - CX) * k), y = (int)(VIEW_H + (by - VIEW_H) * k);
            if (tor) { gfx_rect(f, x - 2, y - 1, 5, 4, RGB(255, 140, 50)); gfx_rect(f, x - 1, y, 3, 2, RGB(255, 255, 220)); }
            else gfx_rect(f, x - 1, y, 3, 2, RGB(255, 250, 160));
        }
        gfx_rect(f, (int)bx - 3, (int)by - 3, 7, 7, RGB(255, 255, 255));
    }
    /* 左: 状況 */
    snprintf(buf, sizeof buf, "SECTOR %c%d  TURN %d", 'A' + g->cur % GN, g->cur / GN + 1, g->turn);
    gfx_text(f, buf, 4, 4, 1, RGB(255, 255, 255));
    bar(f, 4, 16, 50, g->energy * 100 / MAX_ENERGY, RGB(240, 200, 70), "NRG");
    bar(f, 4, 26, 50, g->shield, RGB(70, 170, 255), "SHD");
    bar(f, 4, 36, 50, g->hull, g->hull > 35 ? RGB(90, 220, 110) : RGB(255, 80, 70), "HLL");
    snprintf(buf, sizeof buf, "TORP %d  PWR %d", g->torps, g->pwr);
    gfx_text(f, buf, 4, 47, 1, RGB(170, 190, 230));
    snprintf(buf, sizeof buf, "DAYS %d  NRG %d", g->days, g->energy);
    gfx_text(f, buf, 4, 57, 1, RGB(255, 225, 140));
    /* 右: 敵の一覧 */
    int row = 0;
    for (int i = 0; i < MAX_EN; i++) {
        const Enemy *e = &g->en[i];
        if (!e->alive) continue;
        snprintf(buf, sizeof buf, "%d %s %3dHP R%d%s", i + 1, e->heavy ? "WAR" : "RDR", e->hp, (int)e->rng, e->chg ? " !" : "");
        if (i == g->sel) gfx_text(f, ">", 214, 4 + row * 9, 1, RGB(255, 225, 90));
        gfx_text(f, buf, 222, 4 + row * 9, 1, e->chg ? RGB(255, 110, 100) : RGB(235, 190, 180));
        row++;
    }
    if (g->msg_t > 0) gfx_text_center(f, g->msg, CX, 113, 1, RGB(255, 245, 160));
    /* コマンド行 */
    gfx_rect(f, 0, 125, SCR_W, 15, RGB(8, 10, 22));
    gfx_rect(f, 0, 125, SCR_W, 1, RGB(60, 90, 140));
    gfx_text(f, "CMD>", 4, 129, 1, RGB(110, 255, 170));
    if (g->bphase) gfx_text(f, "...", 34, 129, 1, RGB(130, 140, 170));
    else {
        gfx_text(f, g->cmd, 34, 129, 1, RGB(255, 255, 255));
        if ((g->tick / 8) % 2 == 0) gfx_rect(f, 34 + g->cmdlen * 6, 129, 5, 7, RGB(255, 255, 255));
        if (g->cmdlen == 0) gfx_text(f, "TYPE HELP", 70, 129, 1, RGB(90, 105, 140));
    }
}

static void overlay(Frame *f, const char *t1, const char *t2, const char *t3) {
    gfx_rect(f, 40, 36, 240, 66, RGB(6, 10, 26));
    gfx_frame_rect(f, 40, 36, 240, 66, RGB(110, 140, 220));
    gfx_text_center(f, t1, CX, 46, 2, RGB(255, 255, 255));
    gfx_text_center(f, t2, CX, 70, 1, RGB(200, 220, 255));
    gfx_text_center(f, t3, CX, 84, 1, RGB(255, 210, 120));
}

static void bar2(Frame *f, int x, int y, int w, int v, int vmax, uint16_t col, const char *label) {
    gfx_text(f, label, x, y, 1, RGB(200, 210, 220));
    gfx_frame_rect(f, x + 42, y - 1, w + 2, 9, RGB(120, 130, 150));
    gfx_rect(f, x + 43, y, w, 7, RGB(10, 14, 24));
    int fill = vmax > 0 ? w * (v < 0 ? 0 : v) / vmax : 0;
    gfx_rect(f, x + 43, y, fill > w ? w : fill, 7, col);
}

static void render_map(const Game *g, Frame *f) {
    gfx_clear(f, RGB(3, 5, 14));
    for (int i = 0; i < 40; i++) {   /* 背景の星 */
        unsigned h = (unsigned)i * 2654435761u;
        gfx_pixel(f, (int)(h % SCR_W), (int)((h >> 9) % VIEW_H), RGB(70, 80, 120));
    }
    const int ox = 16, oy = 12, cs = 21;
    for (int x = 0; x < GN; x++) {
        char c[2] = {(char)('A' + x), 0};
        gfx_text(f, c, ox + x * cs + cs / 2 - 3, 3, 1, RGB(150, 170, 220));
    }
    for (int y = 0; y < GN; y++) {
        char c[2] = {(char)('1' + y), 0};
        gfx_text(f, c, 5, oy + y * cs + cs / 2 - 3, 1, RGB(150, 170, 220));
    }
    for (int y = 0; y < GN; y++)
        for (int x = 0; x < GN; x++) {
            int i = y * GN + x, px = ox + x * cs, py = oy + y * cs;
            int known = g->gal_known[i];
            gfx_rect(f, px, py, cs - 1, cs - 1, known ? RGB(16, 26, 52) : RGB(9, 12, 26));
            char t[2] = {0, 0};
            if (!known) gfx_text(f, "?", px + 8, py + 7, 1, RGB(80, 90, 120));
            else if (g->gal_n[i] > 0) {
                t[0] = (char)('0' + g->gal_n[i]);
                gfx_text(f, t, px + 8, py + 7, 1, g->gal_heavy[i] ? RGB(255, 120, 255) : RGB(255, 90, 80));
                if (g->gal_heavy[i]) gfx_rect(f, px + 2, py + 2, 3, 3, RGB(255, 120, 255));
            } else if (g->gal_base[i]) gfx_text(f, "B", px + 8, py + 7, 1, RGB(90, 255, 140));
            else gfx_rect(f, px + 9, py + 9, 2, 2, RGB(70, 90, 130));
            if (g->gal_known[i] && g->gal_base[i] && g->gal_n[i] > 0) gfx_rect(f, px + cs - 6, py + 2, 3, 3, RGB(90, 255, 140));
        }
    /* 自艦(青い枠と三角)とカーソル(黄色の枠) */
    {
        int px = ox + g->gx * cs, py = oy + g->gy * cs;
        gfx_frame_rect(f, px, py, cs - 1, cs - 1, RGB(90, 160, 255));
        gfx_rect(f, px + 2, py + cs - 6, 5, 3, RGB(120, 190, 255));
        gfx_rect(f, px + 3, py + cs - 8, 3, 2, RGB(120, 190, 255));
    }
    gfx_frame_rect(f, ox + g->cx * cs - 1, oy + g->cy * cs - 1, cs + 1, cs + 1, RGB(255, 225, 90));
    gfx_frame_rect(f, ox + g->cx * cs, oy + g->cy * cs, cs - 1, cs - 1, RGB(255, 225, 90));

    /* 右の状況パネル */
    const int rx = 154;
    char b[48];
    snprintf(b, sizeof b, "DAYS LEFT %d", g->days);
    gfx_text(f, b, rx, 6, 1, g->days <= 5 ? RGB(255, 100, 90) : RGB(255, 235, 150));
    bar2(f, rx, 18, 60, g->energy, MAX_ENERGY, RGB(80, 170, 255), "ENERGY");
    bar2(f, rx, 30, 60, g->hull, 100, g->hull > 35 ? RGB(90, 220, 110) : RGB(255, 80, 70), "HULL");
    snprintf(b, sizeof b, "ENEMY LEFT %d", game_enemies_total(g));
    gfx_text(f, b, rx, 44, 1, RGB(255, 120, 100));
    int idx = g->cy * GN + g->cx;
    snprintf(b, sizeof b, "TARGET %c%d", 'A' + g->cx, g->cy + 1);
    gfx_text(f, b, rx, 62, 1, RGB(255, 225, 90));
    if (!g->gal_known[idx]) gfx_text(f, "NOT SCANNED", rx, 73, 1, RGB(140, 150, 180));
    else if (g->gal_n[idx]) {
        snprintf(b, sizeof b, "RAIDERS %d%s", g->gal_n[idx], g->gal_heavy[idx] ? " + WARBIRD" : "");
        gfx_text(f, b, rx, 73, 1, RGB(255, 110, 100));
    } else if (g->gal_base[idx]) gfx_text(f, "STARBASE", rx, 73, 1, RGB(90, 255, 140));
    else gfx_text(f, "QUIET SECTOR", rx, 73, 1, RGB(160, 180, 220));
    int d = cheb(g->gx, g->gy, g->cx, g->cy);
    if (d > 0) {
        int ok = g->energy >= cost_energy(d);
        snprintf(b, sizeof b, "WARP E%d  D%d", cost_energy(d), cost_days(d));
        gfx_text(f, b, rx, 86, 1, ok ? RGB(170, 230, 200) : RGB(255, 100, 90));
    } else gfx_text(f, "HERE", rx, 86, 1, RGB(120, 190, 255));
    gfx_text(f, "BASE REFILLS ENERGY", rx, 104, 1, RGB(110, 130, 170));
    gfx_text(f, "AND REPAIRS THE SHIP", rx, 113, 1, RGB(110, 130, 170));
    if (g->msg_t > 0) gfx_text_center(f, g->msg, SCR_W / 2, 130, 1, RGB(255, 245, 160));
    buttons(g, f);
}

void game_render(const Game *g, Frame *f) {
    if (g->state == ST_TITLE) {
        Game t = *g;
        t.yaw = g->tick * 0.006f; t.pitch = sinf(g->tick * 0.01f) * 0.2f; t.has_base = 0;
        memset(t.en, 0, sizeof t.en);
        draw_world(&t, f, 0);
        buttons(g, f);
        gfx_text_center(f, "NOVA PATROL", CX, 28, 3, RGB(130, 200, 255));
        gfx_text_center(f, "GALAXY PATROL IN 3D", CX, 60, 1, RGB(200, 210, 240));
        if ((g->tick / 15) % 2 == 0) gfx_text_center(f, "PRESS ENTER", CX, 88, 2, RGB(255, 230, 120));
        gfx_text_center(f, "PICK A SECTOR. FIGHT BY COMMAND.", CX, 112, 1, RGB(170, 190, 230));
        gfx_text_center(f, "CLEAR THE GALAXY IN 30 DAYS", CX, 123, 1, RGB(170, 190, 230));
        return;
    }
    int under = g->state == ST_PAUSE ? g->prev_state : g->state;
    if (under == ST_MAP) render_map(g, f);
    else {
        float streak = under == ST_WARP ? (float)(45 - (g->warp_t > 45 ? 45 : g->warp_t)) / 8.0f + 1.0f : 0;
        draw_world(g, f, streak);
        if (under != ST_WARP) hud(g, f);
        buttons(g, f);
    }
    if (g->state == ST_PAUSE) overlay(f, "PAUSED", "ENTER OR 6: RESUME", "ESC: QUIT");
    else if (g->state == ST_WIN) {
        char b[40]; snprintf(b, sizeof b, "DAYS LEFT %d  RAIDERS %d", g->days, g->kills);
        overlay(f, "GALAXY CLEAR", b, "ENTER: PLAY AGAIN");
    } else if (g->state == ST_LOSE) {
        char b[40]; snprintf(b, sizeof b, "ENEMIES LEFT %d", game_enemies_total(g));
        overlay(f, "OUT OF TIME", b, "ENTER: PLAY AGAIN");
    }
}
