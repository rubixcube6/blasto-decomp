/* pad.c: the pads and the mouse: reading both ports each frame, the stick's calibration, and the key demos. */
#include <sys/types.h>	/* u_long, for libetc.h */
#include <libapi.h>	/* InitPAD, StartPAD */
#include <libetc.h>	/* PADLup & co., the button bits */
#include <stdio.h>	/* sprintf */
#include "blasto.h"	/* the game's shared types and declarations */

struct MouseState { int x, y, buttons; };
/* each pad's buttons this frame and last frame; input_pump_frame reads each pair by port */
#define PAD_WORD(word, port) (((int *)&(word))[port])
static void _Mouse(int port);
void demo_record_input(void);
int demo_read_input(void);
static int menu_active_previous;	/* whether a menu was open in the frame before */
static int merge_held_buttons;	/* the buttons that were down when the menu opened */
static signed char *PAD_Rbuf[2];  /* each port's raw pad buffer */
static int MousePMinX;	/* the box the mouse is kept inside */
static int MousePMaxX;
static int MousePMinY;
static int MousePMaxY;
static int MouseDx;	/* nothing uses these two: the mouse always moves by twice its reading */
static int MouseDy;
/* the pads' state, which other files read */
struct PadWord both_pads[2];   /* pads 1 and 2: buttons */
struct PadWord last_joypad_buttons[2];   /* pads 1 and 2, previous frame */
int previous_more_bits;	/* the extra button word, previous frame */
int extra_pads_button_word;	/* the extra button word */
int pads_setup_word;	/* what pad_setup_value_set keeps */

/* what a controller sends as its id (pad_state.buffer[port][1]) */
#define ID_MOUSE 0x12
#define ID_DIGITAL 0x41
#define ID_ANALOG 0x73

/* Pad and mouse state: the two 34-byte InitPAD receive buffers (one per port; byte 0 is the
   status, byte 1 the controller id) and the mouse words (x, y, buttons). */
static struct {
    unsigned char buffer[2][34];
    struct MouseState mouse;
} pad_state;

extern int sticks_min_max_table[2][4];	/* for each stick its smallest and largest x and y */

/* The mouse, from Sony's sample MOUSE.C: InitMouse to _Mouse. */

/* Keeps the two ports' receive buffers, where the mouse functions read. */
void InitMouse(signed char *first, signed char *second)
{
    PAD_Rbuf[0] = first;
    PAD_Rbuf[1] = second;
}

/* Sets the box the mouse positions are kept inside. */
void RangeMouse(int x_min, int x_max, int y_min, int y_max)
{
    MousePMinX = x_min;
    MousePMaxX = x_max;
    MousePMinY = y_min;
    MousePMaxY = y_max;
}

/* Puts `port`'s mouse position at (x, y). */
void SetMouse(int port, int x, int y)
{
    MousePosX[port] = x;
    MousePosY[port] = y;
}

/* Reads `port`'s accumulated mouse position into `mouse`, with the two mouse buttons when a mouse is plugged in
 * there (-256 when none is). */
int MouseRead(int port, struct MouseState *mouse)
{
    signed char *buffer;

    _Mouse(port);
    mouse->x = MousePosX[port];
    mouse->y = MousePosY[port];
    mouse->buttons = -256;
    buffer = PAD_Rbuf[port];
    if (buffer[0] == 0 && buffer[1] == ID_MOUSE)
        mouse->buttons = ~buffer[3] & 0xC;
}

/* Adds a mouse's movement on `port` (twice its reading) to its position, kept inside the box; nothing without a mouse. */
static void _Mouse(int port)
{
    signed char *buffer = PAD_Rbuf[port];

    if (buffer[0] == 0 && buffer[1] == ID_MOUSE) {
        MousePosX[port] += buffer[4] * 2;
        MousePosY[port] += PAD_Rbuf[port][5] * 2;
        if (MousePosX[port] >= MousePMaxX)
            MousePosX[port] = MousePMaxX - 1;
        if (MousePosX[port] < MousePMinX)
            MousePosX[port] = MousePMinX;
        if (MousePosY[port] >= MousePMaxY)
            MousePosY[port] = MousePMaxY - 1;
        if (MousePosY[port] < MousePMinY)
            MousePosY[port] = MousePMinY;
    }
}

/* 1 when a button of `mask` on `port` is down now and none of them was down the frame before. */
int pad_just_pressed(int port, int mask)
{
    int bits, result = 0;

    bits = PAD_WORD(last_joypad_buttons, port) & mask;
    if (bits == 0) {
        bits = PAD_WORD(both_pads[0], port) & mask;
        result = (bits != 0);
    }
    return result;
}

