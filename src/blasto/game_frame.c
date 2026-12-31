/* game_frame.c: a frame of the game, and what is drawn in it beside the level: the sky, the titles of the levels, the
   flash and the colour over the picture, the pause menus and the calibration of the sticks. */
#include <sys/types.h>	/* u_char & co. for libgte.h */
#include <stdio.h>	/* sprintf */
#include <string.h>	/* strcpy, strlen */
#include <libgte.h>	/* SetRotMatrix, SetTransMatrix */
#include <libgpu.h>	/* POLY_FT3, POLY_G4, DR_STP, DR_TWIN, GetTPage */
#include <libetc.h>	/* PADRdown, PADRup */
#include "blasto.h"	/* the shared types and declarations */
#include "../engine/gpvm.h"	/* gp_thread, the running script thread in $s7 */

extern int sticks_min_max_table[2][4];	/* for each stick its smallest and largest x and y */

static DR_STP picture_priority_on[2];	/* set before and cleared after a picture is drawn, for the two pictures in turn */
static DR_STP picture_priority_off[2];
static int title_frames;	/* how long the title of the level has been shown */
static int menu_before;		/* the menu that triangle goes back to */
/* The levels whose title is shown when they start. A title is a heading and the lines below it, each with its 0; an empty line ends it, and
   a row without a title ends the table. */
typedef struct {
	int level;
	char *title;
} LevelTitle;

LevelTitle level_titles[] = {
	{ 0, "URANIAN SPACEPORT\0Toast Aliens and Rescue Babes!\0" },
	{ 1, "URANIAN SPACEPORT\0Where do I find a teleporter off this rock+\0" },
	{ 2, "URANIAN SPACEPORT\0In search of the Escape Pod!\0" },
	{ 7, "URANIAN DUNES\0Duel with Sheik Raghhkk de Cassbah!\0" },
	{ 8, "URANIAN CAVES\0The evil necromancer ant BOB\0" },
	{ 9, "DEPTHS OF URANUS\0Throw the switch for the final step!\0" },
	{ 12, "ALIENVILLE!\0How do I get past the snarf+\0" },
	{ 14, "THE SEWERS\0Unlock the secret passage to Oruanga Oruangai!\0" },
	{ 15, "THE SPIRE MAZE\0The final climb to Bosc's fortress!\0" },
	{ 17, "BOSC'S FORTRESS\0The dark citadel of despair\0(home to the one true ruler of the universe!)\0" },
	{ 23, "ALIEN RUINS\0The lost temple of Nnnumgumffigumff\0(find the sewers!)\0" },
	{ 24, "ALIEN RUINS\0(AN OLD FRIEND GUARDS THE FINAL SWITCH)\0" },
	{ 6, "ALIEN RUINS\0The sacred pond of Nnnnggumfigumph\0(pretty spooky too, don't you think+)\0" },
	{ 21, "Bosc's throne room\0(Where little tyrants wear huge robotic bodies!)\0" },
	{ 0, 0 }
};

/* The title shown when this level starts, or 0. */
char *level_title_lookup(int level)
{
	int row;

	for (row = 0; level_titles[row].title != 0; row++)
		if (level_titles[row].level == level)
			return level_titles[row].title;
	return 0;
}

/* Draws the bar behind the menu's texts: height high, in the middle of the screen, its corners shaded in turn. The empty faces
   before and behind it set how half transparent colours are mixed. */
void menu_bar_draw(int height)
{
	POLY_FT3 *mode;
	POLY_G4 *bar;
	int left, right, top, bottom;
	int bright, dark;
	int pass;

	mode = (POLY_FT3 *)NextPrimitive;
	setPolyFT3((POLY_FT3 *)NextPrimitive);
	NextPrimitive += sizeof(POLY_FT3);
	SetSemiTrans(mode, 1);
	setXY3(mode, -10, -10, -10, -10, -10, -10);
	mode->tpage = GetTPage(0, 1, 0, 0);
	AddPrim(FrameOt + 3, mode);
	top = (240 - height) / 2;
	bottom = top + height;
	for (pass = 0; pass < 1; pass++) {
		left = right = 12;
		right += 488;
		bright = dark = 90;
		dark -= 60;
		bar = (POLY_G4 *)NextPrimitive;
		setPolyG4((POLY_G4 *)NextPrimitive);
		NextPrimitive += sizeof(POLY_G4);
		SetSemiTrans(bar, 1);
		setRGB0(bar, bright, dark, bright);
		setRGB1(bar, dark, bright, bright);
		setRGB2(bar, bright, bright, dark);
		setRGB3(bar, bright, dark, bright);
		setXY4(bar, left, top, right, top, left, bottom, right, bottom);
		AddPrim(FrameOt + 3, bar);
	}
	mode = (POLY_FT3 *)NextPrimitive;
	setPolyFT3((POLY_FT3 *)NextPrimitive);
	NextPrimitive += sizeof(POLY_FT3);
	SetSemiTrans(mode, 1);
	setXY3(mode, -10, -10, -10, -10, -10, -10);
	mode->tpage = GetTPage(0, 0, 0, 0);
	AddPrim(FrameOt + 3, mode);
}

/* The title shown when a level begins (title_level: its number from 1, and flags): its first call starts a script, the next show
   the title and the lines below it for 150 frames. */
