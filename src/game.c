#include "game.h"
#include "lang.h"
#include <math.h>
#include <stdio.h>
#include <ctype.h>
#include <stdlib.h>
#include <string.h>

Tune game_tune = {
    .days = 30,
    .raider_dmg = 34, .heavy_dmg = 34, .charge_dmg = 60,
    .hit_near = 85, .hit_far = 45, .hit_near_evade = 35, .hit_far_evade = 15,
    .phaser_x10 = 20, .shield_cost_x10 = 10,
    .dc_cost = 15, .dc_heal = 20,
    .stock_base = 2, .stock_start = 3, .stock_max = 4,
    .event_unknown_pct = 40, .event_known_pct = 40,
    .siege_pct = 14, .siege_days = 6, .reinforce_every = 8,
    .raider_hp = 40, .heavy_hp = 150,
    .warp_energy = 5, .wreck_days = 4, .wreck_hull = 30,
    .shield_absorb_x10 = 10, .shield_regen = 0, .shield_free = 1,
    .upg_stock = 2, .upg_days = 2,
    .lscan_base = 8, .lscan_per = 3,
    .feat_mask = 7, .feat_pct = 24, .ast_hit_pen = 15, .ast_torp_pen = 20, .storm_cap = 60,
    .bonus_pts = 100, .medic_heal = 8, .lock_x10 = 10, .lock_after = 1,
};

#define FOCAL 150.0f
#define CX 160

/* 難易度: 期限、敵の弾の威力、基地の数、敵の体力、基地の包囲と増援に差をつける */
static const int LV_DAYS[LV_COUNT] = {4, 0, -2};
static const int LV_BASES[LV_COUNT] = {3, 2, 1};            /* 出発点のほかの基地の数 */
static const int LV_HP_PCT[LV_COUNT] = {100, 115, 120};     /* 敵の体力(%) */
static const int LV_SIEGE_PLUS[LV_COUNT] = {0, 3, 6};       /* 基地の包囲が起きる確率に足す(%) */
static const int LV_REINF_MINUS[LV_COUNT] = {0, 1, 2};      /* 増援の間隔から引く(日) */
static const int LV_RAIDER[LV_COUNT] = {-10, 0, 10};
static const int LV_HEAVY[LV_COUNT] = {-10, 0, 10};
static const int LV_CHARGE[LV_COUNT] = {-15, 0, 15};
static const int LV_SCORE_PCT[LV_COUNT] = {70, 100, 130};


/* 強化の効き目 */
static int max_torps(const Game *g) { return MAX_TORPS + ((g->upg & UP_TORP) ? 4 : 0); }
static int shield_absorb(const Game *g) { return game_tune.shield_absorb_x10 + ((g->upg & UP_SHIELD) ? 5 : 0); }
static int cost_energy(const Game *g, int d) { return (game_tune.warp_energy * d * ((g->upg & UP_ENGINE) ? 70 : 100) + 99) / 100; }

static int enemy_hp(const Game *g, int base) { return base * LV_HP_PCT[g->lvl] / 100; }
int game_bonus_pts(void) { return game_tune.bonus_pts; }
int game_start_days(const Game *g) { return game_tune.days + LV_DAYS[g->lvl]; }
const char *game_level_name(int lvl) {
    static const char *const N[LV_COUNT] = {"EASY", "NORMAL", "HARD"};
    return lvl >= 0 && lvl < LV_COUNT ? T(N[lvl]) : "";
}
const char *game_rank_name(int rank) {
    static const char *const N[4] = {"C", "B", "A", "S"};
    return N[rank < 0 ? 0 : rank > 3 ? 3 : rank];
}
/* ランクは難易度の倍率をかける前の点数で決める(どの難易度でも S を狙える) */
static const int LV_RANK_SHIFT[LV_COUNT] = {200, 0, -60};   /* 易しいほど、ランクの基準を高くする */
/* ---------- 途中保存 ---------- */
#define SNAP_MAGIC 0x5654504Eu
#define SNAP_VER 1u
typedef struct { unsigned magic, ver, size, sum; Game g; } Snap;

static unsigned snap_sum(const Game *g) {
    const unsigned char *p = (const unsigned char *)g;
    unsigned s = 2166136261u;
    for (size_t i = 0; i < sizeof *g; i++) { s ^= p[i]; s *= 16777619u; }
    return s;
}
size_t game_snapshot_size(void) { return sizeof(Snap); }
void game_snapshot(const Game *g, void *out) {
    Snap *s = out;
    memset(s, 0, sizeof *s);
    s->magic = SNAP_MAGIC; s->ver = SNAP_VER; s->size = (unsigned)sizeof(Game);
    s->g = *g;
    s->g.nsfx = 0; s->g.want_load = 0; s->g.ckpt = 0; s->g.save_clear = 0; s->g.quit = 0;
    if (s->g.state == ST_PAUSE) s->g.state = s->g.prev_state;   /* 一時停止中に終わっても、続きは再開から */
    s->sum = snap_sum(&s->g);
}
static int snap_ok(const void *in, size_t n) {
    const Snap *s = in;
    return n == sizeof(Snap) && s->magic == SNAP_MAGIC && s->ver == SNAP_VER && s->size == (unsigned)sizeof(Game) && s->sum == snap_sum(&s->g)
           && s->g.state >= 0 && s->g.state <= ST_REFIT;
}
int game_snapshot_info(const void *in, size_t n, int *days, int *enemies, int *lvl) {
    if (!snap_ok(in, n)) return 0;
    const Snap *s = in;
    *days = s->g.days; *enemies = game_enemies_total(&s->g); *lvl = s->g.lvl;
    return 1;
}
/* 音の設定は、タイトルに戻っても、途中の保存を読んでも変えない。初めは BGM 5、SE 7、VOICE 7(すべて ON) */
static void snd_keep(Game *g, const Game *keep) {
    static const int DEF[3] = {5, 7, 7};
    for (int i = 0; i < 3; i++) {
        g->snd_on[i] = keep->snd_set ? keep->snd_on[i] : 1;
        g->snd_vol[i] = keep->snd_set ? keep->snd_vol[i] : DEF[i];
    }
    g->snd_set = 1;
}
int game_restore(Game *g, const void *in, size_t n) {
    if (!snap_ok(in, n)) return 0;
    const Snap *s = in;
    Game keep = *g;
    *g = s->g;
    g->mute = keep.mute; g->lang = keep.lang; g->today = keep.today;
    snd_keep(g, &keep);
    g->lvl = keep.lvl; g->lvl_set = keep.lvl_set;
    memcpy(g->rec_best, keep.rec_best, sizeof g->rec_best);
    memcpy(g->rec_rank, keep.rec_rank, sizeof g->rec_rank);
    memcpy(g->rec_clear, keep.rec_clear, sizeof g->rec_clear);
    g->rec_starts = keep.rec_starts; g->rec_daily_ymd = keep.rec_daily_ymd; g->rec_daily_best = keep.rec_daily_best; g->rec_dirty = keep.rec_dirty; g->rs = keep.rs;
    g->lvl = s->g.lvl;   /* 続きは、保存したときの難易度で */
    g->can_continue = 0; g->want_load = 0; g->nsfx = 0; g->quit = 0;
    return 1;
}
int game_in_progress(const Game *g) {
    if (g->tut || g->demo) return 0;
    int st = g->state == ST_PAUSE || (g->state == ST_SETTINGS && g->set_back == ST_PAUSE) ? g->prev_state : g->state;
    return st == ST_MAP || st == ST_PLAY || st == ST_EVENT || st == ST_REFIT || st == ST_WARP;
}

/* いまの場面に合う曲。ボスがいれば重い曲、船体が危なければ警報のような曲 */
const char *game_music(const Game *g) {
    if (g->mute || !g->snd_on[0] || g->snd_vol[0] == 0) return "";
    int st = g->state == ST_PAUSE || (g->state == ST_SETTINGS && g->set_back == ST_PAUSE) ? g->prev_state : g->state;
    switch (st) {
    case ST_WIN: case ST_LOSE: return "";   /* ファンファーレだけ */
    case ST_PLAY: {
        if (g->hull <= 35 && !g->tut) return "m_danger";
        for (int i = 0; i < MAX_EN; i++) if (g->en[i].alive && g->en[i].heavy) return "m_boss";
        return "m_battle";
    }
    default: return "m_map";
    }
}

int game_rank_of(int raw, int lvl) {
    int s = LV_RANK_SHIFT[lvl];
    return raw >= 3350 + s ? 3 : raw >= 3150 + s ? 2 : raw >= 2450 + s ? 1 : 0;   /* 挑戦のボーナスの平均(約 300)を含む */
}
static int raw_score(const Game *g) {
    int bases = 0;
    for (int i = 0; i < GN * GN; i++) bases += g->gal_base[i] ? 1 : 0;
    int raw = g->bonus_done * game_tune.bonus_pts + 1000 + g->days * 26 * 80 / game_start_days(g) + g->hull * 4 + bases * 100 + g->saved * 100 + g->kills * 10 - g->wrecks * 150;
    return raw < 0 ? 0 : raw;
}
int game_score(const Game *g) { return raw_score(g) * LV_SCORE_PCT[g->lvl] / 100; }
void game_record_get(const Game *g, int *v) {
    for (int i = 0; i < LV_COUNT; i++) { v[i * 3] = g->rec_best[i]; v[i * 3 + 1] = g->rec_rank[i]; v[i * 3 + 2] = g->rec_clear[i]; }
    v[LV_COUNT * 3] = g->rec_starts; v[LV_COUNT * 3 + 1] = g->rec_daily_ymd; v[LV_COUNT * 3 + 2] = g->rec_daily_best;
    int k = RECORD_N_OLD;
    for (int i = 0; i < LV_COUNT; i++) { v[k++] = g->rs.lose[i]; v[k++] = g->rs.dbest[i]; v[k++] = g->rs.dsum[i]; }
    for (int i = 0; i < 5; i++) v[k++] = g->rs.medal[i];
    v[k++] = g->rs.kills; v[k++] = g->rs.warbirds; v[k++] = g->rs.saved; v[k++] = g->rs.streak; v[k++] = g->rs.sbest;
    v[k++] = g->rs.bonus_done; v[k++] = g->rs.bonus_total;
    v[k++] = g->lang + 1;   /* 0 は、まだ選んでいない */
    for (int i = 0; i < 3; i++) { v[k++] = g->snd_on[i] ? 2 : 1; v[k++] = g->snd_vol[i] + 1; }   /* 0 は、まだ選んでいない */
}
static int nn_(int x) { return x < 0 ? 0 : x; }   /* 負の値は 0 にする。引数は 1 回だけ評価される */
void game_record_set(Game *g, const int *v) {
    for (int i = 0; i < LV_COUNT; i++) {
        g->rec_best[i] = v[i * 3] < 0 ? 0 : v[i * 3];
        g->rec_rank[i] = v[i * 3 + 1] < 0 ? 0 : v[i * 3 + 1] > 3 ? 3 : v[i * 3 + 1];
        g->rec_clear[i] = v[i * 3 + 2] < 0 ? 0 : v[i * 3 + 2];
    }
    g->rec_starts = v[LV_COUNT * 3] < 0 ? 0 : v[LV_COUNT * 3];
    g->rec_daily_ymd = v[LV_COUNT * 3 + 1] < 0 ? 0 : v[LV_COUNT * 3 + 1];
    g->rec_daily_best = v[LV_COUNT * 3 + 2] < 0 ? 0 : v[LV_COUNT * 3 + 2];
    int k = RECORD_N_OLD;
    for (int i = 0; i < LV_COUNT; i++) { g->rs.lose[i] = nn_(v[k]); g->rs.dbest[i] = nn_(v[k + 1]); g->rs.dsum[i] = nn_(v[k + 2]); k += 3; }
    for (int i = 0; i < 5; i++) g->rs.medal[i] = nn_(v[k++]);
    g->rs.kills = nn_(v[k]); g->rs.warbirds = nn_(v[k + 1]); g->rs.saved = nn_(v[k + 2]); g->rs.streak = nn_(v[k + 3]); g->rs.sbest = nn_(v[k + 4]);
    g->rs.bonus_done = nn_(v[k + 5]); g->rs.bonus_total = nn_(v[k + 6]);
    if (v[k + 7] > 0) g->lang = v[k + 7] - 1 < LANG_COUNT ? v[k + 7] - 1 : LANG_EN;
    for (int i = 0; i < 3; i++) {
        int on = v[k + 8 + i * 2], vol = v[k + 9 + i * 2];
        if (on > 0) g->snd_on[i] = on == 2;
        if (vol > 0) g->snd_vol[i] = vol - 1 > 10 ? 10 : vol - 1;
    }
}
void game_set_today(Game *g, int ymd) { g->today = ymd; }
/* 毎日の銀河の番号。同じ日は、誰が遊んでも同じ */
int game_daily_id(int ymd);
static int daily_id(int ymd) { return game_daily_id(ymd); }
int game_daily_id(int ymd) {
    unsigned h = (unsigned)ymd;   /* 日付の並びの規則性を崩すため、MurmurHash3 の最終混ぜを通す */
    h ^= h >> 16; h *= 0x85ebca6bu; h ^= h >> 13; h *= 0xc2b2ae35u; h ^= h >> 16;
    return 1 + (int)(h % 9999u);
}
/* いま、それぞれの勲章を狙える状態か(終了時の条件を、途中の値で見たもの) */
static int medal_mask(const Game *g) {
    return (g->days >= 10 ? MD_SWIFT : 0) | (g->wrecks == 0 ? MD_UNBROKEN : 0) |
           (g->saved >= 1 && g->bases_lost == 0 ? MD_GUARD : 0) | (g->min_hull >= 50 ? MD_IRON : 0) |
           (g->energy >= 150 ? MD_FRUGAL : 0);
}
static void sfx(Game *g, int id);
static const char *const MEDAL_NAME[5] = {"SWIFT", "UNBROKEN", "BASE GUARD", "IRON HULL", "FRUGAL"};

/* 狙える状態が変わったら知らせる。BASE GUARD は取れそうになったとき、UNBROKEN / IRON HULL / BASE GUARD は逃したときだけ知らせる */
static void medal_update(Game *g) {
    int now = medal_mask(g), gained = now & ~g->medal_live, lost = g->medal_live & ~now;
    g->medal_live = now;
    if (g->tut) return;
    char m[160];
    if (lost & (MD_UNBROKEN | MD_IRON | MD_GUARD)) {
        int i = (lost & MD_UNBROKEN) ? 1 : (lost & MD_IRON) ? 3 : 2;
        snprintf(m, sizeof m, T("MEDAL LOST: %s"), T(MEDAL_NAME[i]));
        snprintf(g->toast, sizeof g->toast, "%s", m); g->toast_t = 110; g->toast_bad = 1;
        sfx(g, SFX_ERROR);
    } else if (gained & MD_GUARD) {
        snprintf(g->toast, sizeof g->toast, T("MEDAL ON TRACK: %s"), T(MEDAL_NAME[2])); g->toast_t = 130; g->toast_bad = 0;
        sfx(g, SFX_MEDAL);
    }
}

/* 勝ったとき、点数・ランク・勲章を決めて、ベストなら記録する */
static void finish_win(Game *g) {
    if (g->tut) return;
    g->score = game_score(g); g->rank = game_rank_of(raw_score(g), g->lvl);
    g->medals = (g->days >= 10 ? MD_SWIFT : 0) | (g->wrecks == 0 ? MD_UNBROKEN : 0) |
                (g->saved >= 1 && g->bases_lost == 0 ? MD_GUARD : 0) | (g->min_hull >= 50 ? MD_IRON : 0) |
                (g->energy >= 150 ? MD_FRUGAL : 0);
    if (g->demo || g->autop) return;   /* 自動で遊んだ分は記録しない */
    g->rec_clear[g->lvl]++;
    g->rs.dsum[g->lvl] += g->days;
    if (g->days > g->rs.dbest[g->lvl]) g->rs.dbest[g->lvl] = g->days;
    for (int m = 0; m < 5; m++) g->rs.medal[m] += (g->medals >> m) & 1;
    g->rs.streak++;
    if (g->rs.streak > g->rs.sbest) g->rs.sbest = g->rs.streak;
    g->rs.kills += g->kills; g->rs.warbirds += g->boss_kills; g->rs.saved += g->saved;
    g->rs.bonus_done += g->bonus_done; g->rs.bonus_total += g->bonus_total;
    if (g->daily) {   /* 毎日の銀河は、その日のベストだけを残す */
        if (g->rec_daily_ymd != g->today) { g->rec_daily_ymd = g->today; g->rec_daily_best = 0; }
        if (g->score > g->rec_daily_best) { g->rec_daily_best = g->score; g->new_best = 1; }
    } else if (g->score > g->rec_best[g->lvl]) { g->rec_best[g->lvl] = g->score; g->rec_rank[g->lvl] = g->rank; g->new_best = 1; }
    g->rec_dirty = 1;
}

/* 負けたとき、通算の成績に加える(自動で遊んだ分は入れない) */
static void finish_lose(Game *g) {
    if (g->tut || g->demo || g->autop) return;
    g->rs.lose[g->lvl]++;
    g->rs.streak = 0;
    g->rs.kills += g->kills; g->rs.warbirds += g->boss_kills; g->rs.saved += g->saved;
    g->rs.bonus_done += g->bonus_done; g->rs.bonus_total += g->bonus_total;
    g->rec_dirty = 1;
}

static int enemy_dmg(const Game *g, const Enemy *e, int charge) {
    if (charge) return game_tune.charge_dmg + LV_CHARGE[g->lvl];
    return e->heavy ? game_tune.heavy_dmg + LV_HEAVY[g->lvl] : game_tune.raider_dmg + LV_RAIDER[g->lvl];
}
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
/* 整数のハッシュ(MurmurHash3 の最終段): 星の位置を、かたよりなく散らす */
static unsigned hash32(unsigned h) {
    h ^= h >> 16; h *= 0x85ebca6bu; h ^= h >> 13; h *= 0xc2b2ae35u; h ^= h >> 16;
    return h;
}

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

static void sfx(Game *g, int id) {
    int c = id >= VOX_RED_ALERT ? 2 : 1;   /* 音声か効果音か */
    if (g->mute || g->nsfx >= 8 || !g->snd_on[c] || g->snd_vol[c] == 0) return;
    g->sfx[g->nsfx++] = (unsigned char)id;
}

/* 音声: 立て続けに鳴らさない(重要なものは urgent で割り込む) */
static void vox(Game *g, int id, int urgent) {
    if (g->mute || (g->vox_cd > 0 && !urgent)) return;
    g->vox_cd = 75;
    sfx(g, id);
}

int game_sfx_vol(const Game *g, int id) {
    int c = id >= VOX_RED_ALERT ? 2 : 1;
    return g->snd_on[c] ? g->snd_vol[c] * 10 : 0;
}
int game_music_vol(const Game *g) { return g->snd_on[0] ? g->snd_vol[0] * 7 : 0; }

int game_take_sfx(Game *g) {
    if (g->nsfx == 0) return 0;
    int id = g->sfx[0];
    memmove(g->sfx, g->sfx + 1, (size_t)--g->nsfx);
    return id;
}

