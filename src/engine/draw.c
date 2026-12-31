/* draw.c: TIM images in video memory: record pools, the video-memory and palette allocators, the
   texture list, the sounds and textures an entity holds for the scripts, and the vertical-blank callback that slides
   the logo pictures in. */
#include <sys/types.h>	/* u_long, u_short */
#include <libgte.h>	/* MATRIX, SVECTOR & co. for libgpu.h */
#include <libgpu.h>	/* RECT, DR_STP, POLY_G3, LoadImage, SetPolyG3 */
#include <libetc.h>	/* getScratchAddr */
#include <stdio.h>	/* sprintf */
#include <string.h>	/* strncpy & co. */
#include <stdlib.h>	/* abs */
#include <ctype.h>	/* toupper */
#include <convert.h>	/* strtol */
#include <libapi.h>	/* ResetRCnt, and RCntCNT1 through kernel.h */
#include "engine.h"	/* the types and declarations all the programs share */
#include "gpvm.h"	/* gp_thread, the running script thread in $s7 */

/* a free record of a pool: its links on the pool's free list */
typedef struct PoolRecord {
	struct PoolRecord *next, *previous;
} PoolRecord;

struct HandlePool {
	int count;
	int stride;
	u_char *records;
	PoolRecord *free;
};

/* Nothing reads it. */
struct {
	int size[2];
	CVECTOR colour;
	int state;
} tim_unused_colour = { { 100, 100 }, { 100, 100, 100, 0 }, 0 };
/* These three tables are the game's: nothing reads them in the front end.
   The kinds of faces a level or a model without joints has, by their number, and what the graphics chip is told for each: 0 to 3 have three
   corners, 4 to 7 four; odd ones have a colour for each corner, 2, 3, 6 and 7 a texture; 17 is a textured triangle that is seen from both
   sides.  A model with joints has other sizes, but the same codes, and 16, a triangle that mirrors its surroundings. */
int face_sizes[20] = { 36, 44, 48, 56, 44, 56, 64, 56, 0, 0, 0, 0, 0, 0, 0, 0, 0, 56, 0, 0 };	/* bytes of a face */
/* the codes of LIBGPU.H's POLY_F3, G3, FT3, GT3, F4, G4, FT4 and GT4 */
u_char model_face_codes[20] = {
	0x20, 0x30, 0x24, 0x34, 0x28, 0x38, 0x2C, 0x3C, 0, 0, 0, 0, 0, 0, 0, 0, 0x34, 0x34, 0, 0
};

/* where in a face the word with its colour and its code stands */
int solid_face_header_offsets[20] = { 32, 32, 32, 32, 40, 40, 48, 40, 0, 0, 0, 0, 0, 0, 0, 0, 0, 32, 0, 0 };
/* the lowest set bit of each 4-bit mask (the free-cell search of vram_allocate and vram_bit_to_xy); nothing reads the
   last 12 bytes */
u_char lowest_set_bit[28] = {
	0, 0, 1, 0, 2, 0, 1, 0, 3, 0, 1, 0, 2, 0, 1, 0,
	255, 255, 255, 0, 127, 100, 100, 0, 0, 192, 0, 0,
};

static u_long *tim_stream_cursor;
u_char *gp_self_pointer;

u_char vram_page_state_array[172];	/* which parts of the video memory's pages are taken */
u_char *vram_level_usage_pointers[4];	/* for each size of texture, which parts of the video memory are taken */
u_char clut_slots[128];	/* which places for palettes are taken */
unsigned int sample_count;	/* counts accumulate_absolute_sample's calls */
TextureNode *texture_node_list = 0;	/* the textures in video memory, by name */
Model *named_node_list = 0;	/* the loaded models */
int tim_unused_word2 = 0;	/* nothing reads tim_unused_word2, tim_unused_word3 */
int tim_unused_word3 = 0;
HandlePool *entity_texture_pool = 0;
HandlePool *entity_sound_pool = 0;
int draw_state_flag = 0;
int vram_unused_flag = 0;
EntitySound *entity_sounds = 0;	/* the list of every entity sound */
int loading_picture_shown = 0;
int loading_screen_ready = 0;
int loading_animation_frame = 0;
int tim_unused_word4 = 0;	/* nothing reads tim_unused_word4 .. tim_unused_word6 */
int tim_unused_word5 = 576;
int tim_unused_word6 = 256;
u_short quadtree_level_widths[4] = { 256, 128, 64, 32 };	/* the texture width of each quadtree level */
u_long *vram_clear_buffer = 0;
MATRIX shared_light_direction_matrix;
MATRIX lighting_colour_matrix;

/* what turns the mask bit on and off for what is drawn after it, one for each picture */
static DR_STP mask_set_primitives[2];
static DR_STP mask_clear_primitives[2];

/* `count` bits of `value` starting at bit `first`. */
#define BITS(value, first, count) (((value) >> (first)) & ((1 << (count)) - 1))
/* The allocator hands out the VRAM right of x = 512. */
#define TEXTURE_AREA_X 512

/* an object's table of points that is searched by position */
typedef struct {
	short x, y, z;
	short pad_6[7];
} KeyRecord;

typedef struct {
	char pad_0[76];
	int record_count;
	KeyRecord *records;
} KeyTable;

/* the per-axis totals accumulate_absolute_sample adds to (nothing uses the rest of the record) */
typedef struct {
	char pad_0[36];
	int x, y, z;
} SampleTotals;

void texture_read_done_callback(unsigned char *file, TextureNode *node);

/* the first two words of a TIM */
#define TIM_ID 0x10
#define TIM_HAS_CLUT 8	/* in the flags; the low bits are the mode */

