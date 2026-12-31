/* cardai.c: the memory-card screens: memory_card_shell, which runs them,
   and its menu input, their pictures and sprites, the load, save, delete, format and overwrite screens and their
   messages, and building and checking a save record. */
#include <sys/types.h>	/* u_long */
#include <libgte.h>	/* SVECTOR, for libgpu.h */
#include <libgpu.h>	/* DrawSync, ClearOTagR, GetTPage, addPrim */
#include <kernel.h>	/* DIRENTRY */
#include <libetc.h>	/* PADRup, PADRdown, PADRleft, PADLup, PADLdown, PADL1 & co. */
#include <ctype.h>	/* isalnum */
#include <string.h>	/* strlen, strncmp */
#include "frontend.h"	/* the front end's shared types and declarations */
#include "../engine/gpvm.h"	/* gp_thread, the running script thread in $s7 */

/* text_width (text.c) gives a short; the three calls here take it as an int, as an undeclared function's result is */
int text_width();

/* header of a game save on the memory card, followed by the save data */
typedef struct {
    u_long magic;
    char name[16];
    int size;           /* header + data */
    int checksum;
    u_char verified;
    u_char pad_1D;
    short slot;
    u_char ending;
} SaveHeader;

/* what the save file says about all its records: copied from the game's settings at each save */
typedef struct {
    int used_size;          /* bytes from here to the end of the last record */
    int record_count;
    int version;
    u_char first_slot;
    u_char last_slot;
    u_char last_level;
    u_char table[12];      /* the mailbox's table (the button bindings) */
    u_char pad_1B;
    u_short volume[4];
    u_char analog_flip;    /* the mailbox's analog flip */
    u_char auto_save;
    u_char ending;
    u_char audio_mode;
    u_long magic;
} CardSaveSummary;

/* the game's save file on a memory card: the title and icon frames, the summary, then the records one after another */
typedef struct {
    u_char title_frames[512];
    CardSaveSummary summary;
    SaveHeader record;      /* the first record */
} CardSaveFile;

static CardProbe *free_space_probe;
static u_char free_space_index;
static u_char free_space_file_count;
static u_char free_space_first_row;
static u_char free_space_end_row;
static CardSaveFile *load_save_file;
static signed char load_first_slot;
static u_char load_unused_byte;
static u_char load_slot_count;
static CardSaveFile *save_screen_file;
static SpriteNode ** card_sprites;
static u_char card_shell_mode;
static CardSaveFile *save_remove_file;
static SaveHeader * selected_save_record;
static short card_sprite_count;
static u_char save_item_selected;
static u_char auto_save_item_selected;
static u_char exit_item_selected;
static u_char save_item_chosen;
static u_char card_menu_input_enabled;
static signed char card_highlight_shown;
static u_char card_highlight_wanted;
static u_char save_blocked;
static u_char card_unused_option;
static short card_text_line_height;
static signed char card_check_timer;
static short card_text_x;
static short card_text_y;
static short card_shell_result;
static u_char card_menu_opening_active;
static u_long *card_screen_tim;
u_long **cardImage;	/* the screen's pictures */

signed char removeSaveIndex;	/* the save that is to be erased */
u_char card_saves_found;
char cardShortOfRoom;	/* 1: the card had no room for the save; nothing reads it */
u_char *card_directory_buf;	/* the buffer save_scan lists the card's saves in */
int card_channel;
u_char slotOneThere;	/* a card was seen in the first slot */
u_char slotTwoThere;	/* and in the second */

/* the card's screens, by their places in card_screen_handlers */
enum {
	SCREEN_STATUS, SCREEN_ACCESSING, SCREEN_CHECK, SCREEN_PORT, SCREEN_NO_GAMES, SCREEN_SLOT_CHOICE,
	SCREEN_CANNOT_FORMAT, SCREEN_FULL, SCREEN_DELETE, SCREEN_FREE_SPACE, SCREEN_SAVE, SCREEN_OVERWRITE,
	SCREEN_OVERWRITE_CONFIRM, SCREEN_FADE, SCREEN_LOAD, SCREEN_SAVE_CHOICE, SCREEN_BAD_DATA, SCREEN_COMPLETED, SCREEN_LOAD_VERIFY, SCREEN_DELETE_CONFIRM
};

extern void (*card_screen_handlers[])();	/* at the end of the file */
void card_screen_sprites_load(short *result);
void card_menu_input(u_char *);
void card_screen_draw(void);
void card_menu_opening(void);

struct TimSlot { char *tim; short count; };
char *card_file_prefix = "BASCUS-94412-Blasto";
char *card_title_prefix = "Blasto";
struct SaveName save_slot_names[14] = {
	{ "SPACE PORT 1", 0 },
	{ "SPACE PORT 2", 1 },
	{ "SPACE PORT 3", 2 },
	{ "URANIAN DUNES", 7 },
	{ "URANIAN CAVES", 8 },
	{ "URANIAN DEPTHS", 9 },
	{ "ALIENVILLE", 12 },
	{ "SPIRE MAZE", 15 },
	{ "BOSC'S FORTRESS", 17 },
	{ "ALIEN RUINS 1", 23 },
	{ "ALIEN SEWERS", 14 },
	{ "ALIEN RUINS 2", 24 },
	{ "BOSC'S THRONE", 21 },
	{ "" },
};

/* icon templates, 20 bytes each */
u_short icon_templates[17][10] = {
	{ 432, 96, 64, 48, 0, 0, 63, 47, 2, 0 },
	{ 376, 24, 64, 24, 0, 48, 63, 72, 2, 0 },
	{ 352, 64, 120, 24, 0, 72, 119, 95, 2, 0 },
	{ 318, 95, 112, 64, 0, 0, 111, 63, 2, 0 },
	{ 294, 15, 56, 56, 56, 64, 111, 119, 2, 0 },
	{ 294, 55, 56, 56, 0, 64, 55, 119, 2, 0 },
	{ 319, 96, 112, 72, 0, 0, 0, 0, 2, 0 },
	{ 319, 96, 112, 72, 0, 0, 0, 0, 2, 0 },
	{ 319, 96, 112, 72, 0, 0, 0, 0, 2, 0 },
	{ 319, 96, 112, 72, 0, 0, 0, 0, 2, 0 },
	{ 319, 96, 112, 72, 0, 0, 0, 0, 2, 0 },
	{ 352, 24, 120, 24, 0, 0, 119, 23, 2, 0 },
	{ 352, 24, 120, 24, 0, 24, 119, 47, 2, 0 },
	{ 352, 24, 120, 24, 0, 48, 119, 71, 2, 0 },
	{ 352, 24, 120, 24, 0, 72, 119, 95, 2, 0 },
	{ 352, 24, 120, 24, 0, 24, 119, 47, 2, 0 },
	{ 352, 24, 120, 24, 0, 0, 119, 23, 2, 0 },
};

struct TimSlot card_screen_art[9] = {
	{ "M_OVERLY", 3 },
	{ "M_SWITCH", 3 },
	{ "M_CARD1B", 1 },
	{ "M_CARD1C", 1 },
	{ "M_CARD2A", 1 },
	{ "M_CARD2B", 1 },
	{ "M_CARD2C", 1 },
	{ "M_MESS1", 4 },
	{ "M_MESS2", 2 },
};

int card_channel = 0;
char *reading_text = "Reading";
char *saving_text = "Saving";
char *press_to_cancel_text = "PRESS # TO CANCEL";
char *press_to_exit_text = "PRESS # TO EXIT";
char *more_text = "MORE.....";
char *dont_remove_text = "DON'T REMOVE";
char *memory_card_text = "MEMORY CARD";
u_char card_auto_save = 0;
CardSaveFile *load_verify_buffer = 0;
u_char backdrop_fading_out = 1;
u_char backdrop_fading_in = 0;
short free_space_state = -1;
int backdrop_fade_check(signed char step);
int save_scan(int port, u_char state);
unsigned char shown_directory_indices[16];	/* where the game's saves stand among the files of the card */
void save_title_fix(u_char *source, u_char *destination, u_char *header);
int card_poll();
int save_record_verify(const u_char *data, SaveHeader *record);
void save_run();	/* no prototype: the overwrite screen passes a third argument */
void save_record_build(SaveHeader *record);

/* The index of the save-name entry for this area, or -1. */
int save_name_area_index(int area)
{
    int index;

    for (index = 0; save_slot_names[index].name[0] != 0; index++) {
        if (save_slot_names[index].area == area) {
            return index;
        }
    }
    return -1;
}

/* The memory-card screen: sets up its sprites and font, runs the state handlers until one reports it is done, and
   takes everything down again.  Both pads drive player 1 while it is up. */
