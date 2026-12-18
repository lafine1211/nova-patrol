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

enum { ST_TITLE, ST_PLAY, ST_PAUSE, ST_WARP, ST_WIN, ST_LOSE, ST_MAP };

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
int game_enemies_left(const Game *g);     /* 戦闘中の宙域の敵 */
int game_enemies_total(const Game *g);    /* 銀河全体の敵 */

#endif
