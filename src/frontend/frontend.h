/* frontend.h: the declarations of the front end's own files, by the file that defines them.  What the game has too stands in engine/engine.h. */
#include "../engine/engine.h"	/* the types and declarations all the programs share */
#ifndef FRONTEND_H
#define FRONTEND_H

/* Words of the mailbox by their fixed addresses, for the places that read them alone (they are boot_mailbox's members). */
#define mailbox_group1_volume (*(int *)0x80010018)
#define mailbox_group0_volume (*(int *)0x8001001C)
#define mailbox_group2_volume (*(int *)0x80010020)	/* XA */
#define mailbox_voice_level (*(int *)0x80010024)	/* copied into the sound's state at the start */
#define mailbox_audio_mode (*(int *)0x80010028)	/* 1: stereo */
#define mailbox_table ((u_char *)0x80010030)	/* the button bindings */
#define mailbox_table_7 (*(u_char *)0x80010037)
#define mailbox_last_level (*(short *)0x800100AC)

#define boot_once_flag (mailbox->boot_once)
#define ending_select (mailbox->ending_earned)	/* which ending the player earned */

/* One way out of a menu screen: the screen it leads to (0: none) and a word the front end never reads. */
typedef struct MenuLink {
    struct MenuScreen *next;
    int pad_4;
} MenuLink;

/* A menu screen: a word the front end never reads, its ways out, and `update`, which runs once a frame and may change
   which screen is current. */
typedef struct MenuScreen {
    int pad_0;
    MenuLink *links;
    void (*update)(struct MenuScreen **current);
} MenuScreen;

/* A movie's description: where it is on the disc and how to show it (movie.c). */
struct MovieHeader {
	u_long start_sector;
	u_long sector_count;
	u_short frame_count;	/* the stream's frames run below it */
	u_short x;
	u_short y;
	u_char wide;
	u_char skippable;	/* cross and start end it */
	u_char centred;		/* in the middle of the screen, when x and y are 0 */
	u_char cleared_after;	/* the screen is cleared when it ends */
	u_char loops;
	u_char narrow_slice;
};

/* frontend.c: where the front-end TIM of this name sits in the loaded TIM block; 0 when there is none. */
u_long *front_end_tim_lookup(char *name);

/* cardai.c: finds the memory-card screen's nine pictures in the loaded TIM block; reads the game settings from the first
   save on the current card; the save data the card screen loaded and its size. */
void memory_card_art_load(void);
void memory_card_settings_scan(void);
extern u_char *saveGameData;
extern int saveFileSize;

/* movie.c: the movie list, its paths, and opening and playing a movie; the movie's picture size and window. */
extern struct MovieHeader movie_table[];
extern u_char *movie_paths[];
void movie_open(struct MovieHeader *movie, u_char *name);
int movie_play(struct MovieHeader *movie);
void movie_rectangle_set(short width, short height);
void movie_window_set(short x, short y, short width, short height);
/* Calls `callback` when the playing movie reaches frame `frame`, and once now with -1. */
void movie_hook(int frame, void (*callback)(int));

/* movie_seek.c: seeks the CD to a sector at double speed with `callback` as the sync callback, and the sync callback
   movie.c passes it (it records whether the seek completed). */
int movie_seek_callback(int sector, void *callback);
void movie_seek_sync_callback(int status);

/* text.c: a menu picture's texture and its place among the eight menu slots; the buffers of the text, and whether they are
   freed; the big menu font. */
void menu_picture_texture_release(MenuObject *picture);
int menu_slot_allocate(MenuObject *picture);
int menu_slot_free(unsigned int slot);
void menu_text_buffers_free(void);
extern u_char text_buffers_released;	/* 1 once they are */
extern MenuObject big_menu_font_glyphs;

/* frontend.c: how the sticks read at rest, and for each stick its smallest and largest x and y (the controller screen measures them). */
extern int center_readings[4];
extern int analog_min_max_pairs[2][4];
extern u_long primitive_ordering_table_pair[2][2048];	/* the ordering tables of the two pictures */

#endif
