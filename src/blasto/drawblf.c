/* drawblf.c: the level's geometry: loading a level from its .BLF file, reading its cells and their textures from the CD while the game runs,
   which cells are kept, and drawing them. */
#include <string.h>	/* strcmp */
#include <stdlib.h>	/* ABS (through abs.h) */
#include <stdio.h>	/* sprintf */
#include <libapi.h>	/* EnterCriticalSection, ExitCriticalSection */
#include "blasto.h"	/* the shared types and declarations */
#include <libetc.h>	/* getScratchAddr */
#include "../engine/gte.h"	/* gte_*: the GTE's commands as inline instructions */
#include "../engine/gpvm.h"	/* gp_thread, the running script thread in $s7 */

int blf_cell_activate(LevelCell *cell, int reason, LevelNode *level, int unused_argument);
void blf_cells_advance(LevelNode *level);

int cells_loading = 0;
int cell_reads_running = 0;
int cells_unused_1 = 0, cells_unused_2 = 0, cells_unused_3 = 0, cells_unused_4 = 0;	/* nothing uses them */
int cell_reads_started = 0;
int cell_texture_reads_started = 0;
int cells_read_in_blocks = 0;
int cells_unused_5 = 0, cells_unused_6 = 0;	/* nothing uses them */
int level_face_bytes = 0;	/* of every cell loaded so far; nothing reads it */
int all_texture_reads_running = 0;
int cells_loaded = 0;
LevelNode *first_of_levels;

/* How soon a level's own file must be read: before everything else. */
int blf_highest_priority(void)
{
	return 1000000;
}

/* Makes a level out of the head of its .BLF file, a frame after it was read (blf_level_read_done): copies the header, the
   names, the texture names, the markers and the objects into blocks of their own, and works out how much of the file each
   cell takes: its record, the faces that are drawn, by their kind, and 32 bytes for each that is only collided with. The
   last cell with faces is where the player starts until something else says so.
   When the player came through a passage (passage_entered), the level is moved so that its end of the passage meets the
   other level's. Then the level's .NMC file is asked for. */
void blf_level_read_use(u_char *buffer, LevelRead *read)
{
	LevelNode *level;
	BlfCell *cells;
	LevelLink *links;
	int start, data, count, cell, index, kind, x, z, number, offset, object;

	level = level_by_serial(read->level_serial);
	offset = read->data_offset;
	handle_pool_free(read_copy_pool, read);
	start = (int)buffer + offset;
	memory_copy(level->header, (void *)start, sizeof(BlfHeader));
	count = level->header->cells_x * level->header->cells_y * level->header->cells_z;
	level->cell_files = heap_allocate_array(sizeof(CellFile), count);
	level->cell_states = heap_allocate_array(sizeof(int), count);
	data = start + sizeof(BlfHeader);
	cells = (BlfCell *)data;
	level->map = heap_allocate_array((level->header->cells_x + 7) / 8 * level->header->cells_z, 1);
	level_map_restore(level);
	z = 0;
	x = 0;
	for (cell = 0; cell < count; cell++) {
		level->cell_files[cell].offset = cells[cell].data_offset;
		level->cell_files[cell].texture_count = cells[cell].texture_count;
		level->cell_files[cell].size = sizeof(BlfCell);
		for (kind = 0; kind < 20; kind++) {
			switch (kind) {
			case SHAPE_G3:
			case SHAPE_GT3:
			case SHAPE_TWO_SIDED:
				level->cell_files[cell].size += face_sizes[kind] * cells[cell].drawn_counts[kind] + (cells[cell].face_counts[kind] - cells[cell].drawn_counts[kind]) * HIDDEN_FACE_SIZE;
				break;
			}
		}
		if (level->cell_files[cell].size > (int)sizeof(BlfCell)) {
			PlayerStartPositionX = level->header->origin_x + x * level->header->cell_size_x;
			PlayerStartPositionZ = level->header->origin_z + z * level->header->cell_size_z;
			MainGameData->start_position.vx = PlayerStartPositionX;
			MainGameData->start_position.vy = 0;
			MainGameData->start_position.vz = PlayerStartPositionZ;
		}
		if (++x >= level->header->cells_x) {
			z++;
			x = 0;
		}
		if (z >= level->header->cells_z)
			z = 0;
	}
	memory_copy(level->tag_names, (void *)(level->header->names_offset + start), 512);
	data = level->header->texture_names_offset + start;
	if (level->header->texture_count != 0) {
		level->texture_names = heap_allocate_clear(level->header->texture_count * 8, 0, 1);
		memory_copy(level->texture_names, (void *)data, level->header->texture_count * 8);
	}
	level_textures_register(level);
	data = level->header->markers_offset + start;
	if (level->header->marker_count != 0) {
		level->markers = heap_allocate_clear(level->header->marker_count * sizeof(VECTOR), 0, 1);
		memory_copy(level->markers, (void *)data, level->header->marker_count * sizeof(VECTOR));
	}
	data = level->header->links_offset + start;
	links = level->header->link_count != 0 ? (LevelLink *)data : 0;
	level->offset.vx = 0;
	level->offset.vy = 0;
	level->offset.vz = 0;
	if (level->header->link_count != 0) {
		for (index = 0; index < level->header->link_count; index++) {
			number = links[index].level;
			if (passage_entered >= 0 && number == passage_entered) {
				level->offset.vx = links[index].x - first_of_levels->links[number].x;
				level->offset.vy = links[index].y - first_of_levels->links[number].y;
				level->offset.vz = links[index].z - first_of_levels->links[number].z;
				break;
			}
		}
		for (index = 0; index < level->header->link_count; index++) {
			if (links[index].x != 0 || links[index].z != 0) {
				number = links[index].level;
				level->links[number].x = links[index].x - level->offset.vx;
				level->links[number].y = links[index].y - level->offset.vy;
				level->links[number].z = links[index].z - level->offset.vz;
				level->links[number].level = level->number;
			}
		}
		passage_entered = -1;
	}
	for (index = 0; index < level->header->marker_count; index++) {
		if (level->markers[index].vx != 0 || level->markers[index].vz != 0) {
			level->markers[index].vx -= level->offset.vx;
			level->markers[index].vy -= level->offset.vy;
			level->markers[index].vz -= level->offset.vz;
		}
	}
	data = level->header->objects_offset + start;
	level->objects = 0;
	if (level->header->object_count != 0) {
		level->objects = heap_allocate_clear(level->header->object_count * sizeof(BlfObject), 0, 1);
		memory_copy(level->objects, (void *)data, level->header->object_count * sizeof(BlfObject));
	}
	for (object = 0; object < level->header->object_count; object++)
		level->objects[object].radius = csqrt(level->objects[object].size_x * level->objects[object].size_x + level->objects[object].size_y * level->objects[object].size_y
		    + level->objects[object].size_z * level->objects[object].size_z) >> 6;
	level->saved = 0;
	heap_free_if_set(buffer);
	nmc_level_load(level_names[level->number], level);
}

/* A level's file has been read: it is used in the next frame. */
void blf_level_read_done(u_char *buffer, LevelRead *read)
{
	read->data_offset = 0;
	if (cd_queue_head != 0)
		read->data_offset = cd_queue_head->start_offset;
	frame_callback_add(blf_level_read_use, (int)buffer, read);
}