/* Reads the TIM at `cursor` into a TIM_IMAGE: its mode, palette and image parts; the words it took, or -1 when it is not a TIM. */
int tim_block_read(u_long *cursor, TIM_IMAGE *image)
{
    u_long flags, clut_words, image_words;
    if (*cursor++ != TIM_ID) return -1;
    flags = *cursor++;
    image->mode = flags;
    if (flags & TIM_HAS_CLUT) {
        u_long clut_bytes = *cursor;
        image->crect = (RECT *)(cursor + 1);
        image->caddr = cursor + 3;
        clut_words = clut_bytes >> 2;
        cursor += clut_words;
    } else {
        clut_words = 0;
        image->crect = 0;
        image->caddr = 0;
    }
    image_words = (*cursor >> 2) + 2;
    image->prect = (RECT *)(cursor + 1);
    image->paddr = cursor + 3;
    return clut_words + image_words;
}

/* Starts reading the TIMs stored one after another at `data`. */
int tim_stream_set(unsigned long *data) {
    tim_stream_cursor = data;
    return 0;
}

/* Reads the next TIM of the stream into `image`; 0 at the end. */
TIM_IMAGE *tim_stream_next(TIM_IMAGE *image) {
    int words = tim_block_read(tim_stream_cursor, image);
    if (words == -1) {
        return 0;
    }
    tim_stream_cursor += words;
    return image;
}

/* Builds a mask-bit primitive (GP0 0xE6): pixels with the mask bit set are kept when `check_mask` is set, and what is
   drawn gets the mask bit when `set_mask` is set. */
void mask_primitive_build(DR_STP *primitive, int check_mask, int set_mask) {
    unsigned int command;
    setlen(primitive, 2);
    command = 0xe6000000;
    if (check_mask != 0) command = 0xe6000002;
    if (set_mask != 0) command |= 1;
    primitive->code[0] = command;
    primitive->code[1] = 0;
}

/* Adds the mask-bit primitives to this frame's ordering table: set at the back, cleared at the front. */
void mask_primitives_add(void)
{
	mask_primitive_build(&mask_set_primitives[draw_frame], 0, 1);
	mask_primitive_build(&mask_clear_primitives[draw_frame], 0, 0);
	addPrim(&FrameOt[2047], &mask_set_primitives[draw_frame]);
	addPrim(&FrameOt[1], &mask_clear_primitives[draw_frame]);
}

/* VRAM position of an allocator block: the bits of its quadtree cell number go to x and y in turn. */
void vram_bit_to_xy(int level, int byte, int bit, int *x, int *y) {
    int cell = ((byte << 2) | lowest_set_bit[bit]) << ((3 - level) * 2);
    /* the x of the cell's 128-pixel column in the texture area, then the finer bits added below */
    int column = TEXTURE_AREA_X + (BITS(cell, 6, 2) << 7);

    *x = column + (BITS(cell, 4, 1) << 6) + (BITS(cell, 2, 1) << 5) + (BITS(cell, 0, 1) << 4);
    *y = (BITS(cell, 8, 1) << 8) + (BITS(cell, 5, 1) << 7) + (BITS(cell, 3, 1) << 6) + (BITS(cell, 1, 1) << 5);
}

/* A new pool of `count` records of `stride` bytes, all free. */
HandlePool *pool_create(int stride, int count)
{
    HandlePool *pool;
    int index;

    if (stride & 3)
        debug_hook();
    pool = heap_allocate_clear(sizeof(HandlePool), 0, 1);
    pool->count = count;
    pool->stride = stride;
    pool->free = 0;
    pool->records = heap_allocate_clear(count * stride, 0, 1);
    for (index = 0; index < count; index++)
        handle_pool_free(pool, pool->records + index * stride);
    return pool;
}

/* Hands out a record from the pool's free list, cleared, or a heap block of the same size when the list is empty. */
void *handle_pool_allocate(HandlePool *pool)
{
	PoolRecord *record;
	PoolRecord *head;

	head = pool->free;
	if (head == 0)
		return heap_allocate_array(pool->stride, 1);
	record = head;
	head = head->next;
	pool->free = head;
	if (head != 0)
		head->previous = 0;
	memory_fill(record, 0, pool->stride);
	return record;
}

/* Gives a record back to its pool: onto the free list when it is one of the pool's own, else back to the heap. */
void handle_pool_free(HandlePool *pool, void *record)
{
    PoolRecord *free_record = record;
    PoolRecord *head;

    if (pool == 0)
        debug_hook();
    if ((u_char *)record >= pool->records && (u_char *)record < pool->records + pool->stride * pool->count) {
        head = pool->free;
        free_record->next = head;
        if (head != 0)
            head->previous = free_record;
        free_record->previous = 0;
        pool->free = free_record;
        return;
    }
    heap_free_if_set(record);
}

/* Empties a pool: frees the heap blocks on its free list that are not its own records, then its own records. */
void handle_pool_empty(HandlePool *pool)
{
    PoolRecord **free_list = &pool->free;
    PoolRecord *record, *next;

    for (record = *free_list; record != 0; record = next) {
        next = record->next;
        if ((u_char *)record < pool->records || (u_char *)record > pool->records + pool->stride * pool->count)
            heap_free_if_set(record);
    }
    *free_list = 0;
    heap_free_if_set(pool->records);
    pool->records = 0;
    pool->count = 0;
}

/* Takes an entity's sound out of the entity's list and the list of all sounds, stops it and frees it. */
void entity_sound_remove(EntitySound **list, EntitySound *node) {
    if (list == 0 || *list == 0 || node == 0) return;
    if (node->next != 0) node->next->previous = node->previous;
    if (node->previous != 0) node->previous->next = node->next;
    else *list = node->next;
    if (node->all_next != 0) node->all_next->all_previous = node->all_previous;
    if (node->all_previous != 0) node->all_previous->all_next = node->all_next;
    else entity_sounds = node->all_next;
    sound_stop(node->bank, (short)node->voice);
    handle_pool_free(entity_sound_pool, node);
}

/* Stops and frees every sound of an entity's list. */
void entity_sounds_stop(EntitySound **list) {
    EntitySound *node;
    EntitySound *next;
    if (list == 0 || *list == 0) return;
    node = *list;
    do {
        next = node->next;
        entity_sound_remove(list, node);
        node = next;
    } while (node != 0);
    *list = 0;
}