void level_title_draw(void)
{
	int level = (MainGameData->title_level & TITLE_LEVEL) - 1;
	char line[80];	/* nothing uses it */
	char *text;
	int y;

	if ((MainGameData->title_level & (TITLE_UNUSED | TITLE_BEGUN | TITLE_SHOWN)) == 0) {
		title_frames = 0;
		gp_spawn_named(MainGameData, MainGameData->title_level & TITLE_GAME_OVER ? "gamover" : "makepis", "GLOBAL", 0);
		MainGameData->menu_active = 0;
		MainGameData->title_level |= TITLE_BEGUN;
	} else if (MainGameData->title_level & TITLE_BEGUN) {
		MainGameData->menu_active = 0;
	} else {
		text = level_title_lookup(level);
		if ((MainGameData->title_level & TITLE_GAME_OVER) == 0) {
			menu_font_select(menu_font.slot, 1, 5120, 1, 1, 1);
			menu_rgb_set(255, 160, 64);
			text_draw_centred(256, 132, text, 0);
			text += strlen(text) + 1;
			menu_font_select(menu_font.slot, 1, 4096, 1, 1, 1);
			for (y = 156; *text != 0; y += 16) {
				menu_rgb_set(200, 160, 100);
				text_draw_centred(256, y, text, 0);
				text += strlen(text) + 1;
				menu_font_select(menu_font.slot, 1, 3584, 1, 1, 1);
			}
			if (title_frames++ > 150) {
				MainGameData->title_level = 0;
				MainGameData->menu_active = 0;
				last_joypad_buttons[0] = both_pads[0];
				return;
			}
		} else
			MainGameData->next_level = -2;
		MainGameData->title_level |= TITLE_SHOWN;
	}
}

/* Draws the sky of the level with the texture "LAVA", moved on with the time; a polygon outside the screen before it sets the
   way half transparent shapes are drawn, and the texture's window is opened around it. */
void sky_dome_draw(void)
{
	int mark;
	POLY_GT3 *mode;
	TextureImage *texture;
	DR_TWIN *window;
	RECT area;
	int clut, page, scroll;
	u_char code;

	if (MainGameData->sky_dome_shown == 0)
		return;
	mark = profiler_begin(30, 190, 190);
	SetRotMatrix(&main_view_matrix);
	SetTransMatrix(&main_view_matrix);
	mode = (POLY_GT3 *)NextPrimitive;
	setPolyGT3((POLY_GT3 *)NextPrimitive);
	NextPrimitive += sizeof(POLY_GT3);
	setXY3(mode, 512, 256, 512, 256, 512, 256);
	mode->tpage = GetTPage(0, 1, 0, 0);
	addPrim(FrameOt + 1982, mode);
	texture = texture_node_find("LAVA");
	setRECT(&area, 0, 0, 255, 255);
	window = (DR_TWIN *)NextPrimitive;
	NextPrimitive += sizeof(DR_TWIN);
	SetTexWindow(window, &area);
	addPrim(FrameOt + 1982, window);
	clut = GetClut(768, texture->clut);
	page = GetTPage(1, MainGameData->sky_blend, texture->x & ~63, texture->y & ~255);
	scroll = (MainGameData->ticks * 16 >> MainGameData->sky_scroll_shift) & 31;
	code = model_face_codes[SHAPE_GT4];
	sky_dome_emit(clut, page, scroll, MainGameData->sky_top_red | MainGameData->sky_top_green << 8
		      | MainGameData->sky_top_blue << 16 | (MainGameData->sky_half_transparent ? code | SEMI_TRANSPARENT : code) << 24);
	window = (DR_TWIN *)NextPrimitive;
	NextPrimitive += sizeof(DR_TWIN);
	setRECT(&area, texture->column, texture->row, 32, 32);
	SetTexWindow(window, &area);
	addPrim(FrameOt + 1982, window);
	profiler_end(mark);
}

/* The offsets of a marker's four corners. */
typedef struct {
	short corner[4];
} MarkerShape;

MarkerShape calibration_limit_marker = {{-32, 64, 32, -64}};	/* how far a stick must go */
MarkerShape calibration_stick_marker = {{-2, 4, 2, -4}};	/* where it is */
int tick_unused_word = 0;	/* nothing reads it */

/* Unfinished: a step of game_tick between what lies over the picture and the menu. */
void game_tick_unfinished(void)
{
}

/* What lies over the whole picture: a white flash that fades, and a colour of the level or of a script; both half transparent.
   A triangle outside the screen sets the way half transparent shapes are drawn, another one sets it back. */
