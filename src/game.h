#ifndef GAME_H
#define GAME_H
#include "gfx.h"
#include <stddef.h>

#define TICKS_PER_SEC 30
#define VIEW_H 140
#define MAX_EN 8
#define MAX_BOLT 24
#define MAX_PART 120
#define N_STARS_BASE 140
#define N_STARS 520
#define GN 6              /* 銀河は GN x GN の宙域 */
#define MAX_ENERGY 300
#define MAX_TORPS 8

/* ゲームバランスの調整表(初期値は game.c)。試験が書き換えて、数値の影響を測れる */
typedef struct {
    int days;                                   /* 期限(日) */
    int raider_dmg, heavy_dmg, charge_dmg;      /* 敵の弾の威力 */
    int hit_near, hit_far, hit_near_evade, hit_far_evade;   /* 命中率(%) */
    int phaser_x10;                             /* フェイザーの威力の倍率(10 倍) */
    int shield_cost_x10;                        /* シールド 1 点あたりのエネルギー(10 倍。10 で等倍) */
    int dc_cost, dc_heal;                       /* ダメコン */
    int stock_base, stock_start, stock_max;     /* 基地の補給の在庫 */
    int event_unknown_pct, event_known_pct;     /* イベントが起きる確率(%)。調べていない宙域 / 調べ済みの宙域 */
    int siege_pct, siege_days, reinforce_every; /* 基地の包囲、増援の間隔(日) */
    int raider_hp, heavy_hp;
    int warp_energy, wreck_days, wreck_hull;
    int shield_absorb_x10, shield_regen, shield_free;
    int lscan_base, lscan_per;                  /* 長距離スキャンのエネルギー(基本 + 距離ごと) */
    int feat_mask;                              /* 使う特徴(1=星雲 2=小惑星帯 4=イオン嵐) */
    int feat_pct, ast_hit_pen, ast_torp_pen, storm_cap;   /* 特徴のある宙域の割合(%)、小惑星帯での敵の命中率と魚雷の命中率の低下、イオン嵐でのシールドの上限 */
    int bonus_pts;                              /* 挑戦 1 つの成功で加わる点数 */
    int medic_heal;                             /* 衛生艦(紺色)が、1 ターンに回復させる量。0 で衛生艦なし */
    int lock_x10, lock_after;                   /* ストライカーの狙い撃ちの威力(通常弾の何倍か、10 倍)、その前に撃つ通常弾の数 */
    int upg_stock, upg_days;                    /* 強化 1 つの費用(基地の在庫、日数) */        /* シールド 1 点が受ける威力(10 倍。10 で等倍)、敵の番ごとの自然回復 */                            /* ワープ 1 マスのエネルギー */
} Tune;
extern Tune game_tune;

enum {
    IN_UP = 1, IN_DOWN = 2, IN_LEFT = 4, IN_RIGHT = 8, IN_OK = 16, IN_ESC = 32,
    IN_K4 = 64, IN_K5 = 128, IN_K6 = 256, IN_K7 = 512, IN_K8 = 1024, IN_BACK = 2048
};
/* text: そのフレームに打たれた文字(英数字と空白) */
typedef struct { unsigned held, pressed; char text[8]; int ntext; } Input;

/* 効果音の ID(鳴らす処理は端末側。ゲームは ID を並べるだけ) */
enum { SFX_NONE, SFX_MOVE, SFX_SELECT, SFX_ERROR, SFX_PHASER, SFX_TORPEDO, SFX_HIT, SFX_EXPLODE, SFX_ENEMY_FIRE,
       SFX_SHIELD_HIT, SFX_HULL_HIT, SFX_SHIELD_UP, SFX_EVADE, SFX_WARP, SFX_ALERT, SFX_CLEAR, SFX_WIN, SFX_LOSE, SFX_MEDAL, SFX_SCAN,
       /* 男性の英語音声(assets/voice) */
       VOX_RED_ALERT, VOX_TORPEDO, VOX_DESTROYED, VOX_SHIELDS_UP, VOX_EVADE, VOX_CHARGING, VOX_HULL_CRIT, VOX_LOW_ENERGY,
       VOX_SECTOR_CLEAR, VOX_WARPING, VOX_DOCKING, VOX_COMPLETE, VOX_FAILED, VOX_BASE_ATTACK, VOX_REINFORCE, VOX_AMBUSH, VOX_ALLY, VOX_WARBIRD, VOX_LOCK_ON,
       SFX_COUNT };

enum { ST_TITLE, ST_PLAY, ST_PAUSE, ST_WARP, ST_WIN, ST_LOSE, ST_MAP, ST_EVENT, ST_BRIEF, ST_REFIT, ST_STATS, ST_SETTINGS };