short memory_card_shell(u_char mode, u_char unread_option, u_long *card_tim)
{
    char unused[8];     /* nothing uses it */
    short result = 0;
    u_char state = SCREEN_FADE;
    u_char font_loaded = 0;
    u_char buffers_made = 0;
    int buffer;
    u_short index;

    card_shell_mode = mode;
    card_unused_option = unread_option;
    card_screen_tim = card_tim;
    card_auto_save = mailbox->auto_save;
    if (MainGameData != 0)
        MainGameData->menu_active = 1;
    DrawSync(0);
    ClearOTagR(primitive_ordering_table_pair[drawn_buffer], 2048);
    buffer = drawn_buffer;
    FrameOt = primitive_ordering_table_pair[buffer];
    draw_frame = buffer;
    NextPrimitive = PRIMITIVE_AREA + ((int)_text_obj - PRIMITIVE_AREA) / 2 * buffer;
    card_directory_buf = heap_allocate_clear(7680, 0, 1);
    card_sprites = (SpriteNode **)heap_allocate_clear(68, 0, 1);
    card_check_timer = 20;
    if (menu_font.node == 0) {
        if (text_buffers_released != 0) {
            menu_text_init(200, 1);
            buffers_made = 1;
        }
        menu_picture_texture_init(&menu_font, "BFNTSMSM", 0);
        menu_font.slot = menu_slot_allocate(&menu_font);
        font_loaded = 1;
        menu_font_select(menu_font.slot, 1, 4096, 0, 1, 1);
    }
    card_text_line_height = font_line_height(menu_font.slot);
    card_screen_sprites_load(&result);
    exit_item_selected = 1;
    card_menu_input_enabled = 1;
    card_highlight_shown = -1;
    card_highlight_wanted = 15;
    save_item_selected = 0;
    auto_save_item_selected = 0;
    save_item_chosen = 0;
    card_menu_opening_active = 0;
    card_shell_result = 0;
    removeSaveIndex = 0;
    card_saves_found = 0;
    cardShortOfRoom = 0;
    while (result != 1) {
        card_check_timer--;
        input_pump_frame();
        card_screen_handlers[state](card_channel, &state, &result);
        card_menu_input(&state);
        if (result != 1)
            card_screen_draw();
        cd_queue_service();
    }
    if (MainGameData != 0)
        MainGameData->menu_active = 0;
    heap_free_if_set(card_directory_buf);
    card_auto_save = 0;
    for (index = 0; index < card_sprite_count; index++)
        sprite_node_free_value(card_sprites[index]);
    sprite_list_draw();
    for (index = 0; index < 9; index++)
        texture_node_release(texture_node_lookup(card_screen_art[index].tim));
    heap_free_if_set((void *)card_sprites);
    if (font_loaded) {
        menu_slot_free(menu_font.slot);
        menu_picture_texture_release(&menu_font);
    }
    if (buffers_made)
        menu_text_buffers_free();
    return card_shell_result;
}

/* Runs the card menu's pad input: moves the highlight, starts a save, toggles auto save and leaves the menu through
   `command`; then shows the items that go with the state. */
void card_menu_input(u_char *command)
{
    if (card_highlight_shown != card_highlight_wanted) {
        if (card_highlight_shown != -1)
            card_sprites[card_highlight_shown]->flags |= NODE_HIDDEN;
        card_highlight_shown = card_highlight_wanted;
        card_sprites[card_highlight_shown]->flags &= ~NODE_HIDDEN;
    }
    if (save_item_selected) {
        card_sprites[2]->flags |= NODE_HIDDEN;
        card_sprites[0]->flags |= NODE_HIDDEN;
    } else if (auto_save_item_selected) {
        card_sprites[2]->flags &= ~NODE_HIDDEN;
        card_sprites[0]->flags |= NODE_HIDDEN;
    } else if (exit_item_selected) {
        card_sprites[2]->flags |= NODE_HIDDEN;
        card_sprites[0]->flags &= ~NODE_HIDDEN;
    }
    if (card_menu_input_enabled) {
        if (pad_just_pressed(0, PADLup)) {
            sound_play(level_common_bank(), 0, -2, -2);
            if (save_item_selected) {
                save_item_selected = 0;
                exit_item_selected = 1;
                card_highlight_wanted = card_highlight_shown - 1;
            } else if (auto_save_item_selected) {
                save_item_selected = 1;
                auto_save_item_selected = 0;
                card_highlight_wanted = card_highlight_shown + 1;
            } else if (exit_item_selected) {
                auto_save_item_selected = 1;
                exit_item_selected = 0;
            }
        } else if (pad_just_pressed(0, PADLdown)) {
            sound_play(level_common_bank(), 0, -2, -2);
            if (save_item_selected) {
                save_item_selected = 0;
                auto_save_item_selected = 1;
                card_highlight_wanted = card_highlight_shown - 1;
            } else if (auto_save_item_selected) {
                exit_item_selected = 1;
                auto_save_item_selected = 0;
            } else if (exit_item_selected) {
                save_item_selected = 1;
                exit_item_selected = 0;
                card_highlight_wanted = card_highlight_shown + 1;
            }
        } else if (pad_just_pressed(0, PADRdown) && auto_save_item_selected) {
            if (slotOneThere || slotTwoThere) {
                mailbox->auto_save ^= 1;
                sound_play(level_common_bank(), 0, -2, -2);
            }
        } else if (pad_just_pressed(0, PADRdown) && save_item_selected && !save_item_chosen) {
            if (!save_blocked) {
                save_item_chosen = 1;
                sound_play(level_common_bank(), 0, -2, -2);
            }
        } else if (pad_just_pressed(0, PADRdown) && exit_item_selected) {
            *command = SCREEN_FADE;
            sound_play(level_common_bank(), 0, -2, -2);
        } else if (pad_just_pressed(0, PADRup) && !save_item_chosen) {
            *command = SCREEN_FADE;
            sound_play(level_common_bank(), 0, -2, -2);
        }
    }
    if (save_item_chosen)
        card_sprites[4]->flags &= ~NODE_HIDDEN;
    else
        card_sprites[4]->flags |= NODE_HIDDEN;
    if (mailbox->auto_save)
        card_sprites[5]->flags &= ~NODE_HIDDEN;
    else
        card_sprites[5]->flags |= NODE_HIDDEN;
    if (slotOneThere || slotTwoThere) {
        if (card_menu_opening_active)
            card_menu_opening();
    } else {
        card_sprites[3]->flags &= ~NODE_HIDDEN;
        card_sprites[6]->flags |= NODE_HIDDEN;
        card_sprites[7]->flags |= NODE_HIDDEN;
        card_sprites[8]->flags |= NODE_HIDDEN;
        card_sprites[9]->flags |= NODE_HIDDEN;
        card_sprites[10]->flags |= NODE_HIDDEN;
        card_menu_opening_active = 0;
    }
}

/* Plays the card menu's opening: hides the unused entries and steps the highlight in until the menu is shown. */
void card_menu_opening(void)
{
    u_char running = 1;
    u_char timer = 0;
    u_char step = 0;

    if (card_channel < 16) {
        card_sprites[3]->flags |= NODE_HIDDEN;
        card_sprites[8]->flags |= NODE_HIDDEN;
        card_sprites[9]->flags |= NODE_HIDDEN;
        card_sprites[10]->flags |= NODE_HIDDEN;
        step = 1;
        do {
            if (++timer > 5) {
                timer = 0;
                switch (step) {
                case 1:
                    card_sprites[6]->flags &= ~NODE_HIDDEN;
                    step++;
                    break;
                case 2:
                    card_sprites[6]->flags |= NODE_HIDDEN;
                    card_sprites[7]->flags &= ~NODE_HIDDEN;
                    card_menu_opening_active = 0;
                    running = 0;
                    break;
                }
            }
            card_screen_draw();
            cd_queue_service();
        } while (running);
    } else {
        card_sprites[3]->flags |= NODE_HIDDEN;
        card_sprites[6]->flags |= NODE_HIDDEN;
        card_sprites[7]->flags |= NODE_HIDDEN;
        timer = 15;
        do {
            if (++timer > 5) {
                timer = 0;
                switch (step) {
                case 0:
                    card_sprites[8]->flags &= ~NODE_HIDDEN;
                    step++;
                    break;
                case 1:
                    card_sprites[8]->flags |= NODE_HIDDEN;
                    card_sprites[9]->flags &= ~NODE_HIDDEN;
                    step++;
                    break;
                case 2:
                    card_sprites[9]->flags |= NODE_HIDDEN;
                    card_sprites[10]->flags &= ~NODE_HIDDEN;
                    card_menu_opening_active = 0;
                    running = 0;
                    break;
                }
            }
            card_screen_draw();
            cd_queue_service();
        } while (running);
    }
}