void menu_overlay_draw(void)
{
	POLY_FT3 *mode;
	POLY_F4 *cover;
	int flash;

	SetPriority(&picture_priority_on[draw_frame], 0, 1);
	SetPriority(&picture_priority_off[draw_frame], 0, 0);
	addPrim(FrameOt + 2047, &picture_priority_on[draw_frame]);
	addPrim(FrameOt + 1, &picture_priority_off[draw_frame]);
	if (MainGameData->flash != 0) {
		flash = MainGameData->flash << 2;
		if (flash > 255)
			flash = 255;
		mode = (POLY_FT3 *)NextPrimitive;
		setPolyFT3((POLY_FT3 *)NextPrimitive);
		NextPrimitive += sizeof(POLY_FT3);
		setXY3(mode, -5, -5, -5, -5, -5, -5);
		mode->tpage = GetTPage(0, 1, 0, 0);
		addPrim(FrameOt + 1, mode);
		cover = (POLY_F4 *)NextPrimitive;
		setPolyF4((POLY_F4 *)NextPrimitive);
		NextPrimitive += sizeof(POLY_F4);
		setRGB0(cover, flash, flash, flash);
		setXY4(cover, 0, 0, 512, 0, 0, 240, 512, 240);
		SetSemiTrans(cover, 1);
		AddPrim(FrameOt + 1, cover);
		mode = (POLY_FT3 *)NextPrimitive;
		setPolyFT3((POLY_FT3 *)NextPrimitive);
		NextPrimitive += sizeof(POLY_FT3);
		setXY3(mode, -5, -5, -5, -5, -5, -5);
		mode->tpage = GetTPage(0, 2, 0, 0);
		addPrim(FrameOt + 1, mode);
	}
	if (MainGameData->cover_shown != 0 && MainGameData->cover_hidden == 0) {
		mode = (POLY_FT3 *)NextPrimitive;
		setPolyFT3((POLY_FT3 *)NextPrimitive);
		NextPrimitive += sizeof(POLY_FT3);
		setXY3(mode, -5, -5, -5, -5, -5, -5);
		mode->tpage = GetTPage(0, 1, 0, 0);
		addPrim(FrameOt + 1, mode);
		cover = (POLY_F4 *)NextPrimitive;
		setPolyF4((POLY_F4 *)NextPrimitive);
		NextPrimitive += sizeof(POLY_F4);
		setRGB0(cover, MainGameData->cover_red, MainGameData->cover_green, MainGameData->cover_blue);
		setXY4(cover, 0, 0, 512, 0, 0, 240, 512, 240);
		SetSemiTrans(cover, 1);
		AddPrim(FrameOt + 1, cover);
		mode = (POLY_FT3 *)NextPrimitive;
		setPolyFT3((POLY_FT3 *)NextPrimitive);
		NextPrimitive += sizeof(POLY_FT3);
		setXY3(mode, -5, -5, -5, -5, -5, -5);
		mode->tpage = GetTPage(0, MainGameData->cover_blend, 0, 0);
		addPrim(FrameOt + 1, mode);
	}
}

typedef struct {
	short x, y;
} ScreenPoint;

/* Draws a fan of four shaded triangles around a point of the screen: bright in the middle, a quarter as bright at its rim, whose four
   corners stand `offsets` from the middle, above, right, below and left. */
void menu_triangle_fan(int red, int green, int blue, ScreenPoint *center, MarkerShape *offsets)
{
	POLY_G3 *triangle;
	int index;

	for (index = 0; index < 4; index++) {
		triangle = (POLY_G3 *)NextPrimitive;
		setPolyG3(NextPrimitive);
		NextPrimitive += sizeof(POLY_G3);
		setRGB0(triangle, red, green, blue);
		setRGB1(triangle, red >> 2, green >> 2, blue >> 2);
		setRGB2(triangle, red >> 2, green >> 2, blue >> 2);
		if ((index & 1) == 0) {
			setXY3(triangle, center->x, center->y,
			       center->x, center->y + offsets->corner[index],
			       center->x + offsets->corner[(index + 1) % 4], center->y);
		} else {
			setXY3(triangle, center->x, center->y,
			       center->x + offsets->corner[index], center->y,
			       center->x, center->y + offsets->corner[(index + 1) % 4]);
		}
		addPrim(FrameOt + 1, triangle);
	}
}

/* one stick in sticks_min_max_table */
enum { X_MIN, X_MAX, Y_MIN, Y_MAX };
#define CALIBRATION_STARTED 0x100	/* in sticks_calib_stage: the ranges were set back to 40 each way */
int sticks_calib_stage;	/* the step of the calibration (low byte), and CALIBRATION_STARTED */
/* the calibration screen's prompts, one per step from step 1; 0 after the last */
char *calibration_prompts[] = {
	"MOVE BOTH STICKS TO MAXIMUM LEFT", "MOVE BOTH STICKS TO MAXIMUM RIGHT", "MOVE BOTH STICKS TO MAXIMUM DOWN", "MOVE BOTH STICKS TO MAXIMUM UP", "REST BOTH STICKS in CENTER", 0,
};

/* The stick calibration screen: the player holds both sticks at each limit in turn and presses X (triangle goes back);
   after the last step the ranges and the readings at rest go to the mailbox, for the next program. */