/* 1 when a button of `mask` on `port` was down the frame before and none of them is down now. */
int pad_just_released(int port, int mask)
{
    int result = 0;
    int bits;
    if (PAD_WORD(last_joypad_buttons, port) & mask) {
        bits = PAD_WORD(both_pads[0], port) & mask;
        result = ((unsigned)bits) < 1;
    }
    return result;
}

/* As pad_just_pressed, for the extra button word (extra_pads_button_word against previous_more_bits). */
int pad_extra_just_pressed(int mask)
{
    int result = 0;
    int bits;
    if (!(previous_more_bits & mask)) {
        bits = extra_pads_button_word & mask;
        result = (bits != 0);
    }
    return result;
}

/* As pad_just_released, for the extra button word. */
int pad_extra_just_released(int mask)
{
    int result = 0;
    int bits;
    if (previous_more_bits & mask) {
        bits = extra_pads_button_word & mask;
        result = ((unsigned)bits < 1);
    }
    return result;
}

/* Empty in this program: called from the vertical-blank callback (draw.c) and when the pads are set up. */
void pad_vblank_update(void)
{
}

/* Sets pads_setup_word; nothing reads it. */
void pad_setup_value_set(int value)
{
    pads_setup_word = value;
}

/* Starts the pads and the memory cards: InitPAD on the two receive buffers, the mouse box and positions, StartPAD,
   the card library, and the full stick ranges. */
void pad_memory_card_init(void)
{
    int index;

    GameLoading = -1;
    InitPAD(pad_state.buffer[0], 34, pad_state.buffer[1], 34);
    pads_setup_word = 0;
    pad_vblank_update();
    InitMouse((signed char *)pad_state.buffer[0], (signed char *)pad_state.buffer[1]);
    RangeMouse(0, 512, 0, 240);
    RangeMouse(0, 512, 0, 240);
    SetMouse(0, 256, 120);
    SetMouse(1, 256, 120);
    StartPAD();
    InitCARD(1);
    StartCARD();
    _bu_init();
    ChangeClearPAD(0);
    pad_state.mouse.x = pad_state.mouse.y = pad_state.mouse.buttons = 0;
    for (index = 0; index < 34; index++)
        pad_state.buffer[0][index] = pad_state.buffer[1][index] = 255;
    sticks_min_max_table[0][0] = sticks_min_max_table[1][0] = -127;
    sticks_min_max_table[0][1] = sticks_min_max_table[1][1] = 127;
    sticks_min_max_table[0][3] = sticks_min_max_table[1][3] = 127;
    sticks_min_max_table[0][2] = sticks_min_max_table[1][2] = -127;
}

/* What is plugged in there, by the id it sends. */
int pad_type_get(int port)
{
    if (pad_state.buffer[port][0] == 0) {
        if (pad_state.buffer[port][1] == ID_DIGITAL)
            return PAD_DIGITAL;
        if (pad_state.buffer[port][1] == ID_MOUSE)
            return PAD_MOUSE;
        if (pad_state.buffer[port][1] == ID_ANALOG)
            return PAD_ANALOG;
    }
    return PAD_NONE;
}

/* A stick axis reading as -127..127 around its calibrated centre, with a dead zone of 40; 0 while the calibrated
 * travel is no wider than the dead zone.  `axis`: stick 0 x, y, stick 1 x, y. */
int pad_axis_normalize(int value, int axis)
{
    int center = center_readings[axis];
    int *range = &sticks_min_max_table[(axis >> 1) & 1][(axis & 1) * 2];	/* min, max */
    int positive_travel = range[1] - center - 40;
    int negative_travel;

    value -= center;
    if (positive_travel <= 0)
        return 0;
    negative_travel = range[0] - center + 40;
    if (negative_travel >= 0)
        return 0;
    if (value >= -40 && value <= 40)
        value = 0;
    if (value != 0) {
        if (value > 0) {
            value -= 40;
            value = value * 127 / positive_travel;
        } else {
            value += 40;
            value = value * -127 / negative_travel;
        }
    }
    if (value > 127)
        value = 127;
    if (value < -127)
        value = -127;
    return value;
}

/* The raw stick readings of the last poll, around 0: left x, left y, right x, right y. */
int stick_x_1, stick_y_1, stick_x_2, stick_y_2;