/* Starts to read a level's .BLF file in the background, as much of it as its cells do not take, and picks its sounds and music. */
void blf_level_load(LevelNode *level)
{
	char path[64];
	LevelRead *read;
	int size;

	sprintf(path, file_lookup(level_names[level->number], "BLF"));
	MainGameData->level_file_ready = 0;
	level->file = cd_file_open(path, 0, 0, 1);
	size = header_sizes_of_level_files_list[level->number] + 108;
	read = handle_pool_allocate(read_copy_pool);
	read->level_serial = level->serial;
	file_read_span_in_background(level->file, 0, size, blf_level_read_done, 0, (int)read, 0, 0, (int)blf_highest_priority, "drawblf.c", 496, 0, 1);
	cd_queue_pump(0);
	if (strcmp(level_names[level->number], "FORT5") == 0) {
		sound_level_init_by_name(level_names[level->number]);
		music_load(level_names[level->number]);
	} else if (strcmp(level_names[first_of_levels->number], "SP3TOSWP") == 0) {
		music_load(level_names[level->number]);
	} else if (MainGameData->next_level_joins != 0 && strcmp(level_names[level->number], "CITY1") == 0) {
		sound_level_init_by_name("VORTCITY");
		music_load(level_names[level->number]);
	} else if (strcmp(level_names[first_of_levels->number], "DES2ANT1") == 0) {
		sound_level_init_by_name(level_names[level->number]);
		music_load(level_names[level->number]);
	} else if (strcmp(level_names[first_of_levels->number], "DES2SWM3") == 0
	    || strcmp(level_names[first_of_levels->number], "DES2SWM2") == 0
	    || strcmp(level_names[first_of_levels->number], "DES2SWM1") == 0) {
		sound_level_init_by_name(level_names[level->number]);
		music_load(level_names[level->number]);
		debug_hook();
	} else {
		debug_hook();
		sound_level_init_by_name(level_names[level->number]);
		music_load_and_play(level_names[level->number]);
	}
}

int texture_data_offset = 0;
int textures_read_first = -1;
int textures_read_last = -1;

/* Keeps the sizes of the heads of all levels' .BLF files: the .BLH file, a word for each level. */
void blh_load(void *file)
{
	memory_copy(header_sizes_of_level_files_list, file, sizeof(header_sizes_of_level_files_list));
}

/* Frees what was read for nothing, and its record.  Nothing calls it. */
int blf_read_discard(u_char *buffer, void *read)
{
	handle_pool_free(read_copy_pool, read);
	if (buffer != 0)
		heap_free_if_set(buffer);
	return 0;
}

/* How soon a cell must be read: the nearer to the player the sooner; 0, not at all, from a distance of the square root of 7
   cells on. */
int cell_read_priority(int request, CellRead *read)
{
	int x = read->x;
	int z = read->z;
	LevelNode *level = level_by_serial(read->level_serial);
	PlayerEntity *player;
	int player_x, player_z;
	int distance;

	if (level != 0 && level->loaded == LEVEL_LOADED) {
		player = MainGameData->player;
		player_z = (player->position.vz + level->offset.vz - level->header->origin_z) / level->header->cell_size_z;
		player_x = (player->position.vx + level->offset.vx - level->header->origin_x) / level->header->cell_size_x;
		distance = (z - player_z) * (z - player_z) + (x - player_x) * (x - player_x);
		if (distance < 7)
			return 7990 - distance;
	}
	return 0;
}

/* The same for a block of four cells: the distance is that from its middle. */
int cell_block_read_priority(int request, CellRead *read)
{
	int x = read->x;
	int z = read->z;
	LevelNode *level = level_by_serial(read->level_serial);
	PlayerEntity *player;
	int player_x, player_z;
	int distance;

	if (level != 0) {
		player = MainGameData->player;
		player_z = (player->position.vz + level->offset.vz - level->header->origin_z) / level->header->cell_size_z;
		player_x = (player->position.vx + level->offset.vx - level->header->origin_x) / level->header->cell_size_x;
		player_z--;
		player_x--;
		distance = (z - player_z) * (z - player_z) + (x - player_x) * (x - player_x);
		if (distance < 7)
			return 8002 - distance;
	}
	return 0;
}

/* A cell of a level has been read (or not: data 0), a frame later: it goes into the level's table of cells, in the place of
   another if need be, and waits for its textures. */
void blf_cell_read_use(BlfCell *data, CellRead *read)
{
	CellState *state = read->cell_state;
	int x = read->x, z = read->z;
	LevelNode *level = level_by_serial(read->level_serial);
	LevelCell *cell;

	handle_pool_free(read_copy_pool, read);
	cell_reads_running--;
	if (level == 0) {
		heap_free_if_set(data);
		return;
	}
	level->reads_running--;
	if (data == 0) {
		cell_step_set(state, CELL_FAILED);
		return;
	}
	cell = level_cell_find(x, z, level);
	if (cell == 0)
		debug_message("NO INFO PTR FOR BLOCK");
	else if (cell->x >= 0 && cell->z >= 0 && (cell->x != x || cell->z != z) && blf_cell_activate(cell, 1, level, 1) == 0) {
		heap_free_if_set(data);
		return;
	}
	cell_step_set(state, CELL_READ);
	cell->faces.data_offset = data->data_offset;
	cell->texture_count = data->texture_count;
	cell->textures_file_offset = data->textures_offset;
	cell->texture_data_size = data->texture_data_size;
	cell->faces.coloured_count = data->drawn_counts[SHAPE_G3];
	cell->faces.textured_count = data->drawn_counts[SHAPE_GT3];
	cell->faces.two_sided_count = data->drawn_counts[SHAPE_TWO_SIDED];
	cell->faces.coloured_hidden = data->face_counts[SHAPE_G3] - data->drawn_counts[SHAPE_G3];
	cell->faces.textured_hidden = data->face_counts[SHAPE_GT3] - data->drawn_counts[SHAPE_GT3];
	cell->faces.two_sided_hidden = data->face_counts[SHAPE_TWO_SIDED] - data->drawn_counts[SHAPE_TWO_SIDED];
	cell->textures_offset = level->cell_files[x + z * level->header->cells_x].size;
	cell->data = data;
	cells_loaded++;
	cell->x = x;
	cell->z = z;
	level->waiting_cells++;
	blf_cells_advance(level);
}

/* A cell of a level has been read: it is used in the next frame. */
void blf_cell_read_done(u_char *buffer, CellRead *read)
{
	frame_callback_add(blf_cell_read_use, (int)buffer, read);
}

/* 1 when the level has no cell there or its file holds only the cell's header. */
int level_cell_empty(LevelNode *level, int x, int z)
{
	if (x >= 0 && z >= 0 && x < level->header->cells_x && z < level->header->cells_z) {
		CellFile *cell = level->cell_files + z * level->header->cells_x + x;

		if (cell->size == sizeof(BlfCell))
			return 1;
	} else
		return 1;
	return 0;
}

/* Reads a cell of a level in the background, unless it is there already or on its way, has no faces, or is too large for the
   memory that is left. */
void blf_cell_stream(LevelNode *level, int x, int z)
{
	CellState *state = level->cell_states + z * level->header->cells_x + x;
	CellFile *file;
	CellRead *read;
	int offset, size;

	if (state == 0)
		return;
	file = level->cell_files + z * level->header->cells_x + x;
	if (file == 0 || file->size <= (int)sizeof(BlfCell) || file->size > 500000 || state->parts.step != 0)
		return;
	size = file->size + file->texture_count * sizeof(CellTexture);
	if (heap_free_largest() < size * 2)
		return;
	offset = file->offset;
	cell_step_set(state, CELL_READING);
	read = handle_pool_allocate(read_copy_pool);
	read->cell_state = state;
	read->x = x;
	read->z = z;
	read->level_serial = level->serial;
	read->unused_zero = 0;
	level_cell_find(x, z, level);
	level->reads_running++;
	cells_loading++;
	cell_reads_running++;
	cell_reads_started++;
	file_read_span_in_background(level->file, offset, size, blf_cell_read_done, 0, (int)read, 0, 0, (int)cell_read_priority,
	    "drawblf.c", 998, 0, 0);
}

/* The first cell of a block of four (0 to 3, along z first) that is not empty and not read yet, or -1. */
int cell_block_first_unread(LevelNode *level, int x, int z)
{
	int column, row;
	int number;
	CellFile *file;
	CellState *state;

	if (level->loaded != LEVEL_LOADED)
		return -1;
	number = 0;
	for (column = x; column < x + 2; column++) {
		for (row = z; row < z + 2; row++, number++) {
			file = level->cell_files + row * level->header->cells_x + column;
			if (file->size > (int)sizeof(BlfCell)) {
				state = level->cell_states + row * level->header->cells_x + column;
				if (state->parts.step == 0)
					return number;
			}
		}
	}
	return -1;
}