/* Starts `sound` of `bank` for an entity under the tag `key`, unless one is there already, and puts its record on the entity's
   list and on the list of all entities' sounds.  Returns the record, or 0 if the sound did not start. */
EntitySound *entity_sound_attach(EntitySound **list, int bank, int sound, int key)
{
	EntitySound *node;
	int voice;

	node = sound_list_find(*list, key);
	if (node)
		return node;
	sound_volume_at_distance(65535, bank, sound, 0);
	voice = (short)sound_play(bank, (short)sound, -2, -2);
	if (voice == -1)
		return 0;
	node = (EntitySound *)handle_pool_allocate(entity_sound_pool);
	if (node->next = *list)
		node->next->previous = node;
	*list = node;
	if (node->all_next = entity_sounds)
		node->all_next->all_previous = node;
	entity_sounds = node;
	node->bank = bank;
	node->voice = voice;
	node->timer = -1;
	node->tag = key;
	return node;
}

/* Fades out every attached sound and marks it (SOUND_STOPPING). */
void attached_sounds_fade_out(void)
{
    EntitySound *sound;

    for (sound = entity_sounds; sound != 0; sound = sound->all_next) {
        sound->flags |= SOUND_STOPPING;
        sound_volume_set(sound->bank, (short)sound->voice, 0, 0, 2);
    }
}

/* Script native: attached_sounds_fade_out. */
int gp_attached_sounds_fade_out(void)
{
    attached_sounds_fade_out();
    return GP_NEXT;
}

/* Clears the stopping mark of every attached sound. */
void attached_sounds_unmark(void)
{
    EntitySound *sound;

    for (sound = entity_sounds; sound != 0; sound = sound->all_next)
        sound->flags &= ~SOUND_STOPPING;
}

/* Script native: attached_sounds_unmark. */
int gp_attached_sounds_unmark(void)
{
    attached_sounds_unmark();
    return GP_NEXT;
}

/* Script native: starts sound arg1 of bank arg0 on the driven entity under the tag arg2; the result is its voice, or -1. */
int gp_sound_attach(void)
{
    EntitySound *sound;

    sound = entity_sound_attach(&driven_entity->sounds, gp_arg0, gp_arg1, gp_arg2);
    if (sound != 0) gp_thread->result = sound->voice; else gp_thread->result = -1;
    return GP_NEXT;
}

/* Script native: gives the driven entity's sound tagged arg0 the tag arg1. */
int gp_sound_set_key(void)
{
    EntitySound *sound;

    sound = sound_list_find(driven_entity->sounds, gp_arg0);
    if (sound != 0) sound->tag = gp_arg1;
    return GP_NEXT;
}

/* Script native: stops every sound of the driven entity. */
int gp_sound_detach_all(void)
{
    entity_sounds_stop(&driven_entity->sounds);
    return GP_NEXT;
}

/* Script native: stops the driven entity's sound tagged arg0. */
int gp_sound_detach(void)
{
    EntitySound *sound;

    sound = sound_list_find(driven_entity->sounds, gp_arg0);
    entity_sound_remove(&driven_entity->sounds, sound);
    return GP_NEXT;
}

/* Script native: as gp_sound_attach, on the level's sound list. */
int gp_level_sound_attach(void)
{
    EntitySound *sound;

    sound = entity_sound_attach(&driven_level->sounds, gp_arg0, gp_arg1, gp_arg2);
    if (sound != 0) gp_thread->result = sound->voice; else gp_thread->result = -1;
    return GP_NEXT;
}

/* Script native: stops the sound tagged arg0 on the level's list.  A slip: it is taken out of the entity's list, not the level's. */
int gp_level_sound_detach(void)
{
    EntitySound *sound;

    sound = sound_list_find(driven_level->sounds, gp_arg0);
    entity_sound_remove(&driven_entity->sounds, sound);
    return GP_NEXT;
}

/* Script native: plays sound arg1 of bank arg0 at the driven entity's place, or as it is when that is the player. */
int gp_play_sound(void)
{
    if (driven_entity != MainGameData->player)
        entity_3d_sound_apply(driven_entity, gp_arg0, gp_arg1);
    else
        sound_play(gp_arg0, gp_arg1, -1, -2);
    return GP_NEXT;
}

/* Script native: the voice of the driven entity's sound tagged arg0, or 0. */
int gp_sound_voice_get(void)
{
    EntitySound *sound = sound_list_find(driven_entity->sounds, gp_arg0);
    int handle = 0;

    if (sound)
        handle = sound->voice;
    gp_thread->result = handle;
    return GP_NEXT;
}

/* Script native: as gp_sound_voice_get, on the level's sound list. */
int gp_level_sound_voice_get(void)
{
    EntitySound *sound = sound_list_find(driven_level->sounds, gp_arg0);
    int handle = 0;

    if (sound)
        handle = sound->voice;
    gp_thread->result = handle;
    return GP_NEXT;
}

/* Script native: the note adjustment of the driven entity's sound tagged arg0, or 0. */
int gp_sound_note_adjust_get(void)
{
    EntitySound *sound;

    sound = sound_list_find(driven_entity->sounds, gp_arg0);
    if (sound != 0) gp_thread->result = sound->note_adjust; else gp_thread->result = 0;
    return GP_NEXT;
}

/* Script native: the volume adjustment of the driven entity's sound tagged arg0, or 0. */
int gp_sound_volume_adjust_get(void)
{
    EntitySound *sound;

    sound = sound_list_find(driven_entity->sounds, gp_arg0);
    if (sound != 0) gp_thread->result = sound->volume_adjust; else gp_thread->result = 0;
    return GP_NEXT;
}

/* Script native: sets the note adjustment of the driven entity's sound tagged arg0 to arg1. */
int gp_sound_note_adjust_set(void)
{
    EntitySound *sound;

    sound = sound_list_find(driven_entity->sounds, gp_arg0);
    if (sound != 0) sound->note_adjust = gp_arg1;
    return GP_NEXT;
}