void stick_calibration_screen(void)
{
	ScreenPoint position;
	MarkerShape limit_marker = calibration_limit_marker;
	MarkerShape marker;
	MarkerShape stick_marker = calibration_stick_marker;
	int stick;

	menu_font_select(menu_font.slot, 1, 5120, 1, 1, 1);
	text_draw_centred(256, 64, "CALIBRATE CONTROLLER", 0);
	text_draw_centred(256, 168, calibration_prompts[(sticks_calib_stage & 0xFF) - 1], 0);
	text_draw_centred(256, 184, "THEN RELEASE CONTROLS AND PRESS X", 0);
	menu_font_select(menu_font.slot, 1, 4096, 1, 1, 1);
	text_draw_centred(256, 208, "# TO GO BACK", 0);
	if (sticks_min_max_table[0][X_MIN] == sticks_min_max_table[0][X_MAX] || !(sticks_calib_stage & CALIBRATION_STARTED)) {
		sticks_min_max_table[0][X_MIN] = -40;
		sticks_min_max_table[0][Y_MIN] = -40;
		sticks_min_max_table[1][X_MIN] = -40;
		sticks_min_max_table[1][Y_MIN] = -40;
		sticks_min_max_table[0][X_MAX] = 40;
		sticks_min_max_table[0][Y_MAX] = 40;
		sticks_min_max_table[1][X_MAX] = 40;
		sticks_min_max_table[1][Y_MAX] = 40;
		sticks_calib_stage |= CALIBRATION_STARTED;
	}
	position.x = (stick_x_1 >> 1) + 160;
	position.y = (-stick_y_1 >> 2) + 128;
	menu_triangle_fan(200, 200, 200, &position, &stick_marker);
	position.x = (stick_x_2 >> 1) + 352;
	position.y = (-stick_y_2 >> 2) + 128;
	menu_triangle_fan(200, 200, 200, &position, &stick_marker);
	position.y = 128;
	for (stick = 0; stick < 2; stick++) {
		marker.corner[0] = -sticks_min_max_table[stick][Y_MIN] >> 2;
		marker.corner[1] = sticks_min_max_table[stick][X_MAX] >> 1;
		marker.corner[2] = -sticks_min_max_table[stick][Y_MAX] >> 2;
		marker.corner[3] = sticks_min_max_table[stick][X_MIN] >> 1;
		position.x = 160 + stick * 192;
		menu_triangle_fan(0, 200, 0, &position, &marker);
		menu_triangle_fan(200, 0, 0, &position, &limit_marker);
	}
	switch ((sticks_calib_stage & 0xFF) - 1) {
	case 2:
		if (stick_y_1 < sticks_min_max_table[0][Y_MIN])
			sticks_min_max_table[0][Y_MIN] = stick_y_1;
		if (stick_y_2 < sticks_min_max_table[1][Y_MIN])
			sticks_min_max_table[1][Y_MIN] = stick_y_2;
		break;
	case 1:
		if (stick_x_1 > sticks_min_max_table[0][X_MAX])
			sticks_min_max_table[0][X_MAX] = stick_x_1;
		if (stick_x_2 > sticks_min_max_table[1][X_MAX])
			sticks_min_max_table[1][X_MAX] = stick_x_2;
		break;
	case 3:
		if (stick_y_1 > sticks_min_max_table[0][Y_MAX])
			sticks_min_max_table[0][Y_MAX] = stick_y_1;
		if (stick_y_2 > sticks_min_max_table[1][Y_MAX])
			sticks_min_max_table[1][Y_MAX] = stick_y_2;
		break;
	case 0:
		if (stick_x_1 < sticks_min_max_table[0][X_MIN])
			sticks_min_max_table[0][X_MIN] = stick_x_1;
		if (stick_x_2 < sticks_min_max_table[1][X_MIN])
			sticks_min_max_table[1][X_MIN] = stick_x_2;
		break;
	}
	if (pad_just_pressed(0, PADRdown)) {
		sound_play(level_common_bank(), 0, -2, -2);
		sticks_calib_stage++;
		if (!calibration_prompts[(sticks_calib_stage & 0xFF) - 1]) {
			sticks_calib_stage = 0;
			center_readings[0] = stick_x_1;
			center_readings[1] = stick_y_1;
			center_readings[2] = stick_x_2;
			center_readings[3] = stick_y_2;
			memory_copy(mailbox->analog_ranges[0], sticks_min_max_table[0], 16);
			memory_copy(mailbox->analog_ranges[1], sticks_min_max_table[1], 16);
			memory_copy(mailbox->calibration_centre, center_readings, 16);
			mailbox->calibration_axes[0] = stick_x_1;
			mailbox->calibration_axes[1] = stick_y_1;
			mailbox->calibration_axes[2] = stick_x_2;
			mailbox->calibration_axes[3] = stick_y_2;
		}
	} else if (pad_just_pressed(0, PADRup)) {
		sound_play(level_common_bank(), 0, -2, -2);
		if ((sticks_calib_stage & 0xFF) < 5) {
			sticks_min_max_table[0][(sticks_calib_stage & 0xFF) - 1] = sticks_min_max_table[1][(sticks_calib_stage & 0xFF) - 1] =
				(sticks_calib_stage & 1) ? -40 : 40;
		}
		sticks_calib_stage--;
		if ((sticks_calib_stage & 0xFF) > 0) {
			sticks_min_max_table[0][(sticks_calib_stage & 0xFF) - 1] = sticks_min_max_table[1][(sticks_calib_stage & 0xFF) - 1] =
				(sticks_calib_stage & 1) ? -40 : 40;
		} else {
			sticks_calib_stage = 0;
		}
	}
}

