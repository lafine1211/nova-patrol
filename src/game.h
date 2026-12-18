#ifndef GAME_H
#define GAME_H
#include "gfx.h"

#define TICKS_PER_SEC 30
#define VIEW_H 140
#define MAX_EN 8
#define MAX_BOLT 24
#define MAX_PART 120
#define N_STARS 140
#define GN 6              /* 銀河は GN x GN の宙域 */
#define START_DAYS 30
#define MAX_ENERGY 300
#define MAX_TORPS 8

enum {
    IN_UP = 1, IN_DOWN = 2, IN_LEFT = 4, IN_RIGHT = 8, IN_OK = 16, IN_ESC = 32,
    IN_K4 = 64, IN_K5 = 128, IN_K6 = 256, IN_K7 = 512, IN_K8 = 1024, IN_BACK = 2048
};
/* text: そのフレームに打たれた文字(英数字と空白) */
typedef struct { unsigned held, pressed; char text[8]; int ntext; } Input;

/* 効果音の ID(鳴らす処理は端末側。ゲームは ID を並べるだけ) */
enum { SFX_NONE, SFX_MOVE, SFX_SELECT, SFX_ERROR, SFX_PHASER, SFX_TORPEDO, SFX_HIT, SFX_EXPLODE, SFX_ENEMY_FIRE,
       SFX_SHIELD_HIT, SFX_HULL_HIT, SFX_SHIELD_UP, SFX_EVADE, SFX_WARP, SFX_ALERT, SFX_CLEAR, SFX_WIN, SFX_LOSE,
       /* 男性の英語音声(assets/voice) */
       VOX_RED_ALERT, VOX_TORPEDO, VOX_DESTROYED, VOX_SHIELDS_UP, VOX_EVADE, VOX_CHARGING, VOX_HULL_CRIT, VOX_LOW_ENERGY,
       VOX_SECTOR_CLEAR, VOX_WARPING, VOX_DOCKING, VOX_COMPLETE, VOX_FAILED, VOX_BASE_ATTACK, VOX_REINFORCE, VOX_AMBUSH, VOX_ALLY,
       SFX_COUNT };

enum { ST_TITLE, ST_PLAY, ST_PAUSE, ST_WARP, ST_WIN, ST_LOSE, ST_MAP, ST_EVENT };

typedef struct { float x, y, z; } V3;
typedef struct { V3 p; float yaw, pitch, ay, ap, rng, goal; int hp, maxhp, heavy, cd, alive, flash, dir, dirt, chg, var; } Enemy;
typedef struct { V3 p, v; int life, dmg; } Bolt;
typedef struct { V3 p, v; int life; unsigned short col; } Part;

typedef struct {
    int state, prev_state, tick, speed, assist, quit;
    unsigned rng;
    /* 戦闘(3D) */
    V3 pos; float yaw, pitch;
    int shield, hull, last_hit, fire_cd, beam_t, kills, warp_t, win_t;
    float beam_x, beam_y;
    Enemy en[MAX_EN];
    Bolt bolt[MAX_BOLT];
    Part part[MAX_PART];
    V3 star[N_STARS];
    V3 base_pos; int has_base;
    V3 planet_dir; float planet_r;
    char msg[40]; int msg_t;
    float base_spin;
    int diff, pcol;
    /* 戦闘のコマンド入力 */
    int bphase, anim_t, sel, pwr, torps, turn, evading, beam_kind, cmdlen;
    char cmd[28];
    /* モード: タイトルのメニュー、チュートリアル、オートプレイ(デモ) */
    int menu, tut, autop, demo, last_cmd, end_t, ai_wait, ai_pos, ai_len;
    char ai_cmd[16];
    int mute, nsfx, clear_said, vox_cd, vox_hull, vox_low;
    int ev_kind, ambush, ally_left;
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
int game_take_sfx(Game *g);                 /* 鳴らす音の ID を 1 つ取り出す(なければ 0) */
const char *game_sfx_name(int id);          /* ファイル名(拡張子なし) */
int game_enemies_left(const Game *g);     /* 戦闘中の宙域の敵 */
int game_enemies_total(const Game *g);    /* 銀河全体の敵 */

#endif
