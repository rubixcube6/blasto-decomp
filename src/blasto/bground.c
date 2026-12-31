/* bground.c: the picture behind the level and the textures the whole game shares. */
#include <sys/types.h>	/* u_char & co. for libgte.h */
#include <stdio.h>	/* sprintf */
#include <string.h>	/* strcmp, strncmp, strncpy */
#include <libgte.h>	/* CVECTOR & co.; libgpu.h needs them */
#include <libgpu.h>	/* POLY_FT4, GetClut, getTPage, setRGB0 */
#include <libetc.h>	/* getScratchAddr, which the arguments of the scripts need */
#include "blasto.h"	/* the shared types and declarations */
#include "../engine/gpvm.h"	/* gp_thread, the running script thread in $s7 */

int skyTexPalette;	/* the palette of the picture behind the level, as the upper half of a polygon's word */

/* the backdrops, 6 rows of 16 tiles each: a tile's column in the texture (0 to 3) and four times its row; row 0 is repeated
   above the picture and row 5 below it */
u_char sky_tiles[8][6][16] = {
	{
		{ 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
		{ 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
		{ 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
		{ 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
		{ 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
		{ 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
	},
	{
		{ 25, 25, 25, 25, 25, 25, 25, 25, 25, 25, 25, 25, 25, 25, 25, 25 },
		{ 29, 21, 30, 11, 31, 29, 0, 1, 2, 3, 21, 30, 29, 8, 9, 10 },
		{ 22, 20, 27, 15, 24, 26, 4, 5, 6, 7, 28, 27, 26, 12, 13, 14 },
		{ 27, 26, 23, 19, 20, 28, 20, 20, 26, 27, 20, 20, 27, 16, 17, 18 },
		{ 20, 20, 28, 27, 20, 20, 27, 28, 20, 20, 20, 26, 28, 20, 27, 20 },
		{ 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20 },
	},
	{
		{ 27, 27, 27, 27, 27, 27, 27, 27, 27, 27, 27, 27, 27, 27, 27, 27 },
		{ 29, 11, 0, 1, 2, 3, 11, 29, 11, 8, 9, 10, 11, 29, 11, 11 },
		{ 30, 28, 4, 5, 6, 7, 30, 28, 15, 12, 13, 14, 28, 30, 15, 28 },
		{ 21, 19, 31, 26, 19, 19, 19, 19, 31, 16, 17, 18, 26, 19, 31, 20 },
		{ 25, 26, 19, 19, 19, 19, 19, 26, 19, 26, 19, 19, 19, 19, 19, 24 },
		{ 19, 19, 19, 19, 19, 19, 19, 19, 19, 19, 19, 19, 19, 19, 19, 19 },
	},
	{
		{ 25, 25, 25, 25, 25, 25, 25, 25, 25, 25, 25, 25, 25, 25, 25, 25 },
		{ 24, 24, 24, 24, 24, 24, 24, 24, 18, 0, 1, 2, 3, 24, 24, 24 },
		{ 28, 8, 9, 10, 11, 28, 26, 19, 27, 4, 5, 6, 7, 28, 16, 17 },
		{ 31, 12, 13, 14, 15, 31, 22, 29, 31, 31, 31, 31, 23, 29, 20, 21 },
		{ 23, 31, 29, 31, 31, 23, 31, 31, 31, 23, 31, 29, 31, 31, 31, 31 },
		{ 31, 31, 31, 31, 31, 31, 31, 31, 31, 31, 31, 31, 31, 31, 31, 31 },
	},
	{
		{ 22, 22, 22, 22, 22, 22, 22, 22, 22, 22, 22, 22, 22, 22, 22, 22 },
		{ 11, 8, 21, 9, 20, 13, 0, 1, 2, 8, 7, 9, 8, 13, 20, 10 },
		{ 15, 12, 16, 17, 3, 19, 4, 5, 6, 12, 3, 3, 3, 12, 3, 14 },
		{ 3, 17, 3, 3, 3, 3, 3, 3, 3, 17, 3, 16, 3, 18, 3, 3 },
		{ 19, 3, 3, 18, 3, 3, 19, 3, 3, 3, 19, 3, 3, 3, 3, 3 },
		{ 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3 },
	},
	{
		{ 29, 29, 29, 29, 29, 29, 29, 29, 29, 29, 29, 29, 29, 29, 29, 29 },
		{ 29, 28, 0, 1, 2, 28, 28, 25, 28, 29, 25, 26, 27, 25, 28, 28 },
		{ 28, 29, 4, 5, 6, 29, 12, 13, 14, 15, 29, 30, 31, 29, 29, 29 },
		{ 29, 25, 8, 9, 10, 29, 16, 17, 18, 19, 28, 29, 29, 28, 25, 28 },
		{ 7, 3, 7, 11, 11, 3, 20, 21, 22, 23, 3, 7, 11, 3, 7, 11 },
		{ 24, 24, 24, 24, 24, 24, 24, 24, 24, 24, 24, 24, 24, 24, 24, 24 },
	},
	{
		{ 18, 18, 18, 18, 18, 18, 18, 18, 18, 18, 18, 18, 18, 18, 18, 18 },
		{ 23, 31, 18, 29, 18, 18, 0, 1, 2, 3, 18, 31, 19, 18, 29, 30 },
		{ 30, 22, 12, 13, 18, 30, 4, 5, 6, 7, 18, 18, 30, 31, 20, 21 },
		{ 29, 18, 16, 17, 15, 18, 8, 9, 10, 11, 29, 31, 18, 18, 24, 25 },
		{ 26, 14, 27, 14, 14, 26, 14, 14, 14, 27, 14, 26, 14, 14, 27, 14 },
		{ 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28 },
	},
	{
		{ 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
		{ 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
		{ 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
		{ 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
		{ 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
		{ 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
	},
};

/* the picture behind the level (background_names) and whether one is being read */
int background_shown = 0;
int background_reading = 0;

/* The palette of the picture behind the level: the first line of 256 colours. */
void backdrop_clut_get(void)
{
	skyTexPalette = GetClut(768, 0) << 16;
}

int sky_colour_and_code;	/* the colour and code word of the sky's polygons */

/* Fills in one tile of the backdrop, a half transparent textured polygon of 64 x 32: `column` (0 to 96) and `row` (0 to 224)
   say where its picture is in video memory, x and y where it goes on the screen. */
__inline__ void sky_tile_build(POLY_FT4 *tile, int column, int row, int x, int y)
{
	int u = (column & 32) << 1;

	WORD(tile->u0) = u | row << 8 | skyTexPalette;
	WORD(tile->u1) = (u ? 127 : 64) | row << 8 | getTPage(1, 1, column + 512 & 0x3C0, 0) << 16;
	WORD(tile->u2) = u | (row == 224 ? 255 << 8 : (row + 32) << 8);
	WORD(tile->u3) = (u ? 127 : 64) | (row == 224 ? 255 << 8 : (row + 32) << 8);
	WORD(tile->r0) = sky_colour_and_code;
	WORD(tile->x0) = (x & 0xFFFF) | y << 16;
	WORD(tile->x1) = (x + 64 & 0xFFFF) | y << 16;
	WORD(tile->x2) = (x & 0xFFFF) | (y + 32) << 16;
	WORD(tile->x3) = (x + 64 & 0xFFFF) | (y + 32) << 16;
}

/* Draws the picture behind the level as 9 rows of 9 tiles, scrolled by x and y; the picture is a table of 6 rows of 16 tiles.
   Not under water, and not with the picture "BLACK". */
void backdrop_draw(u_long *ordering_table, int buffer, int x, int y)
{
	int row, place, brightness;
	u_long *far_end;

	if (strcmp(background_names[background_shown], "BLACK") != 0
	    && MainGameData->player->surface_height >= MainGameData->camera->position.vy) {
		far_end = FrameOt + 2016;
		brightness = MainGameData->backdrop_brightness;
		sky_colour_and_code = 44 << 24 | brightness << 16 | brightness << 8 | brightness;
		for (row = 0; row < 9; row++) {
			int number = row + (y >> 5);
			u_char (*tiles)[16] = sky_tiles[background_shown];
			u_char *line;
			int column, top, lower;

			if (number < 3)
				line = tiles[0];
			else if ((lower = number - 3) < 6)
				line = tiles[lower];
			else
				line = tiles[5];
			top = row * 32 - (y & 31);
			column = (x >> 6) + MainGameData->backdrop_column & 15;
			for (place = 0; place < 9; place++, column = column + 1 & 15) {
				POLY_FT4 *tile = (POLY_FT4 *)NextPrimitive;

				setPolyFT4((POLY_FT4 *)NextPrimitive);
				NextPrimitive += sizeof(POLY_FT4);
				sky_tile_build(tile, (line[column] & 3) << 5, (line[column] >> 2) << 5, place * 64 - (x & 63), top);
				addPrim(far_end + line[column], tile);
			}
		}
	}
}

/* The picture behind the level has been read: puts it into video memory. */
void background_part_show(u_char *buffer, BackgroundRead *read, int *callback)
{
	int number = read->number;
	int data_offset = read->data_offset;

	background_reading = 0;
	if (number < 0) {
		handle_pool_free(read_copy_pool, read);
		heap_free_if_set(buffer);
	} else {
		background_shown = number;
		if (buffer != 0)
			tim_parse_upload((u_long *)(buffer + data_offset));
		callback[3] = 1;
		read->number = -1;
	}
}

/* A part of a background has been read: it is used in the next frame. */
void background_part_read_done(u_char *buffer, BackgroundRead *read)
{
	read->data_offset = 0;
	if (cd_queue_head != 0)
		read->data_offset = cd_queue_head->start_offset;
	frame_callback_add(background_part_show, (int)buffer, read);
}

/* Shows the picture of this name and number behind the level: its texture is read in the background unless it is the one
   already there.  "NULL" is no picture.  The fog takes the level's background colour in both cases. */
void bground_load(char *name, int number)
{
	char path[64];
	WideColour colour = { MainGameData->background_red, MainGameData->background_green, MainGameData->background_blue };

	if (strcmp(name, "NULL") == 0) {
		fog_colour_set(colour);
		background_shown = 0;
	} else {
		sprintf(path, "LEVEL1\\TIM\\BGROUNDS\\%s.TIM", name);
		if (background_shown != number && background_reading == 0) {
			BackgroundRead *read;

			background_reading = 1;
			read = handle_pool_allocate(read_copy_pool);
			read->number = number;
			file_read_whole_in_background(path, background_part_read_done, (int)read, 1, "bground.c", 296, 1, 0, 0);
		}
	}
	fog_colour_set(colour);
}

/* Script native: the picture behind the level. */
int gp_background_set(void)
{
	MainGameData->background = first_of_levels->background = gp_arg0;
	bground_load(background_names[gp_arg0], gp_arg0);
	return GP_NEXT;
}

/* The number of the picture of this name, or -1. */
int background_number_find(char *name)
{
	int number;

	for (number = 0; background_names[number] != 0; number++)
		if (strcmp(background_names[number], name) == 0)
			return number;
	return -1;
}

/* Script native: the colour the screen is cleared to: red, green, blue. */
int gp_clear_colour_set(void)
{
	setRGB0(&frame_draw_environment_table[0], gp_arg0, gp_arg1, gp_arg2);
	setRGB0(&frame_draw_environment_table[1], gp_arg0, gp_arg1, gp_arg2);
	return GP_NEXT;
}

/* Script native: the colour behind the level: red, green, blue; now, as the colour that is wanted and for every level. */
int gp_background_colour_set(void)
{
	LevelNode *level;

	MainGameData->wanted_red = MainGameData->background_red = gp_arg0;
	MainGameData->wanted_green = MainGameData->background_green = gp_arg1;
	MainGameData->wanted_blue = MainGameData->background_blue = gp_arg2;
	for (level = first_of_levels; level != 0; level = level->next) {
		level->background_red = gp_arg0;
		level->background_green = gp_arg1;
		level->background_blue = gp_arg2;
	}
	return GP_NEXT;
}

/* Script native: how far the levels are drawn; their cells are read 7000 further. */
int gp_draw_distance_set(void)
{
	LevelNode *level;

	MainGameData->draw_distance = gp_arg0;
	MainGameData->wanted_distance = gp_arg0;
	MainGameData->cell_distance = MainGameData->draw_distance + 7000;
	for (level = first_of_levels; level != 0; level = level->next)
		level->draw_distance = gp_arg0;
	return GP_NEXT;
}

/* The number of the texture of this name in the global list, or -1. */
int global_texture_find(char *name)
{
	int number;

	for (number = 0; number < 190; number++)
		if (strncmp(global_texture_list[number].name, name, 8) == 0)
			return number;
	return -1;
}

/* Enters a texture in the global list, or adds a level to those that use it; returns its number. */
int global_texture_register(char *name)
{
	int number = global_texture_find(name);

	if (number == -1) {
		for (number = 0; number < 190; number++)
			if (global_texture_list[number].level_users == 0) {
				strncpy(global_texture_list[number].name, name, 8);
				break;
			}
	}
	if (number == 190)
		error_report("TOO MANY TEXTURES FOR GLOBAL LIST!");
	global_texture_list[number].level_users++;
	return number;
}

/* A level no longer uses this texture: the last one takes it off the global list. */
void global_texture_free(char *name)
{
	int number = global_texture_find(name);

	if (number >= 0) {
		global_texture_list[number].level_users--;
		if (global_texture_list[number].level_users == 0) {
			global_texture_list[number].name[0] = 0;
			global_texture_list[number].users = 0;
			global_texture_list[number].flags = 0;
		}
		if (global_texture_list[number].level_users < 0)
			debug_message("TEXTURE FREED TO MANY TIMES");
	} else
		debug_message("TRYING TO FREE TEXTURE WHICH WASN'T LOADED");
}

/* Enters the textures a level names in the global list. */
void level_textures_register(LevelNode *level)
{
	int number;

	level->texture_slots = heap_allocate_clear(level->header->texture_count * 2, 0, 1);
	for (number = 0; number < level->header->texture_count; number++)
		level->texture_slots[number] = global_texture_register(level->texture_names[number]);
}

/* Takes the textures a level names off the global list. */
void level_textures_release(LevelNode *level)
{
	int number;

	for (number = 0; number < level->header->texture_count; number++)
		global_texture_free(level->texture_names[number]);
	heap_free_if_set(level->texture_slots);
}