/* The volumes of the sounds, the music and the speech, and the sound mode, as the menu shows them. */
int pause_sound_level;
int pause_songs_level;
int pause_talk_volume;
int pause_sound_type;
/* MenuEntry.kind: what its value is */
#define VALUE_ON_OFF 1
#define VALUE_NUMBER 2	/* from low to high */
#define VALUE_NAME 3	/* one of `names` */
/* MenuEntry.action: what happens when it is chosen */
#define DO_RESUME 1
#define DO_SOUNDS 2
#define DO_HUB 3
#define DO_QUIT 4
#define DO_SOUNDS_DONE 5	/* they are kept */
#define DO_CONTINUE 6
#define DO_LEVEL 7	/* to one: no menu has it */
#define DO_YES 8
#define DO_NO 9
#define DO_CALIBRATE 11
#define DO_OPTIONS_DONE 12
#define DO_OPTIONS 14
/* ActiveMenu: menu_tick's `menus` */
#define MENU_PAUSED 0
#define MENU_SOUND 1
#define MENU_CONTINUE 2
#define MENU_QUIT 3
#define MENU_OPTIONS 5
/* A line of a menu.  A line with a value shows it, and left and right change it. */
typedef struct MenuEntry {
	char *text;	/* 0: the end */
	int action;	/* DO_RESUME ...; 0: nothing */
	int kind;	/* VALUE_ON_OFF ... */
	int *value;
	int low, high;
	char **names;	/* 0 at the end */
} MenuEntry;

typedef struct Menu {
	MenuEntry *entries;
	char *title;
} Menu;

static int repeat_wait = 0;	/* pictures until a value that is held changes again */
static char *sound_mode_names[] = {"MONO", "STEREO", 0};
static MenuEntry pause_menu[6] = {
	{"SOUND OPTIONS", DO_SOUNDS},
	{"GAME OPTIONS", DO_OPTIONS},
	{"RESUME GAME", DO_RESUME},
	{"QUIT GAME", DO_QUIT},
	/* here hub_entry when there is a hub to return to */
};

static MenuEntry hub_entry = {"RETURN TO HUB", DO_HUB};
static MenuEntry options_menu[] = {
	{"HEALTH DISPLAY", 0, VALUE_ON_OFF, &hud_bars_pinned},
	{"AUTOSAVE", 0, VALUE_ON_OFF, &mailbox->auto_save},
	{"ANALOG CONTROLLER", DO_CALIBRATE},
	{"MAIN MENU", DO_OPTIONS_DONE},
	{0}
};

static MenuEntry sound_menu[] = {
	{"MUSIC VOLUME", 0, VALUE_NUMBER, &pause_songs_level, 0, 127},
	{"SOUND VOLUME", 0, VALUE_NUMBER, &pause_sound_level, 0, 127},
	{"DIALOG VOLUME", 0, VALUE_NUMBER, &pause_talk_volume, 0, 127},
	{"VERBOSITY", 0, VALUE_NUMBER, &current_voice_level, 0, 10},
	{"MODE", 0, VALUE_NAME, &pause_sound_type, 0, 0, sound_mode_names},
	{"MAIN MENU", DO_SOUNDS_DONE},
	{0}
};

static MenuEntry quit_menu[] = {
	{"NO", DO_NO},
	{"YES", DO_YES},
	{0}
};

static MenuEntry card_menu[] = {
	{0}
};

static int menu_row = 0;

/* A round of the pause menus, of the "continue" question after the last life and of the level titles: opens and closes them,
   takes the pad's buttons for the line that is chosen, does what a chosen line stands for, and draws the menu with the
   counts of babes_and_enemies_count below it.  Changed volumes are set at once. */