/* 宙域の特徴 */
enum { FT_NONE, FT_NEBULA, FT_ASTEROID, FT_STORM };

/* 戦闘の挑戦(ボーナス) */
enum { CH_NONE, CH_QUICK, CH_UNHURT, CH_TORPONLY, CH_THRIFTY, CH_KINDS };
enum { CS_OFF, CS_ACTIVE, CS_FAILED, CS_DONE };

/* 基地での艦の強化(1 つにつき、基地の在庫 1 と 1 日。それぞれ 1 回だけ) */
enum { UP_PHASER = 1, UP_SHIELD = 2, UP_ARMOR = 4, UP_TORP = 8, UP_ENGINE = 16, UP_ALL = 31 };

/* 難易度。期限と敵の弾の威力が変わる */
enum { LV_EASY, LV_NORMAL, LV_HARD, LV_COUNT };
/* 勲章(終了画面に出る) */
enum { MD_SWIFT = 1, MD_UNBROKEN = 2, MD_GUARD = 4, MD_IRON = 8, MD_FRUGAL = 16 };

typedef struct { float x, y, z; } V3;
typedef struct { V3 p; float yaw, pitch, ay, ap, rng, goal; int hp, maxhp, heavy, cd, alive, flash, dir, dirt, chg, var, lk; } Enemy;   /* chg: 1=ボスの溜め 2=ストライカーの狙い。lk: 前の狙いからの経過ターン */
typedef struct { V3 p, v; int life, dmg; } Bolt;
typedef struct { V3 p, v; int life; unsigned short col; } Part;

/* 通算の成績(記録画面に出る)。保存するのは端末側 */
typedef struct {
    int lose[LV_COUNT], dbest[LV_COUNT], dsum[LV_COUNT];   /* 負け数、勝ちでの最大の残り日数、残り日数の合計 */
    int medal[5];                                         /* 勲章の獲得数 */
    int kills, warbirds, saved, streak, sbest;            /* 撃破数、旗艦の撃破数、守った基地、連勝(いま・最高) */
    int bonus_done, bonus_total;                          /* 戦闘の挑戦: 成功した数、出た数 */
} RecStats;

typedef struct {
    int state, prev_state, tick, speed, assist, quit;
    unsigned rng;
    /* 戦闘(3D) */
    V3 pos; float yaw, pitch;
    int shield, hull, last_hit, fire_cd, beam_t, kills, warp_t, win_t;
    float beam_x, beam_y;
    int tor_t, tor_hit, tor_idx, tor_kill, tor_heavy;   /* 飛んでいる魚雷(見た目だけ。当たりは撃った時に決まる) */
    float tor_sx, tor_sy; V3 tor_to; Enemy tor_ghost; char tor_msg[160];
    Enemy en[MAX_EN];
    Bolt bolt[MAX_BOLT];
    Part part[MAX_PART];
    V3 star[N_STARS];
    V3 base_pos; int has_base;
    V3 planet_dir; float planet_r;
    char msg[160]; int msg_t;   /* 日本語は 1 文字 3 バイト */
    float base_spin;
    int diff, pcol;
    /* 戦闘のコマンド入力 */
    int bphase, anim_t, sel, pwr, torps, turn, evading, beam_kind, cmdlen;
    char cmd[28];
    /* モード: タイトルのメニュー、チュートリアル、オートプレイ(デモ) */
    int menu, tut, autop, demo, last_cmd, end_t, ai_wait, ai_pos, ai_len;
    char ai_cmd[16];
    int snd_set, snd_on[3], snd_vol[3], set_sel, set_back;   /* 設定画面。音: 0=BGM 1=SE 2=VOICE(音量は 0〜10)。set_sel: 0=言語 1〜3=音 */
    int mute, nsfx, clear_said, vox_cd, vox_hull, vox_low;
    int ev_kind, ambush, ally_left, arrive_unknown;
    /* 難易度と記録(タイトルに戻っても残る) */
    int today, daily, rec_starts, rec_daily_ymd, rec_daily_best;   /* 今日の日付(年月日の 8 桁)、毎日の銀河の遊びか、通算の開始数、毎日の銀河のベスト */
    int gal_id, next_gal;   /* 銀河の番号(同じ番号は同じ配置)、次に使う番号(0 なら新しい銀河) */
    int lang;           /* 表示言語(LANG_EN / LANG_JA)。タイトルに戻っても残り、記録に保存する */
    int lvl, lvl_set, rec_best[LV_COUNT], rec_rank[LV_COUNT], rec_clear[LV_COUNT], rec_dirty;
    /* 1 回の遊びの成績 */
    RecStats rs;
    int boss_kills;     /* この遊びで倒した旗艦 */
    int story_id, story_pend, story_t, sec_cleared, story_boss_seen;   /* 通信の断片: いま出ているもの、出す予定のもの、表示の時間、制圧した宙域の数 */
    int ch_kind, ch_val, ch_state, ch_turn0, ch_hull0, ch_shield0, ch_pha, ch_en0;   /* 戦闘の挑戦: 種類、しきい値、状態、開始時の値 */
    int bonus_done, bonus_total;                                          /* この遊びで成功した挑戦、出た挑戦 */
    int wrecks, saved, bases_lost, refills, min_hull, boss_t, score, rank, medals, new_best;
    int can_continue, cont_days, cont_enemies, cont_lvl, want_load, ckpt, save_clear;   /* 途中保存: 続きがあるか、その要約、読み込みの要求、保存の合図、消す合図 */
    unsigned char gal_feat[GN * GN], gal_fvis[GN * GN];   /* 宙域の特徴(星雲・小惑星帯・イオン嵐)、地図で見えているか */
    int upg, ref_sel;   /* 強化の済み、強化画面のカーソル */
    int medal_live, toast_t, toast_bad;   /* 勲章がいま狙える状態か、途中の知らせ */
    char toast[160];
    unsigned char gal_stock[GN * GN], gal_siege[GN * GN], gal_event[GN * GN];
    unsigned char sfx[8];
    /* 銀河(戦略) */
    int gx, gy;        /* 自艦の宙域 */
    int cx, cy;        /* マップのカーソル */
    int cur;           /* 戦闘中の宙域 */
    int days, energy;
    unsigned char gal_n[GN * GN], gal_heavy[GN * GN], gal_base[GN * GN], gal_known[GN * GN];
} Game;