/* Finds the memory-card screen's nine pictures in the loaded TIM block. */
void memory_card_art_load(void)
{
	char path[104];	/* nothing uses it */
	u_short index;

	cardImage = heap_allocate_clear(36, 0, 1);
	for (index = 0; index < 9; index++) {
		u_long *image = front_end_tim_lookup(card_screen_art[index].tim);
		cardImage[index] = image;
		if (!image)
			debug_hook();
	}
	loader_run_until_idle((int)"cardai.c", 1271, (int)"LoadMemCardFiles");
}

/* Frees the memory-card screen's picture table. */
void memory_card_art_free(void)
{
	heap_free_if_set(cardImage);
}

char saved_game_titles_table[15][33];

/* The memory-card screen's GPU primitive buffers. */
static POLY_FT4 card_sprite_primitives[4];   /* card icon sprites */
static POLY_F4 card_primitives[2];          /* the fading backdrop, one per buffer */
static DR_MODE card_draw_mode[2];
static POLY_F4 card_box_primitives[2];      /* the highlight's inner box, one per buffer */
static POLY_F4 card_frame_primitives[2];    /* its outer frame */

/* Builds the card screen's backdrop and icon primitives, loads its textures and creates the sprite nodes of the layout table. */
void card_screen_sprites_load(short *result)
{
    TIM_IMAGE image;
    SpriteNode *node;
    u_short *layout;
    u_short slot;
    u_short index;
    short count;
    POLY_FT4 *sprite;

    setPolyF4(&card_box_primitives[0]);
    setRGB0(&card_box_primitives[0], 255, 255, 255);
    setSemiTrans(&card_box_primitives[0], 1);
    card_box_primitives[1] = card_box_primitives[0];
    setPolyF4(&card_frame_primitives[0]);
    setRGB0(&card_frame_primitives[0], 128, 128, 128);
    setSemiTrans(&card_frame_primitives[0], 1);
    card_frame_primitives[1] = card_frame_primitives[0];
    setPolyF4(&card_primitives[0]);
    setRGB0(&card_primitives[0], 255, 255, 255);
    setXY4(&card_primitives[0], 0, 0, 512, 0, 0, 240, 512, 240);
    setSemiTrans(&card_primitives[0], 1);
    card_primitives[1] = card_primitives[0];
    card_text_x = 80;
    card_text_y = 30;
    tim_stream_set(card_screen_tim);
    tim_stream_next(&image);
    sprite = &card_sprite_primitives[0];
    setPolyFT4(sprite);
    setRGB0(sprite, 128, 128, 128);
    setXY4(sprite, 0, 0, 255, 0, 0, 240, 255, 240);
    setUV4(sprite, 0, 0, 255, 0, 0, 240, 255, 240);
    sprite->tpage = getTPage(1, 0, image.prect->x, image.prect->y);
    sprite->clut = getClut(image.crect->x, image.crect->y);
    sprite = &card_sprite_primitives[1];
    setPolyFT4(sprite);
    setRGB0(sprite, 128, 128, 128);
    setXY4(sprite, 255, 0, 510, 0, 255, 240, 510, 240);
    setUV4(sprite, 0, 0, 255, 0, 0, 240, 255, 240);
    sprite->tpage = getTPage(1, 0, image.prect->x + 128, image.prect->y);
    sprite->clut = card_sprite_primitives[0].clut;
    card_sprite_primitives[2] = card_sprite_primitives[0];
    card_sprite_primitives[3] = card_sprite_primitives[1];
    LoadClut(image.caddr, image.crect->x, image.crect->y);
    DrawSync(0);
    LoadImage(image.prect, image.paddr);
    DrawSync(0);
    card_sprite_count = 0;
    for (slot = 0; slot < 9; slot++) {
        tim_to_vram(card_screen_art[slot].tim, cardImage[slot]);
        node = sprite_node_new(card_screen_art[slot].tim);
        count = card_screen_art[slot].count;
        for (index = 0; index < count; index++) {
            card_sprites[card_sprite_count] = node;
            layout = icon_templates[card_sprite_count];
            node->flags = 0;
            /* the first 17 are hidden for now (the second test, 6 to 10, repeats part of the first) */
            if (card_sprite_count < 17)
                node->flags = NODE_HIDDEN;
            else if ((u_short)(card_sprite_count - 6) < 5)
                node->flags = NODE_HIDDEN;
            node->x = layout[0];
            node->y = layout[1];
            node->width = layout[2];
            node->height = layout[3];
            node->depth = layout[8];
            if ((u_char)layout[9]) {
                node->flags |= NODE_HIDDEN | NODE_UNUSED;
                node->rows = layout[4];
                node->columns = layout[5];
                node->frame = 0;
                node->unused_minus_one = -1;
                if (count != 1 && index + 1 < count)
                    node = sprite_node_new(card_screen_art[slot].tim);
            } else if (count != 1) {
                node->u_start = layout[4];
                node->v_start = layout[5];
                node->u_end = layout[6];
                node->v_end = layout[7];
                if (index + 1 < count)
                    node = sprite_node_new(card_screen_art[slot].tim);
            }
            card_sprite_count++;
        }
    }
    card_sprites[3]->flags &= ~NODE_HIDDEN;
    *result = 13;
}

short save_slot;	/* which of save_slot_names the save goes by */
u_char *saveGameData;
int saveFileSize;

/* Steps the backdrop fade in progress; at the end of a fade out clears *faded_out, at the end of a fade in sets
   *faded_in. */
void backdrop_fade_advance(int unused, signed char *faded_out, short *faded_in)
{
	int finished;
	if (backdrop_fading_out) {
		finished = (u_char)backdrop_fade_check(-7);
		if (finished) {
			backdrop_fading_out = 0;
			backdrop_fading_in = 1;
			*faded_out = 0;
		}
	} else if (backdrop_fading_in) {
		finished = (u_char)backdrop_fade_check(7);
		if (finished) {
			backdrop_fading_out = 1;
			backdrop_fading_in = 0;
			*faded_in = 1;
		}
	}
}

/* Fades the backdrop by `step` (negative: darker); 1 when it has reached black or full brightness. */
int backdrop_fade_check(signed char step)
{
    int done = 0;
    int buffer;

    if (step < 0) {
        if (card_primitives[0].r0 + step < 0) {
            card_primitives[0].r0 = 0;
            card_primitives[0].g0 = 0;
            card_primitives[0].b0 = 0;
            done = 1;
        } else {
            card_primitives[0].r0 += step;
            card_primitives[0].g0 += step;
            card_primitives[0].b0 += step;
        }
    } else {
        if (card_primitives[0].r0 + step > 255) {
            card_primitives[0].r0 = 255;
            card_primitives[0].g0 = 255;
            card_primitives[0].b0 = 255;
            done = 1;
        } else {
            card_primitives[0].r0 += step;
            card_primitives[0].g0 += step;
            card_primitives[0].b0 += step;
        }
    }
    card_primitives[1].r0 = card_primitives[0].r0;
    card_primitives[1].g0 = card_primitives[0].g0;
    card_primitives[1].b0 = card_primitives[0].b0;
    SetDrawMode(&card_draw_mode[drawn_buffer], 0, 0, GetTPage(2, 2, 0, 0), 0);
    buffer = drawn_buffer;
    addPrim(FrameOt, &card_primitives[buffer]);
    addPrim(FrameOt, &card_draw_mode[buffer]);
    return done;
}

/* Sets up a memory-card request: the save slot, and the saved game's buffer and size (-1 when unknown). */
void save_request_init(short slot, unsigned char *buffer, int size)
{
    save_slot = slot;
    saveGameData = buffer;
    saveFileSize = size;
    cardShortOfRoom = 0;
}

/* The first screen: looks whether there is a card in the first slot and goes on to reading it. */
void card_status_get(int port, u_char *state, u_char *unused)
{
    short status;

    slotOneThere = 0;
    slotTwoThere = 0;
    card_menu_input_enabled = 0;
    status = card_info(0);
    if (status == 1 || status == -3)
        slotOneThere = 1;
    if (slotOneThere) {
        card_menu_opening_active = 1;
        if (slotTwoThere == 0)
            card_channel = 0;
    }
    *state = SCREEN_ACCESSING;
}

/* Read the game settings (sound mode, ending selection, last level) from
 * the first save on the current card whose name starts with the game
 * prefix: walk the directory records to END_OF_FILES, load
 * the 640-byte file and copy three bytes out of it. */