void menu_tick(void)
{
	char text[256], number[64];
	MenuEntry continue_menu[3] = {
		{"CONTINUE", DO_CONTINUE, VALUE_NUMBER, &MainGameData->continues, MainGameData->continues, MainGameData->continues},
		{"QUIT GAME", DO_QUIT},
		{0}
	};
	Menu menus[6] = {
		{pause_menu, "PAUSED"},
		{sound_menu, "SOUND OPTIONS"},
		{continue_menu, ""},
		{quit_menu, "QUIT+"},
		{card_menu, "MEMORY CARD"},	/* 4: nothing opens it */
		{options_menu, "GAME OPTIONS"}
	};
	LevelNode *level = 0, *place;
	MenuEntry *entries;
	char *value;
	int row, sound_volume, music_volume, speech_volume, sound_mode, sway;

	if (MainGameData->menu_active != 0 && (MainGameData->title_level == 0 || MainGameData->title_level & TITLE_GAME_OVER)
	    && ActiveMenu != MENU_SOUND) {
		music_pause_resume(MainGameData->menu_active);
		sound_effects_pause(MainGameData->menu_active);
	} else {
		music_pause_resume(0);
		sound_effects_pause(0);
	}
	if (GameLoading >= 0)
		return;
	if (input_frozen != 0)
		return;
	if (save_requested != 0)
		return;
	if (MainGameData->title_level != 0)
		for (level = first_of_levels; level != 0; level = level->next)
			if (level->number == (MainGameData->title_level & TITLE_LEVEL) - 1)
				break;
	if (MainGameData->lives < 0 && MainGameData->continues > 0) {
		if (MainGameData->menu_active == 0) {
			MainGameData->menu_active = 1;
			ActiveMenu = MENU_CONTINUE;
			menu_before = MENU_CONTINUE;
			babes_and_enemies_count();
			menu_row = 0;
		}
	} else {
		if (MainGameData->lives < 0 && MainGameData->continues == 0 && !(MainGameData->title_level & TITLE_GAME_OVER)) {
			MainGameData->title_level = TITLE_GAME_OVER;
			MainGameData->player_locked = 1;
			MainGameData->level_over = 1;
		}
		if (MainGameData->title_level != 0 && (MainGameData->title_level & TITLE_GAME_OVER || level == 0
		    || (level->visible != 0 && MainGameData->frames - level->start_time >= 2)))
			MainGameData->menu_active = 1;
		else if (MainGameData->player_locked == 0 && sticks_calib_stage == 0
		    && (pad_just_pressed(0, PADstart) || (pad_type_get(0) == PAD_NONE && MainGameData->menu_active == 0))) {
			MainGameData->menu_active = MainGameData->menu_active == 0;
			babes_and_enemies_count();
			ActiveMenu = MENU_PAUSED;
			menu_before = MENU_PAUSED;
		}
	}
	if (MainGameData->menu_active == 0)
		return;
	if ((MainGameData->title_level != 0 && level != 0 && level->visible != 0)
	    || (MainGameData->title_level != 0 && level == 0) || MainGameData->title_level & TITLE_GAME_OVER) {
		level_title_draw();
		return;
	}
	/* the way back to the hub is offered in the other levels, except while the player is a chicken (ENTITY_CHANGED) */
	if (mailbox->hub_entry_kept == 0) {
		for (place = first_of_levels; place != 0; place = place->next)
			if (place->number == 17 || place->number == 21)
				break;
		if (mailbox->hub_return_open != 0 && place == 0 && !(MainGameData->player->flags & ENTITY_CHANGED))
			memory_copy(&pause_menu[4], &hub_entry, sizeof(MenuEntry));
		else
			pause_menu[4].text = 0;
	}
	entries = menus[ActiveMenu].entries;
	sound_volume = pause_sound_level = (short)group_volume_get(0);
	music_volume = pause_songs_level = (short)group_volume_get(1);
	speech_volume = pause_talk_volume = (short)group_volume_get(2);
	sound_mode = pause_sound_type = sound_mode_get();
	menu_bar_draw(208);
	if (sticks_calib_stage != 0) {
		stick_calibration_screen();
		return;
	}
	for (row = 0; entries[row].text != 0; row++)
		;
	if (pad_just_pressed(0, PADRup) && ActiveMenu != menu_before) {
		ActiveMenu = menu_before;
		sound_play(level_common_bank(), 0, -2, -2);
	}
	if (pad_just_pressed(0, PADLup)) {
		menu_row--;
		sound_play(level_common_bank(), 1, -2, -2);
	}
	if (pad_just_pressed(0, PADLdown)) {
		menu_row++;
		sound_play(level_common_bank(), 1, -2, -2);
	}
	if (entries[menu_row].value != 0) {
		if (repeat_wait > 0)
			repeat_wait--;
		switch (entries[menu_row].kind) {
		case VALUE_ON_OFF:
			if (pad_just_pressed(0, PADLleft)) {
				*entries[menu_row].value = 0;
				sound_play(level_common_bank(), 2, -2, -2);
			}
			if (pad_just_pressed(0, PADLright)) {
				*entries[menu_row].value = 1;
				sound_play(level_common_bank(), 2, -2, -2);
			}
			break;
		case VALUE_NUMBER:
			if (both_pads[0].buttons & PADLleft) {
				if (pad_just_pressed(0, PADLleft))
					repeat_wait = 10;
				if (repeat_wait == 0 || repeat_wait == 10) {
					--*entries[menu_row].value;
					if (*entries[menu_row].value < entries[menu_row].low)
						*entries[menu_row].value = entries[menu_row].low;
					else
						sound_play(level_common_bank(), 2, -2, -2);
				}
			}
			if (both_pads[0].buttons & PADLright) {
				if (pad_just_pressed(0, PADLright))
					repeat_wait = 10;
				if (repeat_wait == 0 || repeat_wait == 10) {
					++*entries[menu_row].value;
					if (*entries[menu_row].value > entries[menu_row].high)
						*entries[menu_row].value = entries[menu_row].high;
					else
						sound_play(level_common_bank(), 2, -2, -2);
				}
			}
			break;
		case VALUE_NAME:
			if (both_pads[0].buttons & PADLleft) {
				if (pad_just_pressed(0, PADLleft))
					repeat_wait = 10;
				if (repeat_wait == 0 || repeat_wait == 10) {
					--*entries[menu_row].value;
					if (*entries[menu_row].value < 0)
						*entries[menu_row].value = 0;
					else
						sound_play(level_common_bank(), 2, -2, -2);
				}
			}
			if (both_pads[0].buttons & PADLright) {
				if (pad_just_pressed(0, PADLright))
					repeat_wait = 10;
				if (repeat_wait == 0 || repeat_wait == 10) {
					++*entries[menu_row].value;
					if (entries[menu_row].names[*entries[menu_row].value] == 0)
						--*entries[menu_row].value;
					else
						sound_play(level_common_bank(), 2, -2, -2);
				}
			}
			break;
		}
	}
	if (menu_row >= row)
		menu_row -= row;
	if (menu_row < 0)
		menu_row += row;
	if (pad_just_pressed(0, PADRdown))
		switch (entries[menu_row].action) {
		case DO_RESUME:
			MainGameData->menu_active = 0;
			break;
		case DO_SOUNDS:
			ActiveMenu = MENU_SOUND;
			menu_row = 0;
			sound_play(level_common_bank(), 0, -2, -2);
			break;
		case DO_HUB:
			MainGameData->next_level = 2 * 64 + 17;	/* level 17, from its third start */
			sound_play(level_common_bank(), 0, -2, -2);
			music_pause_resume(0);
			sound_effects_pause(0);
			break;
		case DO_QUIT:
			ActiveMenu = MENU_QUIT;
			menu_row = 0;
			sound_play(level_common_bank(), 0, -2, -2);
			break;
		case DO_SOUNDS_DONE:	/* they are kept */
			ActiveMenu = MENU_PAUSED;
			menu_row = 0;
			sound_play(level_common_bank(), 0, -2, -2);
			mailbox->group1_volume = pause_songs_level;
			mailbox->group0_volume = pause_sound_level;
			mailbox->group2_volume = pause_talk_volume;
			mailbox->voice_level = current_voice_level;
			mailbox->audio_mode = pause_sound_type;
			break;
		case DO_CONTINUE:
			MainGameData->lives = 5;
			MainGameData->menu_active = 0;
			MainGameData->continues--;
			sound_play(level_common_bank(), 0, -2, -2);
			break;
		case DO_LEVEL:
			MainGameData->next_level = *entries[menu_row].value;
			MainGameData->menu_active = 0;
			sound_play(level_common_bank(), 0, -2, -2);
			music_pause_resume(0);
			sound_effects_pause(0);
			break;
		case DO_YES:
			MainGameData->lives = -1;
			MainGameData->continues = 0;
			MainGameData->player_locked = 1;
			MainGameData->level_over = 1;
			sound_play(level_common_bank(), 0, -2, -2);
			break;
		case DO_NO:
		case DO_OPTIONS_DONE:
			ActiveMenu = menu_before;
			menu_row = 0;
			sound_play(level_common_bank(), 0, -2, -2);
			break;
		case DO_CALIBRATE:
			sticks_calib_stage = 1;
			sticks_min_max_table[0][X_MIN] = sticks_min_max_table[0][X_MAX];
			break;
		case DO_OPTIONS:
			ActiveMenu = MENU_OPTIONS;
			menu_row = 0;
			sound_play(level_common_bank(), 0, -2, -2);
			break;
		}
	entries = menus[ActiveMenu].entries;
	menu_font_select(menu_font.slot, 1, 5120, 1, 1, 1);
	menu_rgb_set(255, 50, 50);
	text_draw_centred(256, 32, menus[ActiveMenu].title, 0);
	for (row = 0; entries[row].text != 0; row++) {
		value = "";
		if (entries[row].value != 0)
			switch (entries[row].kind) {
			case VALUE_ON_OFF:
				value = *entries[row].value != 0 ? " ON" : " OFF";
				break;
			case VALUE_NUMBER:
				sprintf(number, " %d", *entries[row].value);
				value = number;
				break;
			case VALUE_NAME:
				sprintf(number, " %s", entries[row].names[*entries[row].value]);
				value = number;
				break;
			}
		sprintf(text, "%s%s", entries[row].text, value);
		if (menu_row != row) {
			menu_font_select(menu_font.slot, 1, 4096, 1, 1, 1);
			text_draw_centred(256, row * 16 + 72, text, 0);
		} else {
			menu_font_select(menu_font.slot, 1, 5120, 1, 1, 1);
			sway = MainGameData->frames & 7;
			text_draw_centred(256, row * 16 + 70, text, sway < 4 ? sway - 2 : 6 - sway);
		}
	}
	menu_font_select(menu_font.slot, 1, 4096, 1, 1, 1);
	menu_rgb_set(80, 255, 255);
	sprintf(text, "BABES SAVED x %d", MainGameData->babes_freed);
	text_draw_centred(128, 170, text, 0);
	sprintf(text, "BABES REMAINING x %d", MainGameData->babes_left);
	text_draw_centred(128, 186, text, 0);
	sprintf(text, "ENEMIES KILLED x %d", MainGameData->enemies_killed);
	text_draw_centred(384, 170, text, 0);
	sprintf(text, "ENEMIES REMAINING x %d", MainGameData->enemies_left);
	text_draw_centred(384, 186, text, 0);
	if (MainGameData->lives >= 0) {
		sprintf(text, "LIVES REMAINING x %d", MainGameData->lives);
		text_draw_centred(256, 202, text, 0);
	}
	if (sound_volume != pause_sound_level) {
		mailbox->group0_volume = pause_sound_level;
		audio_volume_set(0, pause_sound_level);
		blip_play();
	}
	if (music_volume != pause_songs_level) {
		mailbox->group1_volume = pause_songs_level;
		audio_volume_set(1, pause_songs_level);
	}
	if (speech_volume != pause_talk_volume) {
		mailbox->group2_volume = pause_talk_volume;
		audio_volume_set(2, pause_talk_volume);
		sample_voice_play();
	}
	if (sound_mode != pause_sound_type) {
		mailbox->audio_mode = pause_sound_type;
		audio_mode_set(pause_sound_type);
		if (sound_mode != pause_sound_type)
			pause_sound_type = sound_mode;
	}
	mailbox->voice_level = current_voice_level;
	if (MainGameData->menu_active == 0)
		both_pads[0].buttons = 0;
}