void game_init(Game *g, unsigned seed);   /* タイトル画面の状態にする */
void game_new(Game *g);                   /* 新しい銀河で始める(銀河マップへ) */
void game_update(Game *g, const Input *in);
void game_render(const Game *g, Frame *f);
int game_wants_quit(const Game *g);
int game_daily_id(int ymd);   /* その日の「毎日の銀河」の番号(試験用に公開) */
int game_sfx_vol(const Game *g, int id);   /* 効果音・音声の音量(0〜100。鳴らさないなら 0) */
int game_music_vol(const Game *g);           /* 曲の音量(0〜70) */
int game_take_sfx(Game *g);                 /* 鳴らす音の ID を 1 つ取り出す(なければ 0) */
const char *game_sfx_name(int id);          /* ファイル名(拡張子なし) */
int game_enemies_left(const Game *g);     /* 戦闘中の宙域の敵 */
int game_enemies_total(const Game *g);    /* 銀河全体の敵 */
const char *game_music(const Game *g);      /* いま流す曲の名前(なければ空)。曲は assets/music */
int game_shield_cap(const Game *g);        /* いまの宙域でシールドを張れる上限 */
const char *game_feature_name(int feat);
int game_bonus_pts(void);
const char *game_story_text(int id);        /* 通信の断片('|' で行を分ける。先頭の行が見出し) */
int game_start_days(const Game *g);       /* 難易度を含めた期限 */
const char *game_level_name(int lvl);
const char *game_rank_name(int rank);     /* 0=C 1=B 2=A 3=S */
int game_score(const Game *g);            /* 勝ったときの点数(難易度の倍率つき) */
int game_rank_of(int raw, int lvl);                /* 倍率をかける前の点数から */
void game_record_get(const Game *g, int *v);    /* 記録 -> 保存用の数列(RECORD_N 個) */
void game_record_set(Game *g, const int *v);
#define RECORD_N_OLD (LV_COUNT * 3 + 3)   /* 古い保存の個数。足りない分は 0 として読む */
#define RECORD_N (RECORD_N_OLD + LV_COUNT * 3 + 5 + 5 + 2 + 1 + 6)
/* 途中保存。ゲームの状態をそのまま取り出す(ファイルの読み書きは端末側) */
size_t game_snapshot_size(void);
void game_snapshot(const Game *g, void *out);
int game_restore(Game *g, const void *in, size_t n);   /* 1: 成功。記録・難易度・音の設定は、いまのまま残す */
int game_snapshot_info(const void *in, size_t n, int *days, int *enemies, int *lvl);   /* 1: 読める保存 */
int game_in_progress(const Game *g);                   /* 保存する価値のある遊びの最中か */
void game_set_today(Game *g, int ymd);     /* 毎日の銀河の日付(年月日)。端末の時計から */

#endif