/* Script native: sets the volume adjustment of the driven entity's sound tagged arg0 to arg1. */
int gp_sound_volume_adjust_set(void)
{
    EntitySound *sound;

    sound = sound_list_find(driven_entity->sounds, gp_arg0);
    if (sound != 0) sound->volume_adjust = gp_arg1;
    return GP_NEXT;
}

/* Script native: as gp_sound_note_adjust_get, on the level's sound list. */
int gp_level_sound_note_adjust_get(void)
{
    EntitySound *sound;

    sound = sound_list_find(driven_level->sounds, gp_arg0);
    if (sound != 0) gp_thread->result = sound->note_adjust; else gp_thread->result = 0;
    return GP_NEXT;
}

/* Script native: as gp_sound_volume_adjust_get, on the level's sound list. */
int gp_level_sound_volume_adjust_get(void)
{
    EntitySound *sound;

    sound = sound_list_find(driven_level->sounds, gp_arg0);
    if (sound != 0) gp_thread->result = sound->volume_adjust; else gp_thread->result = 0;
    return GP_NEXT;
}

/* Script native: sets the note adjustment of a sound on the level's list and raises its playing note by it. */
int gp_level_sound_note_adjust_set(void)
{
    EntitySound *sound;
    short note;

    sound = sound_list_find(driven_level->sounds, gp_arg0);
    if (sound != 0) {
        sound->note_adjust = gp_arg1;
        note = sound_note_get(sound->bank, sound->voice, -1) + gp_arg1;
        sound_note_set(sound->bank, sound->voice, note, 5, 2);
    }
    return GP_NEXT;
}

/* Script native: sets the volume adjustment of a sound on the level's list to arg1 percent and changes its
 * playing volume by that much. */
int gp_level_sound_volume_adjust_set(void)
{
    EntitySound *sound;
    int volume;

    sound = sound_list_find(driven_level->sounds, gp_arg0);
    if (sound != 0) {
        sound->volume_adjust = gp_arg1;
        volume = sound_volume_get(sound->bank, (short)sound->voice, -1);
        volume = (short)volume;
        sound_volume_set(sound->bank, (short)sound->voice, (short)(volume + gp_arg1 * volume / 100), 0, 2);
    }
    return GP_NEXT;
}

/* Frees every record of an entity's texture list back to `pool`, dropping its texture. */
void texture_list_free(EntityTexture *texture, HandlePool *pool)
{
    EntityTexture *next;

    while (texture != 0) {
        next = texture->next;
        if (texture != 0)
            texture_node_release(texture_node_lookup(texture->name));
        handle_pool_free(pool, texture);
        texture = next;
    }
}

/* Gives the entity the texture `name` (requested, loading it if needed) on its list of named textures; 0 when the
 * texture or a list record cannot be had. */
int entity_texture_add(PlayerEntity *entity, char *name)
{
    EntityTexture *texture;

    if (name != 0) {
        if (texture_request(name) == 0)
            return 0;
        texture = handle_pool_allocate(entity_texture_pool);
        if (texture != 0) {
            strncpy(texture->name, name, 8);
            texture->next = entity->textures;
            entity->textures = texture;
            return 1;
        }
        texture_node_release(texture_node_lookup(name));
    }
    return 0;
}

/* Script native: gives the driven entity the texture named by the first argument. */
int gp_texture_attach(void) {
    /* getScratchAddr(3): the first argument's text (GpArgument.text) */
    gp_thread->result = entity_texture_add(driven_entity, (char *)getScratchAddr(3));
    return GP_NEXT;
}

/* Spins for a while: four rounds, each four times as long as the one before.  Nothing calls it. */
void spin_for_a_while(void)
{
    int round, spin;
    char bit_counts[16] = { 0, 1, 1, 2, 1, 2, 2, 3, 1, 2, 2, 3, 2, 3, 3, 4 };	/* not used */
    volatile int delay;
    char unused[8];	/* nothing uses it */

    round = 0;
    debug_hook();
    delay = 2;
    do {
        if (delay > 0) {
            spin = 0;
            do {
                spin += 1;
            } while (spin < delay);
        }
        debug_hook();
        round += 1;
        delay = delay << 2;
    } while (round < 4);
    debug_hook();
}

/* Script native 534: never written. */
int gp_unfinished_native_534(void){}

/* Script native 533: never written. */
int gp_unfinished_native_533(void){}

/* Release one node of the texture quadtree (both nibbles of the bit), optionally blank its VRAM for debugging, and
   release the parent node once all four children are free. */
void vram_free(short level, short byte, u_char bit)
{
	RECT rectangle;
	int x, y;

	vram_level_usage_pointers[level][byte] &= ~bit;
	vram_level_usage_pointers[level][byte] &= ~(bit << 4);
	if (MainGameData->vram_clear_on_free) {
		vram_clear_buffer = heap_allocate_array(16384, 1);
		vram_bit_to_xy(level, byte, bit, &x, &y);
		rectangle.w = quadtree_level_widths[level] >> 1;
		rectangle.h = quadtree_level_widths[level];
		rectangle.x = x;
		rectangle.y = y;
		LoadImage(&rectangle, vram_clear_buffer);
	}
	if (!vram_level_usage_pointers[level][byte]) {
		vram_level_usage_pointers[level][byte] = 15;
		if (level > 0)
			vram_free(level - 1, byte >> 2, 1 << (byte & 3));
	}
}

/* Finds room for a texture of width x height in video memory and describes the place in `image` (when one is given).
   Memory is a quadtree of cells: sizes round up to 32, 64 or 128, and a texture twice as wide as tall (or as tall as
   wide) takes two quarters of a cell.  Returns 0, and reports it, when there is no room. */