void memory_card_settings_scan(void)
{
    u_short status[2];
    int channel;
    int length;
    struct DIRENTRY *entry;
    u_char *file;

    card_status_get(card_channel, (u_char *)&status[0], (u_char *)&status[1]);
    channel = card_channel;
    if (card_channel_probe(channel)->free_blocks != -1) {
        entry = save_menu_game_files;
        length = strlen(card_file_prefix);
        while (entry->size != END_OF_FILES) {
            if (strncmp((char *)entry, card_file_prefix, (short)length) == 0)
                break;
            entry++;
        }
        if (entry->size != END_OF_FILES) {
            file = heap_allocate_clear(640, 0, 1);
            if ((short)file_read_raw(entry->name, file, 640, channel) >= 0) {
                mailbox->auto_save = file[549];
                ending_select = file[550];
                mailbox_last_level = file[526];
            }
            heap_free_if_set(file);
        }
    }
}

/* Shows "Accessing" while it probes the card in `port`, then picks the next state from what it found. */
void memory_card_accessing_screen(int port, u_char *state, short *result)
{
    CardProbe *probe;
    short x;
    card_screen_draw();
    x = card_text_x - 20;
    text_draw(x, card_text_y + card_text_line_height * 7, "Accessing");
    text_draw(x, card_text_y + card_text_line_height * 8, "Memory Card Slot %d", (port >> 4) + 1);
    card_screen_draw();
    card_screen_draw();
    probe = card_channel_probe(port);
    card_menu_input_enabled = 1;
    if (probe->state == 1 || probe->state == -3) {
        if (probe->status == -4) {
            *state = SCREEN_PORT;
        } else {
            card_saves_found = save_scan(port, *state);
            if (*result == SCREEN_FREE_SPACE) {
                *state = SCREEN_FREE_SPACE;
                *result = 0;
            } else {
                *state = SCREEN_PORT;
            }
        }
    } else {
        *state = SCREEN_CHECK;
    }
}

/* Lists the game's saves on the card (their titles), returning how many there are. */
int save_scan(int port, u_char state)
{
    int entry_index = 0;
    struct DIRENTRY *entry = save_menu_game_files;
    char *title = (char *)saved_game_titles_table;
    short count = 0;
    u_char *buffer;
    short length;

    length = strlen(card_file_prefix);
    buffer = card_directory_buf;
    if (state != SCREEN_FREE_SPACE) {
        for (; entry->size != END_OF_FILES; entry++, entry_index++) {
            if (strncmp((char *)entry, card_file_prefix, (short)length) == 0) {
                shown_directory_indices[count++] = entry_index;
                break;
            }
        }
        if (count > 0) {
            card_screen_draw();
            text_draw(card_text_x, card_text_y + card_text_line_height * 7, reading_text);
            card_screen_draw();
            card_screen_draw();
            if ((short)file_read_sector(entry->name, port, buffer) >= 0)
                save_title_fix((u_char *)(buffer + 4), (u_char *)title, (u_char *)entry);
        }
    } else {
        for (; entry->size != END_OF_FILES; entry++, entry_index++) {
            card_screen_draw();
            text_draw(card_text_x, card_text_y + card_text_line_height * 7, reading_text);
            card_screen_draw();
            card_screen_draw();
            if ((short)file_read_sector(entry->name, port, buffer) >= 0) {
                save_title_fix((u_char *)(buffer + 4), (u_char *)title, (u_char *)entry);
                buffer += 512;
                title += 33;
            }
            if (strncmp((char *)entry, card_file_prefix, (short)length) == 0)
                shown_directory_indices[count++] = entry_index;
        }
    }
    return count;
}

/* A save's title for the card screens: the game's own Shift-JIS conversion,
   else the plain ASCII name (stored as halfwords), else a fallback by the
   product code's region letter. */
void save_title_fix(u_char *source, u_char *destination, u_char *header)
{
    short index;

    if ((u_char)sjis_string_convert((u_short *)source, destination) != 0 && destination[0] != 255)
        return;
    if (isalnum(source[0])) {
        for (index = 0; index < 32; index++) {
            destination[index * 2] = ((u_short *)source)[index];
            destination[index * 2 + 1] = ((u_short *)source)[index] >> 8;
        }
        destination[index] = 0;
    } else {
        if (header[1] == 'I')
            strcpy(destination, "Japanese Game");
        else
            strcpy(destination, "Unknown Game Type");
        debug_hook();
    }
}

/* The "No Memory Card" screen: every 20 frames it looks whether a card was put in, and begins again when one was. */
void memory_card_check_screen(int port, u_char *state, short *result)
{
    short status;
    short x;

    *result = 0;
    if (card_check_timer < 0) {
        card_check_timer = 20;
        status = card_info();
        if (status == 1 || status == -3) {
            card_menu_opening_active = 1;
            *state = SCREEN_STATUS;
            return;
        }
        if (port < 16)
            slotOneThere = 0;
        else
            slotTwoThere = 0;
    }
    x = card_text_x - 20;
    text_draw(x, card_text_y + card_text_line_height * 5, "NO MEMORY CARD IN");
    text_draw(x, card_text_y + card_text_line_height * 6, "MEMORY CARD SLOT %d", (port >> 4) + 1);
    text_draw(x, card_text_y + card_text_line_height * 8, "Insert a Memory Card");
    text_draw(x, card_text_y + card_text_line_height * 9, "Or Press # to Exit");
    save_blocked = 1;
}

/* The card screen for `port`: starts the game list, or asks to format an unformatted card, or reports the card
 * missing or bad; `state` takes the next screen. */
void memory_card_port_screen(int port, u_char *state)
{
    int slot;
    CardProbe *probe;

    if ((u_char)card_poll() != 0) {
        *state = SCREEN_CHECK;
        return;
    }
    card_check_timer = 20;
    slot = port != 0;
    probe = &cardProbes[slot];
    switch (probe->status) {
    case 1:
        if (card_shell_mode == CARD_TO_LOAD) {
            card_highlight_wanted = 16;
            save_item_selected = 1;
            save_blocked = 0;
            auto_save_item_selected = 0;
            exit_item_selected = 0;
            *state = SCREEN_LOAD;
        } else if (card_shell_mode == CARD_TO_SAVE) {
            *state = SCREEN_SAVE_CHOICE;
        }
        break;
    case -4:
        save_blocked = 1;
        exit_item_selected = 1;
        card_highlight_wanted = 15;
        card_menu_input_enabled = 1;
        save_item_selected = 0;
        save_item_chosen = 0;
        auto_save_item_selected = 0;
        *state = SCREEN_NO_GAMES;
        break;
    case -3:
        *state = SCREEN_ACCESSING;
        break;
    case -2:
        *state = SCREEN_CHECK;
        break;
    }
}

/* The "Memory Card is Full" screen: X goes to the delete menu. */
void memory_card_full_screen(int port, u_char *state)
{
    if ((u_char)card_poll() != 0) {
        *state = SCREEN_CHECK;
    } else {
        card_menu_input_enabled = 0;
        text_draw(card_text_x, card_text_y + card_text_line_height * 4, "Memory Card is Full.");
        text_draw(card_text_x, card_text_y + card_text_line_height * 5, "Insert another memory card");
        text_draw(card_text_x, card_text_y + card_text_line_height * 6, "or delete other saved games.");
        text_draw(card_text_x, card_text_y + card_text_line_height * 8, "Press X For Delete Menu");
        text_draw(card_text_x, card_text_y + card_text_line_height * 9, press_to_exit_text);
        if (pad_just_pressed(0, PADRdown)) {
            *state = SCREEN_FREE_SPACE;
            sound_play(level_common_bank(), 0, -2, -2);
        } else if (pad_just_pressed(0, PADRup)) {
            *state = SCREEN_FADE;
            sound_play(level_common_bank(), 0, -2, -2);
        }
    }
}

/* The card has too little room for a new save: lists the saves on it, five rows at a time, and lets the player pick one
   to delete (X) or go back (#). */