/* Read pad `port`: returns the pressed buttons as a mask and puts the stick or mouse values in the game state. */
u_long pad_read_port(int port)
{
    u_long buttons;
    int held[5];
    int value;	/* a stick reading, stored and then normalised */

    if (port == 1 && pad_type_get(0) != PAD_NONE)
        return 0;
    MouseRead(port, &pad_state.mouse);
    switch (pad_type_get(port)) {
    case PAD_NONE:
        break;
    case PAD_DIGITAL:
        buttons = (pad_state.buffer[port][2] << 8) + pad_state.buffer[port][3];
        MainGameData->left_x = 0;
        MainGameData->right_x = 0;
        MainGameData->left_y = 0;
        MainGameData->right_y = 0;
        return buttons ^ 65535;
    case PAD_MOUSE:
        MouseMoveInX[port] = pad_state.mouse.x;
        MouseMoveOnY[port] = pad_state.mouse.y;
        return pad_state.mouse.buttons;
    case PAD_ANALOG_2:		/* its buttons move to the analog pad's places */
        held[0] = pad_state.buffer[port][3] & 0x2;
        held[1] = pad_state.buffer[port][3] & 0x10;
        held[2] = pad_state.buffer[port][3] & 0x80;
        held[3] = pad_state.buffer[port][3] & 0x4;
        held[4] = pad_state.buffer[port][3] & 0x8;
        pad_state.buffer[port][3] &= 0x61;
        pad_state.buffer[port][3] |= held[2] >> 6;
        pad_state.buffer[port][3] |= held[4] << 1;
        pad_state.buffer[port][3] |= held[3] << 5;
        pad_state.buffer[port][3] |= held[0] << 1;
        pad_state.buffer[port][3] |= held[1] >> 1;
        debug_hook();
        /* falls through */
    case PAD_ANALOG:
        buttons = (pad_state.buffer[port][2] << 8) + pad_state.buffer[port][3];
        value = pad_state.buffer[port][6] - 128;
        stick_x_1 = value;
        MainGameData->left_x = pad_axis_normalize(value, 0);
        value = 128 - pad_state.buffer[port][7];
        stick_y_1 = value;
        MainGameData->left_y = pad_axis_normalize(value, 1);
        debug_hook();
        debug_hook();
        value = pad_state.buffer[port][4] - 128;
        stick_x_2 = value;
        MainGameData->right_x = pad_axis_normalize(value, 2);
        value = 128 - pad_state.buffer[port][5];
        stick_y_2 = value;
        MainGameData->right_y = pad_axis_normalize(value, 3);
        if (attract_mode_flag != 0) {
            MainGameData->left_x = 0;
            MainGameData->right_x = 0;
            MainGameData->left_y = 0;
            MainGameData->right_y = 0;
        }
        return buttons ^ 65535;
    }
    return 0;
}

short *demoWordPosition;	/* the next word of the key demo */
int DemoInputWordsLeft;	/* the key demo's frames left */
int gameDemoActive;	/* 1 while a key demo plays */

int button_groups_swapped = 0;
int input_frozen = 0;
int save_requested = 0;	/* the game's level scripts ask for a save (gp_save_request): its main loop writes it and clears this; no button remap while set */
int input_unused_word5 = -1;	/* nothing reads it */
int GameLoading;	/* heap blocks are moved only while this is negative (heap.c) */

/* Reads both ports for the frame: the key demo's input while one plays, the left stick as the direction buttons, the
   button remap, the left-handed swap and the analog flip, then the history words. */
