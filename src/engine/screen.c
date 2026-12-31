/* screen.c: the start of the screen (the GPU, the GTE and the frame's drawing and display environments), and showing a
   finished frame. */
#include <sys/types.h>	/* u_long & co. */
#include <libgte.h>	/* InitGeom, SetGeomOffset, SetGeomScreen */
#include <libgpu.h>	/* DRAWENV, DISPENV, SetDefDrawEnv, PutDrawEnv, DrawOTag, GetTPage */
#include <libetc.h>	/* VSync */
#include "engine.h"	/* the types and declarations all the programs share */

DRAWENV frame_draw_environment_table[2];	/* one for each of the two pictures drawn in turn */
DISPENV frame_display_settings_table[2];
static int screen_unused_word1;	/* nothing uses these two */
static int screen_unused_word2;
int drawn_buffer = 0;	/* which of the two buffers is drawn this frame */
u_long *FrameOt;	/* its ordering table */
unsigned int NextPrimitive;	/* the next free byte of the room for primitives */

/* Clears one 512x256 area of the frame buffer by putting a drawing environment over it that clears its background. */
void draw_environment_quad_init(int x, int y)
{
    DRAWENV *environment;
    int height;

    environment = frame_draw_environment_table;
    height = 256;
    SetDefDrawEnv(environment, x, y, 512, height);
    frame_draw_environment_table[1].isbg = 1;
    frame_draw_environment_table[0].isbg = 1;
    frame_draw_environment_table[1].dtd = 1;
    frame_draw_environment_table[0].dtd = 1;
    PutDrawEnv(environment);
    DrawSync(0);
}

/* Starts the GPU and the GTE for a width x height screen, clears video memory and sets up the two buffers. */
void render_init(int width, int height)
{
    int display_offset;
    u_short tpage;

    display_offset = (height != 480) << 8;
    ResetGraph(0);
    InitGeom();
    SetGeomOffset(width / 2, height / 2);
    SetGeomScreen(height);
    draw_environment_quad_init(0, 0);
    draw_environment_quad_init(512, 0);
    draw_environment_quad_init(0, 256);
    draw_environment_quad_init(512, 256);
    SetDefDrawEnv(&frame_draw_environment_table[0], 0, 0, width, height);
    SetDefDispEnv(&frame_display_settings_table[0], 0, display_offset, width, height);
    SetDefDrawEnv(&frame_draw_environment_table[1], 0, display_offset, width, height);
    SetDefDispEnv(&frame_display_settings_table[1], 0, 0, width, height);
    frame_draw_environment_table[1].isbg = 1;
    frame_draw_environment_table[0].isbg = 1;
    frame_draw_environment_table[1].dtd = 1;
    frame_draw_environment_table[0].dtd = 1;
    tpage = GetTPage(0, 1, 0, 0);
    frame_draw_environment_table[1].tpage = tpage;
    frame_draw_environment_table[0].tpage = tpage;
    debug_hook();
    debug_hook();
}

/* Sets up the two buffers again for a width x height screen, clearing the left half of video memory first. */
void render_reinit(int width, int height)
{
    int display_offset;
    u_short tpage;
    DRAWENV *draw;
    DISPENV *display;

    display_offset = (height != 480) << 8;
    draw_environment_quad_init(0, 0);
    draw_environment_quad_init(0, 256);
    draw = frame_draw_environment_table;
    SetDefDrawEnv(&draw[0], 0, 0, width, height);
    display = frame_display_settings_table;
    SetDefDispEnv(&display[0], 0, display_offset, width, height);
    SetDefDrawEnv(&draw[1], 0, display_offset, width, height);
    SetDefDispEnv(&display[1], 0, 0, width, height);
    frame_draw_environment_table[1].isbg = 1;
    frame_draw_environment_table[0].isbg = 1;
    frame_draw_environment_table[1].dtd = 1;
    frame_draw_environment_table[0].dtd = 1;
    tpage = GetTPage(0, 1, 0, 0);
    frame_draw_environment_table[1].tpage = tpage;
    frame_draw_environment_table[0].tpage = tpage;
}

/* Waits for the frame, shows the buffer just drawn, draws the ordering table `ot` and swaps buffers. */
void frame_show_and_swap(u_long *ot)
{
	frame_draw_environment_table[0].isbg = 1;
	DrawSync(0);
	VSync(0);
	loading_picture_shown = 0;
	loading_screen_ready = 0;
	PutDrawEnv(&frame_draw_environment_table[drawn_buffer]);
	if (loading_screen_ready == 0) {
		PutDispEnv(&frame_display_settings_table[drawn_buffer]);
	}
	DrawOTag(ot);
	drawn_buffer = drawn_buffer == 0;
}

/* The same as frame_show_and_swap. */
void frame_present(u_long *ot)
{
	frame_draw_environment_table[0].isbg = 1;
	DrawSync(0);
	VSync(0);
	loading_picture_shown = 0;
	loading_screen_ready = 0;
	PutDrawEnv(&frame_draw_environment_table[drawn_buffer]);
	if (loading_screen_ready == 0) {
		PutDispEnv(&frame_display_settings_table[drawn_buffer]);
	}
	DrawOTag(ot);
	drawn_buffer = drawn_buffer == 0;
}