/* The last such cell of the block, or -1. */
int cell_block_last_unread(LevelNode *level, int x, int z)
{
	int column;
	int row;
	int number;
	CellFile *file;
	CellState *state;

	if (level->loaded != LEVEL_LOADED)
		return -1;
	number = 3;
	for (column = x + 1; column >= x; column--) {
		for (row = z + 1; row >= z; row--, number--) {
			file = level->cell_files + row * level->header->cells_x + column;
			if (file->size > (int)sizeof(BlfCell)) {
				state = level->cell_states + row * level->header->cells_x + column;
				if (state->parts.step == 0)
					return number;
			}
		}
	}
	return -1;
}

/* Where a cell lies in the level's file. */
static __inline__ CellFile *cell_file(LevelNode *level, int x, int z)
{
	return level->cell_files + z * level->header->cells_x + x;
}

/* The number of bytes in the level's file from the first to the last cell to be read (not empty and not read yet) of the
 * block of four that holds this cell. */
int cell_block_unread_size(LevelNode *level, int x, int z)
{
	int column, row;
	int first, last;
	int first_column, first_row, last_column, last_row;
	CellFile *first_file, *last_file;

	if (level->loaded != LEVEL_LOADED)
		return 0;
	column = x & ~1;
	row = z & ~1;
	first = cell_block_first_unread(level, column, row);
	last = cell_block_last_unread(level, column, row);
	first_column = column + (first >> 1);
	first_row = row + (first & 1);
	last_column = column + (last >> 1);
	last_row = row + (last & 1);
	first_file = cell_file(level, first_column, first_row);
	last_file = cell_file(level, last_column, last_row);
	return last_file->offset + last_file->size + last_file->texture_count * sizeof(CellTexture) - first_file->offset;
}

/* The number of bytes in the level's file from the first cell of the block of four that holds this cell to the end of the
 * block's last cell with its textures. Nothing calls it. */
int cell_block_size(LevelNode *level, int x, int z)
{
	int column, row;
	int last_column, last_row;
	CellFile *first, *last;

	if (level->loaded != LEVEL_LOADED)
		return 0;
	column = x & ~1;
	row = z & ~1;
	last_column = column + 1;
	last_row = row + 1;
	first = cell_file(level, column, row);
	last = cell_file(level, last_column, last_row);
	return last->offset + last->size + last->texture_count * sizeof(CellTexture) - first->offset;
}

/* A cell's state in the word the level keeps for it. */
static __inline__ CellState *cell_state(LevelNode *level, int x, int z)
{
	return level->cell_states + z * level->header->cells_x + x;
}

/* Has a cell nothing but its header in the file? */
static __inline__ int cell_is_empty(LevelNode *level, int x, int z)
{
	return cell_file(level, x, z)->size <= (int)sizeof(BlfCell);
}

/* Has a cell not been read yet? */
static __inline__ int cell_is_unread(LevelNode *level, int x, int z)
{
	return cell_state(level, x, z)->parts.step == 0;
}

/* How many of the block of four cells from (x, z) on are not empty and not read yet. */
int cell_block_unread_count(LevelNode *level, int x, int z)
{
	int column, row;
	int count;

	if (level->loaded != LEVEL_LOADED)
		return 0;
	count = 0;
	for (row = z; row < z + 2; row++) {
		for (column = x; column < x + 2; column++) {
			if (!cell_is_empty(level, column, row) && cell_is_unread(level, column, row))
				count++;
		}
	}
	return count;
}

/* A block of up to four cells of a level has been read (or not: buffer 0), a frame later: each cell gets memory of its own and
   goes into the level's table of cells, in the place of another if need be, and waits for its textures. */
void blf_group_read_use(u_char *buffer, CellRead *read)
{
	int block_x, block_z;
	int filled = 0;
	int first, last, offset, data_offset;
	int span, number, x, z;
	LevelNode *level;
	CellFile *file;
	CellState *state;
	LevelCell *cell;
	BlfCell *data;
	u_char *source;

	block_x = read->x;
	block_z = read->z;
	level = level_by_serial(read->level_serial);
	data_offset = read->data_offset;
	span = (int)read->cell_state;
	handle_pool_free(read_copy_pool, read);
	first = span & 3;
	last = span >> 4;
	if (!level_node_valid(level)) {
		if (buffer != 0)
			heap_free_if_set(buffer);
		return;
	}
	if (buffer == 0) {
		debug_message("BLF DATA ERROR");
		number = 0;
		for (x = block_x; x < block_x + 2; x++) {
			for (z = block_z; z < block_z + 2; z++, number++) {
				if (number >= first && number <= last) {
					file = level->cell_files + z * level->header->cells_x + x;
					if (file->size > (int)sizeof(BlfCell)) {
						state = level->cell_states + z * level->header->cells_x + x;
						if (cell_step(state) == CELL_READING_GROUP) {
							level->reads_running--;
							cell_reads_running--;
							cell_step_set(state, CELL_FAILED);
						}
					}
				}
			}
		}
		return;
	}
	number = 0;
	file = level->cell_files + (block_z + (first & 1)) * level->header->cells_x + (block_x + (first >> 1));
	offset = file->offset;
	for (x = block_x; x < block_x + 2; x++) {
		for (z = block_z; z < block_z + 2; z++, number++) {
			if (number >= first && number <= last) {
				file = level->cell_files + z * level->header->cells_x + x;
				state = level->cell_states + z * level->header->cells_x + x;
				if (cell_step(state) == CELL_READING_GROUP && file->size > (int)sizeof(BlfCell)) {
					filled++;
					level->reads_running--;
					cell_reads_running--;
					cell = level_cell_find(x, z, level);
					cell_step_set(state, CELL_READ);
					if (cell == 0) {
						debug_message("NO INFO PTR FOR BLOCK");
						continue;
					}
					if (cell->x >= 0 && cell->z >= 0 && (cell->x != x || cell->z != z)
					    && blf_cell_activate(cell, 1, level, 1) == 0)
						continue;
					source = buffer + data_offset + file->offset - offset;
					data = heap_allocate_clear(file->size + file->texture_count * sizeof(CellTexture), 0, 1);
					cells_loaded++;
					memory_copy(data, source, file->size + file->texture_count * sizeof(CellTexture));
					cell->faces.data_offset = data->data_offset;
					cell->texture_count = data->texture_count;
					cell->textures_file_offset = data->textures_offset;
					cell->texture_data_size = data->texture_data_size;
					cell->faces.coloured_count = data->drawn_counts[SHAPE_G3];
					cell->faces.textured_count = data->drawn_counts[SHAPE_GT3];
					cell->faces.two_sided_count = data->drawn_counts[SHAPE_TWO_SIDED];
					cell->faces.coloured_hidden = data->face_counts[SHAPE_G3] - data->drawn_counts[SHAPE_G3];
					cell->faces.textured_hidden = data->face_counts[SHAPE_GT3] - data->drawn_counts[SHAPE_GT3];
					cell->faces.two_sided_hidden = data->face_counts[SHAPE_TWO_SIDED] - data->drawn_counts[SHAPE_TWO_SIDED];
					cell->textures_offset = level->cell_files[x + z * level->header->cells_x].size;
					cell->data = data;
					cell->x = x;
					cell->z = z;
				}
			}
		}
	}
	level->waiting_cells += filled;
	heap_free_if_set(buffer);
	blf_cells_advance(level);
}

/* A group of a level's cells has been read: it is used in the next frame. */
void blf_group_read_done(u_char *buffer, CellRead *read)
{
	read->unused_zero = 0;
	read->data_offset = 0;
	if (cd_queue_head != 0)
		read->data_offset = cd_queue_head->start_offset;
	frame_callback_add(blf_group_read_use, (int)buffer, read);
}

/* Reads what is missing of a block of four cells of a level in the background, all in one go; how many cells that is, 0 when
   nothing is missing or the memory that is left is too small. */