const char *game_sfx_name(int id) {
    static const char *const N[SFX_COUNT] = {"", "move", "select", "error", "phaser", "torpedo", "hit", "explode", "enemy_fire",
                                              "shield_hit", "hull_hit", "shield_up", "evade", "warp", "alert", "clear", "win", "lose", "medal", "scan",
                                              "v_red_alert", "v_torpedo", "v_destroyed", "v_shields_up", "v_evade", "v_charging",
                                              "v_hull_critical", "v_low_energy", "v_sector_clear", "v_warping", "v_docking",
                                              "v_complete", "v_failed", "v_base_attack", "v_reinforce", "v_ambush", "v_ally", "v_warbird", "v_lock_on"};
    return id > 0 && id < SFX_COUNT ? N[id] : "";
}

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
static int cost_days(int d) { return 1 + d / 3; }

const char *game_feature_name(int feat) {
    static const char *const N[4] = {"", "NEBULA", "ASTEROIDS", "ION STORM"};
    return feat >= 0 && feat < 4 ? T(N[feat]) : "";
}
/* いま戦っている宙域の特徴 */
static int cur_feat(const Game *g) { return g->cur >= 0 && g->cur < GN * GN ? g->gal_feat[g->cur] : FT_NONE; }
int game_shield_cap(const Game *g) { return cur_feat(g) == FT_STORM ? game_tune.storm_cap : 100; }

/* (cx, cy) とその周りの宙域を調べる。新しく分かった敵の数を返す。
   星雲の中は、スキャンが効かない(入って初めて分かる)。星雲の存在だけは見える。arrive: 自艦のいる宙域は必ず分かる */
static int scan_at(Game *g, int cx, int cy, int arrive) {
    int found = 0;
    for (int dy = -1; dy <= 1; dy++)
        for (int dx = -1; dx <= 1; dx++) {
            int x = cx + dx, y = cy + dy;
            if (x < 0 || y < 0 || x >= GN || y >= GN) continue;
            int i = y * GN + x;
            g->gal_fvis[i] = g->gal_feat[i] != FT_NONE;
            if (g->gal_feat[i] == FT_NEBULA && !(arrive && dx == 0 && dy == 0)) continue;
            if (!g->gal_known[i]) { g->gal_known[i] = 1; found += g->gal_n[i]; }
        }
    return found;
}
static void scan_around(Game *g) { scan_at(g, g->gx, g->gy, 1); }

/* 長距離スキャンのエネルギー: 遠いほど高い */
static int lscan_cost(const Game *g) { return game_tune.lscan_base + game_tune.lscan_per * cheb(g->gx, g->gy, g->cx, g->cy); }

static void enemy_pos(Enemy *e, float t) {
    V3 d = forward(e->ay, e->ap);
    float bob = sinf(t * 0.05f + e->ay * 7) * 1.2f;
    e->p = add(mul(d, e->rng), v3(0, bob, 0));
}

static void enemy_phase(Game *g);
static void check_time(Game *g);
static void start_battle(Game *g, int idx);

static void spawn_raider(Game *g) {
    for (int i = 0; i < MAX_EN; i++) {
        Enemy *e = &g->en[i];
        if (e->alive) continue;
        memset(e, 0, sizeof *e);
        e->ay = frs(g) * 0.7f; e->ap = frs(g) * 0.1f; e->rng = e->goal = 105;
        e->hp = e->maxhp = enemy_hp(g, game_tune.raider_hp); e->alive = 1; e->dir = (rnd(g) & 1) ? 1 : -1;
        e->var = (g->cur + g->turn) % 3;
        enemy_pos(e, (float)g->tick);
        sfx(g, SFX_ALERT);
        say(g, T("WARBIRD CALLS REINFORCEMENTS!"), 100);
        return;
    }
}

/* ---------- 通信の断片(物語) ----------
   敵の艦隊は、侵略者ではなく、帰る場所を探していた。制圧のたびに、傍受した記録が少しずつ明かす。 */
enum { SY_NONE, SY_LOG1, SY_LOG2, SY_LOG3, SY_LOG4, SY_LOG5, SY_LOG6, SY_BASE1, SY_BASE2, SY_BOSS, SY_COUNT };
const char *game_story_text(int id) {
    static const char *const TXT[SY_COUNT] = {
        "",
        "INTERCEPTED: RAIDER LOG 114|ONE PATROL SHIP IS HUNTING US.|THE FLAGSHIP SAYS: KEEP MOVING.",
        "INTERCEPTED: RAIDER LOG 131|WE LOST A SQUADRON TO THAT PATROL.|THE WARBIRD ORDERS THE FLEET TO SPLIT.",
        "INTERCEPTED: RAIDER LOG 147|THE STARBASES FEED THE PATROL.|BURN THEM AND IT STARVES.",
        "INTERCEPTED: RAIDER LOG 162|THE NEBULAE HIDE US, BUT NOT FOREVER.|THE PATROL KNOWS HOW TO LOOK.",
        "INTERCEPTED: RAIDER LOG 170|ONLY THE WARBIRD STILL BELIEVES WE WIN.|THE REST OF US WANT TO GO HOME.",
        "INTERCEPTED: RAIDER LOG 188|OUR HOME STAR IS GONE. WE CAME HERE|FOR FUEL, NOT FOR CONQUEST.",
        "STARBASE: THANK YOU, PATROL.|THE SIEGE IS BROKEN. WE RESTOCKED|THE SHELVES AND LOADED TORPEDOES.",
        "STARBASE: THE RAIDERS WENT QUIET.|THEY HAD NO SUPPLIES EITHER.|THEY WERE NEVER BUILT FOR WAR.",
        "FLAGSHIP: THE LAST CALL OF THE WARBIRD|WE ONLY WANTED A NEW HOME.|NOBODY ANSWERED OUR HAILS.",
    };
    return id > 0 && id < SY_COUNT ? T(TXT[id]) : "";
}
static const char *epilogue(const Game *g) {
    static const char *const E[4] = {
        "THE RAIDERS ARE GONE. THE COST WAS HIGH.",
        "THE GALAXY IS QUIET AGAIN.",
        "THE PATROL IS HONORED ACROSS THE GALAXY.",
        "A LEGEND. EVEN THE RAIDERS WOULD SALUTE.",
    };
    return T(E[g->rank < 0 ? 0 : g->rank > 3 ? 3 : g->rank]);
}

/* ---------- 戦闘の挑戦(ボーナス) ---------- */
/* 宙域ごとに 1 つ。銀河の番号と宙域で決まるので、やり直しても同じ */
static void challenge_setup(Game *g, int idx) {
    g->ch_state = CS_OFF;
    if (g->tut) return;
    int n = game_enemies_left(g);
    if (n <= 0) return;
    g->ch_kind = 1 + (g->gal_id + idx * 5) % (CH_KINDS - 1);
    switch (g->ch_kind) {
    case CH_QUICK: g->ch_val = g->gal_heavy[idx] ? 6 : n; break;       /* 1 隻につき 1 コマンド(旗艦の宙域は 6) */
    case CH_THRIFTY: g->ch_val = 15 + 20 * n; break;                    /* 使ってよいエネルギー */
    default: g->ch_val = 0; break;
    }
    if (g->ch_kind == CH_TORPONLY && g->torps < n) g->ch_kind = CH_QUICK, g->ch_val = g->gal_heavy[idx] ? 6 : n;   /* 魚雷が足りなければ、別の挑戦に */
    g->ch_state = CS_ACTIVE;
    g->ch_turn0 = g->turn; g->ch_hull0 = g->hull; g->ch_shield0 = g->shield; g->ch_pha = 0; g->ch_en0 = g->energy;
    g->bonus_total++;
}
/* 条件を破ったら、失敗にする(毎フレーム見る) */
static void challenge_watch(Game *g) {
    if (g->ch_state != CS_ACTIVE) return;
    int bad = 0;
    switch (g->ch_kind) {
    case CH_QUICK: bad = g->turn - g->ch_turn0 + 1 > g->ch_val; break;
    case CH_UNHURT: bad = g->hull < g->ch_hull0 || g->shield < g->ch_shield0; break;   /* シールドの被害も数える */
    case CH_TORPONLY: bad = g->ch_pha > 0; break;
    case CH_THRIFTY: bad = g->ch_en0 - g->energy > g->ch_val; break;
    }
    if (bad) g->ch_state = CS_FAILED;
}
/* 宙域を制圧した: 条件を守っていれば成功 */
static void challenge_finish(Game *g) {
    challenge_watch(g);
    if (g->ch_state != CS_ACTIVE) return;
    g->ch_state = CS_DONE;
    g->bonus_done++;
    char m[160];
    snprintf(m, sizeof m, T("BONUS CLEARED +%d"), game_tune.bonus_pts);
    snprintf(g->toast, sizeof g->toast, "%s", m); g->toast_t = 110; g->toast_bad = 0;
    sfx(g, SFX_MEDAL);
}
static void challenge_text(const Game *g, char *out, size_t n) {
    switch (g->ch_kind) {
    case CH_QUICK: snprintf(out, n, g->ch_val == 1 ? T("BONUS: 1 TURN") : T("BONUS: %d TURNS"), g->ch_val); break;
    case CH_UNHURT: snprintf(out, n, "%s", T("BONUS: NO DAMAGE")); break;
    case CH_TORPONLY: snprintf(out, n, "%s", T("BONUS: TORPS ONLY")); break;
    case CH_THRIFTY: snprintf(out, n, T("BONUS: UNDER %d NRG"), g->ch_val); break;
    default: out[0] = 0;
    }
}

static void start_battle(Game *g, int idx) {
    g->cur = idx;
    int n = g->gal_n[idx], heavy = g->gal_heavy[idx];
    g->diff = heavy ? 2 : n >= 2 ? 1 : 0;
    g->pcol = (idx * 7 + 3) % 3;
    g->pos = v3(0, 0, 0);
    g->yaw = 0; g->pitch = 0;
    g->tor_t = 0; g->tor_ghost.alive = 0;
    memset(g->en, 0, sizeof g->en);
    memset(g->bolt, 0, sizeof g->bolt);
    memset(g->part, 0, sizeof g->part);
    if (g->gal_feat[idx] == FT_STORM && g->shield > game_tune.storm_cap) g->shield = game_tune.storm_cap;   /* イオン嵐: シールドが削られる */
    if (n > MAX_EN) n = MAX_EN;
    for (int i = 0; i < n; i++) {
        Enemy *e = &g->en[i];
        int is_heavy = heavy && i == n - 1;
        e->ay = (i - (n - 1) * 0.5f) * 0.42f + frs(g) * 0.06f;
        e->ap = frs(g) * 0.10f;
        e->rng = e->goal = 74 + frnd(g) * 24;
        e->heavy = is_heavy;
        e->hp = e->maxhp = enemy_hp(g, is_heavy ? game_tune.heavy_hp : game_tune.raider_hp);
        if (g->tut) e->hp = e->maxhp = 120;   /* チュートリアルでは簡単に倒れない */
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
    g->ai_len = 0; g->ai_pos = 0; g->ai_wait = 75;
    if (g->tut) g->shield = 50;   /* 「SHD でシールドを上げる」を体験できるように */
    g->last_hit = g->tick;
    g->state = ST_PLAY;
    g->clear_said = 0; g->vox_hull = 0;
    sfx(g, SFX_ALERT);
    vox(g, g->ambush ? VOX_AMBUSH : VOX_RED_ALERT, 1);
    char m[160];
    if (heavy) snprintf(m, sizeof m, T("WARBIRD AHEAD"));
    else snprintf(m, sizeof m, T("%d RAIDER%s AHEAD"), n, (n > 1 && lang_get() != LANG_JA) ? "S" : "");
    say(g, m, 150);
    if (g->ambush) {   /* 調べていない宙域への突入や罠: 敵が先に撃つ */
        g->ambush = 0;
        enemy_phase(g);
        say(g, T("AMBUSH! ENEMIES FIRE FIRST"), 130);
    }
    challenge_setup(g, idx);   /* 奇襲のあとの状態を基準にする */
}

static void check_time(Game *g) {
    if (g->days <= 0 && game_enemies_total(g) > 0) g->state = ST_LOSE;
}

/* ---------- 日々の出来事・補給・イベント ---------- */
static int siege_count(const Game *g) {
    int n = 0;
    for (int i = 0; i < GN * GN; i++) n += g->gal_siege[i] ? 1 : 0;
    return n;
}

/* 敵が基地を襲う: 近くの敵の群れから 2 隻が、基地の宙域へ向かう */
static void start_siege(Game *g) {
    int cand_b[GN * GN], cand_s[GN * GN], nc = 0;
    int here = g->gy * GN + g->gx;
    for (int b = 0; b < GN * GN; b++) {
        if (!g->gal_base[b] || b == here || g->gal_siege[b]) continue;
        for (int s2 = 0; s2 < GN * GN; s2++) {
            if (g->gal_n[s2] == 0 || g->gal_heavy[s2] || s2 == b || g->gal_base[s2]) continue;
            if (cheb(b % GN, b / GN, s2 % GN, s2 / GN) <= 2) { cand_b[nc] = b; cand_s[nc] = s2; nc++; break; }
        }
    }
    if (!nc) return;
    int k = (int)(rnd(g) % (unsigned)nc), b = cand_b[k], src = cand_s[k];
    int move = g->gal_n[src] < 2 ? g->gal_n[src] : 2;
    g->gal_n[src] = (unsigned char)(g->gal_n[src] - move);
    g->gal_n[b] = (unsigned char)(g->gal_n[b] + move);
    g->gal_siege[b] = (unsigned char)game_tune.siege_days;
    g->gal_known[b] = 1;
    char m[160];
    snprintf(m, sizeof m, T("BASE %c%d UNDER ATTACK! %d DAYS"), 'A' + b % GN, b / GN + 1, game_tune.siege_days);
    say(g, m, 160);
    sfx(g, SFX_ALERT);
    vox(g, VOX_BASE_ATTACK, 1);
}

static void reinforce(Game *g) {
    int cand[GN * GN], nc = 0;
    for (int i = 0; i < GN * GN; i++)
        if (g->gal_n[i] > 0 && g->gal_n[i] < 5 && !g->gal_siege[i]) cand[nc++] = i;
    if (!nc) return;
    int i = cand[rnd(g) % (unsigned)nc];
    g->gal_n[i]++;
    char m[160];
    if (g->gal_known[i]) snprintf(m, sizeof m, T("ENEMY REINFORCEMENTS AT %c%d"), 'A' + i % GN, i / GN + 1);
    else snprintf(m, sizeof m, T("ENEMY REINFORCEMENTS DETECTED"));
    say(g, m, 140);
    sfx(g, SFX_ALERT);
    vox(g, VOX_REINFORCE, 0);
}

/* 日数を進める。本番だけ、基地の包囲の期限と、敵の増援が動く */
static void day_pass(Game *g, int n) {
    for (int k = 0; k < n; k++) {
        g->days--;
        if (g->tut) continue;
        int elapsed = game_start_days(g) - g->days;
        for (int i = 0; i < GN * GN; i++)
            if (g->gal_siege[i] && --g->gal_siege[i] == 0) {
                g->gal_base[i] = 0; g->gal_stock[i] = 0; g->bases_lost++;
                char m[160];
                snprintf(m, sizeof m, T("BASE %c%d WAS DESTROYED"), 'A' + i % GN, i / GN + 1);
                say(g, m, 160);
                sfx(g, SFX_HULL_HIT);
            }
        if (elapsed >= 4 && !siege_count(g) && game_enemies_total(g) > 0 && (int)(rnd(g) % 100) < game_tune.siege_pct + LV_SIEGE_PLUS[g->lvl]) start_siege(g);
        if (elapsed % (game_tune.reinforce_every - LV_REINF_MINUS[g->lvl]) == 0 && game_enemies_total(g) > 0) reinforce(g);
    }
}

/* 基地での補給。在庫がなければ修理だけ */
static void resupply(Game *g, int idx) {
    int need = g->energy < MAX_ENERGY || g->hull < 100 || g->torps < max_torps(g) || g->shield < 100;
    char m[160];
    if (!need) { say(g, T("ALL SYSTEMS ARE FULL"), 60); return; }
    if (g->gal_stock[idx] > 0) {
        g->gal_stock[idx]--; g->refills++;
        g->energy = MAX_ENERGY; g->hull = 100; g->shield = 100; g->torps = max_torps(g);
        snprintf(m, sizeof m, T("RESUPPLIED. BASE STOCK LEFT %d"), g->gal_stock[idx]);
        vox(g, VOX_DOCKING, 0);
    } else {
        g->hull = g->hull + 30 > 100 ? 100 : g->hull + 30;
        g->shield = 100;
        snprintf(m, sizeof m, T("BASE IS EMPTY. REPAIRS ONLY"));
    }
    sfx(g, SFX_SHIELD_UP);
    say(g, m, 110);
}

static const char *const EV_TEXT[4] = {
    "DISTRESS CALL! A FREIGHTER NEEDS HELP|HELP? COSTS 1 DAY. IT MAY BE A TRAP|4: YES    5: NO",
    "A DRIFTING WRECK|SALVAGE? COSTS 1 DAY. IT MAY BE TRAPPED|4: YES    5: NO",
    "A TRADER: 2 TORPEDOES FOR 60 ENERGY|DO YOU TAKE THE DEAL?|4: YES    5: NO",
    "A SPY SELLS INTEL FOR 20 ENERGY|IT REVEALS THE SECTORS AROUND YOU|4: YES    5: NO",
};

static void maybe_event(Game *g, int idx) {
    if (g->tut || g->gal_event[idx] || (int)(rnd(g) % 100) >= (g->arrive_unknown ? game_tune.event_unknown_pct : game_tune.event_known_pct)) return;
    g->gal_event[idx] = 1;
    g->ev_kind = (int)(rnd(g) % 4);
    g->state = ST_EVENT;
    sfx(g, SFX_ALERT);
}

static void event_resolve(Game *g, int yes) {
    int idx = g->cur;
    g->state = ST_MAP; g->cx = g->gx; g->cy = g->gy;
    if (!yes) { say(g, T("YOU MOVE ON"), 60); return; }
    char m[160];
    switch (g->ev_kind) {
    case 0:
        day_pass(g, 1);
        if ((int)(rnd(g) % 100) < 70) {
            g->energy = g->energy + 60 > MAX_ENERGY ? MAX_ENERGY : g->energy + 60;
            if (g->torps < max_torps(g)) g->torps++;
            say(g, T("GRATEFUL CREW. +60 ENERGY +1 TORP"), 120);
            sfx(g, SFX_CLEAR);
        } else {   /* 罠: 敵の待ち伏せ */
            g->gal_n[idx] = 2; g->ambush = 1;
            start_battle(g, idx);
        }
        break;
    case 1:
        day_pass(g, 1);
        if ((int)(rnd(g) % 100) < 65) {
            g->energy = g->energy + 40 > MAX_ENERGY ? MAX_ENERGY : g->energy + 40;
            g->torps = g->torps + 2 > max_torps(g) ? max_torps(g) : g->torps + 2;
            say(g, T("SALVAGED. +40 ENERGY +2 TORPS"), 120);
            sfx(g, SFX_CLEAR);
        } else {
            g->hull = g->hull - 15 < 10 ? 10 : g->hull - 15;
            say(g, T("TRAP! THE WRECK EXPLODES. HULL -15"), 120);
            sfx(g, SFX_HULL_HIT);
        }
        break;
    case 2:
        if (g->energy >= 60 && g->torps < max_torps(g)) {
            g->energy -= 60;
            g->torps = g->torps + 2 > max_torps(g) ? max_torps(g) : g->torps + 2;
            say(g, T("DEAL. +2 TORPEDOES, -60 ENERGY"), 100);
            sfx(g, SFX_SELECT);
        } else say(g, g->torps >= max_torps(g) ? T("NO ROOM FOR TORPEDOES") : T("NO DEAL. NEED 60 ENERGY"), 90);
        break;
    default:
        if (g->energy >= 20) {
            g->energy -= 20;
            for (int dy = -2; dy <= 2; dy++)
                for (int dx = -2; dx <= 2; dx++) {
                    int x = g->gx + dx, y = g->gy + dy;
                    if (x >= 0 && y >= 0 && x < GN && y < GN) g->gal_known[y * GN + x] = 1;
                }
            snprintf(m, sizeof m, T("INTEL RECEIVED. NEARBY SECTORS SCANNED"));
            say(g, m, 110);
            sfx(g, SFX_SELECT);
        } else say(g, T("NO DEAL. NEED 20 ENERGY"), 90);
        break;
    }
    check_time(g);
}

void game_init(Game *g, unsigned seed) {
    Game keep = *g;   /* 音の設定、難易度、記録はタイトルに戻っても残す */
    memset(g, 0, sizeof *g);
    g->mute = keep.mute; g->lang = keep.lang; g->lvl = keep.lvl_set ? keep.lvl : LV_EASY; g->lvl_set = 1;   /* 初めは EASY */
    snd_keep(g, &keep);
    memcpy(g->rec_best, keep.rec_best, sizeof g->rec_best);
    memcpy(g->rec_rank, keep.rec_rank, sizeof g->rec_rank);
    memcpy(g->rec_clear, keep.rec_clear, sizeof g->rec_clear);
    g->rec_dirty = keep.rec_dirty; g->rs = keep.rs;
    g->next_gal = keep.next_gal;
    g->can_continue = keep.can_continue; g->cont_days = keep.cont_days; g->cont_enemies = keep.cont_enemies; g->cont_lvl = keep.cont_lvl;
    g->today = keep.today; g->rec_starts = keep.rec_starts;
    g->rec_daily_ymd = keep.rec_daily_ymd; g->rec_daily_best = keep.rec_daily_best;
    g->rng = seed ? seed : 1;
    g->state = ST_TITLE;
    g->speed = 2; g->assist = 1; g->hull = 100;
    for (int i = 0; i < N_STARS_BASE; i++) g->star[i] = norm(v3(frs(g), frs(g), frs(g)));   /* 銀河の乱数の流れを変えないため、最初の分だけ乱数から */
    for (int i = N_STARS_BASE; i < N_STARS; i++) {   /* 増やした分は、ハッシュで決める(銀河の配置に影響しない) */
        unsigned a = hash32((unsigned)i * 3u + 5u), b = hash32((unsigned)i * 3u + 6u), c = hash32((unsigned)i * 3u + 7u);
        g->star[i] = norm(v3((float)(a & 0xffffu) / 32768.0f - 1.0f, (float)(b & 0xffffu) / 32768.0f - 1.0f, (float)(c & 0xffffu) / 32768.0f - 1.0f));
    }
    g->planet_dir = forward(0.8f, 0.12f);
    g->planet_r = 150;
}

void game_new(Game *g) {
    /* 銀河の配置は番号だけで決まる。同じ番号なら同じ銀河で、やり直せる */
    int id = g->next_gal > 0 ? g->next_gal : 1 + (int)(rnd(g) % 9999);
    unsigned run_rng = g->rng;
    g->next_gal = 0; g->gal_id = id;
    g->rng = (unsigned)id * 2654435761u + 12345u;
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
    for (int placed = 0; placed < 3;) {   /* 乱数の流れを変えないため、3 か所は常に決め、難易度で多い分を消す */
        int i = (int)(rnd(g) % (GN * GN));
        if (g->gal_n[i] || g->gal_base[i]) continue;
        g->gal_base[i] = 1;
        if (placed >= LV_BASES[g->lvl]) g->gal_base[i] = 2;
        placed++;
    }
    for (int i = 0; i < GN * GN; i++) if (g->gal_base[i] == 2) g->gal_base[i] = 0;
    memset(g->gal_feat, 0, sizeof g->gal_feat); memset(g->gal_fvis, 0, sizeof g->gal_fvis);
    for (int i = 0; i < GN * GN; i++) {   /* 宙域の特徴: 基地と出発点にはない。番号が同じなら、同じ配置 */
        int roll = (int)(rnd(g) % 100), kind = 1 + (int)(rnd(g) % 3);
        if (i != start && !g->gal_base[i] && roll < game_tune.feat_pct && ((game_tune.feat_mask >> (kind - 1)) & 1)) g->gal_feat[i] = (unsigned char)kind;
    }
    memset(g->gal_stock, 0, sizeof g->gal_stock);
    memset(g->gal_siege, 0, sizeof g->gal_siege);
    memset(g->gal_event, 0, sizeof g->gal_event);
    for (int i = 0; i < GN * GN; i++) if (g->gal_base[i]) g->gal_stock[i] = (unsigned char)((i == start) ? game_tune.stock_start : game_tune.stock_base);
    g->ally_left = 2;
    g->days = game_start_days(g); g->energy = MAX_ENERGY; g->hull = 100; g->shield = 100; g->torps = 6;
    g->cx = g->gx; g->cy = g->gy; g->cur = start;
    g->kills = 0;
    g->wrecks = g->saved = g->bases_lost = g->refills = g->boss_kills = 0; g->bonus_done = g->bonus_total = 0; g->ch_state = CS_OFF; g->story_id = g->story_pend = g->story_t = g->sec_cleared = g->story_boss_seen = 0; g->min_hull = 100; g->boss_t = 0;
    g->score = g->rank = g->medals = g->new_best = 0;
    g->toast_t = 0; g->upg = 0; g->ref_sel = 0;
    g->rng = run_rng * 1664525u + 1013904223u;   /* 以後の戦闘やイベントは、遊びごとに変わる */
    scan_around(g);
    g->medal_live = medal_mask(g);
    g->state = ST_MAP;
    say(g, T("PICK A SECTOR. ENTER TO WARP"), 150);
}

int game_enemies_left(const Game *g) {
    int n = 0;
    for (int i = 0; i < MAX_EN; i++) n += g->en[i].alive;
    return n;
}

/* ---------- 更新 ---------- */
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
    g->tor_t = 0; g->tor_ghost.alive = 0;
    memset(g->en, 0, sizeof g->en);   /* 離れた戦闘の敵艦や弾が、次のワープの画面に残らないように */
    memset(g->bolt, 0, sizeof g->bolt);
}

