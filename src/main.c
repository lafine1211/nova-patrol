#include "game.h"
#include "platform.h"
#include <string.h>

static Game game;
static Frame frame;

int main(void) {
    if (pf_init() != 0) return 1;
    game_init(&game, (unsigned)pf_ms() | 1u);
    unsigned prev = 0, next = pf_ms();
    const unsigned step = 1000 / TICKS_PER_SEC;
    for (;;) {
        PfIn pin;
        if (pf_poll(&pin)) break;
        Input in;
        memset(&in, 0, sizeof in);
        in.held = pin.held;
        in.pressed = pin.held & ~prev;
        in.ntext = pin.ntext;
        memcpy(in.text, pin.text, sizeof in.text);
        prev = pin.held;
        game_update(&game, &in);
        for (int id; (id = game_take_sfx(&game)) != 0;) pf_sound(game_sfx_name(id));
        if (game_wants_quit(&game)) break;
        game_render(&game, &frame);
        pf_present(&frame);
        next += step;
        unsigned now = pf_ms();
        if (next > now) pf_sleep_ms(next - now);
        else next = now;
    }
    pf_shutdown();
    return 0;
}