int vram_allocate(int width, int height, TextureImage *image)
{
    int level = 0, count = 0, pair = 0, other_pair = 0, position = 0, other_position = 0;
    int texture_width = width, texture_height = height;
    int mask;
    int cell_or_level;      /* a cell of the wanted level; in the split, the level being walked */
    int quarter_or_cell;    /* a quarter of that cell; in the split, the cell */
    int quarter;
    int x, y;
    unsigned char used;

    if (width <= 32)
        width = 32;
    else if (width <= 64)
        width = 64;
    else
        width = 128;
    if (height <= 32)
        height = 32;
    else if (height <= 64)
        height = 64;
    else
        height = 128;
    if (width == height * 2) {
        pair = 3;
        other_pair = 12;
        position = 1;
        other_position = 4;
    } else if (width * 2 == height) {
        pair = 5;
        other_pair = 10;
        position = 1;
        other_position = 2;
    } else if (width < height)
        width = height;
    else
        height = width;
    mask = 15;
    if (width == 128 || height == 128) {
        level = 1;
        count = 8;
    }
    if (width == 64 || height == 64) {
        level = 2;
        count = 32;
    }
    if (width == 32 || height == 32) {
        level = 3;
        count = 128;
    }
    /* look for a free place among this level's cells */
    cell_or_level = 0;
    if (count > 0) {
        do {
            used = vram_level_usage_pointers[level][cell_or_level];
            if ((used & mask) == mask)
                continue;
            if (pair != 0) {
                if ((used & pair) == 0) {
                    mask = pair;
                } else {
                    if ((used & other_pair) != 0)
                        continue;
                    mask = other_pair;
                    position = other_position;
                }
            } else {
                mask = 1;
                for (quarter_or_cell = 0; quarter_or_cell < 4; quarter_or_cell++) {
                    if ((used & mask) == 0)
                        break;
                    mask <<= 1;
                }
                position = mask;
            }
            vram_level_usage_pointers[level][cell_or_level] |= mask;
            vram_bit_to_xy(level, cell_or_level, position, &x, &y);
            if (image != 0) {
                image->x = x;
                image->y = y;
                image->level = level;
                image->mask = mask;
                image->width = texture_width;
                image->height = texture_height;
                image->cell = cell_or_level;
                image->column = (x & 63) * 2;
                image->row = y;
            }
            return 1;
        } while (++cell_or_level < count);
    }
    /* no free place at this level: split a free quarter of a coarser one down to it */
    count >>= 2;
    for (cell_or_level = level - 1; cell_or_level >= 0; cell_or_level--, count >>= 2) {
        quarter_or_cell = 0;
        if (count > 0) {
            do {
                used = vram_level_usage_pointers[cell_or_level][quarter_or_cell];
                if ((used & mask) == mask)
                    continue;
                mask = 1;
                for (quarter = 0; quarter < 4; quarter++) {
                    if ((used & mask) == 0)
                        break;
                    mask <<= 1;
                }
                for (cell_or_level++; cell_or_level <= level; cell_or_level++) {
                    vram_level_usage_pointers[cell_or_level - 1][quarter_or_cell] |= mask;
                    quarter_or_cell <<= 2;
                    quarter_or_cell |= lowest_set_bit[mask];
                    mask = 1;
                    vram_level_usage_pointers[cell_or_level][quarter_or_cell] = 0;
                }
                if (pair != 0)
                    mask = pair;
                else
                    position = mask;
                vram_level_usage_pointers[level][quarter_or_cell] |= mask;
                vram_bit_to_xy(level, quarter_or_cell, position, &x, &y);
                if (image != 0) {
                    image->x = x;
                    image->y = y;
                    image->width = texture_width;
                    image->height = texture_height;
                    image->level = level;
                    image->cell = quarter_or_cell;
                    image->mask = mask;
                    image->column = (x & 63) * 2;
                    image->row = y;
                }
                return 1;
            } while (++quarter_or_cell < count);
        }
    }
    {
        char message[112];

        sprintf(message, "Out of VRAM allocating texture %d %d", width, height);
        error_report(message);
    }
    vram_unused_flag = 1;
    return 0;
}

/* Marks all of video memory free and sets up the allocator's tables. */
void vram_allocator_init(void)
{
	DRAWENV environment;	/* nothing uses it */
	int index;

	vram_level_usage_pointers[0] = vram_page_state_array;
	vram_level_usage_pointers[1] = vram_page_state_array + 2;
	vram_level_usage_pointers[2] = vram_page_state_array + 10;
	vram_level_usage_pointers[3] = vram_page_state_array + 42;
	for (index = 0; index < 170; index++)
		vram_page_state_array[index] = 15;
	vram_page_state_array[0] = 12;
	vram_page_state_array[1] = 1;
	vram_allocate(128, 128, 0);
	vram_allocate(128, 128, 0);
	vram_allocate(128, 128, 0);
	vram_allocate(128, 128, 0);
	vram_free(1, 2, 12);
	vram_free(1, 3, 12);
	for (index = 0; index < 128; index++)
		clut_slots[index] = 0;
	clut_slots[0] = 1;
	clut_slots[1] = 1;
}

/* An unfinished VRAM hook: empty; the game calls it once a frame, the front end does not. */
void vram_unfinished_hook(void){}

/* A free 256-colour palette slot, marked taken; 127 when none is free. */
int clut_allocate_256_colours(void) {
    int slot;

    for (slot = 0; slot < 128; slot++) {
        if (clut_slots[slot] == 0) {
            clut_slots[slot] = 1;
            return slot & 0xffff;
        }
    }
    error_report("Out of CLUT space");
    vram_unused_flag = 1;
    return 127;
}

/* Gives back a palette slot from clut_allocate_256_colours or clut_allocate_16_colours. */
void clut_free_slot(int id) {
    int row;
    int column;
    int mask;
    if ((id & 0xFF00) != 0) {
        row = id & 0xFF;
        column = id >> 8;
        mask = 1 << column;
        clut_slots[row] = clut_slots[row] & ~mask;
    } else {
        clut_slots[id] = 0;
    }
}

/* Gives back palette slot `slot`. */
void clut_slot_release(int slot) {
    clut_free_slot(slot);
}