/* シールドが先に減り、足りない分が船体に通る */
static void hurt(Game *g, int dmg) {
    g->last_hit = g->tick;
    int ab = shield_absorb(g), cap = g->shield * ab / 10;   /* いまのシールドが受けきれる威力 */
    if (cap >= dmg) g->shield -= (dmg * 10 + ab - 1) / ab;
    else { g->hull -= (dmg - cap) * ((g->upg & UP_ARMOR) ? 75 : 100) / 100; g->shield = 0; }
    if (g->shield < 0) g->shield = 0;
    if (g->hull < 0) g->hull = 0;
    if (g->tut && g->hull < 40) g->hull = 40;
    if (g->hull < g->min_hull) g->min_hull = g->hull;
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

#define TOR_FLY 16   /* 魚雷が的に届くまでの tick 数 */
#define TOR_PAST 10   /* 外れた魚雷が、的を過ぎてから消えるまでの tick 数 */

/* 魚雷が着く: 爆発、効果音、知らせの文は、ここで出す */
static void tor_land(Game *g) {
    int left = g->tor_t;
    g->tor_t = 0;
    g->beam_x = g->tor_sx; g->beam_y = g->tor_sy;
    if (g->tor_hit) {
        g->beam_t = 12; g->beam_kind = 1;
        if (g->en[g->tor_idx].alive) g->en[g->tor_idx].flash = 6;
        if (g->tor_kill) {
            sfx(g, SFX_EXPLODE);
            if (g->tor_heavy) { g->boss_t = 100; vox(g, VOX_WARBIRD, 1); }
            else vox(g, VOX_DESTROYED, 0);
            burst(g, g->tor_to, g->tor_heavy ? 60 : 30, RGB(255, 220, 90), RGB(255, 90, 40));
        } else { sfx(g, SFX_HIT); burst(g, g->tor_to, 6, RGB(255, 255, 160), RGB(255, 160, 60)); }
        say(g, g->tor_msg, 90);
    } else if (left > TOR_PAST) say(g, T("TORPEDO MISSED"), 70);   /* 外れは、的を過ぎた時に知らせ済み */
    g->tor_ghost.alive = 0;
}

static void apply_hit(Game *g, int idx, int dmg, int kind) {
    Enemy *e = &g->en[idx];
    if (g->tor_t > 0) tor_land(g);   /* 前の魚雷が飛んでいるなら、先に着かせる */
    e->hp -= dmg;
    Cam c = make_cam(g);
    float sx, sy;
    int vis = project(to_cam(&c, e->p), &sx, &sy);
    char m[160];
    if (e->hp <= 0) {
        g->kills++;
        snprintf(m, sizeof m, e->heavy ? T("WARBIRD %d DESTROYED") : T("RAIDER %d DESTROYED"), idx + 1);
        if (e->heavy) g->boss_kills++;
    } else snprintf(m, sizeof m, T("HIT %d FOR %d. HP LEFT %d"), idx + 1, dmg, e->hp);
    if (kind == 1) {   /* 魚雷: 勝敗は決まるが、画面の上では飛んでから着く */
        g->tor_t = TOR_FLY; g->tor_hit = 1; g->tor_idx = idx;
        g->tor_kill = e->hp <= 0; g->tor_heavy = e->heavy;
        g->tor_to = e->p; g->tor_sx = vis ? sx : CX; g->tor_sy = vis ? sy : 40;
        snprintf(g->tor_msg, sizeof g->tor_msg, "%s", m);
        g->tor_ghost = *e;   /* 倒した敵は、着くまで描いておく */
        g->tor_ghost.alive = g->tor_kill;
        if (g->tor_kill) e->alive = 0;
        return;
    }
    e->flash = 6;
    if (vis) { g->beam_x = sx; g->beam_y = sy; }
    g->beam_t = 12; g->beam_kind = kind;
    burst(g, e->p, 6, RGB(255, 255, 160), RGB(255, 160, 60));
    if (e->hp <= 0) {
        e->alive = 0;
        sfx(g, SFX_EXPLODE);
        if (e->heavy) { g->boss_t = 100; vox(g, VOX_WARBIRD, 1); }
        else vox(g, VOX_DESTROYED, 0);
        burst(g, e->p, e->heavy ? 60 : 30, RGB(255, 220, 90), RGB(255, 90, 40));
    } else sfx(g, SFX_HIT);
    say(g, m, 90);
}

/* 魚雷が外れたとき: 的の横を飛び過ぎる */
static void tor_miss(Game *g, int idx) {
    if (g->tor_t > 0) tor_land(g);
    Cam c = make_cam(g);
    float sx, sy;
    int vis = project(to_cam(&c, g->en[idx].p), &sx, &sy);
    g->tor_t = TOR_FLY + TOR_PAST; g->tor_hit = 0; g->tor_idx = idx; g->tor_kill = 0; g->tor_heavy = 0;
    g->tor_sx = (vis ? sx : CX) + ((idx & 1) ? 34 : -34); g->tor_sy = (vis ? sy : 40) - 8;
    g->tor_ghost.alive = 0;
}

/* force: -1 なら通常の命中判定、0 なら必ず外れ、1 なら必ず当たる(狙い撃ち) */
static void enemy_fire_ex(Game *g, Enemy *e, int dmg, int force) {
    int far = e->rng > 72;   /* 遠い敵の弾は、当たりにくい */
    int chance = far ? (g->evading ? game_tune.hit_far_evade : game_tune.hit_far) : (g->evading ? game_tune.hit_near_evade : game_tune.hit_near);
    if (cur_feat(g) == FT_ASTEROID) chance = chance > game_tune.ast_hit_pen + 5 ? chance - game_tune.ast_hit_pen : 5;   /* 岩にさえぎられる */
    int hit = force >= 0 ? force : (int)(rnd(g) % 100) < chance;
    sfx(g, SFX_ENEMY_FIRE);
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
static void enemy_fire(Game *g, Enemy *e, int dmg) { enemy_fire_ex(g, e, dmg, -1); }

static void ally_arrives(Game *g) {
    int best = -1;
    for (int i = 0; i < MAX_EN; i++)
        if (g->en[i].alive && !g->en[i].heavy && (best < 0 || g->en[i].hp < g->en[best].hp)) best = i;
    g->hull = g->hull + 15 > 100 ? 100 : g->hull + 15;
    g->shield = g->shield + 25 > 100 ? 100 : g->shield + 25;
    char m[160];
    if (best >= 0) {
        Enemy *e = &g->en[best];
        e->alive = 0; g->kills++;
        burst(g, e->p, 30, RGB(255, 220, 90), RGB(255, 90, 40));
        sfx(g, SFX_EXPLODE);
        snprintf(m, sizeof m, T("ALLIED PATROL ARRIVES! RAIDER %d DOWN"), best + 1);
    } else {
        for (int i = 0; i < MAX_EN; i++) if (g->en[i].alive) { g->en[i].hp -= 40; g->en[i].flash = 6; break; }
        snprintf(m, sizeof m, T("ALLIED PATROL ARRIVES! WARBIRD HIT"));
    }
    say(g, m, 140);
    sfx(g, SFX_CLEAR);
    vox(g, VOX_ALLY, 1);
}

/* 敵の番: 遠ければ近づく。ボスは「溜め」を挟んで強く撃つ */
static void enemy_phase(Game *g) {
    g->bphase = 1; g->anim_t = 50;
    if (!g->tut && g->ally_left > 0 && g->hull < 40 && (int)(rnd(g) % 100) < 40) { g->ally_left--; ally_arrives(g); }
    if (!g->tut && g->turn == 5)
        for (int i = 0; i < MAX_EN; i++)
            if (g->en[i].alive && g->en[i].heavy) { spawn_raider(g); break; }
    for (int i = 0; i < MAX_EN; i++) {
        Enemy *e = &g->en[i];
        if (!e->alive) continue;
        if (g->tut > 0 && g->tut < 11) { if (e->rng > 72) e->goal = e->rng - 24; continue; }
        if (!e->heavy && e->var == 2 && !e->chg && game_tune.medic_heal > 0) {   /* 紺色の衛生艦: 傷ついた味方がいれば、撃たずに修理する */
            int best = -1;
            for (int j = 0; j < MAX_EN; j++) {
                const Enemy *o = &g->en[j];
                if (j == i || !o->alive || o->heavy || o->hp >= o->maxhp) continue;
                if (best < 0 || o->hp * 100 / o->maxhp < g->en[best].hp * 100 / g->en[best].maxhp) best = j;
            }
            if (best >= 0) {
                Enemy *o = &g->en[best];
                o->hp = o->hp + game_tune.medic_heal > o->maxhp ? o->maxhp : o->hp + game_tune.medic_heal;
                burst(g, o->p, 10, RGB(120, 255, 170), RGB(255, 255, 255));
                sfx(g, SFX_SHIELD_UP);
                char mm[160];
                snprintf(mm, sizeof mm, T("MEDIC %d REPAIRS %d"), i + 1, best + 1);
                say(g, mm, 90);
                continue;
            }
        }
        if (e->chg == 2) {   /* ストライカーの狙い撃ち: 回避すれば当たらない。回避しなければ必ず当たる */
            enemy_fire_ex(g, e, enemy_dmg(g, e, 0) * game_tune.lock_x10 / 10, g->evading ? 0 : 1);
            if (g->evading) { sfx(g, SFX_EVADE); say(g, T("LOCK-ON EVADED!"), 70); }
            e->chg = 0;
        }
        else if (e->chg) { enemy_fire(g, e, enemy_dmg(g, e, 1)); e->chg = 0; }
        else if (!e->heavy && e->var == 1 && e->lk >= game_tune.lock_after) {   /* えんじ色の敵は、3 ターンに 1 回、狙いを定める */
            e->chg = 2; e->lk = 0;
            sfx(g, SFX_ALERT); vox(g, VOX_LOCK_ON, 1);
            char lm[160];
            snprintf(lm, sizeof lm, T("STRIKER %d LOCKING ON! EVADE"), (int)(e - g->en) + 1);
            say(g, lm, 100);
        }
        else if (e->rng > 72) { e->goal = e->rng - 24; enemy_fire(g, e, enemy_dmg(g, e, 0)); e->lk++; }   /* 近づきながら、遠くからも撃つ */
        else if (e->heavy && g->turn % 2 == 0) { e->chg = 1; sfx(g, SFX_ALERT); vox(g, VOX_CHARGING, 1); say(g, T("WARBIRD CHARGING! RAISE SHIELDS"), 100); }
        else { enemy_fire(g, e, enemy_dmg(g, e, 0)); e->lk++; }
    }
    g->evading = 0;
    if (game_tune.shield_regen > 0 && g->shield > 0 && g->shield < 100) g->shield = g->shield + game_tune.shield_regen > 100 ? 100 : g->shield + game_tune.shield_regen;
    g->turn++;
}

static void exec_command(Game *g, const char *line) {
    char b[160];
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
    char m[160];

    if (!strncmp(c, "HEL", 3) || !strcmp(c, "?")) { say(g, T("PHA N T  TOR T  SHD N  EVA  DC  RET"), 170); return; }
    if (!strncmp(c, "RET", 3)) {
        if (g->tut && g->tut < 12) { say(g, T("FINISH THE LESSON FIRST"), 70); return; }
        int prev_cmd = g->last_cmd;
        g->last_cmd = 5;
        if (!left && !g->tut && game_enemies_total(g) == 0) { g->state = ST_WIN; return; }
        if (left) {   /* 撤退は成否が決まる: 直前に回避していれば上がり、旗艦や近い敵がいれば下がる */
            int chance = 55 + (prev_cmd == 4 ? 25 : 0);
            for (int i = 0; i < MAX_EN; i++) {
                if (!g->en[i].alive) continue;
                if (g->en[i].heavy) chance -= 20;
                if (g->en[i].rng < 45) chance -= 8;
            }
            chance = chance < 15 ? 15 : chance > 90 ? 90 : chance;
            if ((int)(rnd(g) % 100) < chance) { save_battle(g); day_pass(g, 1); back_to_map(g, T("RETREAT SUCCEEDED. ENEMIES REMAIN")); }
            else {
                char fm[160];
                snprintf(fm, sizeof fm, T("RETREAT FAILED (%d%%)! ENEMIES FIRE"), chance);
                sfx(g, SFX_ERROR); say(g, fm, 110);
                enemy_phase(g);
            }
        }
        else back_to_map(g, T("BACK TO THE GALAXY MAP"));
        return;
    }
    if (!strncmp(c, "DC", 2)) {   /* ダメージコントロール: エネルギー 25 で船体を 20 直す。1 ターンかかる */
        if (g->hull >= 100) { sfx(g, SFX_ERROR); say(g, T("HULL IS ALREADY INTACT"), 60); return; }
        if (g->energy < game_tune.dc_cost) { snprintf(m, sizeof m, T("NEED %d ENERGY"), game_tune.dc_cost); sfx(g, SFX_ERROR); say(g, m, 70); return; }
        g->energy -= game_tune.dc_cost; g->last_cmd = 6;
        g->hull = g->hull + game_tune.dc_heal > 100 ? 100 : g->hull + game_tune.dc_heal;
        sfx(g, SFX_SHIELD_UP);
        snprintf(m, sizeof m, T("DAMAGE CONTROL. HULL %d"), g->hull);
        say(g, m, 90);
        if (left) enemy_phase(g);
        return;
    }
    if (!left) { sfx(g, SFX_ERROR); say(g, T("NO ENEMIES. TYPE RET"), 70); return; }

    if (!strncmp(c, "PHA", 3)) {
        int power = a1 > 0 ? a1 : g->pwr, t = a2 > 0 ? a2 - 1 : g->sel;
        if (power < 5) power = 5;
        if (power > 60) power = 60;
        if (!slot_ok(g, t)) { sfx(g, SFX_ERROR); say(g, T("NO SUCH TARGET"), 60); return; }
        if (g->energy < power) { snprintf(m, sizeof m, T("NEED %d ENERGY"), power); sfx(g, SFX_ERROR); say(g, m, 70); return; }
        g->energy -= power; g->sel = t; g->last_cmd = 1; g->ch_pha++;
        sfx(g, SFX_PHASER);
        apply_hit(g, t, (int)(power * (game_tune.phaser_x10 * ((g->upg & UP_PHASER) ? 1.25f : 1.0f) / 10.0f) * range_eff(g->en[t].rng) + 0.5f), 0);
        if (game_enemies_left(g)) enemy_phase(g);
    } else if (!strncmp(c, "TOR", 3)) {
        int t = a1 > 0 ? a1 - 1 : g->sel;
        if (!slot_ok(g, t)) { sfx(g, SFX_ERROR); say(g, T("NO SUCH TARGET"), 60); return; }
        if (g->torps <= 0) { sfx(g, SFX_ERROR); say(g, T("NO TORPEDOES LEFT"), 70); return; }
        g->torps--; g->sel = t; g->last_cmd = 2;
        sfx(g, SFX_TORPEDO);
        vox(g, VOX_TORPEDO, 0);
        int tp = (g->en[t].rng <= 60 ? 90 : 70) - (cur_feat(g) == FT_ASTEROID ? game_tune.ast_torp_pen : 0);
        if ((int)(rnd(g) % 100) < tp) apply_hit(g, t, 60, 1);
        else tor_miss(g, t);
        if (game_enemies_left(g)) enemy_phase(g);
    } else if (!strncmp(c, "SHD", 3)) {
        int add_s = a1 > 0 ? a1 : 20;
        int scap = game_shield_cap(g);
        if (add_s > scap - g->shield) add_s = scap - g->shield;
        if (add_s <= 0) { sfx(g, SFX_ERROR); say(g, scap < 100 ? T("STORM: SHIELDS CAPPED") : T("SHIELDS ALREADY FULL"), 60); return; }
        int cost = (add_s * game_tune.shield_cost_x10 + 9) / 10;
        if (g->energy < cost) { snprintf(m, sizeof m, T("NEED %d ENERGY"), cost); sfx(g, SFX_ERROR); say(g, m, 70); return; }
        g->energy -= cost; g->shield += add_s; g->last_cmd = 3;
        sfx(g, SFX_SHIELD_UP);
        vox(g, VOX_SHIELDS_UP, 0);
        snprintf(m, sizeof m, T("SHIELDS UP TO %d"), g->shield);
        say(g, m, 70);
        if (!game_tune.shield_free) enemy_phase(g);   /* 張るだけなら、敵の番は進まない設定もある */
    } else if (!strncmp(c, "EVA", 3)) {
        if (g->energy < 5) { sfx(g, SFX_ERROR); say(g, T("NEED 5 ENERGY"), 70); return; }
        g->energy -= 5; g->evading = 1; g->last_cmd = 4;
        sfx(g, SFX_EVADE);
        vox(g, VOX_EVADE, 0);
        for (int i = 0; i < MAX_EN; i++)
            if (g->en[i].alive) g->en[i].goal = fminf(g->en[i].rng + 22, 120);
        say(g, T("EVADING. ENEMIES MISS MORE"), 70);
        enemy_phase(g);
    } else { sfx(g, SFX_ERROR); say(g, T("UNKNOWN COMMAND. TYPE HELP"), 80); }
}

static void battle_tick(Game *g, const Input *in) {
    g->tick++;
    g->base_spin += 0.01f;
    if (g->msg_t > 0) g->msg_t--;
    if (g->beam_t > 0) g->beam_t--;
    if (g->tor_t > 0) {
        if (--g->tor_t <= 0) tor_land(g);
        else if (!g->tor_hit && g->tor_t == TOR_PAST) say(g, T("TORPEDO MISSED"), 70);   /* 的の横を過ぎたところ */
    }
    if (g->boss_t > 0) g->boss_t--;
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
            int held = g->shield * shield_absorb(g) / 10 >= bo->dmg;   /* シールドで受けきれたか */
            hurt(g, bo->dmg);
            bo->life = 0;
            burst(g, add(g->pos, v3(0, 0, 4)), 8, RGB(255, 120, 60), RGB(255, 255, 255));
            sfx(g, held ? SFX_SHIELD_HIT : SFX_HULL_HIT);
            if (g->hull <= 35 && g->hull > 0 && !g->vox_hull) { g->vox_hull = 1; vox(g, VOX_HULL_CRIT, 1); }
            say(g, held ? T("SHIELDS HIT") : T("HULL HIT!"), 50);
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
    challenge_watch(g);
    if (g->hull <= 0) {   /* 撃破されたら銀河マップへ退避し、敵は残ったまま */
        save_battle(g);
        g->wrecks++;
        g->hull = game_tune.wreck_hull; day_pass(g, game_tune.wreck_days);
        back_to_map(g, T("SHIP DAMAGED. RETREATED"));
        return;
    }
    if (game_enemies_left(g) == 0 && g->bphase == 0) {
        g->gal_n[g->cur] = 0; g->gal_heavy[g->cur] = 0;
        if (!g->clear_said) {
            g->clear_said = 1;
            challenge_finish(g);
            if (!g->tut) {   /* 傍受した通信を、地図に戻ったときに出す */
                g->sec_cleared++;
                int was_siege = g->gal_siege[g->cur];
                if (g->boss_kills > g->story_boss_seen) { g->story_boss_seen = g->boss_kills; g->story_pend = SY_BOSS; }
                else if (was_siege) g->story_pend = g->saved % 2 == 0 ? SY_BASE2 : SY_BASE1;
                else if (g->sec_cleared <= 6) g->story_pend = SY_LOG1 + g->sec_cleared - 1;
            }
            if (g->gal_siege[g->cur]) {   /* 包囲を解いた: 基地が礼をする */
                g->gal_siege[g->cur] = 0; g->saved++;
                if (g->gal_stock[g->cur] < game_tune.stock_max) g->gal_stock[g->cur]++;
                g->torps = g->torps + 2 > max_torps(g) ? max_torps(g) : g->torps + 2;
                say(g, T("BASE SAVED! STOCK +1, +2 TORPS"), 140);
            }
            if (game_enemies_total(g)) { sfx(g, SFX_CLEAR); vox(g, VOX_SECTOR_CLEAR, 0); }
        }
        if (game_enemies_total(g) == 0) { if (!g->tut && ++g->win_t > 45) g->state = ST_WIN; }
        else if (g->msg_t == 0) say(g, T("SECTOR CLEAR. TYPE RET OR PRESS 8"), 40);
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
    if (best < 0) { say(g, want_base ? T("NO STARBASE KNOWN") : T("NOTHING LEFT TO FIND"), 60); return; }
    g->cx = best % GN; g->cy = best / GN;
    if (!want_base && !g->gal_known[best]) say(g, T("UNSCANNED. GO LOOK"), 60);
}

static void map_go(Game *g) {
    int idx = g->cy * GN + g->cx, here = g->gy * GN + g->gx;
    if (idx == here) {
        if (g->gal_n[idx] > 0) { g->cur = idx; g->ambush = 0; g->warp_t = 30; g->state = ST_WARP; sfx(g, SFX_WARP); return; }
        if (g->gal_base[idx]) {
            int need = g->energy < MAX_ENERGY || g->hull < 100 || g->torps < max_torps(g) || g->shield < 100;
            if (need) { day_pass(g, 1); resupply(g, idx); check_time(g); }
            else say(g, T("ALREADY FULL"), 40);
            return;
        }
        say(g, T("YOU ARE HERE"), 40);
        return;
    }
    int d = cheb(g->gx, g->gy, g->cx, g->cy);
    int ec = cost_energy(g, d), dc = cost_days(d);
    if (g->energy < ec) {
        if (d > 1) { sfx(g, SFX_ERROR); say(g, T("NOT ENOUGH ENERGY. MOVE 1 STEP"), 90); return; }
        ec = g->energy; dc += 1;   /* 非常用の低速航行: 隣へだけ、1 日余分にかかる */
        say(g, T("LOW POWER DRIVE. +1 DAY"), 90);
    }
    g->energy -= ec;
    day_pass(g, dc);
    g->hull += 4 * dc;
    if (g->hull > 100) g->hull = 100;
    g->gx = g->cx; g->gy = g->cy; g->cur = idx;
    g->arrive_unknown = !g->gal_known[idx];
    g->ambush = !g->gal_known[idx] && g->gal_n[idx] > 0 && !g->tut;   /* 調べずに入ると奇襲される */
    scan_around(g);
    g->pcol = (idx * 7 + 3) % 3;
    g->warp_t = 45; g->state = ST_WARP;
    sfx(g, SFX_WARP);
    vox(g, VOX_WARPING, 0);
}

/* ---------- チュートリアル ---------- */
#define TUT_LAST 13
static int tut_is_continue(int step) { return step == 1 || step == 2 || step == 6; }

static void tut_next(Game *g) { g->tut++; g->last_cmd = 0; }

static void tut_setup(Game *g) {
    memset(g->gal_feat, 0, sizeof g->gal_feat); memset(g->gal_fvis, 0, sizeof g->gal_fvis);
    memset(g->gal_n, 0, sizeof g->gal_n);
    memset(g->gal_heavy, 0, sizeof g->gal_heavy);
    int nx = g->gx >= 2 ? g->gx - 2 : g->gx + 2;   /* 2 つ離す: カーソルを少し動かしただけでは載らない */
    int idx = g->gy * GN + nx;
    g->gal_n[idx] = 2;
    g->gal_known[idx] = 1;
    g->tut = 1;
    g->msg_t = 0;
}

static void tut_advance(Game *g) {
    int i = g->cy * GN + g->cx;
    switch (g->tut) {
    case 3: if (g->cx != g->gx || g->cy != g->gy) tut_next(g); break;
    case 4: if (g->state == ST_MAP && g->gal_known[i] && g->gal_n[i] > 0) tut_next(g); break;
    case 5: if (g->state == ST_PLAY) tut_next(g); break;
    case 7: if (g->last_cmd == 1) tut_next(g); break;
    case 8: if (g->last_cmd == 2) tut_next(g); break;
    case 9: if (g->last_cmd == 3) tut_next(g); break;
    case 10: if (g->last_cmd == 4) tut_next(g); break;
    case 11: if (g->state == ST_PLAY && game_enemies_left(g) == 0 && g->bphase == 0) tut_next(g); break;
    case 12: if (g->state == ST_MAP) tut_next(g); break;
    default: break;
    }
}

/* ---------- オートプレイ(AI)---------- */
static int ai_map_target(const Game *g) {
    int here = g->gy * GN + g->gx, best = -1, bd = 99;
    for (int i = 0; i < GN * GN; i++)   /* 包囲された基地を、間に合うなら救う */
        if (g->gal_siege[i] && g->gal_known[i]) {
            int d = cheb(g->gx, g->gy, i % GN, i / GN);
            if (cost_days(d) < g->gal_siege[i] && g->hull > 40 && g->energy >= cost_energy(g, d)) return i;
        }
    int need_base = g->energy < 130 || g->hull < 60;
    int can_refuel = g->energy < MAX_ENERGY || g->hull < 100 || g->torps < max_torps(g);
    for (int i = 0; i < GN * GN; i++) {
        int d = cheb(g->gx, g->gy, i % GN, i / GN);
        int ok = need_base ? (g->gal_known[i] && g->gal_base[i]) : (g->gal_known[i] && g->gal_n[i] > 0);
        if (!ok) continue;
        if (d == 0 && !(need_base && can_refuel)) continue;
        if (d < bd) { bd = d; best = i; }
    }
    if (best < 0)   /* 敵が見つからない: いちばん近い未調査の宙域へ */
        for (int i = 0; i < GN * GN; i++) {
            int d = cheb(g->gx, g->gy, i % GN, i / GN);
            if (!g->gal_known[i] && d < bd) { bd = d; best = i; }
        }
    if (best < 0) return here;
    if (bd > 0 && g->energy < cost_energy(g, bd)) {   /* 足りなければ 1 歩ずつ(非常用の低速航行) */
        int tx = best % GN, ty = best / GN, bb = -1, bbd = 99;
        for (int i = 0; i < GN * GN; i++) {
            int d = cheb(g->gx, g->gy, i % GN, i / GN);
            if (g->gal_base[i] && g->gal_known[i] && d > 0 && d < bbd) { bbd = d; bb = i; }
        }
        if (bb >= 0) { tx = bb % GN; ty = bb / GN; }
        if (!(bb >= 0 && cost_energy(g, bbd) <= g->energy)) {
            tx = g->gx + (tx > g->gx) - (tx < g->gx);
            ty = g->gy + (ty > g->gy) - (ty < g->gy);
        }
        return ty * GN + tx;
    }
    return best;
}

static void ai_pick_command(Game *g) {
    char b[16];
    if (game_enemies_left(g) == 0) { snprintf(g->ai_cmd, sizeof g->ai_cmd, "RET"); g->ai_len = 3; g->ai_pos = 0; return; }
    int chg = 0, lock = 0, heavy = -1, tgt = -1;
    float br = 1e9f;
    for (int i = 0; i < MAX_EN; i++) {
        const Enemy *e = &g->en[i];
        if (!e->alive) continue;
        if (e->chg == 1) chg = 1;
        if (e->chg == 2) lock = 1;
        if (e->heavy) heavy = i;
        if (e->rng < br) { br = e->rng; tgt = i; }
    }
    for (int i = 0; i < MAX_EN; i++) {   /* 衛生艦が残っていて、ほかにも敵がいれば、先に倒す */
        const Enemy *e = &g->en[i];
        if (e->alive && !e->heavy && e->var == 2 && game_enemies_left(g) > 1) { tgt = i; break; }
    }
    int near_n = 0;
    for (int i = 0; i < MAX_EN; i++) if (g->en[i].alive && g->en[i].rng <= 72) near_n++;
    (void)near_n;
    if (lock && !chg && g->shield < (game_shield_cap(g) < 80 ? game_shield_cap(g) - 10 : 60) && g->energy >= 70) snprintf(b, sizeof b, "SHD 60");   /* 狙われたら、先にシールドを張る(ターンを使わない) */
    else if (!chg && g->hull < 45 && g->energy >= 80) snprintf(b, sizeof b, "DC");           /* 退避すると 3 日失う。その前に直す */
    else if (chg && g->shield < (game_shield_cap(g) < 80 ? game_shield_cap(g) - 10 : 70) && g->energy >= 40) snprintf(b, sizeof b, "SHD 40");   /* シールドは、ボスの溜めのときだけ */
    else if (heavy >= 0 && g->torps > 0 && g->en[heavy].rng < 70) snprintf(b, sizeof b, "TOR %d", heavy + 1);
    else {
        const Enemy *e = &g->en[tgt];
        float eff = range_eff(e->rng);
        int power = (int)(e->hp / (2.0f * eff)) + 1;
        if (power < 5) power = 5;
        if (power > 60) power = 60;
        if (g->energy < power) {
            if (g->hull < 30 || g->energy < 5) snprintf(b, sizeof b, "RET");
            else snprintf(b, sizeof b, "PHA %d %d", g->energy, tgt + 1);
        } else snprintf(b, sizeof b, "PHA %d %d", power, tgt + 1);
    }
    snprintf(g->ai_cmd, sizeof g->ai_cmd, "%s", b);
    g->ai_len = (int)strlen(g->ai_cmd);
    g->ai_pos = 0;
}

/* AI が、人が操作したかのような入力を 1 フレーム分つくる(1 文字ずつ打つ) */
/* 強化を買う価値があるか: 基地の在庫が 2 以上(1 は補給に残す)、日数に余裕がある、強化が残っている */
static int ai_wants_refit(const Game *g) {
    return g->gal_base[g->gy * GN + g->gx] && g->gal_stock[g->gy * GN + g->gx] >= game_tune.upg_stock + 1 && g->upg != UP_ALL && g->days >= 9 + game_tune.upg_days;
}
static int ai_refit_pick(const Game *g) {
    static const int ORDER[5] = {1, 0, 2, 3, 4};   /* SHIELD、PHASER、ARMOR、TORPEDO、ENGINE */
    for (int k = 0; k < 5; k++) if (!(g->upg & (1 << ORDER[k]))) return ORDER[k];
    return 0;
}

static void ai_think(Game *g, Input *ai) {
    memset(ai, 0, sizeof *ai);
    if (g->ai_wait > 0) { g->ai_wait--; return; }
    if (g->state == ST_PLAY) {
        if (g->bphase) return;
        if (g->ai_len == 0) ai_pick_command(g);
        if (g->ai_pos < g->ai_len) { ai->text[0] = g->ai_cmd[g->ai_pos++]; ai->ntext = 1; g->ai_wait = 7; }
        else { ai->pressed |= IN_OK; g->ai_len = 0; g->ai_wait = 90; }
    } else if (g->state == ST_EVENT) {
        int yes;
        switch (g->ev_kind) {
        case 0: yes = g->hull > 40; break;                        /* 助ける: 罠でも戦える船体があれば */
        case 1: yes = g->hull > 35; break;
        case 2: yes = g->energy >= 110 && g->torps <= 6; break;
        default: yes = g->energy >= 70; break;
        }
        ai->text[0] = yes ? 'Y' : 'N'; ai->ntext = 1; g->ai_wait = 100;
    } else if (g->state == ST_REFIT) {
        int want = ai_refit_pick(g);
        if (g->ref_sel != want) { ai->pressed |= IN_DOWN; g->ai_wait = 15; }
        else { ai->pressed |= IN_OK; g->ai_wait = 60; }
    } else if (g->state == ST_MAP && g->story_id > 0) {
        ai->pressed |= IN_OK; g->ai_wait = 20;
    } else if (g->state == ST_MAP && ai_wants_refit(g)) {
        ai->text[0] = 'U'; ai->ntext = 1; g->ai_wait = 40;
    } else if (g->state == ST_MAP) {
        int want = ai_map_target(g), wx = want % GN, wy = want / GN;
        if (g->cx != wx) { ai->pressed |= wx > g->cx ? IN_RIGHT : IN_LEFT; g->ai_wait = 10; g->ai_pos = 0; }
        else if (g->cy != wy) { ai->pressed |= wy > g->cy ? IN_DOWN : IN_UP; g->ai_wait = 10; g->ai_pos = 0; }
        else if (!g->gal_known[want] && !(g->gal_fvis[want] && g->gal_feat[want] == FT_NEBULA) && g->energy >= lscan_cost(g) + 150) { ai->text[0] = 'L'; ai->ntext = 1; g->ai_wait = 50; }   /* 余裕があれば、先に調べる */
        else if (g->ai_pos == 0) { g->ai_pos = 1; g->ai_wait = 60; }          /* 行き先を見せてから、ワープする */
        else { ai->pressed |= IN_OK; g->ai_pos = 0; g->ai_wait = 90; }
    }
}

/* mode: 0 本番、1 チュートリアル、2 デモ、3 毎日の銀河 */
static void start_mode(Game *g, int mode) {
    unsigned seed = g->rng + (unsigned)g->tick * 7919u;
    game_init(g, seed);   /* 同じ銀河でやり直すときは、next_gal が引き継がれる */
    if (mode == 3) g->next_gal = daily_id(g->today > 0 ? g->today : 20260101);
    game_new(g);
    if (mode == 0 || mode == 3) { g->state = ST_BRIEF; g->rec_starts++; g->rec_dirty = 1; }   /* 本番は、状況の説明から */
    if (mode == 3) g->daily = 1;
    if (mode == 1) tut_setup(g);
    if (mode == 2) { g->autop = 1; g->demo = 1; g->ai_wait = 90; }
}

/* 強化の一覧。名前と効き目 */
static const char *const UP_NAME[5] = {"PHASER", "SHIELD", "ARMOR", "TORPEDO", "ENGINE"};
static const char *const UP_DESC[5] = {"PHA DAMAGE X1.25", "SHIELD ABSORBS X1.5", "HULL DAMAGE X0.75", "MAX TORPEDOES 12", "WARP ENERGY X0.7"};

static int refit_stock_here(const Game *g) { return g->gal_base[g->gy * GN + g->gx] ? g->gal_stock[g->gy * GN + g->gx] : 0; }

/* 強化を買う: 基地の在庫 1 と 1 日。補給も済む */
static void refit_buy(Game *g, int i) {
    int here = g->gy * GN + g->gx;
    if (g->upg & (1 << i)) { sfx(g, SFX_ERROR); say(g, T("ALREADY INSTALLED"), 70); return; }
    if (refit_stock_here(g) < game_tune.upg_stock) { sfx(g, SFX_ERROR); say(g, T("NOT ENOUGH STOCK"), 70); return; }
    g->gal_stock[here] -= (unsigned char)game_tune.upg_stock;
    g->upg |= 1 << i;
    g->energy = MAX_ENERGY; g->hull = 100; g->shield = 100; g->torps = max_torps(g);
    char m[160];
    snprintf(m, sizeof m, T("%s UPGRADED"), T(UP_NAME[i]));
    say(g, m, 110);
    sfx(g, SFX_MEDAL);
    day_pass(g, game_tune.upg_days);
    check_time(g);
    if (g->state != ST_LOSE) g->state = ST_MAP;
}

static void update_core(Game *g, const Input *in) {
    switch (g->state) {
    case ST_TITLE:
        g->tick++;
        {   /* 上下は F / X キー(CardputerZero の方向キー)か、矢印キー */
            int up = (in->pressed & IN_UP) != 0, down = (in->pressed & IN_DOWN) != 0;
            for (int i = 0; i < in->ntext; i++) {
                int ch = toupper((unsigned char)in->text[i]);
                if (ch == 'F') up = 1;
                if (ch == 'X') down = 1;
                if (ch == 'R') { g->state = ST_STATS; sfx(g, SFX_SELECT); }   /* 記録 */
                if (ch == 'S') { g->set_back = ST_TITLE; g->set_sel = 0; g->state = ST_SETTINGS; sfx(g, SFX_SELECT); }   /* 設定 */
                if (ch == 'G') { g->lang = (g->lang + 1) % LANG_COUNT; lang_set(g->lang); g->rec_dirty = 1; sfx(g, SFX_MOVE); }   /* 言語 */
                if (ch == 'Z') { g->lvl = (g->lvl + LV_COUNT - 1) % LV_COUNT; sfx(g, SFX_MOVE); }
                if (ch == 'C') { g->lvl = (g->lvl + 1) % LV_COUNT; sfx(g, SFX_MOVE); }
            }
            if (in->pressed & IN_LEFT) { g->lvl = (g->lvl + LV_COUNT - 1) % LV_COUNT; sfx(g, SFX_MOVE); }
            if (in->pressed & IN_RIGHT) { g->lvl = (g->lvl + 1) % LV_COUNT; sfx(g, SFX_MOVE); }
            if (up || down) sfx(g, SFX_MOVE);
            int n = 4 + g->can_continue;   /* 続きがあれば、先頭に CONTINUE が加わる */
            if (g->menu >= n) g->menu = 0;
            if (up) g->menu = (g->menu + n - 1) % n;
            else if (down) g->menu = (g->menu + 1) % n;
        }
        if ((in->pressed & IN_OK) && g->can_continue && g->menu == 0) { g->want_load = 1; sfx(g, SFX_SELECT); }   /* 読み込みは端末側 */
        else if (in->pressed & IN_OK) {
            int item = g->menu - g->can_continue;
            int keep = g->mute;
            start_mode(g, item == 0 ? 0 : item == 1 ? 3 : item == 2 ? 1 : 2);
            g->mute = keep; sfx(g, SFX_SELECT);
        }
        else if (in->pressed & IN_ESC) g->quit = 1;
        break;
    case ST_SETTINGS: {   /* 設定: 言語と、BGM / SE / VOICE ごとの ON/OFF と音量 */
        g->tick++;
        int up = (in->pressed & IN_UP) != 0, down = (in->pressed & IN_DOWN) != 0, left = (in->pressed & IN_LEFT) != 0, right = (in->pressed & IN_RIGHT) != 0;
        int toggle = (in->pressed & IN_OK) != 0;
        for (int i = 0; i < in->ntext; i++) {
            int ch = toupper((unsigned char)in->text[i]);
            if (ch == 'F') up = 1;
            if (ch == 'X') down = 1;
            if (ch == 'Z') left = 1;
            if (ch == 'C') right = 1;
        }
        if (up) g->set_sel = (g->set_sel + 3) % 4;
        if (down) g->set_sel = (g->set_sel + 1) % 4;
        int s = g->set_sel - 1;   /* 音の欄の番号。-1 は言語 */
        if (s < 0) {
            if (left || right || toggle) {
                g->lang = (g->lang + (left ? LANG_COUNT - 1 : 1)) % LANG_COUNT;
                lang_set(g->lang); g->rec_dirty = 1; sfx(g, SFX_MOVE);
            } else if (up || down) sfx(g, SFX_MOVE);
        } else {
            int before_on = g->snd_on[s], before_vol = g->snd_vol[s];
            if (left && g->snd_vol[s] > 0) g->snd_vol[s]--;
            if (right && g->snd_vol[s] < 10) g->snd_vol[s]++;
            if (toggle) g->snd_on[s] = !g->snd_on[s];
            if (g->snd_on[s] != before_on || g->snd_vol[s] != before_vol) {
                g->rec_dirty = 1;
                if (s == 1) sfx(g, SFX_SELECT);        /* 鳴らして、音量を確かめられる */
                else if (s == 2) { g->vox_cd = 0; vox(g, VOX_TORPEDO, 1); }
            } else if (up || down) sfx(g, SFX_MOVE);
        }
        if (in->pressed & (IN_ESC | IN_BACK)) { g->state = g->set_back; sfx(g, SFX_SELECT); }
        break;
    }
    case ST_STATS:
        g->tick++;
        if (in->pressed & (IN_OK | IN_ESC | IN_BACK)) { g->state = ST_TITLE; sfx(g, SFX_SELECT); }
        break;
    case ST_BRIEF:
        g->tick++;
        if (in->pressed & IN_OK) { g->state = ST_MAP; sfx(g, SFX_SELECT); say(g, T("PICK A SECTOR. ENTER TO WARP"), 150); }
        else if (in->pressed & IN_ESC) game_init(g, g->rng + (unsigned)g->tick);
        break;
    case ST_MAP:
        g->tick++;
        if (g->msg_t > 0) g->msg_t--;
        if (g->story_id > 0) {   /* 通信は、どれかのキーか、一定時間で閉じる */
            if (++g->story_t > 600 || in->pressed || in->ntext) { g->story_id = 0; g->story_t = 0; }
            break;
        }
        if (in->pressed & (IN_ESC | IN_K6)) { g->prev_state = ST_MAP; g->state = ST_PAUSE; break; }
        int ox = g->cx, oy = g->cy;
        if ((in->pressed & IN_LEFT) && g->cx > 0) g->cx--;
        if ((in->pressed & IN_RIGHT) && g->cx < GN - 1) g->cx++;
        if ((in->pressed & IN_UP) && g->cy > 0) g->cy--;
        if ((in->pressed & IN_DOWN) && g->cy < GN - 1) g->cy++;
        if (g->cx != ox || g->cy != oy) sfx(g, SFX_MOVE);
        for (int i = 0; i < in->ntext; i++) {   /* 文字キーでも動かせる(F Z X C / W A S D) */
            int ch = toupper((unsigned char)in->text[i]);
            if ((ch == 'F' || ch == 'W') && g->cy > 0) g->cy--;
            if ((ch == 'X' || ch == 'S') && g->cy < GN - 1) g->cy++;
            if ((ch == 'Z' || ch == 'A') && g->cx > 0) g->cx--;
            if ((ch == 'C' || ch == 'D') && g->cx < GN - 1) g->cx++;
            if (ch == 'L') {   /* 長距離スキャン: カーソルの宙域と、その周りを調べる */
                int ci = g->cy * GN + g->cx, cost = lscan_cost(g);
                char sm[160];
                if (g->gal_known[ci]) { sfx(g, SFX_ERROR); say(g, T("ALREADY SCANNED"), 60); }
                else if (g->gal_feat[ci] == FT_NEBULA && g->gal_fvis[ci]) { sfx(g, SFX_ERROR); say(g, T("NEBULA: SCANS FAIL. GO IN"), 70); }
                else if (g->energy < cost) { snprintf(sm, sizeof sm, T("SCAN NEEDS %d ENERGY"), cost); sfx(g, SFX_ERROR); say(g, sm, 80); }
                else {
                    g->energy -= cost;
                    int found = scan_at(g, g->cx, g->cy, 0);
                    sfx(g, SFX_SCAN);
                    if (g->gal_feat[ci] == FT_NEBULA) snprintf(sm, sizeof sm, T("NEBULA BLOCKS THE SCAN"));
                    else if (found > 0) snprintf(sm, sizeof sm, T("SCAN: %d RAIDERS FOUND"), found);
                    else snprintf(sm, sizeof sm, T("SCAN: NO ENEMIES NEAR"));
                    say(g, sm, 100);
                }
            }
            if (ch == 'U') {   /* 基地での艦の強化 */
                if (!g->gal_base[g->gy * GN + g->gx]) {
                    sfx(g, SFX_ERROR);
                    /* カーソルが基地の上にあるときは、自艦がまだ着いていないことを伝える */
                    say(g, g->gal_base[g->cy * GN + g->cx] ? T("WARP TO THE STARBASE FIRST") : T("UPGRADES NEED A STARBASE"), 80);
                }
                else if (g->upg == UP_ALL) { sfx(g, SFX_ERROR); say(g, T("ALL UPGRADES INSTALLED"), 80); }
                else if (refit_stock_here(g) < game_tune.upg_stock) { sfx(g, SFX_ERROR); say(g, T("NOT ENOUGH STOCK"), 80); }
                else { g->state = ST_REFIT; sfx(g, SFX_SELECT); }
            }
        }
        if (in->pressed & IN_K7) { g->cx = g->gx; g->cy = g->gy; }
        if (in->pressed & IN_K4) jump_cursor(g, 1);
        if (in->pressed & IN_K5) jump_cursor(g, 0);
        if (in->pressed & (IN_OK | IN_K8)) map_go(g);
        break;
    case ST_REFIT: {
        g->tick++;
        int up = (in->pressed & IN_UP) != 0, down = (in->pressed & IN_DOWN) != 0;
        for (int i = 0; i < in->ntext; i++) {
            int ch = toupper((unsigned char)in->text[i]);
            if (ch == 'F') up = 1;
            if (ch == 'X') down = 1;
        }
        if (up) { g->ref_sel = (g->ref_sel + 4) % 5; sfx(g, SFX_MOVE); }
        if (down) { g->ref_sel = (g->ref_sel + 1) % 5; sfx(g, SFX_MOVE); }
        if (in->pressed & IN_OK) refit_buy(g, g->ref_sel);
        else if (in->pressed & IN_ESC) g->state = ST_MAP;
        break;
    }
    case ST_EVENT: {
        g->tick++;
        int yes = (in->pressed & IN_K4) != 0, no = (in->pressed & (IN_K5 | IN_OK | IN_ESC)) != 0;
        for (int i = 0; i < in->ntext; i++) {
            int ch = toupper((unsigned char)in->text[i]);
            if (ch == 'Y') yes = 1;
            if (ch == 'N') no = 1;
        }
        if (yes) event_resolve(g, 1);
        else if (no) event_resolve(g, 0);
        break;
    }
    case ST_PLAY:
        if (in->pressed & IN_ESC) { g->prev_state = ST_PLAY; g->state = ST_PAUSE; break; }
        battle_tick(g, in);
        break;
    case ST_PAUSE:
        for (int i = 0; i < in->ntext; i++)
            {
                int ch = toupper((unsigned char)in->text[i]);
                if (ch == 'A') { g->autop = !g->autop; g->demo = 0; g->ai_wait = 30; }
                if (ch == 'S') { g->set_back = ST_PAUSE; g->set_sel = 0; g->state = ST_SETTINGS; sfx(g, SFX_SELECT); }   /* 設定 */
            }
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
                if (g->gal_base[g->cur]) resupply(g, g->cur);
                else { say(g, T("SECTOR IS QUIET"), 90); maybe_event(g, g->cur); }
            }
        }
        break;
    case ST_WIN:
    case ST_LOSE:
        g->tick++;
        for (int i = 0; i < in->ntext && !g->demo; i++)
            if (toupper((unsigned char)in->text[i]) == 'R') {   /* 同じ銀河でやり直す */
                int id = g->gal_id;
                g->next_gal = id;
                start_mode(g, 0);
                sfx(g, SFX_SELECT);
                return;
            }
        if (in->pressed & IN_OK) { unsigned s = g->rng + (unsigned)g->tick; game_init(g, s); }
        break;
    }
}

void game_update(Game *g, const Input *in) {
    lang_set(g->lang);
    Input local = *in;
    if (g->autop && g->demo) {
        if (in->pressed || in->ntext) { game_init(g, g->rng + (unsigned)g->tick); return; }   /* どのキーでも止まる */
        if ((g->state == ST_WIN || g->state == ST_LOSE) && ++g->end_t > 150) { game_init(g, g->rng + (unsigned)g->tick); return; }
    }
    if (g->autop && (g->state == ST_MAP || g->state == ST_PLAY || g->state == ST_EVENT || g->state == ST_REFIT) && !((in->pressed & IN_ESC) && !g->demo)) {
        ai_think(g, &local);
        local.held = local.pressed;
    }
    if (g->tut) {
        if (tut_is_continue(g->tut) && (local.pressed & IN_OK)) { tut_next(g); local.pressed &= ~IN_OK; }
        else if (g->tut == TUT_LAST && (local.pressed & IN_OK)) { game_init(g, g->rng + (unsigned)g->tick); return; }
    }
    if (g->vox_cd > 0) g->vox_cd--;
    int before = g->state;
    update_core(g, &local);
    if (g->toast_t > 0) g->toast_t--;
    if (g->state == ST_MAP && g->story_pend > 0 && g->story_id == 0 && !g->tut) {   /* 地図に戻ったら、通信を出す */
        g->story_id = g->story_pend; g->story_pend = 0; g->story_t = 0;
        sfx(g, SFX_SCAN);
        if (g->autop) g->ai_wait = 100;   /* 自動のときも、読める間を置く */
    }
    if (g->state == ST_MAP || g->state == ST_PLAY) medal_update(g);
    /* 途中保存の合図: 銀河マップに戻ったら保存、勝ち負けが決まったら保存を消す */
    if (g->state == ST_MAP && before != ST_MAP && before != ST_PAUSE && before != ST_TITLE && !g->tut && !g->demo) g->ckpt = 1;
    if ((g->state == ST_WIN || g->state == ST_LOSE) && before != g->state) g->save_clear = 1;
    if (g->state != before) {
        if (g->state == ST_WIN) { finish_win(g); sfx(g, SFX_WIN); vox(g, VOX_COMPLETE, 1); }
        else if (g->state == ST_LOSE) { finish_lose(g); sfx(g, SFX_LOSE); vox(g, VOX_FAILED, 1); }
    }
    if ((g->state == ST_MAP || g->state == ST_PLAY) && !g->tut) {   /* エネルギーが減ったら一度だけ知らせる */
        if (g->energy < 50 && !g->vox_low) { g->vox_low = 1; vox(g, VOX_LOW_ENERGY, 0); }
        else if (g->energy >= 100) g->vox_low = 0;
    }
    if (g->tut) tut_advance(g);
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
    static const char *lab_ev[5] = {"YES", "NO", "---", "---", "---"};
    int map = g->state == ST_MAP || g->state == ST_EVENT;
    const char *const *lab = g->state == ST_EVENT ? lab_ev : map ? lab_map : lab_play;
    gfx_rect(f, 0, VIEW_H, SCR_W, SCR_H - VIEW_H, RGB(14, 16, 26));
    gfx_rect(f, 0, VIEW_H, SCR_W, 1, RGB(70, 90, 140));
    for (int i = 0; i < 5; i++) {
        int on = 0;
        if (!map) on = (i == 4 && game_enemies_left(g) == 0) || (i == 1 && g->torps == 0 && 0);
        uint16_t bg = on ? RGB(40, 90, 70) : RGB(28, 34, 54);
        const char *lb = (lab == lab_play) ? lab[i] : T(lab[i]);
        int bw = gfx_text_width(lb, 1) + 4;   /* 「いいえ」など、ラベルが広いときは枠も広げる */
        if (bw < 22) bw = 22;
        gfx_rect(f, cx[i] - bw / 2, 142, bw, 22, bg);
        gfx_frame_rect(f, cx[i] - bw / 2, 142, bw, 22, on ? RGB(120, 255, 190) : RGB(90, 110, 160));
        gfx_text_center(f, lb, cx[i], 146, 1, RGB(240, 240, 255));
        gfx_text_center(f, num[i], cx[i], 155, 1, RGB(255, 190, 90));
        gfx_rect(f, cx[i], 165, 1, 4, RGB(90, 110, 160));
    }
}

/* ワープの放射線: 画面の中心から、全方向へ等しく伸びる線。縦横の比に合わせた楕円で、四隅まで届く */
static void warp_streaks(Frame *f, float streak) {
    const int n = 150;
    for (int i = 0; i < n; i++) {
        unsigned h1 = hash32((unsigned)i * 2u + 1u), h2 = hash32((unsigned)i * 2u + 2u), h3 = hash32((unsigned)i + 977u);
        float ang = (float)(h1 & 0xffffu) / 65536.0f * 6.2831853f;
        float u = (float)(h2 & 0xffffu) / 65536.0f;
        float spd = 0.6f + (float)(h3 & 0xffu) / 255.0f * 0.8f;
        float r = u + streak * 0.07f * spd;
        r -= floorf(r);                    /* 外へ出たら、中心から出直す */
        float len = r * (0.05f + streak * 0.04f);
        float ca = cosf(ang), sa = sinf(ang);
        int bright = 90 + (int)(r * 165.0f);
        if (bright > 255) bright = 255;
        uint16_t col = RGB(bright, bright, bright < 215 ? bright + 40 : 255);
        for (int k = 0; k < 8; k++) {
            float rr = r - len * (float)k / 7.0f;
            if (rr < 0.02f) break;
            int x = (int)(CX + ca * rr * (SCR_W / 2 + 40)), y = (int)(CY + sa * rr * (VIEW_H / 2 + 20));
            if (x >= 0 && x < SCR_W && y >= 0 && y < VIEW_H) gfx_pixel(f, x, y, col);
        }
    }
}

static void stars(const Game *g, Frame *f, const Cam *cam, float streak) {
    if (streak > 0) { warp_streaks(f, streak); return; }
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
    if (g->tor_t > 0 && g->tor_ghost.alive) draw_warship(f, &cam, &g->tor_ghost);   /* 魚雷が届くまで、倒した敵も描く */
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

/* 勲章のアイコン(7x7)。迅速=稲妻、不沈=錨、基地防衛=基地のドーム、鉄壁=盾、節約=電池 */
static const char *const MEDAL_ART[5][7] = {
    {"...###.", "..###..", ".###...", ".#####.", "..###..", "..##...", ".#....."},
    {"..###..", "..#.#..", "..###..", "...#...", "#..#..#", "##.#.##", ".#####."},
    {"..###..", ".#####.", "#######", "#######", "#######", "..###..", ".#####."},
    {"#######", "#######", "#######", "#######", ".#####.", "..###..", "...#..."},
    {"..###..", ".#####.", ".#...#.", ".#...#.", ".#####.", ".#####.", ".#####."},
};
static void draw_medal_icon(Frame *f, int idx, int x, int y, uint16_t col) {
    for (int j = 0; j < 7; j++)
        for (int i = 0; i < 7; i++)
            if (MEDAL_ART[idx][j][i] == '#') gfx_pixel(f, x + i, y + j, col);
}

static void draw_msg(Frame *f, const char *m, int cx, int y, uint16_t col);
static void hud(const Game *g, Frame *f) {
    Cam cam = make_cam(g);
    char buf[160];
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
        uint16_t nc = e->chg == 2 ? RGB(255, 190, 60) : e->chg ? RGB(255, 80, 70) : RGB(255, 255, 255);
        gfx_read_center(f, t, x, y - h - 13, 14, nc);
        if (e->chg && (g->tick / 4) % 2) gfx_frame_rect(f, x - h - 2, y - h - 2, h * 2 + 5, h * 2 + 5, e->chg == 2 ? RGB(255, 190, 60) : RGB(255, 70, 60));
        if (i == g->sel) {
            uint16_t rc = RGB(255, 225, 90);
            gfx_rect(f, x - h, y - h, 4, 1, rc); gfx_rect(f, x - h, y - h, 1, 4, rc);
            gfx_rect(f, x + h - 3, y - h, 4, 1, rc); gfx_rect(f, x + h, y - h, 1, 4, rc);
            gfx_rect(f, x - h, y + h, 4, 1, rc); gfx_rect(f, x - h, y + h - 3, 1, 4, rc);
            gfx_rect(f, x + h - 3, y + h, 4, 1, rc); gfx_rect(f, x + h, y + h - 3, 1, 4, rc);
        }
    }
    if (g->tor_t > 0) {   /* 飛んでいく魚雷: 手前から的へ、遠ざかるので小さくなる */
        float k = (float)(TOR_FLY + (g->tor_hit ? 0 : TOR_PAST) - g->tor_t) / (float)TOR_FLY;   /* 外れは 1 を超えて飛び続ける */
        for (int s = 6; s >= 0; s--) {   /* 尾 */
            float kk = k - s * 0.035f;
            if (kk < 0) break;
            int x = (int)(CX + (g->tor_sx - CX) * kk), y = (int)(VIEW_H + (g->tor_sy - VIEW_H) * kk);
            int r = (int)(4.0f - 3.0f * kk) - (s > 3 ? 1 : 0);
            if (r < 1) r = 1;
            if (s == 0) { gfx_rect(f, x - r - 1, y - r - 1, 2 * r + 3, 2 * r + 3, RGB(255, 120, 40)); gfx_rect(f, x - r, y - r, 2 * r + 1, 2 * r + 1, RGB(255, 255, 220)); }
            else gfx_rect(f, x - r / 2, y - r / 2, r + 1, r + 1, s > 3 ? RGB(150, 70, 30) : RGB(255, 150, 60));
        }
    }
    if (g->beam_t > 0) {
        float bx = g->beam_x, by = g->beam_y;
        if (g->beam_kind != 1) {   /* フェイザー: 一瞬で届く光の筋 */
            for (int i = 0; i < 24; i++) {
                float k = i / 23.0f;
                int x = (int)(CX + (bx - CX) * k), y = (int)(VIEW_H + (by - VIEW_H) * k);
                gfx_rect(f, x - 1, y, 3, 2, RGB(255, 250, 160));
            }
        }
        int r = g->beam_kind == 1 ? 3 + (12 - g->beam_t) / 3 : 3;   /* 魚雷は、着いたところで広がる */
        gfx_rect(f, (int)bx - r, (int)by - r, 2 * r + 1, 2 * r + 1, g->beam_kind == 1 && g->beam_t < 6 ? RGB(255, 190, 90) : RGB(255, 255, 255));
    }
    /* 左: 状況 */
    snprintf(buf, sizeof buf, T("SECTOR %c%d  TURN %d"), 'A' + g->cur % GN, g->cur / GN + 1, g->turn);
    gfx_text(f, buf, 4, 4, 1, RGB(255, 255, 255));
    bar(f, 4, 16, 50, g->energy * 100 / MAX_ENERGY, RGB(240, 200, 70), T("NRG"));
    bar(f, 4, 26, 50, g->shield, RGB(70, 170, 255), T("SHD"));
    bar(f, 4, 36, 50, g->hull, g->hull > 35 ? RGB(90, 220, 110) : RGB(255, 80, 70), T("HLL"));
    snprintf(buf, sizeof buf, T("TORP %d  PWR %d"), g->torps, g->pwr);
    gfx_text(f, buf, 4, 47, 1, RGB(170, 190, 230));
    snprintf(buf, sizeof buf, T("DAYS %d  NRG %d"), g->days, g->energy);
    gfx_text(f, buf, 4, 57, 1, RGB(255, 225, 140));
    if (cur_feat(g) == FT_ASTEROID) gfx_text(f, T("ASTEROIDS: FOES MISS MORE"), 4, 67, 1, RGB(210, 160, 90));
    else if (cur_feat(g) == FT_STORM) { snprintf(buf, sizeof buf, T("ION STORM: SHD MAX %d"), game_tune.storm_cap); gfx_text(f, buf, 4, 67, 1, RGB(100, 210, 240)); }
    else if (cur_feat(g) == FT_NEBULA) gfx_text(f, T("NEBULA: SENSORS BLIND"), 4, 67, 1, RGB(190, 130, 255));
    if (g->ch_state != CS_OFF) {   /* 戦闘の挑戦 */
        char ct[160];
        challenge_text(g, ct, sizeof ct);
        int ly = cur_feat(g) != FT_NONE ? 77 : 67;
        if (g->ch_state == CS_FAILED) gfx_text(f, T("BONUS FAILED"), 4, ly, 1, RGB(170, 130, 130));
        else gfx_text(f, ct, 4, ly, 1, g->ch_state == CS_DONE ? RGB(120, 230, 150) : RGB(255, 225, 120));
    }
    /* 右: 敵の一覧 */
    int row = 0;
    for (int i = 0; i < MAX_EN; i++) {
        const Enemy *e = &g->en[i];
        if (!e->alive) continue;
        snprintf(buf, sizeof buf, "%d %s %3dHP R%d%s", i + 1, e->heavy ? "WAR" : e->var == 1 ? "STK" : e->var == 2 ? "MED" : "RDR", e->hp, (int)e->rng, e->chg == 2 ? " *" : e->chg ? " !" : "");
        if (i == g->sel) gfx_text(f, ">", 214, 4 + row * 9, 1, RGB(255, 225, 90));
        gfx_text(f, buf, 222, 4 + row * 9, 1, e->chg == 2 ? RGB(255, 200, 90) : e->chg ? RGB(255, 110, 100) : (!e->heavy && e->var == 2) ? RGB(150, 235, 170) : RGB(235, 190, 180));
        row++;
    }
    {   /* 予告が出ている間は、対応を消えない表示で示す */
        int charge = 0, lock = 0;
        for (int i = 0; i < MAX_EN; i++) { if (g->en[i].alive && g->en[i].chg == 1) charge = 1; if (g->en[i].alive && g->en[i].chg == 2) lock = 1; }
        if (!g->bphase && (g->tick / 10) % 2 == 0) {   /* ボスの溜めと狙われが重なったら、2 行とも出す */
            if (charge) gfx_text_center(f, T("WARBIRD CHARGING: RAISE SHIELDS WITH SHD"), CX, lock ? 94 : 103, 1, RGB(255, 110, 100));
            if (lock) gfx_text_center(f, T("LOCKED ON: EVADE WITH EVA"), CX, 103, 1, RGB(255, 200, 90));
        }
    }
    if (g->msg_t > 0) draw_msg(f, g->msg, CX, 111, RGB(255, 245, 160));
    /* コマンド行 */
    gfx_rect(f, 0, 125, SCR_W, 15, RGB(8, 10, 22));
    gfx_rect(f, 0, 125, SCR_W, 1, RGB(60, 90, 140));
    gfx_text(f, T("CMD>"), 4, 129, 1, RGB(110, 255, 170));
    if (g->bphase) gfx_text(f, "...", 34, 129, 1, RGB(180, 190, 220));
    else {
        gfx_text(f, g->cmd, 34, 129, 1, RGB(255, 255, 255));
        if ((g->tick / 8) % 2 == 0) gfx_rect(f, 34 + g->cmdlen * 6, 129, 5, 7, RGB(255, 255, 255));
        if (g->cmdlen == 0) gfx_text(f, T("TYPE HELP"), 70, 129, 1, RGB(150, 165, 200));
    }
}

static void overlay(Frame *f, const char *t1, const char *t2, const char *t3) {
    gfx_rect(f, 40, 36, 240, 66, RGB(6, 10, 26));
    gfx_frame_rect(f, 40, 36, 240, 66, RGB(110, 140, 220));
    gfx_read_center(f, t1, CX, 44, 18, RGB(255, 255, 255));
    gfx_read_center(f, t2, CX, 68, 12, RGB(200, 220, 255));
    gfx_read_center(f, t3, CX, 84, 12, RGB(255, 210, 120));
}

static const char *const TUT_TEXT[TUT_LAST + 1] = {
    "",
    "WELCOME TO NOVA PATROL|THIS IS THE GALAXY MAP|PRESS ENTER",
    "NUMBERS ARE ENEMIES, B IS|A BASE, ? IS UNKNOWN|PRESS ENTER",
    "MOVE THE CURSOR|WITH THE ARROW KEYS|OR THE F Z X C KEYS",
    "PRESS 5 TO JUMP THE|CURSOR TO AN ENEMY SECTOR",
    "PRESS ENTER TO WARP|IT COSTS ENERGY AND DAYS",
    "THIS IS A BATTLE. ENEMIES ARE NUMBERED|THE YELLOW FRAME IS YOUR TARGET|PRESS ENTER",
    "TYPE PHA AND PRESS ENTER|TO FIRE PHASERS|LEFT/RIGHT CHANGES THE TARGET",
    "PRESS 5 TO FIRE A TORPEDO|STRONG, BUT YOU HAVE FEW",
    "PRESS 6 TO RAISE SHIELDS|SHD 20 SPENDS 20 ENERGY|IT DOES NOT USE UP YOUR TURN",
    "PRESS 7 TO EVADE|ENEMIES MISS MORE OFTEN",
    "NOW DESTROY THE RAIDERS|THEY FIGHT BACK. USE SHD",
    "WELL DONE. PRESS 8 TO|RETURN TO THE MAP",
    "TUTORIAL COMPLETE|PRESS ENTER FOR TITLE",
};

/* UTF-8 の 1 文字の長さ(バイト) */
static int u8len(const char *s) {
    unsigned char c = (unsigned char)*s;
    return c < 0x80 ? 1 : (c & 0xE0) == 0xC0 ? 2 : (c & 0xF0) == 0xE0 ? 3 : 1;
}

/* 行頭に来てはいけない記号(句読点、閉じ括弧、感嘆符など)か */
static int no_break_before(const char *s) {
    static const char *const NB[] = {"。", "、", "，", "．", "」", "』", "）", "！", "？", "：", "・", "ー", "ぁ", "ぃ", "ぅ", "ぇ", "ぉ", "っ", "ゃ", "ゅ", "ょ", "!", "?", ":", ".", ",", 0};
    for (int i = 0; NB[i]; i++) if (!strncmp(s, NB[i], strlen(NB[i]))) return 1;
    return 0;
}

/* 文を、幅 avail(px)に収めて折り返す。半角はスペースで、全角はどこでも折る。行数を返す。文字の大きさは px */
static int wrap_text(const char *s, int avail, int px, char out[][160], int maxlines) {
    int n = 0, len = 0, last_space = -1;
    out[0][0] = 0;
    while (*s) {
        int cl = u8len(s);
        if (len + cl >= 159) break;
        memcpy(out[n] + len, s, (size_t)cl);
        out[n][len + cl] = 0;
        if (gfx_read_width(out[n], px) > avail && len > 0 && !no_break_before(s)) {   /* はみ出す: ここで折る(行頭に来てはいけない記号は、はみ出させる) */
            int brk = len;
            int ascii = (unsigned char)*s < 0x80 && *s != ' ';
            if (ascii && last_space > 0) brk = last_space;
            char rest[160];
            int carry = len - (brk == last_space && ascii ? brk + 1 : brk);
            if (carry < 0) carry = 0;
            memcpy(rest, out[n] + len - carry, (size_t)carry);
            rest[carry] = 0;
            out[n][brk] = 0;
            if (++n >= maxlines) return n;
            memcpy(out[n], rest, (size_t)carry + 1);
            len = carry;
            last_space = -1;
            memcpy(out[n] + len, s, (size_t)cl);
            out[n][len + cl] = 0;
        }
        if (*s == ' ') last_space = len;
        len += cl;
        s += cl;
    }
    return n + 1;
}

/* 看板。text は '|' で段落に分ける(先頭の段落が見出し)。幅に収まれば、大きな文字で折り返し、収まらなければ、小さい文字で 1 段落 1 行。
   footer があれば、箱の下に 1 行足す。箱の位置と高さを返す */
static void draw_banner_ex(Frame *f, const char *text, int bx, int y, int bw, int maxh, const char *footer, int *out_y, int *out_h) {
    char para[4][160];
    int np = 0, len = 0;
    for (const char *p = text; ; p++) {
        if (*p == '|' || *p == 0) {
            para[np][len] = 0;
            if (++np >= 4 || *p == 0) break;
            len = 0;
        } else if (len < 158) para[np][len++] = *p;
    }
    const int px = gfx_ttf_ready() ? 13 : 16;   /* アウトラインフォントがなければ、ビットマップの 2 倍 */
    const int pitch = gfx_read_line_h(px);
    static char lines[12][160];
    int owner[12], nl = 0;
    for (int k = 0; k < np && nl < 12; k++) {
        static char tmp[8][160];
        int m = wrap_text(para[k], bw - 16, px, tmp, 8);
        for (int a = 0; a < m && nl < 12; a++) { memcpy(lines[nl], tmp[a], 160); owner[nl++] = k; }
    }
    int foot = footer ? 12 : 0;
    int h2 = nl * pitch + 10 + foot;
    if (h2 <= maxh) {
        int by = y;
        if (by + h2 > 138) by = 138 - h2;
        if (by < 6) by = 6;
        gfx_rect(f, bx, by, bw, h2, RGB(8, 12, 30));
        gfx_frame_rect(f, bx, by, bw, h2, RGB(110, 210, 255));
        for (int i = 0; i < nl; i++)
            gfx_read_center(f, lines[i], bx + bw / 2, by + 5 + i * pitch, px, owner[i] == 0 ? RGB(255, 245, 160) : RGB(228, 234, 250));
        if (footer) gfx_read_center(f, footer, bx + bw / 2, by + h2 - 13, 11, RGB(255, 210, 120));
        if (out_y) *out_y = by;
        if (out_h) *out_h = h2;
        return;
    }
    int n = np > 3 ? 3 : np;
    int h = n * 10 + 8 + foot;
    gfx_rect(f, bx, y, bw, h, RGB(8, 12, 30));
    gfx_frame_rect(f, bx, y, bw, h, RGB(110, 210, 255));   /* カーソルの黄色と区別する */
    for (int i = 0; i < n; i++)
        gfx_text_center(f, para[i], bx + bw / 2, y + 5 + i * 10, 1, i == 0 ? RGB(255, 245, 160) : RGB(215, 225, 245));
    if (footer) gfx_text_center(f, footer, bx + bw / 2, y + h - 11, 1, RGB(255, 210, 120));
    if (out_y) *out_y = y;
    if (out_h) *out_h = h;
}
static void draw_banner(Frame *f, const char *text, int bx, int y, int bw, int maxh) {
    draw_banner_ex(f, text, bx, y, bw, maxh, 0, 0, 0);
}

/* 1 行の知らせ: 幅に収まる最大の大きさ(13 → 11)で、中央に描く */
static void draw_msg(Frame *f, const char *m, int cx, int y, uint16_t col) {
    int px = 13;
    if (gfx_read_width(m, px) > 308) px = 11;
    gfx_read_center(f, m, cx, y, px, col);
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
    for (int i = 0; i < 70; i++) {   /* 背景の星: x と y を別のハッシュで決めて、画面全体に散らす */
        unsigned hx = hash32((unsigned)i * 2u + 11u), hy = hash32((unsigned)i * 2u + 12u);
        int br = 55 + (int)(hx >> 24) % 60;
        gfx_pixel(f, (int)(hx % SCR_W), (int)(hy % VIEW_H), RGB(br, br + 10, br + 50));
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
            int ft = g->gal_fvis[i] ? g->gal_feat[i] : FT_NONE;
            static const uint16_t FTBG[4] = {0, RGB(48, 22, 78), RGB(60, 44, 24), RGB(16, 50, 70)};
            static const uint16_t FTFG[4] = {0, RGB(190, 130, 255), RGB(210, 160, 90), RGB(100, 210, 240)};
            gfx_rect(f, px, py, cs - 1, cs - 1, ft ? FTBG[ft] : known ? RGB(16, 26, 52) : RGB(9, 12, 26));
            char t[2] = {0, 0};
            if (!known) gfx_read_center(f, "?", px + 10, py + 3, 14, ft ? FTFG[ft] : RGB(80, 90, 120));
            else if (g->gal_n[i] > 0) {
                t[0] = (char)('0' + g->gal_n[i]);
                gfx_read_center(f, t, px + 10, py + 3, 14, g->gal_heavy[i] ? RGB(255, 120, 255) : RGB(255, 90, 80));
                if (g->gal_heavy[i]) gfx_rect(f, px + 2, py + 2, 3, 3, RGB(255, 120, 255));
            } else if (g->gal_base[i]) gfx_read_center(f, "B", px + 10, py + 3, 14, RGB(90, 255, 140));
            else if (ft) { char gl[2] = {ft == FT_NEBULA ? 'N' : ft == FT_ASTEROID ? 'A' : 'S', 0}; gfx_read_center(f, gl, px + 10, py + 3, 14, FTFG[ft]); }
            else gfx_rect(f, px + 9, py + 9, 2, 2, RGB(70, 90, 130));
            if (g->gal_known[i] && g->gal_base[i] && g->gal_n[i] > 0) gfx_rect(f, px + cs - 6, py + 2, 3, 3, RGB(90, 255, 140));
            if (g->gal_known[i] && g->gal_siege[i]) {
                char t2[2] = {(char)('0' + g->gal_siege[i]), 0};
                if ((g->tick / 8) % 2 == 0) gfx_frame_rect(f, px, py, cs - 1, cs - 1, RGB(255, 80, 70));
                gfx_text(f, t2, px + cs - 8, py + cs - 9, 1, RGB(255, 140, 120));
            }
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
    char b[160];
    snprintf(b, sizeof b, T("DAYS LEFT %d"), g->days);
    gfx_text(f, b, rx, 6, 1, g->days <= 5 ? RGB(255, 100, 90) : RGB(255, 235, 150));
    bar2(f, rx, 18, 60, g->energy, MAX_ENERGY, RGB(80, 170, 255), T("ENERGY"));
    bar2(f, rx, 30, 60, g->hull, 100, g->hull > 35 ? RGB(90, 220, 110) : RGB(255, 80, 70), T("HULL"));
    snprintf(b, sizeof b, T("ENEMY LEFT %d"), game_enemies_total(g));
    gfx_text(f, b, rx, 44, 1, RGB(255, 120, 100));
    int idx = g->cy * GN + g->cx;
    int tft = g->gal_fvis[idx] ? g->gal_feat[idx] : FT_NONE;
    snprintf(b, sizeof b, T("TARGET %c%d  %s"), 'A' + g->cx, g->cy + 1, game_feature_name(tft));
    gfx_text(f, b, rx, 62, 1, RGB(255, 225, 90));
    if (!g->gal_known[idx] && tft == FT_NEBULA) gfx_text(f, T("NEBULA: SCANS FAIL"), rx, 72, 1, RGB(190, 130, 255));
    else if (!g->gal_known[idx]) {
        char sc[160];
        snprintf(sc, sizeof sc, T("NOT SCANNED  L: SCAN E%d"), lscan_cost(g));
        gfx_text(f, sc, rx, 72, 1, g->energy >= lscan_cost(g) ? RGB(140, 200, 230) : RGB(140, 150, 180));
    }
    else if (g->gal_n[idx]) {
        snprintf(b, sizeof b, T("RAIDERS %d%s"), g->gal_n[idx], g->gal_heavy[idx] ? T(" + WARBIRD") : "");
        gfx_text(f, b, rx, 72, 1, RGB(255, 110, 100));
    } else if (g->gal_base[idx]) {
        snprintf(b, sizeof b, T("STARBASE  STOCK %d"), g->gal_stock[idx]);
        gfx_text(f, b, rx, 72, 1, RGB(90, 255, 140));
    }
    else gfx_text(f, T("QUIET SECTOR"), rx, 72, 1, RGB(160, 180, 220));
    int d = cheb(g->gx, g->gy, g->cx, g->cy);
    if (d > 0) {
        int ok = g->energy >= cost_energy(g, d);
        snprintf(b, sizeof b, T("WARP E%d  D%d"), cost_energy(g, d), cost_days(d));
        gfx_text(f, b, rx, 82, 1, ok ? RGB(170, 230, 200) : RGB(255, 100, 90));
    } else gfx_text(f, T("HERE"), rx, 82, 1, RGB(120, 190, 255));
    int sg = -1;
    for (int i = 0; i < GN * GN; i++) if (g->gal_siege[i]) sg = i;
    if (sg >= 0) {
        snprintf(b, sizeof b, T("ALERT! BASE %c%d UNDER ATTACK"), 'A' + sg % GN, sg / GN + 1);
        gfx_text(f, b, rx, 102, 1, RGB(255, 110, 100));
        snprintf(b, sizeof b, T("%d DAYS LEFT. FREE IT NOW"), g->gal_siege[sg]);
        gfx_text(f, b, rx, 111, 1, RGB(255, 170, 150));
    } else {
        gfx_text(f, T("BASE STOCK IS LIMITED. EACH"), rx, 103, 1, RGB(160, 180, 220));
        gfx_text(f, T("REFILL USES ONE"), rx, 112, 1, RGB(160, 180, 220));
    }
    if (g->msg_t > 0) draw_msg(f, g->msg, SCR_W / 2, 126, RGB(255, 245, 160));
    if (!g->tut && g->gal_base[g->gy * GN + g->gx] && g->upg != UP_ALL && g->gal_stock[g->gy * GN + g->gx] >= game_tune.upg_stock)
        gfx_text(f, T("U: STARBASE REFIT"), rx, 92, 1, RGB(120, 230, 150));
    if (!g->tut && g->msg_t <= 0) {   /* 勲章をいま狙えているか(金色が点灯)。知らせが出ている間は、重なるので隠す */
        static const char *const TAG[5] = {"SW", "UN", "BG", "IH", "FR"};
        const char *lab = T("MEDALS");
        int lw = gfx_text_width(lab, 1), tw = 0;
        for (int i = 0; i < 5; i++) { int w = gfx_text_width(T(TAG[i]), 1); if (w > tw) tw = w; }
        int with_text = lw + 5 + 5 * (7 + 3 + tw) + 4 * 3 <= 162;   /* 札の文字まで入るか。入らなければ、アイコンだけ */
        gfx_text(f, lab, rx, 121, 1, RGB(185, 200, 235));
        int x = rx + lw + 5;
        for (int i = 0; i < 5; i++) {
            uint16_t col = (g->medal_live >> i) & 1 ? RGB(255, 230, 90) : RGB(70, 80, 110);
            draw_medal_icon(f, i, x, 122, col);
            if (with_text) { gfx_text(f, T(TAG[i]), x + 10, 121, 1, col); x += 10 + tw + 3; }
            else x += 7 + 10;
        }
    }
    buttons(g, f);
}

static void draw_brief(const Game *g, Frame *f) {
    char b[160];
    int sectors = 0;
    for (int i = 0; i < GN * GN; i++) sectors += g->gal_n[i] > 0 ? 1 : 0;
    gfx_rect(f, 14, 8, 292, 154, RGB(6, 10, 26));
    gfx_frame_rect(f, 14, 8, 292, 154, RGB(110, 210, 255));
    gfx_read_center(f, T("MISSION BRIEFING"), CX, 14, 18, RGB(255, 245, 160));
    gfx_read_center(f, T("RAIDERS HAVE INVADED THE GALAXY."), CX, 36, 12, RGB(215, 225, 245));
    snprintf(b, sizeof b, T("%d SHIPS IN %d SECTORS. A WARBIRD"), game_enemies_total(g), sectors);
    gfx_read_center(f, b, CX, 50, 12, RGB(255, 140, 130));
    gfx_read_center(f, T("LEADS THEM FROM A FAR CORNER."), CX, 64, 12, RGB(255, 140, 130));
    snprintf(b, sizeof b, T("DESTROY THEM ALL IN %d DAYS."), g->days);
    gfx_read_center(f, b, CX, 82, 12, RGB(255, 245, 160));
    gfx_read_center(f, T("BASES RESUPPLY YOU. SAVE THEM FROM"), CX, 100, 12, RGB(215, 225, 245));
    gfx_read_center(f, T("SIEGE BEFORE THE TIMER RUNS OUT."), CX, 114, 12, RGB(215, 225, 245));
    snprintf(b, sizeof b, T("%s NO. %d   LEVEL %s"), g->daily ? T("DAILY GALAXY") : T("GALAXY"), g->gal_id, game_level_name(g->lvl));
    gfx_read_center(f, b, CX, 131, 12, RGB(120, 230, 150));
    if ((g->tick / 15) % 2 == 0) gfx_read_center(f, T("ENTER: LAUNCH   ESC: BACK"), CX, 147, 12, RGB(255, 210, 120));
}

static void draw_result(const Game *g, Frame *f, int win) {
    char b[160];
    gfx_rect(f, 10, 4, 300, 162, RGB(6, 10, 26));
    gfx_frame_rect(f, 10, 4, 300, 162, win ? RGB(110, 210, 255) : RGB(220, 110, 100));
    if (win) {
        static const uint16_t RK[4] = {RGB(190, 190, 200), RGB(120, 200, 255), RGB(130, 255, 160), RGB(255, 230, 90)};
        gfx_read_center(f, T("GALAXY CLEAR"), CX, 6, 18, RGB(255, 255, 255));
        gfx_read_center(f, epilogue(g), CX, 26, 12, RGB(185, 200, 235));
        gfx_read(f, T("RANK"), 30, 38, 11, RGB(185, 200, 235));
        gfx_text(f, game_rank_name(g->rank), 30, 48, 4, RK[g->rank]);
        snprintf(b, sizeof b, T("SCORE %d"), g->score);
        gfx_text(f, b, 84, 41, 2, RGB(255, 255, 255));
        if (g->demo || g->autop) gfx_read(f, T("AUTOPLAY: NOT RECORDED"), 84, 59, 12, RGB(165, 180, 215));
        else if (g->new_best) { if ((g->tick / 10) % 2 == 0) gfx_read(f, T("NEW BEST!"), 84, 59, 12, RGB(255, 230, 90)); }
        else if (g->daily) { snprintf(b, sizeof b, T("DAILY BEST %d"), g->rec_daily_best); gfx_read(f, b, 84, 59, 12, RGB(165, 180, 215)); }
        else { snprintf(b, sizeof b, T("BEST %s %d"), game_rank_name(g->rec_rank[g->lvl]), g->rec_best[g->lvl]); gfx_read(f, b, 84, 59, 12, RGB(165, 180, 215)); }
        snprintf(b, sizeof b, "%s", game_level_name(g->lvl));
        gfx_read(f, b, 232, 45, 12, RGB(120, 230, 150));
        snprintf(b, sizeof b, T("BONUS %d/%d"), g->bonus_done, g->bonus_total);
        gfx_read(f, b, 232, 59, 12, RGB(255, 225, 120));
        snprintf(b, sizeof b, T("DAYS LEFT %d  HULL %d  RAIDERS %d  WRECKS %d"), g->days, g->hull, g->kills, g->wrecks);
        gfx_read_center(f, b, CX, 77, 12, RGB(200, 220, 255));
        static const char *const MN[5] = {"SWIFT      10+ DAYS LEFT", "UNBROKEN   NO SHIP LOST", "BASE GUARD SAVED A BASE, LOST NONE",
                                          "IRON HULL  NEVER BELOW 50", "FRUGAL     150+ ENERGY LEFT"};
        for (int i = 0; i < 5; i++) {
            int got = (g->medals >> i) & 1;
            uint16_t col = got ? RGB(255, 230, 90) : RGB(120, 132, 165);
            draw_medal_icon(f, i, 34, 95 + i * 11, col);
            gfx_read(f, T(MN[i]), 46, 93 + i * 11, 11, got ? RGB(255, 230, 90) : RGB(165, 178, 210));
        }
        { char ft[160]; snprintf(ft, sizeof ft, T("ENTER: TITLE   R: RETRY GALAXY %d"), g->gal_id); gfx_read_center(f, ft, CX, 151, 11, RGB(255, 210, 120)); }
    } else {
        gfx_read_center(f, T("OUT OF TIME"), CX, 10, 18, RGB(255, 255, 255));
        int flag = 0;
        for (int i = 0; i < GN * GN; i++) flag += g->gal_heavy[i] && g->gal_n[i] ? 1 : 0;
        snprintf(b, sizeof b, T("ENEMIES LEFT %d   WARBIRD %s"), game_enemies_total(g), flag ? T("ALIVE") : T("DOWN"));
        gfx_read_center(f, b, CX, 33, 12, RGB(255, 170, 150));
        snprintf(b, sizeof b, T("SHIPS LOST %d   REFILLS %d   BASES LOST %d"), g->wrecks, g->refills, g->bases_lost);
        gfx_read_center(f, b, CX, 48, 12, RGB(200, 220, 255));
        const char *t1, *t2;
        if (g->wrecks >= 2) { t1 = T("EACH LOST SHIP COSTS DAYS."); t2 = T("RAISE SHD OR RETREAT BEFORE HULL IS LOW."); }
        else if (g->refills >= 4) { t1 = T("REFILLS AND LONG WARPS EAT DAYS."); t2 = T("USE TORPEDOES UP CLOSE TO END FIGHTS FAST."); }
        else if (g->bases_lost >= 1) { t1 = T("A BASE FELL. FREE A BASE UNDER SIEGE FIRST."); t2 = T("IT RESTOCKS THE BASE AND GIVES 2 TORPEDOES."); }
        else { t1 = T("WARP STRAIGHT TO ENEMIES. DO NOT WANDER."); t2 = T("PHA IS WEAK FAR AWAY. TORPEDOES HIT HARD."); }
        gfx_read_center(f, T("THE RAIDERS HOLD THE GALAXY. FOR NOW."), CX, 66, 12, RGB(185, 200, 235));
        gfx_read_center(f, T("HINT"), CX, 86, 12, RGB(255, 230, 90));
        gfx_read_center(f, t1, CX, 101, 12, RGB(225, 232, 248));
        gfx_read_center(f, t2, CX, 115, 12, RGB(225, 232, 248));
        if (g->lvl != LV_EASY) gfx_read_center(f, T("TRY EASY IF THE FIGHTS FEEL TOUGH."), CX, 132, 12, RGB(120, 230, 150));
        { char ft[160]; snprintf(ft, sizeof ft, T("ENTER: TITLE   R: RETRY GALAXY %d"), g->gal_id); gfx_read_center(f, ft, CX, 151, 11, RGB(255, 210, 120)); }
    }
}

/* シールドの色: 張られている間、戦闘の背景に青みを、ごく薄く重ねる。縁ほど少し濃く(泡のように)、
   シールドが減ると薄くなる。被弾した瞬間は、少しだけ明るくなる */
static void shield_tint(const Game *g, Frame *f) {
    if (g->shield <= 0) return;
    int a0 = g->shield * 30 / 100;                                  /* 0..30 / 256: 最大でも約 12% */
    int dt = g->tick - g->last_hit;
    if (g->last_hit > 0 && dt >= 0 && dt < 10) a0 += (10 - dt) * 4;   /* 被弾の瞬間 */
    if (a0 < 2) return;
    const int tr = 70 >> 3, tg = 150 >> 2, tb = 255 >> 3;           /* 青みがかった色(RGB565 の各成分) */
    for (int y = 0; y < VIEW_H; y++) {
        int dy = (y - VIEW_H / 2) * 256 / (VIEW_H / 2);              /* -256..256 */
        for (int x = 0; x < SCR_W; x++) {
            int dx = (x - SCR_W / 2) * 256 / (SCR_W / 2);
            int d2 = (dx * dx + dy * dy) >> 8;                       /* 0..512。縁ほど大きい */
            int e = d2 > 256 ? 256 : d2;
            int a = a0 * (100 + 156 * e / 256) / 256;               /* 中央は 4 割、縁は全力 */
            if (a <= 0) continue;
            uint16_t p = f->px[y][x];
            int r = (p >> 11) & 31, gg = (p >> 5) & 63, b = p & 31;
            r += ((tr - r) * a) >> 8; gg += ((tg - gg) * a) >> 8; b += ((tb - b) * a) >> 8;
            f->px[y][x] = (uint16_t)((r << 11) | (gg << 5) | b);
        }
    }
}

/* 星雲の背景: 紫・桃・青のもやが、ゆっくり横に流れる。模様は最初の 1 回だけ作る(画像ファイルは使わない) */
#define NEB_W 160
#define NEB_H 70
static unsigned char neb_a[NEB_H][NEB_W], neb_c[NEB_H][NEB_W];
static int neb_ready;
static unsigned hsh(unsigned a);

/* 横にくり返せる値ノイズ(period 個の格子で 1 周) */
static float vnoise(float x, float y, int period, unsigned seed) {
    int ix = (int)floorf(x), iy = (int)floorf(y);
    float fx = x - (float)ix, fy = y - (float)iy;
    fx = fx * fx * (3 - 2 * fx); fy = fy * fy * (3 - 2 * fy);
    unsigned h00 = hsh(seed + (unsigned)(((ix % period) + period) % period) * 374761393u + (unsigned)iy * 668265263u) & 255u;
    unsigned h10 = hsh(seed + (unsigned)((((ix + 1) % period) + period) % period) * 374761393u + (unsigned)iy * 668265263u) & 255u;
    unsigned h01 = hsh(seed + (unsigned)(((ix % period) + period) % period) * 374761393u + (unsigned)(iy + 1) * 668265263u) & 255u;
    unsigned h11 = hsh(seed + (unsigned)((((ix + 1) % period) + period) % period) * 374761393u + (unsigned)(iy + 1) * 668265263u) & 255u;
    float a = (float)h00 + ((float)h10 - (float)h00) * fx, b = (float)h01 + ((float)h11 - (float)h01) * fx;
    return a + (b - a) * fy;
}
static float fbm(int x, int y, unsigned seed) {
    float sum = 0, amp = 0.5f, norm = 0;
    int period = 4;
    float cell = (float)NEB_W / (float)period;
    for (int o = 0; o < 4; o++) {
        sum += amp * vnoise((float)x / cell, (float)y / cell, period, seed + (unsigned)o * 131u);
        norm += amp; amp *= 0.5f; period *= 2; cell *= 0.5f;
    }
    return sum / norm;
}
static void nebula_init(void) {
    for (int y = 0; y < NEB_H; y++)
        for (int x = 0; x < NEB_W; x++) {
            float n = fbm(x, y * 2, 11u);                     /* 濃さ */
            float c = fbm(x, y * 2, 777u);                    /* 色(紫 → 桃 → 青) */
            int a = (int)((n - 92.0f) * 1.9f);
            neb_a[y][x] = (unsigned char)(a < 0 ? 0 : a > 110 ? 110 : a);
            neb_c[y][x] = (unsigned char)(c < 0 ? 0 : c > 255 ? 255 : c);
        }
    neb_ready = 1;
}
static void nebula_fx(const Game *g, Frame *f) {
    if (!neb_ready) nebula_init();
    int off = g->tick / 7;                                    /* ゆっくり横に流れる */
    for (int y = 0; y < VIEW_H; y++) {
        const unsigned char *ra = neb_a[(y >> 1) % NEB_H], *rc = neb_c[(y >> 1) % NEB_H];
        for (int x = 0; x < SCR_W; x++) {
            int sx = ((x >> 1) + off) % NEB_W;
            int a = ra[sx] + 10;                              /* 全体にも、ごく薄いもや */
            int c = rc[sx];
            /* 色: 紫(150,60,210) と 桃(235,90,170)、濃いところは青(70,100,240)に寄る */
            int r = 150 + (85 * c >> 8), gg = 60 + (30 * c >> 8), b = 210 - (40 * c >> 8);
            if (ra[sx] > 70) { r = (r * 2 + 70) / 3; gg = (gg * 2 + 100) / 3; b = (b * 2 + 240) / 3; }
            uint16_t p = f->px[y][x];
            int pr = (p >> 11) & 31, pg = (p >> 5) & 63, pb = p & 31;
            pr += (((r >> 3) - pr) * a) >> 8; pg += (((gg >> 2) - pg) * a) >> 8; pb += (((b >> 3) - pb) * a) >> 8;
            f->px[y][x] = (uint16_t)((pr << 11) | (pg << 5) | pb);
        }
    }
}

/* イオン嵐のノイズ: 細かい火花、流れる筋、ときどき走る稲妻。時間だけで決まる(状態を変えない) */
static unsigned hsh(unsigned a) { a ^= a >> 16; a *= 0x7feb352du; a ^= a >> 15; a *= 0x846ca68bu; a ^= a >> 16; return a; }
static void storm_noise(const Game *g, Frame *f) {
    unsigned t = (unsigned)g->tick;
    static const uint16_t SP[4] = {RGB(120, 225, 255), RGB(235, 245, 255), RGB(70, 150, 205), RGB(40, 100, 150)};
    for (unsigned i = 0; i < 100; i++) {   /* 火花 */
        unsigned h = hsh(t * 977u + i * 7919u);
        int x = (int)(h % SCR_W), y = (int)((h >> 10) % VIEW_H);
        gfx_pixel(f, x, y, SP[(h >> 20) & 3]);
        if (((h >> 24) & 7) == 0) gfx_pixel(f, x + 1, y, SP[(h >> 20) & 3]);
    }
    for (unsigned k = 0; k < 3; k++) {   /* 流れる筋 */
        unsigned h = hsh((t / 2u) * 31u + k * 104729u);
        int y = (int)(h % VIEW_H), x = (int)((h >> 8) % SCR_W), len = 16 + (int)((h >> 17) % 60);
        gfx_rect(f, x, y, len, 1, RGB(36, 96, 136));
    }
    if (t % 130u < 3u) {   /* 稲妻: 130 フレームに 1 回、3 フレームだけ */
        unsigned h = hsh(t / 130u + 17u);
        int x = 30 + (int)(h % 260);
        for (int y = 0; y < 120; y += 10) {
            h = hsh(h + (unsigned)y);
            x += (int)(h % 17u) - 8;
            gfx_rect(f, x, y, 2, 11, RGB(220, 240, 255));
            gfx_rect(f, x - 1, y, 1, 11, RGB(90, 170, 230));
        }
    }
}

/* 記録の画面: 難易度ごとの成績と、通算 */
static void draw_stats(const Game *g, Frame *f) {
    char b[160];
    gfx_rect(f, 0, 0, SCR_W, SCR_H, RGB(8, 12, 28));
    gfx_frame_rect(f, 4, 2, SCR_W - 8, SCR_H - 4, RGB(110, 140, 220));
    gfx_read_center(f, T("RECORDS"), CX, 6, 18, RGB(255, 245, 160));
    gfx_text(f, T("LEVEL"), 12, 30, 1, RGB(150, 170, 220));
    gfx_text(f, T("WON"), 62, 30, 1, RGB(150, 170, 220));
    gfx_text(f, T("RATE"), 104, 30, 1, RGB(150, 170, 220));
    gfx_text(f, T("BEST"), 146, 30, 1, RGB(150, 170, 220));
    gfx_text(f, T("DAYS LEFT MAX/AVG"), 208, 30, 1, RGB(150, 170, 220));
    static const uint16_t LVCOL[LV_COUNT] = {RGB(120, 230, 150), RGB(255, 230, 120), RGB(255, 120, 110)};
    for (int i = 0; i < LV_COUNT; i++) {
        int y = 42 + i * 12, won = g->rec_clear[i], played = won + g->rs.lose[i];
        gfx_text(f, game_level_name(i), 12, y, 1, LVCOL[i]);
        snprintf(b, sizeof b, "%d/%d", won, played);
        gfx_text(f, b, 62, y, 1, RGB(215, 225, 245));
        if (played > 0) snprintf(b, sizeof b, "%d%%", won * 100 / played); else snprintf(b, sizeof b, "-");
        gfx_text(f, b, 104, y, 1, RGB(215, 225, 245));
        if (g->rec_best[i] > 0) snprintf(b, sizeof b, "%s %d", game_rank_name(g->rec_rank[i]), g->rec_best[i]); else snprintf(b, sizeof b, "-");
        gfx_text(f, b, 146, y, 1, RGB(215, 225, 245));
        if (won > 0) { int a10 = g->rs.dsum[i] * 10 / won; snprintf(b, sizeof b, "%d / %d.%d", g->rs.dbest[i], a10 / 10, a10 % 10); } else snprintf(b, sizeof b, "-");
        gfx_text(f, b, 208, y, 1, RGB(215, 225, 245));
    }
    snprintf(b, sizeof b, T("RAIDERS %d   WARBIRDS %d   BASES SAVED %d"), g->rs.kills, g->rs.warbirds, g->rs.saved);
    gfx_text_center(f, b, CX, 83, 1, RGB(200, 220, 255));
    snprintf(b, sizeof b, T("WIN STREAK %d   BEST STREAK %d   GAMES %d"), g->rs.streak, g->rs.sbest, g->rec_starts);
    gfx_text_center(f, b, CX, 95, 1, RGB(200, 220, 255));
    snprintf(b, sizeof b, T("BONUS CLEARED %d OF %d"), g->rs.bonus_done, g->rs.bonus_total);
    gfx_text_center(f, b, CX, 106, 1, RGB(255, 225, 120));
    gfx_text_center(f, T("MEDALS EARNED"), CX, 118, 1, RGB(255, 230, 90));
    snprintf(b, sizeof b, T("SWIFT %d   UNBROKEN %d   BASE GUARD %d"), g->rs.medal[0], g->rs.medal[1], g->rs.medal[2]);
    gfx_text_center(f, b, CX, 129, 1, RGB(255, 230, 90));
    snprintf(b, sizeof b, T("IRON HULL %d   FRUGAL %d"), g->rs.medal[3], g->rs.medal[4]);
    gfx_text_center(f, b, CX, 139, 1, RGB(255, 230, 90));
    gfx_text_center(f, T("ENTER: BACK"), CX, 153, 1, RGB(255, 210, 120));
}

static void draw_settings(const Game *g, Frame *f) {
    gfx_rect(f, 0, 0, SCR_W, SCR_H, RGB(4, 6, 16));
    gfx_read_center(f, T("SETTINGS"), CX, 6, 18, RGB(255, 255, 255));
    static const char *const SET_NAME[4] = {"LANGUAGE", "BGM", "SE", "VOICE"};
    for (int i = 0; i < 4; i++) {
        int y = 32 + i * 28, sel = i == g->set_sel;
        if (sel) { gfx_rect(f, 14, y - 5, 292, 25, RGB(18, 30, 62)); gfx_frame_rect(f, 14, y - 5, 292, 25, RGB(110, 140, 220)); }
        gfx_read(f, T(SET_NAME[i]), 24, y, 13, sel ? RGB(255, 230, 120) : RGB(190, 205, 235));
        if (i == 0) {
            char lb[40];
            snprintf(lb, sizeof lb, "< %s >", g->lang == LANG_JA ? T("JAPANESE") : T("ENGLISH"));
            gfx_read(f, lb, 100, y, 13, RGB(255, 255, 255));
            continue;
        }
        int s = i - 1, on = g->snd_on[s];
        gfx_read(f, on ? T("ON") : T("OFF"), 100, y, 13, on ? RGB(120, 230, 150) : RGB(150, 120, 120));
        for (int k = 0; k < 10; k++) {
            uint16_t c = !on ? RGB(50, 54, 70) : k < g->snd_vol[s] ? RGB(90, 180, 255) : RGB(30, 40, 66);
            gfx_rect(f, 150 + k * 12, y + 2, 10, 10, c);
        }
        char nb[8];
        snprintf(nb, sizeof nb, "%d", g->snd_vol[s]);
        gfx_read(f, nb, 280, y, 13, on ? RGB(255, 255, 255) : RGB(120, 120, 140));
    }
    const char *ft = T("F/X:SELECT Z/C:CHANGE ENTER:ON/OFF ESC:BACK");
    if (gfx_ttf_ready() && gfx_read_width(ft, 11) <= 314) gfx_read_center(f, ft, CX, 148, 11, RGB(255, 210, 120));
    else gfx_text_center(f, ft, CX, 152, 1, RGB(255, 210, 120));
}

void game_render(const Game *g, Frame *f) {
    lang_set(g->lang);
    if (g->state == ST_STATS) { draw_stats(g, f); return; }
    if (g->state == ST_SETTINGS) { draw_settings(g, f); return; }
    if (g->state == ST_TITLE) {
        Game t = *g;
        t.yaw = g->tick * 0.006f; t.pitch = sinf(g->tick * 0.01f) * 0.2f; t.has_base = 0;
        memset(t.en, 0, sizeof t.en);
        draw_world(&t, f, 0);
        gfx_rect(f, 0, VIEW_H, SCR_W, SCR_H - VIEW_H, RGB(14, 16, 26));
        gfx_rect(f, 0, VIEW_H, SCR_W, 1, RGB(70, 90, 140));
        gfx_text_center(f, T("NOVA PATROL"), CX, 20, 3, RGB(130, 200, 255));
        {   /* 題名の下の飾り罫: 中央にひし形、両端に短い縦線 */
            const uint16_t c1 = RGB(120, 190, 255), c2 = RGB(60, 100, 160);
            gfx_rect(f, 36, 49, 112, 1, c1); gfx_rect(f, 172, 49, 112, 1, c1);
            gfx_rect(f, 60, 52, 88, 1, c2); gfx_rect(f, 172, 52, 88, 1, c2);
            gfx_rect(f, 36, 46, 1, 7, c1); gfx_rect(f, 283, 46, 1, 7, c1);
            for (int d = 0; d < 5; d++) {   /* ひし形(高さ 9) */
                int w = d <= 2 ? d : 4 - d;
                gfx_rect(f, CX - w, 46 + d, 2 * w + 1, 1, RGB(255, 230, 120));
                gfx_rect(f, CX - w, 54 - d, 2 * w + 1, 1, RGB(255, 230, 120));
            }
            gfx_rect(f, 150, 50, 3, 1, c2); gfx_rect(f, 167, 50, 3, 1, c2);
        }
        static const char *const ITEMS[5] = {"CONTINUE", "START GAME", "DAILY GALAXY", "TUTORIAL", "AUTOPLAY DEMO"};
        int n = 4 + g->can_continue, first = g->can_continue ? 0 : 1, step = n == 5 ? 12 : 14;
        for (int i = 0; i < n; i++) {
            int y = (n == 5 ? 54 : 55) + i * step, sel = i == g->menu;
            const char *label = T(ITEMS[first + i]);
            gfx_read_center(f, label, CX, y, 13, sel ? RGB(255, 230, 120) : RGB(170, 185, 220));
            if (sel && (g->tick / 12) % 2 == 0) gfx_read(f, ">", CX - gfx_read_width(label, 13) / 2 - 12, y, 13, RGB(255, 230, 120));
        }
        {
            static const uint16_t LVCOL[LV_COUNT] = {RGB(120, 230, 150), RGB(255, 230, 120), RGB(255, 120, 110)};
            char dm[160];
            snprintf(dm, sizeof dm, "< %s >", game_level_name(g->lvl));
            gfx_read_center(f, dm, CX, n == 5 ? 116 : 113, 12, LVCOL[g->lvl]);
            int item = g->menu - g->can_continue;   /* -1: CONTINUE、0: START、1: DAILY ... */
            if (item < 0) snprintf(dm, sizeof dm, T("SAVED: %d DAYS LEFT  %d RAIDERS  %s"), g->cont_days, g->cont_enemies, game_level_name(g->cont_lvl));
            else if (item == 1) {   /* 毎日の銀河: 今日の番号と、今日のベスト */
                int ymd = g->today > 0 ? g->today : 20260101;
                int best = g->rec_daily_ymd == ymd ? g->rec_daily_best : 0;
                if (best > 0) snprintf(dm, sizeof dm, T("TODAY NO. %d   BEST %d"), daily_id(ymd), best);
                else snprintf(dm, sizeof dm, T("TODAY NO. %d   NOT PLAYED YET"), daily_id(ymd));
            } else if (g->rec_best[g->lvl] > 0) snprintf(dm, sizeof dm, T("BEST %s %d  CLEARS %d  GAMES %d"), game_rank_name(g->rec_rank[g->lvl]), g->rec_best[g->lvl], g->rec_clear[g->lvl], g->rec_starts);
            else snprintf(dm, sizeof dm, T("CLEAR THE GALAXY IN %d DAYS"), game_start_days(g));
            gfx_read_center(f, dm, CX, n == 5 ? 127 : 126, 11, RGB(180, 198, 235));
        }
        {
            const char *ft = T("F/X:MOVE Z/C:LEVEL R:RECS S:SETTINGS ESC:QUIT");
            if (gfx_ttf_ready() && gfx_read_width(ft, 11) <= 314) gfx_read_center(f, ft, CX, 150, 11, RGB(180, 198, 235));
            else gfx_text_center(f, ft, CX, 153, 1, RGB(170, 190, 230));
        }
        return;
    }
    int under = g->state == ST_PAUSE ? g->prev_state : g->state;
    if (under == ST_EVENT || under == ST_BRIEF || under == ST_REFIT) under = ST_MAP;
    if (under == ST_MAP) render_map(g, f);
    else {
        float streak = under == ST_WARP ? (float)(45 - (g->warp_t > 45 ? 45 : g->warp_t)) / 8.0f + 1.0f : 0;
        draw_world(g, f, streak);
        if (under == ST_PLAY && cur_feat(g) == FT_NEBULA) nebula_fx(g, f);   /* 星雲のもや */
        if (under == ST_PLAY) shield_tint(g, f);   /* シールド展開中の背景の色 */
        if (under == ST_PLAY && cur_feat(g) == FT_STORM) storm_noise(g, f);   /* 画面の文字より下に重ねる */
        if (under != ST_WARP) hud(g, f);
        buttons(g, f);
    }
    if (g->state == ST_EVENT) draw_banner(f, T(EV_TEXT[g->ev_kind % 4]), 20, 82, 280, 120);
    if (g->state == ST_MAP && g->story_id > 0) {   /* 傍受した通信 */
        int by, bh;
        gfx_rect(f, 8, 4, 304, 134, RGB(4, 6, 16));   /* 後ろの地図の文字を隠す */
        draw_banner_ex(f, game_story_text(g->story_id), 16, 40, 288, 128, (g->tick / 15) % 2 == 0 ? T("PRESS ANY KEY") : " ", &by, &bh);
    }
    if (g->tut && (under == ST_MAP || under == ST_PLAY)) {
        /* 地図の上に重ねるとカーソルを隠すので、地図では右のパネルに出す */
        if (under == ST_MAP) draw_banner(f, T(TUT_TEXT[g->tut]), 150, 62, 168, 76);
        else draw_banner(f, T(TUT_TEXT[g->tut]), 20, 74, 280, 62);
    }
    if (g->autop && (under == ST_MAP || under == ST_PLAY)) {
        gfx_rect(f, 252, 128, 64, 11, RGB(70, 20, 30));
        gfx_frame_rect(f, 252, 128, 64, 11, RGB(255, 110, 100));
        gfx_text_center(f, g->demo ? T("DEMO") : T("AUTO"), 284, 130, 1, RGB(255, 190, 170));
    }
    if (g->state == ST_PAUSE) {
        char b[160];
        snprintf(b, sizeof b, T("A: AUTO %s   S: SETTINGS"), g->autop ? T("ON") : T("OFF"));
        overlay(f, T("PAUSED"), b, (g->tut || g->demo) ? T("ENTER: RESUME  ESC: QUIT") : T("ENTER: RESUME  ESC: SAVE, QUIT"));
    }
    if (g->toast_t > 0 && (g->state == ST_MAP || g->state == ST_PLAY)) {   /* 勲章の知らせ */
        uint16_t col = g->toast_bad ? RGB(255, 130, 110) : RGB(255, 230, 90);
        gfx_rect(f, 30, 94, 260, 22, RGB(6, 10, 26));
        gfx_frame_rect(f, 30, 94, 260, 22, col);
        draw_msg(f, g->toast, CX, 98, col);
    }
    if (g->boss_t > 0 && g->state == ST_PLAY) {   /* 旗艦を倒した演出 */
        uint16_t col = (g->boss_t / 6) % 2 ? RGB(255, 240, 150) : RGB(255, 150, 90);
        if (g->boss_t > 85) gfx_frame_rect(f, 0, 0, SCR_W, VIEW_H, RGB(255, 255, 255));
        gfx_rect(f, 50, 40, 220, 34, RGB(6, 10, 26));
        gfx_frame_rect(f, 50, 40, 220, 34, col);
        gfx_read_center(f, T("WARBIRD DOWN!"), CX, 44, 18, col);
        gfx_text_center(f, T("THE FLAGSHIP IS DESTROYED"), CX, 64, 1, RGB(200, 220, 255));
    }
    if (g->state == ST_REFIT) {
        gfx_rect(f, 16, 10, 288, 122, RGB(6, 10, 26));
        gfx_frame_rect(f, 16, 10, 288, 122, RGB(110, 210, 255));
        gfx_read_center(f, T("STARBASE REFIT"), CX, 14, 18, RGB(255, 245, 160));
        char b[160];
        snprintf(b, sizeof b, T("COST: %d STOCK + %d DAY.  STOCK HERE %d"), game_tune.upg_stock, game_tune.upg_days, refit_stock_here(g));
        gfx_read_center(f, b, CX, 34, 12, RGB(200, 220, 255));
        for (int i = 0; i < 5; i++) {
            int y = 50 + i * 14, own = (g->upg >> i) & 1, sel = i == g->ref_sel;
            uint16_t col = own ? RGB(110, 130, 110) : sel ? RGB(255, 230, 120) : RGB(190, 205, 235);
            if (sel) gfx_rect(f, 24, y - 3, 272, 12, RGB(28, 40, 76));
            snprintf(b, sizeof b, lang_get() == LANG_JA ? "%s　%s" : "%-8s %s", T(UP_NAME[i]), T(UP_DESC[i]));
            gfx_read(f, b, 34, y - 2, 12, col);
            if (own) gfx_read(f, T("INSTALLED"), 232, y - 2, 12, RGB(120, 230, 150));
        }
        gfx_read_center(f, T("F/X: SELECT   ENTER: BUY   ESC: BACK"), CX, 120, 11, RGB(255, 210, 120));
    }
    if (g->state == ST_BRIEF) draw_brief(g, f);
    else if (g->state == ST_WIN) draw_result(g, f, 1);
    else if (g->state == ST_LOSE) draw_result(g, f, 0);
}