int blf_group_stream(LevelNode *level, int x, int z)
{
	int block_x = x & -2, block_z = z & -2;
	int count, first, last, size, offset;
	int number, end;
	CellFile *file;
	CellState *state;
	CellRead *read;

	count = cell_block_unread_count(level, block_x, block_z);
	if (count == 0)
		return 0;
	first = cell_block_first_unread(level, block_x, block_z);
	last = cell_block_last_unread(level, block_x, block_z);
	size = cell_block_unread_size(level, x, z);
	if (heap_free_largest() < size * 3)
		return 0;
	file = level->cell_files + (block_z + (first & 1)) * level->header->cells_x + (block_x + (first >> 1));
	offset = file->offset;
	number = 0;
	for (x = block_x; x < block_x + 2; x++) {
		end = block_z + 2;
		for (z = block_z; z < end; z++, number++) {
			if (number >= first && number <= last) {
				file = level->cell_files + z * level->header->cells_x + x;
				if (file->size > (int)sizeof(BlfCell)) {
					state = level->cell_states + z * level->header->cells_x + x;
					if (state->word >> 24 == 0)
						cell_step_set(state, CELL_READING_GROUP);
				}
			}
		}
	}
	read = handle_pool_allocate(read_copy_pool);
	read->cell_state = (CellState *)(first + (last << 4));
	read->x = block_x;
	read->z = block_z;
	read->level_serial = level->serial;
	level->reads_running += count;
	cells_loading += count;
	cell_reads_running += count;
	cells_read_in_blocks += count;
	file_read_span_in_background(level->file, offset, size, blf_group_read_done, 0, (int)read, 0, 0, (int)cell_block_read_priority,
	    "drawblf.c", 1428, 0, 1);
	return count;
}

/* The textures of a cell have been read (buffer 0: the reading failed): notes that in the cell's state. */
void cell_textures_arrived(u_char *buffer, CellRead *read)
{
	CellState *state = read->cell_state;
	int x = read->x;
	int z = read->z;
	LevelNode *level = level_by_serial(read->level_serial);
	LevelCell *cell;
	u_char *pixels;	/* nothing uses it */

	texture_data_offset = read->data_offset;
	handle_pool_free(read_copy_pool, read);
	if (level == 0) {
		all_texture_reads_running--;
		return;
	}
	cell = level_cell_find(x, z, level);
	if (cell->x != x || cell->z != z) {
		if (buffer != 0)
			heap_free_if_set(buffer);
		all_texture_reads_running--;
		return;
	}
	pixels = cell_memory(state);
	if (--level->texture_reads_running < 0)
		level->texture_reads_running = 0;
	if (buffer == 0) {
		cell_step_set(state, CELL_FAILED);
		all_texture_reads_running--;
	} else {
		level->waiting_cells++;
		cell_step_set(state, CELL_TEXTURES_READ);
	}
}

/* Textures of a level have been read: they are used in the next frame. */
void blf_textures_read_done(u_char *buffer, CellRead *read)
{
	read->data_offset = 0;
	if (cd_queue_head != 0)
		read->data_offset = cd_queue_head->start_offset;
	frame_callback_add(cell_textures_arrived, (int)buffer, read);
}

/* How soon the textures of a cell must be read: before any cell, and from any distance. */
int cell_textures_read_priority(int request, CellRead *read)
{
	int x = read->x;
	int z = read->z;
	LevelNode *level = level_by_serial(read->level_serial);
	PlayerEntity *player;
	int player_x, player_z;
	int distance;

	if (level != 0 && level->loaded == LEVEL_LOADED) {
		player = MainGameData->player;
		player_z = (player->position.vz + level->offset.vz - level->header->origin_z) / level->header->cell_size_z;
		player_x = (player->position.vx + level->offset.vx - level->header->origin_x) / level->header->cell_size_x;
		distance = (z - player_z) * (z - player_z) + (x - player_x) * (x - player_x);
		distance = 8006 - distance;
		return distance;
	}
	return 0;
}

/* Reads the textures of a cell from the first to the last in the background, when the cell's faces are there. */
void blf_textures_stream(LevelNode *level, LevelCell *cell, CellState *state, int x, int z, int first, int last)
{
	CellRead *read;
	CellTexture *texture;
	int start, size, length;

	textures_read_first = first;
	textures_read_last = last;
	if (state == 0 || cell_step(state) != CELL_READ)
		return;
	cell_step_set(state, CELL_TEXTURES_READING);
	read = handle_pool_allocate(read_copy_pool);
	read->cell_state = state;
	read->x = x;
	read->z = z;
	read->level_serial = level->serial;
	read->data_offset = 0;
	level->texture_reads_running++;
	cell_texture_reads_started++;
	texture = (CellTexture *)((char *)cell->data + cell->textures_offset) + first;
	start = texture->data_offset;
	texture = (CellTexture *)((char *)cell->data + cell->textures_offset) + last;
	length = texture->data_offset;
	size = texture->width * texture->height;
	length += texture->bits == 4 ? size >> 1 : size;
	length += texture->bits == 4 ? 32 : 128;
	length -= start;
	cell_memory_set(state, heap_allocate_clear(length + 4096, 0, 1));
	file_read_span_in_background(level->file, cell->textures_file_offset + start, length, blf_textures_read_done, 0, (int)read,
	    cell_memory(state), 0, (int)cell_textures_read_priority, "drawblf.c", 1625, 0, 1);
	all_texture_reads_running++;
}

/* Frees a cell of a level: its textures that no other cell shows, the faces that scripts can change, its data and what was
   being read for it. */
void blf_cell_teardown(LevelCell *cell, int reason, LevelNode *level, int unused_argument)
{
	CellTexture *use;
	ModelTexture *texture;
	TaggedFaces *faces, *next;
	CellState *state;
	int number;
	void *address;

	if (cell == 0)
		return;
	use = (CellTexture *)((char *)cell->data + cell->textures_offset);
	for (number = 0; number < cell->texture_count; number++, use++) {
		texture = &global_texture_list[level->texture_slots[use->texture]];
		if (texture->flags & TEXTURE_HAS_PLACE && --texture->users == 0) {
			vram_free(texture->image.level, texture->image.cell, texture->image.mask);
			clut_free_slot(texture->image.clut);
			texture->flags &= ~(TEXTURE_IS_THERE | TEXTURE_HAS_PLACE);
		}
	}
	while (cell->tagged_faces != 0)
		tagged_face_free(cell->tagged_faces);
	for (faces = cell->tagged_groups; faces != 0; faces = next) {
		next = faces->next_sibling;
		if (faces->faces == 0)
			tagged_faces_free(faces);
		else
			faces->cell = 0;
	}
	if (cell->data != 0) {
		cells_loaded--;
		heap_free_if_set(cell->data);
		cell->data = 0;
	}
	if (cell->x != -1 || cell->z != -1) {
		state = level->cell_states + cell->z * level->header->cells_x + cell->x;
		cell_step_set(state, 0);
		address = cell_memory(state);
		if ((int)address != NO_CELL_MEMORY) {
			heap_free_if_set(address);
			cell_memory_set(state, 0);
		}
	}
	memory_fill(cell, 0, sizeof(LevelCell));
	cell->x = -1;
	cell->z = -1;
}

/* Makes a record of the cells free for another cell.  2: it was free; 1: it is now; 0: it cannot be, as its cell is being
   read. */
int blf_cell_activate(LevelCell *cell, int reason, LevelNode *level, int unused_argument)
{
	CellState *state;
	int step, now;
	int x, z;

	if (cell == 0) {
		debug_hook();
		return 0;
	}
	x = cell->x;
	z = cell->z;
	if (x == -1 && z == -1)
		return 2;
	state = level->cell_states + z * level->header->cells_x + x;
	if (state->word >> 24 == 0) {
		cell->x = -1;
		cell->z = -1;
		return 2;
	}
	step = cell_step(state);
	if (step == CELL_READ) {
		cell_step_set(state, 0);
		if (cell->data != 0) {
			cells_loaded--;
			heap_free_if_set(cell->data);
			cell->data = 0;
		}
		memory_fill(cell, 0, sizeof(LevelCell));
		cell->x = -1;
		cell->z = -1;
		cells_loading--;
		level->waiting_cells--;
		return 1;
	}
	if (step != CELL_READY) {
		debug_hook();
		return 0;
	}
	if (cell->x != -1 || cell->z != -1) {
		state = level->cell_states + cell->z * level->header->cells_x + cell->x;
		now = state->parts.step;
		if ((now & 0xFF) != CELL_READY) {
			if (now != 0)
				debug_hook();
			debug_hook();
			return 0;
		}
	}
	blf_cell_teardown(cell, reason, level, 0);
	return 1;
}