void memory_card_free_space_screen(int port, u_char *state, short *result)
{
    u_char up_arrow = 0;
    u_char down_arrow = 0;
    short row;
    short title_column;
    int buffer;
    int title_width;
    int inner_right;
    int outer_right;
    CardProbe *probe;

    if ((u_char)card_poll() != 0) {
        *state = SCREEN_CHECK;
        free_space_state = -1;
        return;
    }
    if (free_space_state == -1) {
        save_scan(port, *state);
        free_space_state = 0;
        if (port == 0)
            free_space_index = 0;
        else
            free_space_index = 1;
        probe = &cardProbes[free_space_index];
        free_space_probe = probe;
        free_space_file_count = probe->file_count;
        card_menu_input_enabled = 0;
        free_space_first_row = 0;
        if (free_space_file_count >= 5)
            free_space_end_row = 5;
        else
            free_space_end_row = free_space_file_count;
    }
    if (free_space_file_count == 0) {
        *state = SCREEN_ACCESSING;
        free_space_state = -1;
        *result = 0;
        return;
    }
    if (free_space_file_count >= 6) {
        up_arrow = free_space_first_row > 0;
        down_arrow = free_space_end_row < free_space_file_count;
    }
    menu_rgb_set(100, 200, 200);
    text_draw(card_text_x - 64, card_text_y, "BLOCKS");
    title_column = text_width("BLOCKS") + 20;
    text_draw(card_text_x + title_column - 64, card_text_y, "TITLE");
    menu_rgb_set(-1, -1, -1);
    for (row = free_space_first_row; row < free_space_end_row; row++) {
        free_space_index = row - free_space_first_row;
        text_draw(card_text_x + ((title_column - 20) >> 1) - 64, card_text_y + card_text_line_height * (free_space_index + 2), "%d", card_directory_buf[row * 512 + 3]);
        if (free_space_state == row) {
            title_width = text_width(saved_game_titles_table[row]);
            /* a box around the chosen line and a frame around the box */
            inner_right = title_width - 62;
            outer_right = title_width - 60;
            buffer = drawn_buffer;
            setXY4(&card_box_primitives[buffer], card_text_x + title_column - 66, card_text_y + card_text_line_height * (free_space_index + 2) - 1, card_text_x + title_column + inner_right, card_text_y + card_text_line_height * (free_space_index + 2) - 1, card_text_x + title_column - 66, card_text_y + card_text_line_height * (free_space_index + 2) + (menu_font.height + 1), card_text_x + title_column + inner_right, card_text_y + card_text_line_height * (free_space_index + 2) + (menu_font.height + 1));
            addPrim(FrameOt + 5, &card_box_primitives[buffer]);
            setXY4(&card_frame_primitives[buffer], card_text_x + title_column - 68, card_text_y + card_text_line_height * (free_space_index + 2) - 2, card_text_x + title_column + outer_right, card_text_y + card_text_line_height * (free_space_index + 2) - 2, card_text_x + title_column - 68, card_text_y + card_text_line_height * (free_space_index + 2) + (menu_font.height + 2), card_text_x + title_column + outer_right, card_text_y + card_text_line_height * (free_space_index + 2) + (menu_font.height + 2));
            addPrim(FrameOt + 5, &card_frame_primitives[buffer]);
            SetDrawMode(&card_draw_mode[drawn_buffer], 0, 0, GetTPage(2, 3, 0, 0), 0);
            addPrim(FrameOt + 2, &card_draw_mode[drawn_buffer]);
        }
        text_draw(card_text_x + title_column - 64, card_text_y + card_text_line_height * (free_space_index + 2), "%s", saved_game_titles_table[row]);
    }
    menu_rgb_set(200, 50, 50);
    if (down_arrow)
        text_draw(card_text_x + title_column - 64, card_text_y + card_text_line_height * (free_space_index + 3), more_text);
    if (up_arrow)
        text_draw(card_text_x + title_column - 64, card_text_y + card_text_line_height, more_text);
    menu_rgb_set(100, 200, 200);
    text_draw(card_text_x, card_text_y + card_text_line_height * (free_space_index + 5), "need %d block to save", 1);
    text_draw(card_text_x, card_text_y + card_text_line_height * (free_space_index + 6), "currently have %d blocks free", free_space_probe->free_blocks);
    if (free_space_state >= 0)
        text_draw_centred(256, card_text_y + card_text_line_height * (free_space_index + 8), "Press X to delete", 0);
    text_draw_centred(256, card_text_y + card_text_line_height * (free_space_index + 9), "Press # to return to previous screen", 0);
    menu_rgb_set(-1, -1, -1);
    if (pad_just_pressed(0, PADLup)) {
        if (free_space_state == free_space_first_row && free_space_state != 0) {
            free_space_state--;
            free_space_first_row--;
            free_space_end_row--;
        } else {
            free_space_state--;
            if (free_space_state < 0) {
                free_space_state = 0;
                return;
            }
        }
    } else if (pad_just_pressed(0, PADLdown)) {
        if (free_space_state == free_space_end_row - 1 && free_space_end_row != free_space_file_count) {
            free_space_state++;
            free_space_end_row++;
            free_space_first_row++;
        } else {
            free_space_state++;
            if (free_space_state >= free_space_file_count) {
                free_space_state = free_space_file_count - 1;
                return;
            }
        }
    } else if (pad_just_pressed(0, PADRup)) {
        *state = SCREEN_ACCESSING;
        free_space_state = -1;
        *result = 0;
    } else if (pad_just_pressed(0, PADRdown)) {
        removeSaveIndex = free_space_state;
        *state = SCREEN_DELETE;
        *result = SCREEN_FREE_SPACE;
        free_space_state = -1;
    } else {
        return;
    }
    sound_play(level_common_bank(), 0, -2, -2);
}

/* The delete screen: names the save, X asks for confirmation. */
void memory_card_delete_screen(int port, u_char *state, short *result)
{
    if ((u_char)card_poll() != 0) {
        *state = SCREEN_CHECK;
        return;
    }
    if (*result == SCREEN_FREE_SPACE)
        text_draw(card_text_x, card_text_y + card_text_line_height * 4, "Delete %s+", saved_game_titles_table[removeSaveIndex]);
    else
        text_draw(card_text_x, card_text_y + card_text_line_height * 4, "Delete %s+", selected_save_record->name);
    text_draw(card_text_x, card_text_y + card_text_line_height * 7, "Press X to Delete");
    text_draw(card_text_x, card_text_y + card_text_line_height * 8, press_to_cancel_text);
    if (pad_just_pressed(0, PADRdown)) {
        *state = SCREEN_DELETE_CONFIRM;
    } else if (pad_just_pressed(0, PADRup)) {
        if (*result == SCREEN_FREE_SPACE) {
            *state = *result;
        } else if (card_shell_mode == CARD_TO_LOAD) {
            *state = SCREEN_LOAD;
        } else if (card_shell_mode == CARD_TO_SAVE) {
            *state = SCREEN_SAVE_CHOICE;
        }
        sound_play(level_common_bank(), 0, -2, -2);
    }
}

/* The delete confirmation: X deletes the save from the card. */
void memory_card_delete_confirm_screen(int port, u_char *state, short *result)
{
    if ((u_char)card_poll() != 0) {
        *state = SCREEN_CHECK;
        return;
    }
    if (card_auto_save == 0) {
        text_draw(card_text_x, card_text_y + card_text_line_height * 5, "Are you sure you want");
        text_draw(card_text_x, card_text_y + card_text_line_height * 6, "to delete %s+", saved_game_titles_table[removeSaveIndex]);
        text_draw(card_text_x, card_text_y + card_text_line_height * 8, "Press X to Delete");
        text_draw(card_text_x, card_text_y + card_text_line_height * 9, press_to_exit_text);
    }
    if (pad_just_pressed(0, PADRdown) || card_auto_save != 0) {
        struct DIRENTRY *entry = &save_menu_game_files[removeSaveIndex];
        sound_play(level_common_bank(), 0, -2, -2);
        card_screen_draw();
        text_draw(card_text_x, card_text_y + card_text_line_height * 7, "Deleting");
        text_draw(card_text_x, card_text_y + card_text_line_height * 8, "%s", dont_remove_text);
        text_draw(card_text_x, card_text_y + card_text_line_height * 9, "%s", memory_card_text);
        card_screen_draw();
        card_screen_draw();
        card_file_delete(entry, port);
        *state = SCREEN_ACCESSING;
    } else if (pad_just_pressed(0, PADRup)) {
        sound_play(level_common_bank(), 0, -2, -2);
        if (*result == SCREEN_FREE_SPACE) {
            *state = *result;
        } else if (card_shell_mode == CARD_TO_LOAD) {
            *state = SCREEN_LOAD;
        } else if (card_shell_mode == CARD_TO_SAVE) {
            *state = SCREEN_SAVE_CHOICE;
        }
    }
}

/* Removes the chosen save from the card's file, packing the saves after it; 1 when the file became empty and was deleted. */
int memory_card_save_remove(int port, int channel, short *state)
{
    int *header = &save_remove_file->summary.used_size;
    SaveHeader *record = selected_save_record;
    int data_size = record->size;
    int end = (int)header + header[0];
    int aligned;
    int result;

    if (header[1] == 1 && *state == 2) {
        card_file_delete(port);
        heap_free_if_set((void *)save_remove_file);
        return 1;
    }
    if ((int)record + data_size < end)
        memory_copy(record, (u_char *)selected_save_record + selected_save_record->size, end - ((int)selected_save_record + selected_save_record->size));
    header[0] -= data_size;
    aligned = header[0] + 512;
    header[1] -= 1;
    if ((aligned & 127) != 0)
        aligned = ((aligned >> 7) + 1) << 7;
    result = (short)file_write_raw(port, card_file_prefix, save_remove_file, aligned, channel);
    heap_free_if_set((void *)save_remove_file);
    return result;
}