/* One frame of the game's own work: notes whether the camera is under water, with the sounds of going in and out, draws the sky
   and what lies over the picture, runs the menu and counts the time that is played. */
void game_tick(void)
{
	if (mailbox->cheats & CHEAT_WATER || button_groups_swapped != 0)
		MainGameData->camera_under_water = MainGameData->camera_under_water == 0;
	if (MainGameData->cover_hidden != 0)
		MainGameData->cover_shown = 1;
	else if (MainGameData->player->surface_height < MainGameData->camera->position.vy) {
		if (MainGameData->camera_under_water == 0 && button_groups_swapped == 0) {
			sound_play(AMFX, 36, -2, -2);
			sound_play(AMFX, 42, 50, -2);
		}
		MainGameData->cover_shown = MainGameData->camera_under_water = 1;
	} else {
		if (MainGameData->camera_under_water != 0 && button_groups_swapped == 0) {
			sound_stop(AMFX, 36);
			sound_play(AMFX, 42, 50, -2);
		}
		MainGameData->cover_shown = MainGameData->camera_under_water = 0;
	}
	if (mailbox->cheats & CHEAT_WATER || button_groups_swapped != 0)
		MainGameData->camera_under_water = MainGameData->camera_under_water == 0;
	sky_dome_draw();
	menu_overlay_draw();
	game_tick_unfinished();
	if (gameDemoActive != 1)
		menu_tick();
	if (MainGameData->frames > 20 && MainGameData->menu_active == 0 && save_requested == 0)
		MainGameData->ticks++;
}