CVECTOR distanceColour;	/* what far things fade to */

/* Sets the colour that far things fade to. */
void fog_colour_set(WideColour colour)
{
	distanceColour.r = colour.red;
	distanceColour.g = colour.green;
	distanceColour.b = colour.blue;
}

/* How many faces of a kind a cell draws, and how many are only collided with. */
#define cell_drawn_count(faces, kind) ((kind) == SHAPE_G3 ? (faces)->coloured_count : (kind) == SHAPE_GT3 ? (faces)->textured_count \
	: (kind) == SHAPE_TWO_SIDED ? (faces)->two_sided_count : 0)
#define cell_hidden_count(faces, kind) ((kind) == SHAPE_G3 ? (faces)->coloured_hidden : (kind) == SHAPE_GT3 ? (faces)->textured_hidden \
	: (kind) == SHAPE_TWO_SIDED ? (faces)->two_sided_hidden : 0)

/* Makes a cell ready to draw once its data has come: finds places in video memory for the textures that are not there
   yet and asks for their pixels, sets the drawing codes, texture coordinates, pages and palettes of its faces, puts the
   faces with a number into their groups (and starts the script of a group that waits for it), and at last gives every
   face its place. A cell with 64 textures or more, or more than 1000 faces of a kind, is given up. */
void blf_cell_init(LevelNode *level, int x, int z)
{
	VECTOR place;
	int corner_x, corner_y = 0, corner_z;
	LevelCell *cell;
	CellState *state;
	BlfCell **data;
	int last;
	CellFaces *faces;
	int first, missing, number, kind, column, loading, size;
	ModelTextureUse *use;
	ModelTexture *texture;
	LevelFace *face, *current;
	TaggedFaces *group;

	corner_z = level->header->origin_z + level->header->cell_size_z * z;
	corner_x = level->header->origin_x + level->header->cell_size_x * x;
	state = level->cell_states + z * level->header->cells_x + x;
	cell = level_cell_find(x, z, level);
	if (cell == 0)
		return;
	missing = 0;
	use = (ModelTextureUse *)((u_char *)cell->data + cell->textures_offset);
	for (number = 0; number < cell->texture_count; number++, use++) {
		texture = &global_texture_list[level->texture_slots[use->texture]];
		if (!(texture->flags & TEXTURE_HAS_PLACE))
			missing++;
	}
	if (missing != 0 && all_texture_reads_running != 0)
		return;
	if (cell->texture_count >= 64) {
		cell_step_set(state, CELL_FAILED);
		return;
	}
	for (number = 0; number < cell->texture_count; number++)
		;	/* nothing is done with them */
	data = &cell->data;
	use = (ModelTextureUse *)((u_char *)cell->data + cell->textures_offset);
	*data = cell->data;	/* what is there already */
	faces = &cell->faces;
	first = last = -1;
	loading = 0;
	cells_loading--;
	level->waiting_cells--;
	for (number = 0; number < cell->texture_count; number++, use++) {
		texture = &global_texture_list[level->texture_slots[use->texture]];
		texture->users++;
		if (!(texture->flags & TEXTURE_HAS_PLACE)) {
			if (first == -1)
				first = number;
			last = number;
			if ((texture->image.clut = clut_allocate_16_colours()) != 0) {
				int width;

				texture->image.bits = use->bits;
				width = use->width;
				if (vram_allocate(use->bits == 4 ? width >> 1 : width, use->height, &texture->image)) {
					loading++;
					texture->texture_page = GetTPage(use->bits != 4, 1, texture->image.x & ~63, texture->image.y & ~255);
					texture->clut = GetClut(CLUT_X(texture->image.clut), CLUT_Y(texture->image.clut));
					texture->clut_x = CLUT_X(texture->image.clut);
					texture->clut_y = CLUT_Y(texture->image.clut);
					column = texture->image.x & 63;
					texture->u = use->bits == 4 ? column << 2 : column << 1;
					texture->flags |= TEXTURE_HAS_PLACE;
					texture->v = texture->image.y & 255;
					texture->width = use->width;
					texture->height = use->height;
					texture->bits = use->bits;
				} else
					clut_free_slot(texture->image.clut);
			}
		}
	}
	if (loading != 0)
		blf_textures_stream(level, cell, state, x, z, first, last);
	else
		state->word = CELL_READY << 24;
	face = (LevelFace *)(*data + 1);
	for (kind = 0; kind < 20; kind++) {
		size = face_sizes[kind];
		if (kind == SHAPE_G3)
			level_face_bytes += size * faces->coloured_count;
		else if (kind == SHAPE_GT3)
			level_face_bytes += size * faces->textured_count;
		else if (kind == SHAPE_TWO_SIDED)
			level_face_bytes += size * faces->two_sided_count;
		if (cell_step(state) == CELL_FAILED)
			return;
		switch (kind) {
		case SHAPE_G3:
			if (cell_drawn_count(faces, kind) > 1000) {
				cell_step_set(state, CELL_FAILED);
				break;
			}
			for (number = 0; number < cell_drawn_count(faces, kind); number++, face = (LevelFace *)((char *)face + face_sizes[kind])) {
				current = face;
				face->colours[0].cd = face->colours[0].cd >> 7 << 1 | 0x30;
				if (mailbox->cheats & CHEAT_SEE_THROUGH)
					face->colours[0].cd |= SEMI_TRANSPARENT;
				if (current->ground >> 10 != 0) {
					group = tagged_faces_find(current->ground >> 10, current->tag & 0xFF, 0, level);
					if (group == 0) {
						place.vx = current->x0 + corner_x;
						place.vy = current->y0 + corner_y;
						place.vz = current->z0 + corner_z;
						group = tagged_faces_make(current->ground >> 10, current->tag & 0xFF, &place, cell, 0, level);
					} else if (group->cell_loaded == 0) {
						call_frame_push(&group->scripts, 0, 2, 0, 0);
						group->cell_loaded = 1;
					}
					if (group != 0)
						tagged_face_add(group, kind, current, cell);
				}
			}
			break;
		case SHAPE_TWO_SIDED:
			for (number = 0; number < cell_drawn_count(faces, kind); number++)
				;	/* nor with these */
		case SHAPE_GT3:
			if (cell_drawn_count(faces, kind) > 1000) {
				cell_step_set(state, CELL_FAILED);
				break;
			}
			for (number = 0; number < cell_drawn_count(faces, kind); number++, face = (LevelFace *)((char *)face + face_sizes[kind])) {
				LevelFace *textured = face;

				face->colours[0].cd = face->colours[0].cd >> 7 << 1 | 0x34;
				texture = &global_texture_list[level->texture_slots[face->texture]];
				if (mailbox->cheats & CHEAT_SEE_THROUGH)
					face->colours[0].cd |= SEMI_TRANSPARENT;
				face->u0 += texture->u;
				face->u1 += texture->u;
				face->u2 += texture->u;
				face->v0 += texture->v;
				face->v1 += texture->v;
				face->v2 += texture->v;
				face->texture_page = texture->texture_page;
				face->clut = texture->clut;
				if (textured->ground >> 10 != 0) {
					group = tagged_faces_find(textured->ground >> 10, textured->tag & 0xFF, 0, level);
					if (group == 0) {
						place.vx = textured->x0 + corner_x;
						place.vy = textured->y0 + corner_y;
						place.vz = textured->z0 + corner_z;
						group = tagged_faces_make(textured->ground >> 10, textured->tag & 0xFF, &place, cell, 0, level);
					} else if (group->cell_loaded == 0) {
						call_frame_push(&group->scripts, 0, 2, 0, 0);
						group->cell_loaded = 1;
					}
					if (group != 0)
						tagged_face_add(group, kind, textured, cell);
				}
			}
			break;
		}
		for (number = cell_hidden_count(faces, kind); number > 0; face = (LevelFace *)((char *)face + HIDDEN_FACE_SIZE), number--) {
			current = face;
			if (current->ground >> 10 != 0) {
				group = tagged_faces_find(current->ground >> 10, current->tag & 0xFF, 0, level);
				if (group == 0) {
					place.vx = current->x0 + corner_x;
					place.vy = current->y0 + corner_y;
					place.vz = current->z0 + corner_z;
					group = tagged_faces_make(current->ground >> 10, current->tag & 0xFF, &place, cell, 0, level);
				} else if (group->cell_loaded == 0 && current->ground & FACE_STAYS_IN_GROUP) {
					call_frame_push(&group->scripts, 0, 2, 0, 0);
					group->cell_loaded = 1;
				}
				if (group != 0 && current->ground & FACE_STAYS_IN_GROUP)
					tagged_face_add(group, SHAPE_HIDDEN, current, cell);
			}
		}
	}
	if (cell_step(state) == CELL_FAILED)
		return;
	face = (LevelFace *)(*data + 1);
	for (kind = 0; kind < 20; kind++) {
		switch (kind) {
		case SHAPE_G3:
		case SHAPE_GT3:
		case SHAPE_TWO_SIDED:
			for (number = 0; number < cell_drawn_count(faces, kind); number++, face = (LevelFace *)((char *)face + face_sizes[kind]))
				face_init(face, 0);
			break;
		}
		for (number = cell_hidden_count(faces, kind); number > 0; number--, face = (LevelFace *)((char *)face + HIDDEN_FACE_SIZE))
			face_init(face, 0);
	}
}