/* A free 16-colour palette slot (its row, and its column in bits 8-15), marked taken; 127 when none is free. */
int clut_allocate_16_colours(void) {
    int row;
    int one;
    int full_row;
    unsigned char *flags;
    int column;
    unsigned char x;
    int bit;
    row = 0;
    one = 1;
    full_row = 0x1E;
    flags = clut_slots;
    do {
        if (*flags != one && *flags != full_row) {
            column = 1;
            do {
                x = *flags;
                if (((int)(unsigned int)x >> column & 1) == 0) {
                    bit = one << column;
                    *flags = x | bit;
                    return (row | column << 8) & 0xFFFF;
                }
                column++;
            } while (column < 5);
        }
        row++;
        flags++;
    } while (row < 128);
    return 127;
}

/* Set up a primitive of the given kind in both draw buffers (the second one follows the first) and return its GPU
   code byte; 0 for a kind that has no primitive. */
int primitive_pair_setup(void *primitive, int type, int transparent)
{
	void *second;
	int code = 0;

	switch (type) {
	case SHAPE_G3:
		SetPolyG3(primitive);
		second = primitive + sizeof(POLY_G3);
		SetPolyG3(second);
		break;
	case SHAPE_F3:
		SetPolyF3(primitive);
		second = primitive + sizeof(POLY_F3);
		SetPolyF3(second);
		break;
	case SHAPE_FT3: case SHAPE_MIRROR:
		SetPolyFT3(primitive);
		second = primitive + sizeof(POLY_FT3);
		SetPolyFT3(second);
		break;
	case SHAPE_F4:
		SetPolyF4(primitive);
		second = primitive + sizeof(POLY_F4);
		SetPolyF4(second);
		break;
	case SHAPE_G4:
		SetPolyG4(primitive);
		second = primitive + sizeof(POLY_G4);
		SetPolyG4(second);
		break;
	case SHAPE_FT4:
		SetPolyFT4(primitive);
		second = primitive + sizeof(POLY_FT4);
		SetPolyFT4(second);
		break;
	case SHAPE_GT4:
		SetPolyGT4(primitive);
		second = primitive + sizeof(POLY_GT4);
		SetPolyGT4(second);
		break;
	case SHAPE_GT3: case SHAPE_TWO_SIDED:
		SetPolyGT3(primitive);
		second = primitive + sizeof(POLY_GT3);
		SetPolyGT3(second);
		break;
	default:	/* a kind with no primitive: code stays 0 */
		goto done;
	}
	SetSemiTrans(primitive, transparent);
	SetSemiTrans(second, transparent);
	code = getcode(primitive);
done:
	return code;
}

/* Looks up a named node by its name in capitals. */
Model *named_node_lookup(char *name)
{
	Model *node = named_node_list;
	char upper[32];
	int index;

	if (name) {
		if (!*name)
			return 0;
		for (index = 0; index <= strlen(name); index++)
			upper[index] = toupper(name[index]);
		for (; node; node = node->next)
			if (!strcmp(upper, node->name))
				return node;
		debug_hook();
	}
	return 0;
}

/* Index of the table's record at the key's position; -1 if none. */
int table_record_index(KeyTable *table, short *key)
{
	int index;
	KeyRecord *record;

	for (index = 0; index < table->record_count; index++) {
		record = table->records + index;
		if (key[0] == record->x && key[1] == record->y && key[2] == record->z)
			return index;
	}
	return -1;
}

/* Copies a sample point and adds the absolute value of each of its coordinates to the totals.  Nothing calls it. */
void accumulate_absolute_sample(SVECTOR *point, SVECTOR *sample, SampleTotals *totals) {
	point->vx = sample->vx;
	point->vy = sample->vy;
	point->vz = sample->vz;
	sample_count++;
	totals->x += abs(point->vx);
	totals->y += abs(point->vy);
	totals->z += abs(point->vz);
}

/* Sets dead on an entity, its children and their siblings, deepest first. */
void entity_tree_mark(PlayerEntity *entity) {
    if (entity->child != 0)
        entity_tree_mark(entity->child);
    if (entity->sibling != 0)
        entity_tree_mark(entity->sibling);
    entity->dead = 1;
}

/* The loaded texture named `name`, or 0. */
TextureNode *texture_node_lookup(char *name) {
    TextureNode *node;

    node = texture_node_list;
    if (node != 0) {
        do {
            if (strncmp(node->name, name, 8) == 0)
                return node;
            node = node->next;
        } while (node != 0);
    }
    return 0;
}

/* An unfinished stub after texture_node_lookup: empty, nothing calls it. */
void texture_unfinished(void){}

/* Load the light matrices: rotate by the transpose of source_matrix, take the three light directions from the game state, and
   let an entity override the third light and its colour. */
void light_matrix_load(PlayerEntity *entity, MATRIX *source_matrix, int set_matrix)
{
	MATRIX rotation;
	MATRIX transpose;
	VECTOR out;
	long flag;

	transpose = *source_matrix;
	transpose.m[0][1] = source_matrix->m[1][0];
	transpose.m[0][2] = source_matrix->m[2][0];
	transpose.m[1][2] = source_matrix->m[2][1];
	transpose.m[1][0] = source_matrix->m[0][1];
	transpose.m[2][0] = source_matrix->m[0][2];
	transpose.m[2][1] = source_matrix->m[1][2];
	rotation = transpose;
	SetRotMatrix(&rotation);
	if (set_matrix)
		SetRotMatrix(source_matrix);
	RotTrans(&MainGameData->light_direction[0], &out, &flag);
	shared_light_direction_matrix.m[0][0] = out.vx;
	shared_light_direction_matrix.m[0][1] = out.vy;
	shared_light_direction_matrix.m[0][2] = out.vz;
	RotTrans(&MainGameData->light_direction[1], &out, &flag);
	shared_light_direction_matrix.m[1][0] = out.vx;
	shared_light_direction_matrix.m[1][1] = out.vy;
	shared_light_direction_matrix.m[1][2] = out.vz;
	RotTrans(&MainGameData->light_direction[2], &out, &flag);
	shared_light_direction_matrix.m[2][0] = out.vx;
	shared_light_direction_matrix.m[2][1] = out.vy;
	shared_light_direction_matrix.m[2][2] = out.vz;
	if (entity) {
		shared_light_direction_matrix.m[2][0] = entity->light_direction.vx;
		shared_light_direction_matrix.m[2][1] = entity->light_direction.vy;
		shared_light_direction_matrix.m[2][2] = entity->light_direction.vz;
		lighting_colour_matrix.m[0][2] = entity->light_red;
		lighting_colour_matrix.m[1][2] = entity->light_green;
		lighting_colour_matrix.m[2][2] = entity->light_blue;
	}
	SetLightMatrix(&shared_light_direction_matrix);
	SetColorMatrix(&lighting_colour_matrix);
}