/* Script native: writes a text centred at arguments 0, 1, as bright as argument 2 / 32: the texts from argument 3 on, one after
   the other. */
int gp_print_text(void)
{
	char text[256];
	char *end;
	int argument, brightness;

	menu_font_select(menu_font.slot, 1, 4096, 1, 1, 1);
	brightness = gp_argument(2) / 32;
	menu_rgb_set(brightness, brightness, brightness);
	end = text;
	for (argument = 3; argument < scriptArgumentTotal; argument++) {
		strcpy(end, gp_argument_text(argument));
		end += strlen(gp_argument_text(argument));
	}
	text_draw_centred(gp_argument(0), gp_argument(1), text, 0);
	menu_rgb_set(128, 128, 128);
	return GP_NEXT;
}

/* One frame of the game: what was read from the disc, the sounds, the camera and the game itself, then everything is drawn. */
void game_frame(void)
{
	u_long *table;
	int y, height;

	frame_callbacks_run();
	texture_upload_step();
	audio_command_tick();
	camera_update(MainGameData->player, 0, &main_view_matrix);
	if (MainGameData->frames >= 20 && MainGameData->next_level == -1)
		game_tick();
	entity_tree_draw(&main_view_matrix, MainGameData->entities);
	sprite_bank_draw(&main_view_matrix);
	solid_models_draw_unfinished();
	sprite_frame_draw(&main_view_matrix);
	backdrop_draw(primitive_ordering_table_pair[draw_frame], draw_frame, MainGameData->view_rotation.vy >> 2,
	    72 - (MainGameData->view_rotation.vx << 20 >> 20) / 4);
	table = primitive_ordering_table_pair[draw_frame];
	height = MainGameData->view_position.vy >> 7;
	y = (MainGameData->view_rotation.vx << 20 >> 20) / 4 - 64;
	DrawBLF(&main_view_matrix, table, draw_frame, height - y);
	mask_primitives_add();
}

/* Unfinished, and nothing calls it. */
void game_frame_unfinished_1(void)
{
}

/* Unfinished too; nothing calls it. */
void game_frame_unfinished_2(void)
{
}

/* Script native: draws the counts of babes, argument 0 saved and argument 1 remaining, as bright as argument 2 percent. */
int gp_babes_counts_draw(void)
{
	char text[256];
	int brightness;

	menu_font_select(menu_font.slot, 1, 4096, 1, 1, 1);
	brightness = gp_argument(2);
	menu_rgb_set(brightness * 255 / 100, brightness * 160 / 100, brightness * 64 / 100);
	sprintf(text, "BABES SAVED x %d", gp_argument(0));
	text_draw_centred(256, 80, text, 0);
	sprintf(text, "BABES REMAINING x %d", gp_argument(1));
	text_draw_centred(256, 96, text, 0);
	return GP_NEXT;
}

/* Script native: counts the babes; those that are freed go to the variable of argument 0, those that are left to argument 1's. */
int gp_babes_counts_get(void)
{
	babes_and_enemies_count();
	gp_result_store(0, MainGameData->babes_freed)
	gp_result_store(1, MainGameData->babes_left)
	return GP_NEXT;
}