/* Goes on with the cells around the player: starts the reading of the next one, frees what was read for the ones that are done or
 * failed, and copies the textures that have arrived into video memory. */
void blf_cells_advance(LevelNode *level)
{
	PlayerEntity *player;
	LevelCell *cell;
	CellState *state;
	int player_x, player_z;
	int first_x, first_z;
	int x, z;
	int cell_z;

	if (!level_node_valid(level) || level->loaded != LEVEL_LOADED)
		return;
	player = MainGameData->player;
	player_z = (player->position.vz + level->offset.vz - level->header->origin_z) / level->header->cell_size_z;
	player_x = (player->position.vx + level->offset.vx - level->header->origin_x) / level->header->cell_size_x;
	first_x = player_x - 5;
	first_z = player_z - 5;
	for (z = first_z; z < first_z + 10; z++) {
		if (z >= level->header->cells_z)
			break;
		if (z < 0)
			continue;
		for (x = first_x; x < first_x + 10; x++) {
			if (x >= level->header->cells_x)
				break;
			if (x < 0)
				continue;
			cell = level_cell_find(x, z, level);
			if (cell == 0)
				continue;
			cell_z = cell->z;
			if (cell->x != -1 && cell_z != -1 && (cell->x != x || cell_z != z))
				blf_cell_activate(cell, 2, level, 0);
			if (cell->x == -1 && cell->z == -1)
				continue;
			state = level->cell_states + cell->z * level->header->cells_x + cell->x;
			if (state->parts.step == 0)
				continue;
			if (frame_callback_count() == 0 && cd_queue_head == 0 && (cell_step(state) == CELL_READING || cell_step(state) == CELL_READING_GROUP)) {
				blf_cell_activate(cell, 17, level, 1);
			} else if (cd_queue_head == 0 && cell_step(state) == CELL_TEXTURES_READING && frame_callback_count() == 0) {
				blf_cell_activate(cell, 18, level, 1);
			} else if (cell_step(state) == CELL_TEXTURES_LOADED) {
				all_texture_reads_running--;
				if ((int)cell_memory(state) != NO_CELL_MEMORY) {
					heap_free_if_set(cell_memory(state));
					cell_memory_set(state, 0);
				}
				level->waiting_cells--;
				cell_step_set(state, CELL_READY);
			} else if (cell_step(state) == CELL_FAILED) {
				blf_cell_activate(cell, 3, level, 0);
			} else if (cell_step(state) == CELL_READ) {
				blf_cell_init(level, cell->x, cell->z);
			} else if (cell_step(state) == CELL_TEXTURES_READ && (int)cell < 0) {
				CellTexture *texture;
				ModelTexture *loaded;
				u_char *pixels;
				RECT area;
				int number, first, last, start, size;

				first = textures_read_first;
				last = textures_read_last;
				texture = (CellTexture *)((char *)cell->data + cell->textures_offset) + first;
				start = texture->data_offset;
				for (number = first; number <= last; number++, texture++) {
					pixels = (u_char *)(texture->data_offset + ((int)cell_memory(state) - start));
					pixels += texture_data_offset;
					loaded = &global_texture_list[level->texture_slots[texture->texture]];
					if (loaded->flags & TEXTURE_HAS_PLACE && !(loaded->flags & TEXTURE_IS_THERE)) {
						if (texture->width != 0 && texture->height != 0) {
							area.w = texture->bits == 4 ? texture->width >> 2 : texture->width >> 1;
							area.h = texture->height;
							area.x = loaded->image.x;
							area.y = loaded->image.y;
							LoadImage(&area, (u_long *)pixels);
							area.x = loaded->clut_x;
							area.y = loaded->clut_y;
							area.w = 64;
							area.h = 1;
							size = texture->width * texture->height;
							LoadImage(&area, (u_long *)(pixels + (texture->bits == 4 ? size >> 1 : size)));
						}
						loaded->flags |= TEXTURE_IS_THERE;
					}
				}
				cell_step_set(state, CELL_TEXTURES_LOADED);
			}
		}
	}
}

/* Takes the cells of a level out of memory that are too far from the player: of the ten by ten around the player, or with force all
 * the cells of the level, however near. */
void blf_cells_update(int force, LevelNode *level)
{
	PlayerEntity *player;
	LevelCell *cell;
	CellState *state;
	int player_x, player_z;
	int start_x, start_z;
	int first_x, first_z, last_x, last_z = 0;
	int x, z;
	int step;
	int cell_x, cell_z;
	int distance_x, distance_z, limit;

	if (!level_node_valid(level))
		return;
	/* nothing uses this limit: it is set again below */
	if (level->loaded == LEVEL_LOADED)
		limit = MainGameData->cell_distance;
	else
		limit = 0;
	player = MainGameData->player;
	player_x = (player->position.vx + level->offset.vx - level->header->origin_x) / level->header->cell_size_x;
	player_z = (player->position.vz + level->offset.vz - level->header->origin_z) / level->header->cell_size_z;
	start_x = player_x - 5;
	start_z = player_z - 5;
	if (force) {
		first_z = first_x = last_z;
		last_x = level->header->cells_x;
		last_z = level->header->cells_z;
	} else {
		first_x = start_x;
		last_x = start_x + 10;
		first_z = start_z;
		last_z = start_z + 10;
		if (last_x > level->header->cells_x)
			last_x = level->header->cells_x;
		if (last_z > level->header->cells_z)
			last_z = level->header->cells_z;
		if (first_x < 0)
			first_x = 0;
		if (first_z < 0)
			first_z = 0;
	}
	z = first_z;
	cell_z = level->header->origin_z + level->header->cell_size_z * z;
	for (; z < last_z; z++, cell_z += level->header->cell_size_z) {
		x = first_x;
		state = level->cell_states + z * level->header->cells_x + x;
		cell_x = level->header->origin_x + level->header->cell_size_x * x;
		for (; x < last_x; x++, cell_x += level->header->cell_size_x, state++) {
			cell = level_cell_find(x, z, level);
			if (cell != 0 && (cell->x == -1 || cell->z == -1 || (cell->x == x && cell->z == z)
			    || blf_cell_activate(cell, 21, level, 0) != 0) && (step = state->parts.step) != 0) {
				if (((u_char)step == CELL_TEXTURES_LOADED || (u_char)step == CELL_TEXTURES_READ) && force)
					all_texture_reads_running--;
				if (force) {
					blf_cell_teardown(cell, 14, level, 0);
				} else {
					distance_x = cell_x - (MainGameData->player->position.vx + level->offset.vx) + level->header->cell_size_x / 2;
					distance_x = abs(distance_x);
					distance_x -= level->header->cell_size_x;
					limit = MainGameData->cell_distance;
					distance_z = cell_z - (MainGameData->player->position.vz + level->offset.vz) + level->header->cell_size_z / 2;
					distance_z = abs(distance_z);
					distance_z -= level->header->cell_size_z;
					if (distance_x >= limit || distance_z >= limit)
						blf_cell_activate(cell, 5, level, 0);
					else if (distance_x * distance_x + distance_z * distance_z > limit * limit)
						blf_cell_activate(cell, 6, level, 0);
				}
			}
		}
	}
}