/* The "No Games To Load" screen. */
void memory_card_no_games_screen(int port, u_char *state)
{
    if ((u_char)card_poll(port)) {
        *state = SCREEN_CHECK;
        return;
    }
    text_draw(card_text_x, card_text_y + card_text_line_height * 7, "No Games To Load");
}

/* The screen asking which memory card slot to use. */
void memory_card_slot_choice_screen(int port, u_char *state)
{
	short x = card_text_x;

	x -= 20;
	text_draw(x, card_text_y + card_text_line_height * 5, "Memory Card in");
	text_draw(x, card_text_y + card_text_line_height * 6, "Memory Card Slot %d", (port >> 4) + 1);
	text_draw(x, card_text_y + card_text_line_height * 7, "is formatted");
	text_draw(x, card_text_y + card_text_line_height * 9, "Press X to Continue");
	if (pad_just_pressed(0, PADRdown)) {
		*state = SCREEN_ACCESSING;
		save_item_chosen = 0;
		sound_play(level_common_bank(), 0, -2, -2);
	}
}

/* The "Can't Format Card" screen. */
void memory_card_cannot_format_screen(int port, u_char *state)
{
    text_draw(card_text_x, card_text_y + card_text_line_height * 5, "Can't Format Card");
    text_draw(card_text_x, card_text_y + card_text_line_height * 6, "Card might be bad");
    text_draw(card_text_x, card_text_y + card_text_line_height * 8, press_to_exit_text);
    if (pad_just_pressed(0, PADRup)) {
        *state = SCREEN_FADE;
        save_item_chosen = 0;
        sound_play(level_common_bank(), 0, -2, -2);
    }
}

/* The overwrite screen: names the save, X asks for confirmation. */
void memory_card_overwrite_screen(int port, u_char *state)
{
    if ((u_char)card_poll() != 0) {
        *state = SCREEN_CHECK;
        return;
    }
    if (card_auto_save == 0) {
        text_draw(card_text_x, card_text_y + card_text_line_height * 6, "OverWrite %s", selected_save_record->name);
        text_draw(card_text_x, card_text_y + card_text_line_height * 7, "with %s+", save_slot_names[save_slot].name);
        text_draw(card_text_x, card_text_y + card_text_line_height * 9, "Press X to Overwrite");
        text_draw(card_text_x, card_text_y + card_text_line_height * 10, press_to_exit_text);
    }
    if (pad_just_pressed(0, PADRdown) || card_auto_save != 0) {
        exit_item_selected = 0;
        *state = SCREEN_OVERWRITE_CONFIRM;
    } else if (pad_just_pressed(0, PADRup)) {
        sound_play(level_common_bank(), 0, -2, -2);
        heap_free_if_set((void *)save_remove_file);
        *state = SCREEN_FADE;
    }
}

/* The overwrite confirmation: X writes over the save. */
void memory_card_overwrite_confirm_screen(int port, u_char *state, short *result)
{
    if ((u_char)card_poll() != 0) {
        *state = SCREEN_CHECK;
        return;
    }
    if (card_auto_save == 0) {
        text_draw(card_text_x, card_text_y + card_text_line_height * 5, "Are you sure you");
        text_draw(card_text_x, card_text_y + card_text_line_height * 6, "want to overwrite+");
        text_draw(card_text_x, card_text_y + card_text_line_height * 8, "Press X to Overwrite");
        text_draw(card_text_x, card_text_y + card_text_line_height * 9, press_to_exit_text);
    }
    if (pad_just_pressed(0, PADRdown) || card_auto_save) {
        sound_play(level_common_bank(), 0, -2, -2);
        card_screen_draw();
        text_draw(card_text_x, card_text_y + card_text_line_height * 7, saving_text);
        text_draw(card_text_x, card_text_y + card_text_line_height * 8, "%s", dont_remove_text);
        text_draw(card_text_x, card_text_y + card_text_line_height * 9, "%s", memory_card_text);
        card_screen_draw();
        card_screen_draw();
        save_run(port, state, result);
        heap_free_if_set((void *)save_remove_file);
        *state = SCREEN_COMPLETED;
    } else if (pad_just_pressed(0, PADRup)) {
        sound_play(level_common_bank(), 0, -2, -2);
        heap_free_if_set((void *)save_remove_file);
        *state = SCREEN_FADE;
    }
}

/* The "Save Completed" or "Load Completed" screen. */
void memory_card_completed_screen(int port, u_char *state)
{
    short x;
    int pressed;

    x = card_text_x;
    if (card_shell_mode == CARD_TO_SAVE) {
        text_draw(x, card_text_y + card_text_line_height * 6, "Save Completed");
        text_draw(card_text_x, card_text_y + card_text_line_height * 8, press_to_exit_text);
        pressed = pad_just_pressed(0, PADRup);
    } else {
        text_draw(x, card_text_y + card_text_line_height * 6, "Load Completed");
        text_draw(card_text_x, card_text_y + card_text_line_height * 8, "Press X to Start");
        pressed = pad_just_pressed(0, PADRdown);
    }
    if (pressed) {
        *state = SCREEN_FADE;
        sound_play(level_common_bank(), 0, -2, -2);
    }
}

u_char load_buffer_empty = 1;
u_char load_screen_restart = 1;
u_char chosen_file_id;

/* The load-game screen: reads the save file from the card, lists the saved games in it and starts the load of the
   chosen one on X, or backs out on #. */
void memory_card_load_screen(int channel, u_char *out)
{
    char title[17];
    u_char card_status[4];
    SaveHeader *record = 0;
    u_char empty = 0;
    u_char count;
    u_char save;
    u_char first;
    short result;
    int other;
    int y;
    int title_width;
    int inner_right;
    int outer_right;
    int buffer;
    struct DIRENTRY *entry;
    CardSaveFile *file;

    card_status[0] = 16;
    if (card_check_timer < 0) {
        card_check_timer = 20;
        result = card_info(channel);
        if (result < 0) {
            *out = 2;
            if (!load_buffer_empty) {
                heap_free_if_set(load_save_file);
                load_buffer_empty = 1;
            }
            load_screen_restart = 1;
            mailbox->auto_save = 0;
            return;
        }
        if (result == -3) {
            card_clear(channel);
            card_status[0] = 0;
        }
        other = channel ^ 16;
        result = card_info_other_port(other);
        if (result == -3) {
            card_clear(other);
            card_status[0] = 0;
        }
        if (card_status[0] == 0) {
            card_status_get(channel, card_status, card_status + 2);
            card_menu_input_enabled = 1;
        }
    }
    entry = &save_menu_game_files[shown_directory_indices[0]];
    if (card_saves_found == 0) {
        text_draw(card_text_x, card_text_y + card_text_line_height * 7, "No Games To Load");
        if (load_screen_restart) {
            empty = 1;
            load_first_slot = 0;
            save_blocked = 1;
            card_menu_input_enabled = 1;
            card_highlight_wanted = 15;
            exit_item_selected = 1;
            auto_save_item_selected = 0;
            save_item_selected = 0;
            load_screen_restart = 0;
            save_item_chosen = 0;
        }
    } else {
        if (load_buffer_empty) {
            load_save_file = heap_allocate_clear(entry->size, 0, 1);
            card_screen_draw();
            text_draw(card_text_x, card_text_y + card_text_line_height * 7, reading_text);
            card_screen_draw();
            card_screen_draw();
            if ((short)file_read_raw(entry->name, load_save_file, entry->size, channel) < 0) {
                *out = 1;
                heap_free_if_set(load_save_file);
                load_screen_restart = 1;
                return;
            }
            load_buffer_empty = 0;
            load_first_slot = 0;
            load_unused_byte = 0;
            count = load_save_file->summary.last_slot;
            count++;    /* slots 0 to last_slot */
            if (count >= 10)
                load_slot_count = 10;
            else
                load_slot_count = count;
        }
        file = load_save_file;
        empty = 0;
        record = &file->record;
        count = file->summary.last_slot;
        count++;    /* slots 0 to last_slot */
        first = file->summary.first_slot;
        load_first_slot = first;
        for (save = 0; save < count; save++) {
            strcpy(title, save_slot_names[save].name);
            load_first_slot = first; /* the first slot, set again each round */
            if (save == first) {
                y = card_text_y + 7 + card_text_line_height * 4;
                if (save_item_chosen) {
                    if (save == load_first_slot) {
                        title_width = text_width(title);
                        text_draw(card_text_x, y, "%s", title);
                        /* a box around the chosen line and a frame around the box */
                        inner_right = title_width + 2;
                        outer_right = title_width + 4;
                        buffer = drawn_buffer;
                        setXY4(&card_box_primitives[buffer], card_text_x - 2, y - 1, card_text_x + inner_right, y - 1, card_text_x - 2, y + (menu_font.height + 1), card_text_x + inner_right, y + (menu_font.height + 1));
                        addPrim(FrameOt + 2, &card_box_primitives[buffer]);
                        setXY4(&card_frame_primitives[buffer], card_text_x - 4, y - 2, card_text_x + outer_right, y - 2, card_text_x - 4, y + (menu_font.height + 2), card_text_x + outer_right, y + (menu_font.height + 2));
                        addPrim(FrameOt + 5, &card_frame_primitives[buffer]);
                        SetDrawMode(&card_draw_mode[drawn_buffer], 0, 0, GetTPage(2, 3, 0, 0), 0);
                        addPrim(FrameOt + 2, &card_draw_mode[drawn_buffer]);
                    } else {
                        text_draw(card_text_x, y, "%s", title);
                    }
                } else {
                    menu_font_select(-1, -1, -1, 1, 0, -1);
                    text_draw(card_text_x, y, "%s", title);
                    menu_font_select(-1, -1, -1, 0, 1, -1);
                }
            }
        }
        if (!save_item_chosen)
            menu_font_select(-1, -1, -1, 1, 0, -1);
        menu_font_select(-1, -1, -1, 0, 1, -1);
        if (save_item_chosen) {
            menu_font_select(-1, -1, -1, 1, 0, -1);
            text_draw(card_text_x, card_text_y + card_text_line_height * 8, "Press X to load");
            text_draw(card_text_x, card_text_y + card_text_line_height * 9, press_to_cancel_text);
            menu_font_select(-1, -1, -1, 0, 1, -1);
        }
    }
    if (save_item_chosen) {
        card_menu_input_enabled = 0;
        if (pad_just_pressed(0, PADRdown) && !empty) {
            sound_play(level_common_bank(), 0, -2, -2);
            selected_save_record = record;
            chosen_file_id = load_first_slot;
            *out = 18;
            load_verify_buffer = 0;
            if (!load_buffer_empty) {
                load_buffer_empty = 1;
                load_verify_buffer = load_save_file;
            }
            load_screen_restart = 1;
        } else if (pad_just_pressed(0, PADRup)) {
            sound_play(level_common_bank(), 0, -2, -2);
            card_highlight_wanted = 15;
            save_item_chosen = 0;
            exit_item_selected = 1;
            save_item_selected = 0;
            auto_save_item_selected = 0;
            load_screen_restart = 1;
            card_menu_input_enabled = 1;
            input_pump_frame();
        }
    } else if ((pad_just_pressed(0, PADRdown) && exit_item_selected) || (pad_just_pressed(0, PADRup) && !save_item_chosen)) {
        if (!load_buffer_empty) {
            heap_free_if_set(load_save_file);
            load_buffer_empty = 1;
        }
        load_screen_restart = 1;
        sound_play(level_common_bank(), 0, -2, -2);
    }
}