void input_pump_frame(void)
{
	int port;
	int *current;
	int *previous;
	u_long merged;

	current = (int *)&both_pads[0];
	previous = (int *)&last_joypad_buttons;
	port = 0;
	do {
		previous[port] = current[port];
		current[port] = pad_read_port(port);
		port++;
	} while (port < 2);
	if (gameDemoActive == 1) {
		if (MainGameData != 0 && MainGameData->player_locked == 0 &&
		    (both_pads[0].buttons != 0 || (both_pads[1].buttons & PADselect) != 0))
			MainGameData->next_level = -2;
		both_pads[0].buttons = (short)demo_read_input();
	} else {
		demo_record_input();
	}
	if (MainGameData != 0) {
		merged = MainGameData->menu_active != 0;
		if ((merged ^ (menu_active_previous != 0)) != 0) {
			if (MainGameData->menu_active != 0) {
				merge_held_buttons = both_pads[0].buttons;
			} else {
				both_pads[0].buttons |= merge_held_buttons;
				last_joypad_buttons[0].buttons |= both_pads[0].buttons;
			}
		}
		menu_active_previous = MainGameData->menu_active;
		if (MainGameData != 0) {
			/* the left stick also works the direction buttons */
			if (MainGameData->next_level == 999 || MainGameData->menu_active != 0) {
				if (MainGameData->left_x < -100)
					both_pads[0].buttons |= PADLleft;
				if (MainGameData->left_x > 100)
					both_pads[0].buttons |= PADLright;
				if (MainGameData->left_y > 100)
					both_pads[0].buttons |= PADLup;
				if (MainGameData->left_y < -100)
					both_pads[0].buttons |= PADLdown;
			}
			if (MainGameData != 0 && MainGameData->menu_active == 0 && save_requested == 0 && MainGameData->frames != 0) {
				int mapped = (both_pads[0].buttons & 0xFF00) | joypad_button_map[both_pads[0].buttons & 0xFF];

				both_pads[0].buttons = mapped;
				if (button_groups_swapped != 0) {
					int swap;

					both_pads[0].buttons = (mapped & 0xF0F) | ((mapped & 0xF000) >> 8) |
						     ((mapped & 0xF0) << 8);
					both_pads[1].buttons = (both_pads[1].buttons & 0xF0F) | ((both_pads[1].buttons & 0xF000) >> 8) |
						     ((both_pads[1].buttons & 0xF0) << 8);
					both_pads[0].buttons = (both_pads[0].buttons & 0xFFFA) | ((both_pads[0].buttons & PADL2) << 2) |
						     ((both_pads[0].buttons & PADL1) >> 2);
					both_pads[1].buttons = (both_pads[1].buttons & 0xFFFA) | ((both_pads[1].buttons & PADL2) << 2) |
						     ((both_pads[1].buttons & PADL1) >> 2);
					swap = MainGameData->left_x;
					MainGameData->left_x = MainGameData->right_x;
					MainGameData->right_x = swap;
					swap = MainGameData->left_y;
					MainGameData->left_y = MainGameData->right_y;
					MainGameData->right_y = swap;
				}
				if (mailbox_analog_flip != 0 && MainGameData->player != 0 &&
				    ((MainGameData->mode == MODE_SWIM && MainGameData->player->animation != 0) || MainGameData->mode == MODE_RIDE)) {
					int pad, up, down;

					/* analog flip: the stick's y and the up and down buttons swap */
					MainGameData->left_y = -MainGameData->left_y;
					pad = both_pads[0].buttons;
					up = pad & PADLup;
					down = pad & PADLdown;
					both_pads[0].buttons = pad & ~(PADLup | PADLdown);
					if (up)
						both_pads[0].buttons |= PADLdown;
					if (down)
						both_pads[0].buttons |= PADLup;
				}
			}
		}
	}
	MainGameData->history_previous = MainGameData->history_now;
	MainGameData->history_now = both_pads[0].buttons;
	if (GameLoading >= 0 || input_frozen != 0) {
		u_long pad = both_pads[0].buttons;
		if ((pad & PADRright) == 0) {
			both_pads[0].buttons = 0;
		} else {
			if (MainGameData->history_hold == 0)
				both_pads[0].buttons = pad & ~PADRright;
			MainGameData->history_previous = PADRright;
			MainGameData->history_now = PADRright;
		}
	}
}

/* An unfinished stub of the demo recorder, before demo_record_input: empty, nothing calls it. */
void demo_record_start_unfinished(void)
{
}

/* Empty in this program: input_pump_frame calls it when no demo is playing back, where the game would record one. */
void demo_record_input(void){}

/* An unfinished stub of the demo recorder, after demo_record_input: empty, nothing calls it. */
void demo_record_stop_unfinished(void){}

/* Loads the key demo of the current level (level1\keydemos\key<n>_1.key); no demo when the file is missing. */
void demo_load_key(void)
{
    u_char path[64];
    short *data;

    sprintf(path, "level1\\keydemos\\key%d_%d.key", MainGameData->level_number, 1);
    data = (short *)file_load(path);
    demoWordPosition = data;
    DemoInputWordsLeft = file_load_size / 2;
    if (data == 0)
        gameDemoActive = 0;
}

/* The next frame's buttons from the key demo; 0, and the demo ends, when ten frames are left or lives is not 5. */
int demo_read_input(void)
{
    int frames = DemoInputWordsLeft;
    DemoInputWordsLeft = frames - 1;
    if (frames < 11 || MainGameData->lives != 5) {
        MainGameData->next_level = -2;
        return 0;
    }
    return *demoWordPosition++;
}