int unused_floor_count;	/* only cleared */
int fog_near_dist;	/* from here on things fade to distanceColour */
int FrameFacesDrawnTotal;	/* how many faces of the level are drawn */

/* Draws the levels, seen through `view`, into the picture's ordering table.  For each level it looks at the 10 by 10 cells
   around the player, takes those that are near enough and in sight, and draws the faces of those that are loaded: with
   the near emitters up to 3,400 in front (they are then marked as seen on the map), with the far ones beyond.  Cells that
   are not loaded are asked for, a block or one cell at a time.  During the first 20 pictures it goes on until everything
   asked for has been read. */
void DrawBLF(MATRIX *view, u_long *ordering_table, int buffer, int y)
{
	static int unused_count = 0, unused_count_2 = 0;	/* only cleared */
	SVECTOR offset, middle;
	SVECTOR turn = {0, 0, 0, 0};
	static int unused_3 = 0, unused_4 = 0, unused_5 = 0;	/* nothing uses them */
	VECTOR seen[2];
	MATRIX turned, matrix, unused[3];	/* nothing uses unused */
	LevelNode *level;
	LevelCell *cell;
	CellFile *file;
	int first_x, first_z;
	CellState *state;
	int away_z, world_z, part, block_z, draw_distance;
	int x, z, world_x, away_x, block_x, visible;
	int left, across, along, sine, depth, number, locked;
	int limited;	/* nothing uses what it is limited to */

	unused_count = unused_count_2 = 0;
	/* gives back the records of cells near the player that hold another cell's faces */
	for (level = first_of_levels; level != 0; level = level->next) {
		if (level->loaded != LEVEL_LOADED)
			continue;
		first_x = (MainGameData->player->position.vx + level->offset.vx - level->header->origin_x) / level->header->cell_size_x - 5;
		first_z = (MainGameData->player->position.vz + level->offset.vz - level->header->origin_z) / level->header->cell_size_z - 5;
		for (z = first_z; z < first_z + 10; z++) {
			if (z >= level->header->cells_z)
				break;
			if (z < 0)
				continue;
			for (x = first_x; x < first_x + 10; x++) {
				if (x >= level->header->cells_x)
					break;
				if (x < 0)
					continue;
				cell = level_cell_find(x, z, level);
				if (cell != 0 && (cell->x != -1 || cell->z != -1) && (cell->x != x || cell->z != z))
					blf_cell_activate(cell, 28, level, 0);
			}
		}
	}
	draw_distance = MainGameData->draw_distance;
	limited = draw_distance;
	if (limited > 16000)
		limited = 16000;
	if (MainGameData->sound_mix_off == 0)
		sound_mix_tick();
	if (player_restart_pending != 0 && MainGameData->camera != 0) {
		locked = MainGameData->player_locked;
		MainGameData->player_locked = 0;
		MainGameData->camera->as.camera.view = VIEW_BEHIND;
		for (number = 0; number < 10; number++)
			camera_mode_tick(MainGameData->camera);
		MainGameData->player_locked = locked;
	}
	if (MainGameData->frames < 20) {
		MainGameData->view_position.vx = MainGameData->player->position.vx + first_of_levels->offset.vx;
		MainGameData->view_position.vy = MainGameData->player->position.vy + first_of_levels->offset.vy - 900;
		MainGameData->view_position.vz = MainGameData->player->position.vz + first_of_levels->offset.vz - 1500;
	}
	for (level = first_of_levels; level != 0; level = level->next) {
		if (level->loaded != LEVEL_LOADED)
			continue;
		middle.vx = level->header->cell_size_x / 2;
		middle.vy = 0;
		middle.vz = level->header->cell_size_z / 2;
		first_x = (MainGameData->player->position.vx + level->offset.vx - level->header->origin_x) / level->header->cell_size_x - 5;
		first_z = (MainGameData->player->position.vz + level->offset.vz - level->header->origin_z) / level->header->cell_size_z - 5;
		KeptCellsCorner.vx = first_x;
		KeptCellsCorner.vz = first_z;
		if (MainGameData->frames == 30)
			blf_wave_table_init(MainGameData->wave_height);
		unused_floor_count = 0;
		if (MainGameData->levels_drawn == 0) {
			MainGameData->draw_distance = draw_distance;
			return;
		}
		if (MainGameData->frames == 0) {
			MainGameData->draw_distance = draw_distance;
			return;
		}
		part = profiler_begin(200, 100, 100);
		PushMatrix();
		RotMatrixYXZ(&turn, &turned);
		matrix = *view;
		PopMatrix();
		SetRotMatrix(&matrix);
		middle.vx = level->header->cell_size_x / 2;
		middle.vy = 0;
		middle.vz = level->header->cell_size_z / 2;
		RotTrans(&middle, &rotated_cell_center, (long *)getScratchAddr(3));
		limited = y + 183;
		fog_near_dist = MainGameData->draw_distance;
		if (limited > 0)
			limited = 0;
		if (limited < -240)
			limited = -240;
		memory_copy(getScratchAddr(11), &distanceColour, 4);
		cd_queue_service();
		do {
			cd_queue_pump(0);
			if (MainGameData->frames == 2)
				frame_callbacks_run();
			z = first_z;
			world_z = level->header->origin_z + level->header->cell_size_z * z;
			for (; z < first_z + 10; z++, world_z += level->header->cell_size_z) {
				if (z >= level->header->cells_z)
					break;
				away_z = world_z - (MainGameData->view_position.vz + level->offset.vz) + level->header->cell_size_z / 2;
				if (MainGameData->every_cell_drawn == 0) {
					if (away_z <= -MainGameData->cell_distance)
						continue;
					if (away_z >= MainGameData->cell_distance)
						break;
				}
				x = first_x;
				state = level->cell_states + z * level->header->cells_x + x;
				world_x = level->header->origin_x + level->header->cell_size_x * x;
				block_z = BLOCK_CORNER(world_z);
				for (; x < first_x + 10; x++, state++, world_x += level->header->cell_size_x) {
					if (x >= level->header->cells_x)
						break;
					cell = level_cell_find(x, z, level);
					if (cell == 0)
						continue;
					if (cell->x != -1 && cell->z != -1 && (cell->x != x || cell->z != z)
					    && blf_cell_activate(cell, 22, level, 0) == 0)
						continue;
					file = level->cell_files + z * level->header->cells_x + x;
					if (file->size == sizeof(BlfCell))	/* a cell without faces */
						continue;
					left = MainGameData->view_position.vx + level->offset.vx;
					away_x = world_x - left + level->header->cell_size_x / 2;
					if (MainGameData->every_cell_drawn == 0) {
						if (away_x <= -MainGameData->cell_distance)
							continue;
						if (away_x >= MainGameData->cell_distance)
							break;
						if (away_x * away_x + away_z * away_z > MainGameData->cell_distance * MainGameData->cell_distance)
							continue;
						if (ABS(away_x) >= draw_distance + 1024 + level->header->cell_size_x)
							continue;
						if (ABS(away_z) >= level->header->cell_size_z + draw_distance + 2024)
							continue;
					}
					/* the matrix's place takes shorts: what is over a multiple of 16384 goes into the point */
					block_x = BLOCK_CORNER(world_x);
					offset.vx = block_x - left;
					offset.vz = block_z - (MainGameData->view_position.vz + level->offset.vz);
					offset.vy = -(MainGameData->view_position.vy + level->offset.vy);
					RotTrans(&offset, (VECTOR *)matrix.t, (long *)getScratchAddr(3));
					SetTransMatrix(&matrix);
					middle.vx = (world_x & 16383) + level->header->cell_size_x / 2;
					middle.vy = MainGameData->view_position.vy + level->offset.vy;
					middle.vz = (world_z & 16383) + level->header->cell_size_z / 2;
					RotTrans(&middle, seen, (long *)getScratchAddr(3));
					seen[0].vx <<= 8;
					visible = 0;
					if (MainGameData->every_cell_drawn != 0
					    || (seen[0].vx < MainGameData->view_slope * (seen[0].vz + level->header->cell_size_z) + 102400
					    && seen[0].vx > -(MainGameData->view_slope * (seen[0].vz + level->header->cell_size_z) + 102400)))
						visible = 1;
					if (visible) {
						across = world_x - MainGameData->player->position.vx + level->header->cell_size_x / 2 - level->offset.vx;
						along = world_z - MainGameData->player->position.vz + level->header->cell_size_z / 2 - level->offset.vz;
						sine = rsin(MainGameData->view_rotation.vy);
						depth = across * sine + along * rcos(MainGameData->view_rotation.vy) >> 12;
						if ((u_char)state->parts.step != CELL_READY) {
							matrix.t[0] = 0;
							matrix.t[1] = 0;
							matrix.t[2] = 0;
							SetTransMatrix(&matrix);
							if (MainGameData->frames >= 2 && state->parts.step == 0 && MainGameData->every_cell_drawn == 0
							    && blf_group_stream(level, x, z) == 0)
								blf_cell_stream(level, x, z);
							continue;
						}
						if (MainGameData->frames != 2 && MainGameData->frames >= 20 && player_restart_pending == 0
						    && level->visible != 0 && level->start_time < MainGameData->frames
						    && (MainGameData->primitive_limit_off != 0
						    || NextPrimitive < ((int)_text_obj - PRIMITIVE_AREA) / 2 * draw_frame
						    + (PRIMITIVE_AREA - 15000 + ((int)_text_obj - PRIMITIVE_AREA) / 2))) {
							if (depth > 3400 || MainGameData->every_cell_drawn != 0) {
								EnterCriticalSection();
								blf_emit_g3_far(cell, 0, MainGameData->view_position.vy + level->offset.vy, 0);
								blf_emit_gt3_far(cell, 0, MainGameData->view_position.vy + level->offset.vy, 0);
								blf_emit_gt3_far(cell, 1, MainGameData->view_position.vy + level->offset.vy, 0);
							} else {
								if (x >= 0 && x < level->header->cells_x && z >= 0 && z < level->header->cells_z) {
									int bit = x + z * level->header->cells_x;

									level->map[bit / 8] |= 1 << (bit & 7);
								}
								EnterCriticalSection();
								blf_emit_g3_near(cell, 0, MainGameData->view_position.vy + level->offset.vy, 0);
								blf_emit_gt3_near(cell, 0, MainGameData->view_position.vy + level->offset.vy, 0);
								blf_emit_gt3_near(cell, 1, MainGameData->view_position.vy + level->offset.vy, 0);
							}
							ExitCriticalSection();
						}
					}
					matrix.t[0] = 0;
					matrix.t[1] = 0;
					matrix.t[2] = 0;
					SetTransMatrix(&matrix);
				}
			}
			/* asks for the faces of more cells around the player when none is under way */
			if (MainGameData->every_cell_drawn == 0 && cells_loading == 0 && MainGameData->frames >= 3) {
				z = first_z;
				world_z = level->header->origin_z + level->header->cell_size_z * z;
				for (; z < first_z + 10; z++, world_z += level->header->cell_size_z) {
					if (z >= level->header->cells_z)
						break;
					away_z = world_z - (MainGameData->player->position.vz + level->offset.vz) + level->header->cell_size_z / 2;
					if (away_z <= -MainGameData->cell_distance)
						continue;
					if (away_z >= MainGameData->cell_distance)
						break;
					x = first_x;
					state = level->cell_states + z * level->header->cells_x + x;
					world_x = level->header->origin_x + level->header->cell_size_x * x;
					for (; x < first_x + 10; x++, state++, world_x += level->header->cell_size_x) {
						if (x >= level->header->cells_x)
							break;
						cell = level_cell_find(x, z, level);
						if (cell == 0)
							continue;
						if (cell->x == x && cell->z == z)
							continue;
						if (cell->x != -1 && cell->z != -1 && (cell->x != x || cell->z != z)
						    && blf_cell_activate(cell, 23, level, 0) == 0) {
							debug_hook();
							continue;
						}
						file = level->cell_files + z * level->header->cells_x + x;
						if (file->size == sizeof(BlfCell))	/* a cell without faces */
							continue;
						if (state->parts.step != 0)
							continue;
						away_x = world_x - (MainGameData->player->position.vx + level->offset.vx) + level->header->cell_size_x / 2;
						if (away_x <= -MainGameData->cell_distance)
							continue;
						if (away_x >= MainGameData->cell_distance)
							break;
						if (away_x * away_x + away_z * away_z > MainGameData->cell_distance * MainGameData->cell_distance)
							continue;
						if (blf_cell_activate(cell, 8, level, 0) != 0 && blf_group_stream(level, x, z) == 0)
							blf_cell_stream(level, x, z);
					}
				}
			}
			cells_update_unfinished(0, 0, 0);
			if (MainGameData->frames < 20)
				loader_run_until_idle("drawblf.c", 3059, "DrawBLF");
			if (MainGameData->frames > 20)
				blf_cells_update(0, level);
			if (level->waiting_cells != 0 || MainGameData->frames == 2)
				blf_cells_advance(level);
		} while (MainGameData->frames < 20 && cd_queue_head != 0);
		MainGameData->unused_level_bounds = 0;
		profiler_end(part);
	}
	MainGameData->draw_distance = draw_distance;
	MainGameData->faces_drawn += FrameFacesDrawnTotal;
	gte_SetFarColor(16, 16, 58);
}

