/* shutdown.c: the shutdown before the next program runs, and the fade to black. */
#include <sys/types.h>	/* u_char, u_short, u_long */
#include <libgte.h>	/* SVECTOR & co.; libgpu.h needs them */
#include <libapi.h>	/* StopPAD, EnterCriticalSection, CloseEvent, DisableEvent, _96_remove, _96_init */
#include <libgpu.h>	/* DRAWENV, DISPENV, POLY_F4, POLY_FT3, ResetGraph, DrawSync */
#include <libetc.h>	/* StopCallback, VSync, VSyncCallback */
#include <libsnd.h>	/* SsEnd, SsQuit */
#include "engine.h"	/* the types and declarations all the programs share */

long quitGameEventHandle;	/* the event that game_shutdown closes */
int menupre_unused_word = 0;	/* nothing reads it */

/* Shuts the game's systems down before the next program runs: sound, drawing, the card events, pads and graphics. */
void game_shutdown(void)
{
	music_stop();
	DrawSync(0);
	VSync(0);
	VSync(0);
	if (quitGameEventHandle != 0) {
		EnterCriticalSection();
		DisableEvent(quitGameEventHandle);
		CloseEvent(quitGameEventHandle);
		ExitCriticalSection();
	}
	SsEnd();
	SsQuit();
	debug_hook();
	DeInitializeCardAndEvents();
	VSyncCallback(0);
	StopPAD();
	ResetGraph(3);
	StopCallback();
	_96_remove();
	_96_init();
}

/* A debug message with a format and its values; it is switched off and prints nothing.  Nothing calls it. */
void debug_printf_stub(int format, int first, int second, int third, ...) {}

/* Darken the picture on show to black: a faint subtractive quad drawn over it for 35 frames. */
void screen_fade_to_black(void)
{
    POLY_F4 quad;
    POLY_FT3 triangle;
    int frame;

    frame_draw_environment_table[draw_frame == 0].isbg = 0;
    frame_draw_environment_table[draw_frame == 0].dtd = 0;
    DrawSync(0);
    VSync(0);
    PutDispEnv(&frame_display_settings_table[draw_frame]);
    PutDrawEnv(draw_frame != 0 ? &frame_draw_environment_table[0] : &frame_draw_environment_table[1]);
    SetPolyF4(&quad);
    SetSemiTrans(&quad, 1);
    setRGB0(&quad, 8, 8, 8);
    setXY4(&quad, 0, 0, 512, 0, 0, 256, 512, 256);
    SetPolyFT3(&triangle);
    SetSemiTrans(&triangle, 1);
    /* the off-screen triangle only selects the subtractive blend mode for the quad */
    triangle.tpage = GetTPage(2, 2, 0, 0);
    setXY3(&triangle, -10, -10, -10, -10, -10, -10);
    for (frame = 0; frame < 35; frame++) {
        DrawPrim(&triangle);
        DrawPrim(&quad);
        DrawSync(0);
        VSync(0);
    }
    frame_draw_environment_table[draw_frame == 0].dtd = 1;
    frame_draw_environment_table[draw_frame == 0].isbg = 1;
}

/* Never written; nothing calls it. */
void screen_fade_unfinished(void) { }