/* Loads the chosen save into a heap buffer and checks its checksum; a bad one goes to the bad-data screen. */
void memory_card_load_verify(int unused, u_char *result)
{
	if (card_poll() & 0xFF) {
		*result = 2;
		return;
	}
	sound_play(level_common_bank(), 0, -2, -2);
	if (selected_save_record) {
		memory_copy(saveGameData = heap_allocate_clear(saveFileSize = selected_save_record->size - sizeof(SaveHeader), 0, 1),
		       selected_save_record + 1, saveFileSize);
		mailbox_ending = selected_save_record->ending;
		if (!(save_record_verify(saveGameData, selected_save_record) << 16)) {
			*result = 16;
			return;
		}
	}
	save_item_chosen = 0;
	*result = 17;
	card_shell_result = 1;
	if (load_verify_buffer) {
		heap_free_if_set(load_verify_buffer);
		load_verify_buffer = 0;
	}
}

u_char save_buffer_empty = 1;	/* no saved game has been made yet */

/* The save screen for `port`: watches the card, asks for confirmation and starts the save, or sends the player to
   the screen for a missing, full or already used card. */
void memory_card_save_screen(int port, u_char *state)
{
    u_char card_status[4];
    u_char *next_state;
    struct DIRENTRY *entry;
    CardProbe *probe;
    SaveHeader *record;
    int slot;
    u_char has_save;
    short result;

    card_status[0] = 16;
    next_state = state;     /* the caller's screen state, set below to the next screen */
    if (card_check_timer < 0) {
        card_check_timer = 20;
        result = card_info(port);
        if (result < 0) {
            *next_state = SCREEN_CHECK;
            if (save_buffer_empty == 0) {
                heap_free_if_set(save_screen_file);
                save_buffer_empty = 1;
            }
            mailbox->auto_save = 0;
            return;
        }
        if (result == -3) {
            card_clear(port);
            card_status[0] = 0;
        }
        result = card_info_other_port(port ^ 16);
        if (result == -3) {
            card_clear(port ^ 16);
            card_status[0] = 0;
        }
        if (card_status[0] == 0) {
            card_status_get(port, card_status, card_status + 2);
            card_menu_input_enabled = 1;
        }
    }
    entry = &save_menu_game_files[shown_directory_indices[0]];
    has_save = card_saves_found;
    slot = port != 0;
    probe = &cardProbes[slot];
    if (has_save == 0) {
        if (probe->free_blocks <= 0) {
            *next_state = SCREEN_FULL;
            cardShortOfRoom = 1;
            if (save_buffer_empty == 0) {
                heap_free_if_set(save_screen_file);
                save_buffer_empty = 1;
            }
            return;
        }
    } else {
        if (save_buffer_empty) {
            save_screen_file = (CardSaveFile *)heap_allocate_clear(entry->size, 0, 1);
            card_screen_draw();
            text_draw(card_text_x, card_text_y + card_text_line_height * 7, reading_text);
            card_screen_draw();
            card_screen_draw();
            if ((short)file_read_raw(entry->name, save_screen_file, entry->size, port) < 0) {
                *next_state = SCREEN_ACCESSING;
                heap_free_if_set(save_screen_file);
                return;
            }
            save_buffer_empty = 0;
        }
        record = &save_screen_file->record;
        if (save_screen_file->summary.record_count > 0) {
            *next_state = SCREEN_OVERWRITE;
            selected_save_record = record;
            save_buffer_empty = 1;
            save_remove_file = save_screen_file;
            return;
        }
    }
    if (card_auto_save == 0) {
        text_draw(card_text_x, card_text_y + card_text_line_height * 6, "Save %s+", save_slot_names[save_slot].name);
        text_draw(card_text_x, card_text_y + card_text_line_height * 8, "(ONE MEMORY CARD BLOCK REQUIRED)");
        text_draw(card_text_x, card_text_y + card_text_line_height * 10, "Press X to Save");
        text_draw(card_text_x, card_text_y + card_text_line_height * 11, press_to_cancel_text);
    }
    card_menu_input_enabled = 0;
    if (pad_just_pressed(0, PADRdown) || card_auto_save) {
        sound_play(level_common_bank(), 0, -2, -2);
        card_screen_draw();
        text_draw(card_text_x, card_text_y + card_text_line_height * 7, saving_text);
        text_draw(card_text_x, card_text_y + card_text_line_height * 8, "%s", dont_remove_text);
        text_draw(card_text_x, card_text_y + card_text_line_height * 9, "%s", memory_card_text);
        card_screen_draw();
        *next_state = SCREEN_SAVE;
        if (save_buffer_empty == 0)
            heap_free_if_set(save_screen_file);
        save_buffer_empty = 1;
    } else {
        pad_just_pressed(0, PADRleft);
        if (pad_just_pressed(0, PADRup)) {
            sound_play(level_common_bank(), 0, -2, -2);
            *next_state = SCREEN_FADE;
            if (save_buffer_empty == 0) {
                heap_free_if_set(save_screen_file);
                save_buffer_empty = 1;
            }
            card_menu_input_enabled = 1;
        }
    }
}

/* Checks a save's data against the checksum in its header and marks the header verified when it matches. */
int save_record_verify(const u_char *data, SaveHeader *record)
{
    short index = 0;
    int sum = 0;
    int count = record->size - sizeof(SaveHeader);

    for (; index < count; index++)
        sum += data[index] + index;
    if (sum == record->checksum)
        record->verified = 1;
    return record->verified;
}