/* Script native: the waves of the levels' water start again (blf_wave_table_init). */
int gp_blf_wave_table_init(void)
{
	blf_wave_table_init(MainGameData->wave_height);
	return GP_NEXT;
}

ClipHeights model_part;	/* the part of a model that is drawn (blf_emit_gt3.c) */

/* Script native: of what is drawn from now on only the part between these two heights is shown (model_part). */
int gp_drawn_part_set(void)
{
	int low = gp_arg0;
	int high = gp_arg1;

	model_part.low = low;
	model_part.high = high;
	return GP_NEXT;
}

/* Script native: all of it is shown again. */
int gp_drawn_part_clear(void)
{
	model_part.low = model_part.high;
	return GP_NEXT;
}

/* The place of a cell in its level's cache of 100 cells; 0: the level is gone or has no such cell. */
LevelCell *level_cell_find(int x, int z, LevelNode *level)
{
	LevelNode *loaded;
	int found = 0;

	for (loaded = first_of_levels; loaded != 0; loaded = loaded->next) {
		if (loaded == level) {
			found = 1;
			break;
		}
	}
	if (!found)
		return 0;
	if (x < 0 || z < 0 || x >= level->header->cells_x || z >= level->header->cells_z)
		return 0;
	x += 1000;
	x %= 10;
	z += 1000;
	z %= 10;
	return &level->cells[x + z * 10];
}

/* Script native: the result says whether the loaded level named by argument 0 is visible (-1: it is not loaded);
   argument 1, when it is given, changes that. */
int gp_level_visible_set(void)
{
	LevelNode *level;

	gp_thread->result = -1;
	for (level = first_of_levels; level != 0; level = level->next) {
		if (strcmp((char *)getScratchAddr(3), level_names[level->number]) == 0) {
			gp_thread->result = level->visible;
			if (scriptArgumentTotal >= 2)
				level->visible = gp_argument(1);
		}
	}
	return GP_NEXT;
}