/* Each frame: expire an entity's attached sounds, place the others at its root ancestor, and fade those with a
   volume step (tag SOUND_DOPPLER: Doppler). */
void entity_sounds_tick(PlayerEntity *entity)
{
	EntitySound *node;
	PlayerEntity *top;
	short volume;

	for (node = entity->sounds; node; node = node->next) {
		if (node->timer != -1) {
			if (--node->timer == 0) {
				entity_sound_remove(&entity->sounds, node);
				continue;
			}
		}
		if (entity == MainGameData->player || (node->flags & SOUND_STOPPING))
			continue;
		top = entity;
		while (top->parent)
			top = top->parent;
		sound_3d_apply(top, node->bank, node->voice, node->volume_adjust);
		if (node->tag == SOUND_DOPPLER) {
			sound_doppler(top, node->bank, node->voice, node->note_adjust);
		} else if (node->note_adjust) {
			volume = sound_note_get(node->bank, node->voice, -1) + node->note_adjust;
			if (volume < 0)
				volume = 0;
			if (volume > 127)
				volume = 127;
			sound_note_set(node->bank, node->voice, volume, 5, 2);
		}
	}
}

HandlePool *TextureNodes;	/* the pool of the TextureNodes; main makes it */

/* Adds a texture named `name` to the list and uploads the TIM `data` into video memory; with no data the entry waits
 * for it. */
TextureNode *tim_to_vram(char *name, u_long *data)
{
    char message[64];
    TextureNode *node;
    TextureImage *image;

    node = handle_pool_allocate(TextureNodes);
    strncpy(node->name, name, 8);
    node->references = 1;
    node->next = texture_node_list;
    if (texture_node_list != 0)
        texture_node_list->previous = node;
    texture_node_list = node;
    if (data != 0) {
        image = tim_parse_upload(data);
        if (image == 0) {
            node->image.x = node->image.y = 0;
            sprintf(message, "Texture space unavailable for %s\n", node->name);
            debug_message(message);
        } else {
            node->image = *image;
        }
    } else {
        node->pending = 1;
    }
    return node;
}

/* Drops one reference to a texture; with the last one its video memory is given back and the node freed. */
void texture_node_release(TextureNode *node)
{
    if (node == 0)
        return;
    if (--node->references > 0)
        return;
    node->references = 0;
    if (node->pending != 0 || node->file != 0)
        return;
    if (node->image.x != 0 && node->image.y != 0) {
        vram_free(node->image.level, node->image.cell, node->image.mask);
        clut_slot_release(node->image.clut);
    }
    if (node->next != 0)
        node->next->previous = node->previous;
    if (node->previous != 0)
        node->previous->next = node->next;
    else
        texture_node_list = node->next;
    handle_pool_free(TextureNodes, node);
}

/* The texture `name`, loading its TIM from the CD when it is not loaded yet. */
TextureNode *texture_request(char *name) {
    char path[104];
    TextureNode *node;

    node = texture_node_lookup(name);
    if (node != 0) {
        node->references++;
    } else {
        strcpy(path, file_lookup(name, "TIM"));
        if (file_get_size(path) == 0) {
            return 0;
        }
        node = tim_to_vram(name, 0);
        file_read_whole_in_background(path, texture_read_done_callback, (int)node, 1, "draw.c", 2325, 1, 0, 0);
    }
    return node;
}

/* Done callback of a texture's file read: keeps the file and where its TIM starts, for the upload. */
void texture_read_done_callback(unsigned char *file, TextureNode *node)
{
    int offset;

    if (file != 0) {
        offset = cd_queue_head->start_offset;	/* where the TIM starts in the file */
        node->file = file;
        node->pending = 2;
        node->file_offset = offset;
    }
}

/* Where the last upload went.  Nothing reads or writes the last 4 bytes. */
static struct {
    TextureImage image;
    char pad_C[4];
} uploaded;

/* Loads the TIM `data` into video memory, choosing a place for one that has no position of its own, and returns
   where it went (0: no room). */
TextureImage *tim_parse_upload(u_long *data)
{
    TIM_IMAGE tim;
    RECT rectangle;
    int bits;
    int clut;
    int span;

    tim_stream_set(data);
    tim_stream_next(&tim);
    rectangle = *tim.prect;
    tim.prect = &rectangle;
    if ((tim.mode & 7) == 1)
        bits = 8;
    else
        bits = 4;
    uploaded.image.bits = bits;
    if (rectangle.x == 0 && rectangle.y == 0) {
        if (bits == 4)
            clut = (u_short)clut_allocate_16_colours();
        else
            clut = (u_short)clut_allocate_256_colours();
        uploaded.image.clut = clut;
        if (vram_allocate(tim.prect->w * 2, tim.prect->h, &uploaded.image) == 0) {
            clut_slot_release(clut);
            return 0;
        }
        tim.prect->x = uploaded.image.x;
        tim.prect->y = uploaded.image.y;
        tim.crect->x = CLUT_X(clut);
        tim.crect->y = CLUT_Y(clut);
        LoadImage(tim.prect, tim.paddr);
        if (bits != 4)
            LoadClut(tim.caddr, CLUT_X(uploaded.image.clut), CLUT_Y(uploaded.image.clut));
        else
            LoadClut2(tim.caddr, CLUT_X(uploaded.image.clut), CLUT_Y(uploaded.image.clut));
    } else {
        uploaded.image.x = tim.prect->x;
        uploaded.image.y = tim.prect->y;
        uploaded.image.column = (tim.prect->x & 63) << 1;
        uploaded.image.row = tim.prect->y;
        span = tim.prect->w * 2;
        if (bits == 4)
            uploaded.image.width = span >> 1;
        else
            uploaded.image.width = span;
        uploaded.image.height = tim.prect->h;
        uploaded.image.clut = tim.crect->y;
        LoadImage(tim.prect, tim.paddr);
        if ((tim.mode & 2) == 0)
            LoadClut(tim.caddr, tim.crect->x, tim.crect->y);
    }
    return &uploaded.image;
}