/* The "Data is bad. Cannot Load" screen. */
void memory_card_bad_data_screen(int port, u_char *state)
{
    if ((u_char)card_poll() != 0) {
        *state = SCREEN_CHECK;
        return;
    }
    text_draw(card_text_x, card_text_y + card_text_line_height * 6, "Data In %s", selected_save_record->name);
    text_draw(card_text_x, card_text_y + card_text_line_height * 8, "is bad.  Cannot Load");
    text_draw(card_text_x, card_text_y + card_text_line_height * 9, press_to_cancel_text);
    if (pad_just_pressed(0, PADRup)) {
        sound_play(level_common_bank(), 0, -2, -2);
        *state = SCREEN_LOAD;
        if (load_verify_buffer) {
            heap_free_if_set(load_verify_buffer);
            load_verify_buffer = 0;
        }
    }
}

/* Checks the card every 20 frames; 1 when it was taken out (and then turns automatic saving off). */
int card_poll()
{
    int removed = 0;
    if (card_check_timer < 0) {
        card_check_timer = 20;
        if ((card_info() << 16) < 0) {
            removed = 1;
            mailbox->auto_save = 0;
        }
    }
    return removed;
}

/* Writes the game's save into the card's file for `port`, creating the file (title and icon) when there is none:
   builds the new file image around the record, writes it and chooses the next screen. */
void save_run(int port, u_char *state)
{
    char name[32];
    char path[104];
    struct DIRENTRY *entry;
    CardSaveFile *old_file;
    CardSaveFile *new_file;
    CardSaveFile *output;
    CardSaveFile *title;
    CardSaveSummary *header;
    SaveHeader *record;
    int size;
    u_char blocks;
    u_char create = 0;
    short result;

    saveFileSize += 4 - (saveFileSize & 3);
    strcpy(name, card_file_prefix);
    for (entry = save_menu_game_files; entry->size != END_OF_FILES; entry++) {
        if (strcmp(entry->name, name) == 0)
            break;
    }
    if (entry->size == END_OF_FILES) {
        entry = 0;
        create = 1;
        if (cardProbes[port != 0].free_blocks <= 0) {
            *state = SCREEN_FULL;
            return;
        }
    }
    if (entry != 0) {
        old_file = (CardSaveFile *)heap_allocate_clear(entry->size, 0, 1);
        new_file = (CardSaveFile *)heap_allocate_clear(saveFileSize + sizeof(SaveHeader) + entry->size, 0, 1);
        if ((short)file_read_raw(entry->name, old_file, entry->size, port) < 0) {
            *state = SCREEN_ACCESSING;
            return;
        }
        header = &old_file->summary;
        memory_copy(new_file, old_file, sizeof(new_file->title_frames));
        memory_copy(&new_file->summary, header, sizeof(CardSaveSummary));
        header = &new_file->summary;
        save_record_build(&new_file->record);
        output = new_file;
        title = new_file;
        new_file->summary.record_count = 1;
        new_file->summary.first_slot = new_file->record.slot;
        new_file->summary.last_slot = new_file->record.slot;
        new_file->summary.used_size = new_file->record.size + sizeof(CardSaveSummary);
    } else {
        old_file = (CardSaveFile *)heap_allocate_clear(saveFileSize + sizeof(CardSaveFile), 0, 1);
        new_file = 0;
        header = &old_file->summary;
        old_file->summary.used_size = sizeof(CardSaveSummary);
        old_file->summary.record_count = 0;
        old_file->summary.magic = 0xBABEFACE;
        old_file->summary.first_slot = save_slot;
        old_file->summary.last_slot = save_slot;
        old_file->summary.ending = 0;
        old_file->summary.audio_mode = 1;
        old_file->summary.last_level = 0;
        title = old_file;
        output = old_file;
        record = (SaveHeader *)((u_char *)header + header->used_size);
        save_record_build(record);
        header->used_size += record->size;
        header->record_count += 1;
    }
    header->version = 9;
    header->volume[0] = mailbox->group1_volume;
    header->volume[1] = mailbox->group0_volume;
    header->volume[2] = mailbox->group2_volume;
    header->volume[3] = mailbox->voice_level;
    header->analog_flip = mailbox->analog_flip;
    header->auto_save = mailbox->auto_save;
    header->audio_mode = mailbox->audio_mode;
    if (header->ending == 0)
        header->ending = mailbox->ending_earned;
    if (header->last_level == 0)
        header->last_level = mailbox->last_level;
    memory_copy(header->table, mailbox->table, 12);
    size = header->used_size + 512;
    if (size & 127)
        size = ((size >> 7) + 1) << 7;
    blocks = size / 8192 + (size % 8192 ? 1 : 0);
    if (blocks < 2)
        blocks = 1;
    if (create) {
        bzero((u_char *)title, 512);
        title->title_frames[0] = 'S';
        title->title_frames[1] = 'C';
        title->title_frames[2] = 17;
        title->title_frames[3] = blocks;
        strcpy(path, file_lookup("BLOGO", "TIM"));
        tim_header_load(title->title_frames, path);
    }
    strcpy(path, card_title_prefix);
    strcat(path, " - ");
    strcat(path, save_slot_names[save_slot].name);
    asc2kanji((u_char *)path, title->title_frames + 4);
    result = file_write_raw(entry, name, output, size, port);
    if (result >= 0) {
        *state = SCREEN_COMPLETED;
        card_shell_result = 1;
    } else if (result == -12) {
        *state = SCREEN_FULL;
        cardShortOfRoom = 1;
    } else {
        *state = SCREEN_ACCESSING;
    }
    if (new_file != 0)
        heap_free_if_set(new_file);
    heap_free_if_set(old_file);
}

/* Builds the save record around the data to be saved: name, size, checksum, slot and ending, then the data. */
void save_record_build(SaveHeader *record)
{
    int sum = 0;
    int index = 0;

    strcpy(record->name, save_slot_names[save_slot].name);
    record->size = saveFileSize + sizeof(SaveHeader);
    for (index = 0; index < saveFileSize; index++)
        sum += saveGameData[index] + index;
    record->checksum = sum;
    record->verified = 0;
    record->magic = 0xDEADBEEF;
    record->slot = save_slot;
    record->ending = mailbox_ending;
    memory_copy(record + 1, saveGameData, saveFileSize);
}

/* Save menu, with a card in each slot: L1 or L2 chooses the card in slot 1 (channel 0), R1 or R2 the one in slot 2 (channel 16), with a
   sound.  Returns 1 when that is another card than before. */
int save_menu_slot_input(void)
{
	if (save_item_chosen)
		return 0;
	if (slotOneThere == 0)
		return 0;
	if (slotTwoThere == 0)
		return 0;
	if (pad_just_pressed(0, PADL1) || pad_just_pressed(0, PADL2)) {
		if (card_channel == 0)
			return 0;
		sound_play(level_common_bank(), 0, -2, -2);
		card_channel = 0;
		card_menu_opening_active = 1;
		return 1;
	}
	if (pad_just_pressed(0, PADR1) || pad_just_pressed(0, PADR2)) {
		if (card_channel == 16)
			return 0;
		sound_play(level_common_bank(), 0, -2, -2);
		card_channel = 16;
		card_menu_opening_active = 1;
		return 1;
	}
	return 0;
}

/* Draws the card screen's frame: its sprites and primitives, then swaps the buffers and starts the next frame's text. */
void card_screen_draw(void)
{
    int buffer = drawn_buffer;
    int next_buffer;

    addPrim(&FrameOt[6], &card_sprite_primitives[buffer * 2 + 1]);
    addPrim(&FrameOt[6], &card_sprite_primitives[buffer * 2]);
    sprite_list_draw();
    frame_present(&primitive_ordering_table_pair[drawn_buffer][2048] - 1);
    ClearOTagR(primitive_ordering_table_pair[drawn_buffer], 2048);
    next_buffer = drawn_buffer;
    FrameOt = primitive_ordering_table_pair[next_buffer];
    draw_frame = next_buffer;
    text_tick();
    /* the two primitive buffers share the RAM below the program image */
    NextPrimitive = PRIMITIVE_AREA + ((int)_text_obj - PRIMITIVE_AREA) / 2 * drawn_buffer;
}

/* the memory-card screen's state handlers */
void (*card_screen_handlers[20])() = {
	card_status_get,
	memory_card_accessing_screen,
	memory_card_check_screen,
	memory_card_port_screen,
	memory_card_no_games_screen,
	memory_card_slot_choice_screen,
	memory_card_cannot_format_screen,
	memory_card_full_screen,
	memory_card_delete_screen,
	memory_card_free_space_screen,
	save_run,
	memory_card_overwrite_screen,
	memory_card_overwrite_confirm_screen,
	backdrop_fade_advance,
	memory_card_load_screen,
	memory_card_save_screen,
	memory_card_bad_data_screen,
	memory_card_completed_screen,
	memory_card_load_verify,
	memory_card_delete_confirm_screen,
};