/* Finishes one texture per call: uploads the first whose file has arrived, or releases the first one left unused. */
void texture_upload_step(void)
{
    TextureNode *node;
    TextureImage *image;

    for (node = texture_node_list; node != 0; node = node->next) {
        if (node->pending == 2) {
            image = tim_parse_upload((u_long *)(node->file + node->file_offset));
            if (image == 0) {
                node->image.x = node->image.y = 0;
                sprintf(error_text_for_texture, "Texture space unavailable for %s\n", node->name);
                debug_message(error_text_for_texture);
            } else {
                node->image = *image;
            }
            node->pending = 0;
            return;
        }
        if (node->pending == 0) {
            if (node->file != 0) {
                heap_free_if_set(node->file);
                node->file = 0;
            }
            if (node->pending == 0 && node->references == 0) {
                texture_node_release(node);
                return;
            }
        }
    }
}

/* The picture data of the loaded texture `name`; 0 while it is not uploaded or not there. */
TextureImage *texture_node_find(char *name)
{
    TextureNode *node;

    node = texture_node_list;
    if (node != 0) {
        do {
            if (strncmp(node->name, name, 8) == 0) {
                if (node->pending != 0)
                    return 0;
                return &node->image;
            }
            node = node->next;
        } while (node != 0);
    }
    debug_hook();
    return 0;
}

/* Does nothing but report. */
int error_report_only(void)
{
    debug_hook();
    return 2;
}

/* The first number in the text of the entity's model's name, 0 when it has none; 2 when there is no model. */
long entity_info_number(PlayerEntity *entity)
{
    unsigned char *cursor;

    if (entity == 0 || entity->model == 0)
        return 2;
    for (cursor = entity->model->name; *cursor != 0; cursor++) {
        if (*cursor >= '0' && *cursor <= '9')
            return strtol((char *)cursor, (char **)0, 0);
    }
    return 0;
}

/* The sound of a list with key `key`, or 0. */
EntitySound *sound_list_find(EntitySound *list, int key)
{
    while (list != 0) {
        if (list->tag == key)
            return list;
        list = list->next;
    }
    return 0;
}

int ticks_since_frame;
int vsyncs_to_timer_restart;	/* counts to 6, then the root counter starts again */
int placeOfFirstImage;	/* the x of the first of the two pictures that slide over the loading screen */
int second_image_x_position;	/* the x of the second one, which moves half as fast */

/* Clears draw_state_flag when it is set. */
void draw_state_flag_clear(void)
{
    if (draw_state_flag != 0)
        draw_state_flag = 0;
}

/* An unfinished stub beside draw_state_flag_clear: empty, nothing calls it. */
void draw_state_unfinished(void){}

/* An unfinished stub just before vsync_overlay_callback: empty, nothing calls it. */
void vsync_overlay_unfinished(void){}

/* Vertical-blank callback: steps the frame counters; while a level loads, two pictures slide over the loading screen and a third
   one stands in its corner, all three moving (loading_animation_frame). */
void vsync_overlay_callback(void)
{
    POLY_FT4 primitive;

    restore_global_pointer();
    ticks_since_frame++;
    pad_vblank_update();
    vsyncs_to_timer_restart++;
    if (vsyncs_to_timer_restart == 6) {
        vsyncs_to_timer_restart = 0;
        ResetRCnt(RCntCNT1);
    }
    if (loading_picture_shown != 0 && loading_screen_ready != 0) {
        if ((placeOfFirstImage | second_image_x_position) == 0) {
            placeOfFirstImage = -730;
            second_image_x_position = -80;
        }
        if (placeOfFirstImage > 512)
            placeOfFirstImage = 512;
        if (second_image_x_position > 512)
            second_image_x_position = 512;
        if (loading_animation_frame < 256)
            loading_animation_frame = loading_animation_frame + 1 & 63;
        SetPolyFT4(&primitive);
        setRGB0(&primitive, 100, 100, 100);
        primitive.tpage = GetTPage(1, 0, 0, 256);
        primitive.clut = GetClut(0, 511);
        setUVWH(&primitive, (loading_animation_frame & 12) << 4, (loading_animation_frame & 16) * 4 - 128, 63, 63);
        setXYWH(&primitive, second_image_x_position, 50, 92, 64);
        DrawPrim(&primitive);
        setXYWH(&primitive, placeOfFirstImage, 50, 92, 64);
        setUVWH(&primitive, (loading_animation_frame & 12) << 4, (loading_animation_frame & 16) * 4, 63, 63);
        DrawPrim(&primitive);
        primitive.tpage = GetTPage(1, 0, 128, 256);
        setXYWH(&primitive, 384, 192, 92, 32);
        setUVWH(&primitive, (loading_animation_frame >> 4) << 6, (loading_animation_frame & 14) << 4, 63, 31);
        DrawPrim(&primitive);
        second_image_x_position++;
        placeOfFirstImage += 2;
    } else {
        second_image_x_position = 0;
        placeOfFirstImage = 0;
    }
}
