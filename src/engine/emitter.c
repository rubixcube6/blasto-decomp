/* emitter.c: the particle emitters and their sprites, and the script natives about them. */
#include <sys/types.h>	/* u_char, u_short, u_long */
#include <libgte.h>	/* MATRIX, SVECTOR, VECTOR, RotTransPers, RotMatrix, SetRotMatrix, csqrt & co. */
#include <libgpu.h>	/* POLY_FT4, setPolyFT4, setRGB0, addPrim, GetTPage, GetClut, SetSemiTrans */
#include <libetc.h>	/* getScratchAddr */
#include <stdlib.h>	/* ABS (through abs.h) */
#include <rand.h>	/* rand */
#include "engine.h"	/* the types and declarations all the programs share */
#include "gpvm.h"	/* gp_thread, the running script thread in $s7 */

struct EmitterType {
	u_char life;		/* +0x00 */
	u_char particle_life;	/* +0x01: how long a particle flies before it starts anew; 0: as long as the emitter lives */
	u_char spread_vx;		/* +0x02 */
	u_char spread_vy;		/* +0x03 */
	u_char max_vy;		/* +0x04 */
	u_char w;			/* +0x05 */
	u_char h;			/* +0x06 */
	u_char spread_x;		/* +0x07 */
	u_char spread_y;		/* +0x08 */
	u_char r, g, b;		/* +0x09 */
	u_char spread_rgb;		/* +0x0c */
	u_char delay_max;		/* +0x0d */
	signed char gravity;		/* +0x0e */
	signed char drag;		/* +0x0f */
	u_short grid;		/* +0x10 SHEET(columns, rows) of the texture, 0: one picture */
	short colour_step;	/* +0x12 */
	u_long flags;		/* +0x14 */
	char *texture;		/* +0x18 */
};

/* EmitterType.flags */
#define TRANSPARENT 1		/* its sprites are half transparent */
#define TRIANGLES 2		/* they are triangles (with SPINS) */
#define SPINS 4
#define DRIFTS 8		/* sideways, one way or the other or not at all, by chance */
/* 0x40: one type has it, nothing reads it */
#define FADES 0x20		/* by colour_step each frame, and a new particle takes a new colour */
#define SIZED_BY_DEPTH 0x80	/* the size follows the distance in every frame, else it is set once */
#define UNDER_WATER 0x100	/* only while the camera is under water */
#define ABOVE_WATER 0x200	/* only while it is above */
#define RISES 0x400		/* spread_vy only lifts */
#define RISES_FAST 0x800	/* spread_vy is the least it lifts */
#define SHEET(columns, rows) ((columns) << 8 | (rows))	/* EmitterType.grid */
/* the emitter types the scripts name by number */
struct EmitterType emitter_types[29] = {
	{ 120, 0, 10, 3, 10, 50, 0, 1, 0, 128, 128, 128, 50, 3, -10, 0, 0, 2, TRANSPARENT | DRIFTS | FADES | SIZED_BY_DEPTH | UNDER_WATER, "BUBBLE" },
	{ 10, 15, 20, 20, 30, 30, 0, 0, 0, 150, 150, 150, 80, 3, 1, 0, SHEET(2, 2), 25, TRANSPARENT | ABOVE_WATER, "BLSTPLAS" },
	{ 20, 0, 60, 70, 150, 30, 0, 2, 2, 150, 30, 50, 50, 4, 10, 0, SHEET(2, 2), 10, TRANSPARENT, "SMOKE" },
	{ 20, 0, 80, 80, 150, 30, 0, 10, 10, 40, 150, 90, 50, 4, 10, 0, SHEET(2, 2), 10, TRANSPARENT, "SMOKE" },
	{ 40, 0, 50, 150, 200, 30, 0, 100, 100, 40, 150, 90, 50, 4, 10, 0, SHEET(2, 2), 13, TRANSPARENT | FADES, "SMOKE" },
	{ 20, 12, 10, 20, 30, 80, 0, 0, 0, 128, 128, 128, 80, 0, -6, 0, SHEET(2, 2), 9, TRANSPARENT | FADES | 0x40, "BLSTPLAS" },
	{ 35, 0, 60, 120, 150, 200, 200, 15, 15, 100, 100, 100, 50, 0, 10, 0, 0, 10, TRANSPARENT | TRIANGLES | SPINS, "TRWHITE" },
	{ 35, 0, 60, 120, 150, 100, 100, 10, 10, 100, 100, 100, 50, 0, 10, 0, 0, 10, TRANSPARENT | TRIANGLES | SPINS, "TRWHITE" },
	{ 35, 0, 60, 120, 150, 50, 50, 5, 5, 30, 20, 10, 75, 0, 10, 0, 0, 10, TRIANGLES | SPINS, "TRWHITE" },
	{ 30, 0, 6, 0, 25, 90, 0, 0, 10, 120, 120, 120, 25, 4, -2, 0, SHEET(2, 2), 5, TRANSPARENT | DRIFTS | FADES | SIZED_BY_DEPTH | ABOVE_WATER, "SMOKE" },
	{ 10, 0, 6, 0, 10, 65, 0, 0, 2, 120, 120, 120, 25, 4, -2, 0, SHEET(2, 2), 20, TRANSPARENT | DRIFTS | FADES, "SMOKE" },
	{ 20, 0, 1, 1, 4, 55, 0, 50, 30, 130, 105, 69, 25, 4, -1, 0, SHEET(2, 2), 10, TRANSPARENT | DRIFTS | FADES | SIZED_BY_DEPTH, "SMOKE" },
	{ 35, 0, 60, 140, 150, 80, 0, 0, 0, 120, 120, 120, 50, 0, 10, 0, SHEET(2, 2), 10, TRANSPARENT | SPINS, "ASPLAT" },
	{ 35, 0, 60, 140, 150, 80, 0, 0, 0, 120, 120, 120, 50, 0, 10, 0, SHEET(2, 2), 10, TRANSPARENT | SPINS, "EYEBOT" },
	{ 20, 0, 5, 5, 150, 60, 0, 50, 50, 200, 200, 200, 30, 0, 10, 0, SHEET(2, 2), 25, TRANSPARENT | FADES, "BLSTPLAS" },
	{ 20, 0, 10, 50, 70, 15, 0, 2, 2, 20, 120, 20, 50, 4, 5, 0, SHEET(2, 2), 10, TRANSPARENT | RISES, "SMOKE" },
	{ 13, 0, 25, 45, 50, 120, 0, 50, 50, 0, 60, 180, 30, 0, 8, 0, SHEET(2, 2), 10, TRANSPARENT | FADES, "BLSTPLAS" },
	{ 35, 0, 60, 140, 150, 90, 0, 0, 0, 120, 120, 120, 50, 0, 10, 0, SHEET(2, 2), 10, TRANSPARENT | SPINS, "JELLY" },
	{ 35, 0, 60, 140, 150, 90, 0, 0, 0, 120, 120, 120, 50, 0, 10, 0, SHEET(2, 2), 10, TRANSPARENT | SPINS, "EYEBOSS" },
	{ 35, 0, 60, 140, 150, 110, 0, 0, 0, 120, 120, 120, 50, 0, 10, 0, SHEET(2, 2), 10, TRANSPARENT | SPINS, "SHEIK" },
	{ 10, 0, 20, 20, 150, 40, 0, 10, 10, 20, 100, 80, 50, 0, 10, 0, SHEET(2, 2), 10, TRANSPARENT | FADES, "SMOKE" },
	{ 35, 0, 60, 140, 150, 90, 0, 0, 0, 120, 120, 120, 50, 0, 10, 0, SHEET(2, 2), 10, TRANSPARENT | SPINS, "FISH" },
	{ 35, 0, 60, 140, 150, 110, 0, 0, 0, 120, 120, 120, 50, 0, 10, 0, SHEET(2, 2), 10, TRANSPARENT | SPINS, "TINY" },
	{ 20, 0, 25, 60, 150, 60, 0, 50, 0, 32, 64, 88, 15, 4, 10, 0, SHEET(2, 2), 3, TRANSPARENT | FADES | ABOVE_WATER | RISES_FAST, "BLSTPLAS" },
	{ 20, 0, 10, 30, 150, 30, 0, 8, 8, 32, 64, 88, 15, 4, 5, 0, SHEET(2, 2), 5, TRANSPARENT | FADES | ABOVE_WATER | RISES, "BLSTPLAS" },
	{ 14, 0, 3, 15, 130, 60, 0, 60, 0, 32, 64, 88, 15, 4, 3, 0, SHEET(2, 2), 6, TRANSPARENT | FADES | ABOVE_WATER | RISES_FAST, "BLSTPLAS" },
	{ 40, 0, 20, 0, 4, 50, 0, 140, 10, 20, 128, 78, 50, 3, -2, 0, 0, 4, TRANSPARENT | DRIFTS | FADES | SIZED_BY_DEPTH, "BUBBLE" },
	{ 30, 0, 6, 0, 25, 90, 0, 140, 10, 120, 120, 120, 25, 4, -2, 0, SHEET(2, 2), 5, TRANSPARENT | DRIFTS | FADES | SIZED_BY_DEPTH | ABOVE_WATER, "SMOKE" },
	{ 120, 0, 80, 19, 20, 100, 50, 20, 20, 128, 128, 128, 25, 5, 2, 3, SHEET(2, 2), 2, TRANSPARENT | SIZED_BY_DEPTH | RISES, "FEATHR" },
};

long emitter_slots_mask = 0;

/* The sprite code's flag word, the scratchpad's first word: the flags of the type being drawn. */
#define sprite_flags (*getScratchAddr(0))

struct Particle {
	u_short angle;		/* +0x00 */
	short pad_02[3];
	u_short spin[3];		/* +0x08 */
	short pad_0e;
	short x, y;		/* +0x10 offset from the emitter */
	u_short u, v;		/* +0x14 */
	short r, g, b;		/* +0x18 */
	u_short life_span;		/* +0x1e */
	short life;		/* +0x20 respawn time */
	short vx, vy;		/* +0x22 */
	short w, h;		/* +0x26 */
	short delay;		/* +0x2a */
};

struct Emitter {
	VECTOR position;	/* +0x00 */
	short age;		/* +0x10 */
	short type;		/* +0x12 */
	struct Particle *particles;	/* +0x14 */
	u_short flags;		/* +0x18 */
	short count;		/* +0x1a */
	TextureImage *texture;	/* +0x1c */
	short clut, tpage;	/* +0x20 */
	short frame_width, frame_height;	/* +0x24 */
	short life;		/* +0x28 */
	short range;		/* +0x2a */
};

/* Emitter.flags */
#define SECOND_FRAME 4		/* turned over in every frame; nothing reads it */
#define NOT_SIZED 0x20		/* the sizes are not yet scaled to the distance */
#define NO_TEXTURE 0x800	/* the texture is not loaded yet */
#define BEGAN_UNDER_WATER 0x1000	/* it goes when the camera comes up; the others go when it dives */

/* 32 emitters of 44 bytes; the slot numbers the scripts use run 1..32. */
struct Emitter particle_sources_pool[32];	/* the emitters */

/* Ends the emitter in slot `slot`: its texture is released and its particles are freed. */
void emitter_free(u_long slot, struct Emitter *emitter, struct EmitterType *type)
{
    emitter_slots_mask &= ~(1 << slot);
    texture_node_release(texture_node_lookup(type->texture));
    heap_free_if_set(emitter->particles);
}

/* Frees the particles of every live emitter and ends them all. */
void emitters_free_all(void)
{
    int slot;
    for (slot = 0; slot < 32; slot++) {
        if ((1 << slot) & emitter_slots_mask)
            heap_free_if_set(particle_sources_pool[slot].particles);
    }
    emitter_slots_mask = 0;
}

/* Fades one colour channel of a particle by `step`: downward (positive step) it stops at 0; upward it stays put
 * when the step would pass 255. */
#define FADE_CHANNEL(channel)                           \
    do {                                                \
        value = (channel);                              \
        if (step > 0) {                                 \
            if (step >= value)                          \
                faded = 0;                              \
            else                                        \
                faded = value - step;                   \
        } else {                                        \
            if (step < value - 255)                     \
                faded = value;                          \
            else                                        \
                faded = value - step;                   \
        }                                               \
        (channel) = faded;                              \
    } while (0)

/* Fades a particle's colour one step and colours its primitive with the result. */
void particle_colour_fade(struct Particle *particle, POLY_FT4 *primitive, int step)
{
    int value;
    int faded;

    FADE_CHANNEL(particle->r);
    FADE_CHANNEL(particle->g);
    FADE_CHANNEL(particle->b);
    setRGB0(primitive, particle->r, particle->g, particle->b);
}

/* Gives an emitter its texture page, CLUT and frame size and each particle a frame of the sheet, once the texture is
   loaded.  Until then NO_TEXTURE is set, and after 61 tries the emitter is freed. */
short emitter_texture_bind(int slot, struct Emitter *emitter, struct EmitterType *type)
{
    TextureImage *image;
    int frame_width, u_base, v_base, columns, rows, frame_height, pixels, index;
    struct Particle *particle;
    u_short u, v;

    image = texture_node_find(type->texture);
    if (image != 0) {
        emitter->texture = image;
        u_base = (image->x & 63) * (image->bits == 4 ? 4 : 2);
        v_base = image->y & 255;
        emitter->tpage = GetTPage(image->bits != 4, 1, image->x & ~63, image->y & 256);
        emitter->clut = GetClut(CLUT_X(image->clut), CLUT_Y(image->clut));
        rows = type->grid & 0xFF;
        columns = type->grid >> 8;
        /* a frame's width in texels: the picture's width (twice it for a 4-bit picture) shared by the columns */
        if (columns > 1) {
            pixels = image->width;
            emitter->frame_width = image->bits == 4 ? pixels * 2 / columns : pixels / columns;
        } else {
            pixels = image->width;
            emitter->frame_width = image->bits == 4 ? pixels * 2 : pixels;
        }

        frame_width = emitter->frame_width = emitter->frame_width;
        emitter->frame_height = rows > 1 ? image->height / rows : image->height;
        frame_height = emitter->frame_height = emitter->frame_height;
        particle = emitter->particles;
        for (index = 0; index < emitter->count; index++) {
            u = u_base;
            if (columns > 1)
                u = u_base + rand() % columns * frame_width;
            particle->u = u;
            v = v_base;
            if (rows > 1)
                v = v_base + rand() % rows * frame_height;
            particle->v = v;
            particle++;
        }
        emitter->flags &= ~NO_TEXTURE;
        emitter->age = 0;
        return 1;
    }
    emitter->flags |= NO_TEXTURE;
    if (emitter->age++ > 60)
        emitter_free(slot, emitter, type);
    return 0;
}

/* Add a scaled copy of `value` to itself and clamp the result to 0..255. */
int value_scale_clamp(int value, int scale)
{
    int sum = (value * scale * 40 >> 12) + value;

    if (sum >= 0) {
        value = 255;
        if (sum < 256)
            value = sum;
    } else
        value = 0;
    return value;
}

/* The camera is above the water (surface_height: FAR_BELOW where there is none; y grows downwards). */
#define CAMERA_ABOVE_SURFACE() (MainGameData->camera->surface_height > MainGameData->camera->position.vy)

/* A random value from -*limit to +*limit. */
static inline int spread(u_char *limit)
{
	int roll = rand();
	int range = *limit;

	return roll % (range * 2 + 1) - range;
}

/* Starts an emitter of `type` at `position` with `count` particles at `scale`; returns its slot (0 when none is free). */
short sprite_spawn(u_long type, VECTOR *position, int count, int scale)
{
	struct EmitterType *type_record;
	struct Emitter *emitter;
	struct Particle *particle;
	int slot, index, width_scale, height_scale, jitter, value, velocity_y, height;
	int type_height;
	u_long flags;

	type_record = &emitter_types[type];
	if (count > 32)
		count = 32;
	for (slot = 0; slot < 32; slot++) {
		if (((u_long)emitter_slots_mask >> slot) & 1)
			continue;
		emitter = &particle_sources_pool[slot];
		emitter->type = type;
		emitter->position.vx = position->vx;
		emitter->position.vy = position->vy;
		emitter->position.vz = position->vz;
		emitter->range = 12000;
		emitter->flags = NO_TEXTURE;
		if (!CAMERA_ABOVE_SURFACE())
			emitter->flags = BEGAN_UNDER_WATER | NO_TEXTURE;
		flags = type_record->flags;
		if ((flags & ABOVE_WATER) && !CAMERA_ABOVE_SURFACE())
			return 0;
		if ((flags & UNDER_WATER) && CAMERA_ABOVE_SURFACE())
			return 0;
		if (type_record->texture == 0)
			return 0;
		emitter->particles = heap_allocate_clear(count * sizeof(struct Particle), 0, 1);
		if (emitter->particles == 0)
			return 0;
		texture_request(type_record->texture);
		emitter->age = 0;
		emitter->count = count;
		emitter->life = type_record->life;
		particle = emitter->particles;
		if (!(type_record->flags & SIZED_BY_DEPTH))
			emitter->flags |= NOT_SIZED;
		width_scale = 0;
		if (scale != 0)
			width_scale = (type_record->w * scale * 40) >> 12;
		height_scale = 0;
		if (scale != 0) {
			type_height = type_record->h;
			if (type_height != 0)
				height_scale = (type_height * scale * 40) >> 12;
			else
				height_scale = width_scale;
		}
		for (index = 0; index < count; particle++, index++) {
			particle->x = type_record->spread_x ? spread(&type_record->spread_x) : 0;
			particle->y = type_record->spread_y ? spread(&type_record->spread_y) : 0;
			particle->vx = type_record->spread_vx ? spread(&type_record->spread_vx) : 0;
			velocity_y = 0;
			if (type_record->spread_vy != 0) {
				if (type_record->flags & RISES_FAST) {
					int roll = rand();
					u_long range = type_record->spread_vy;

					velocity_y = -range - roll % (int)((range >> 1) + 1);
				} else if (type_record->flags & RISES) {
					velocity_y = -(rand() % type_record->spread_vy);
				} else {
					velocity_y = spread(&type_record->spread_vy);
				}
			}
			particle->vy = velocity_y;
			if (type_record->particle_life != 0) {
				int roll = rand();
				u_long range = type_record->particle_life;

				value = (range >> 1) + (roll % (int)range >> 1);
			} else {
				value = 0;
			}
			particle->life_span = value;
			particle->life = value;
			particle->delay = type_record->delay_max != 0 ? rand() % type_record->delay_max : 0;
			jitter = 0;
			if (type_record->spread_rgb != 0)
				jitter = spread(&type_record->spread_rgb);
			particle->r = value_scale_clamp(type_record->r, jitter);
			particle->g = value_scale_clamp(type_record->g, jitter);
			particle->b = value_scale_clamp(type_record->b, jitter);
			value = rand();
			if (width_scale == 0)
				particle->w = value % type_record->w + 1;
			else
				particle->w = value % width_scale + 1;
			if (type_record->h != 0) {
				value = rand();
				if (height_scale == 0)
					height = value % type_record->h + 1;
				else
					height = value % height_scale + 1;
			} else {
				height = (u_short)particle->w;
			}
			particle->h = height;
			if (type_record->flags & SPINS) {
				memory_fill(particle, 0, 8);
				particle->spin[0] = rand() % 64 - 32;
				particle->spin[1] = 0;
				particle->spin[2] = rand() % 64 - 32;
			}
		}
		emitter_slots_mask |= 1 << slot;
		return slot + 1;
	}
	return 0;
}

/* Moves a live emitter slot to `position`: the emitter's x, y, z and the word after them, copied as one VECTOR
   (gp_emitter_move passes three words; the fourth is whatever follows them). */
void emitter_position_set(int slot, VECTOR *position)
{
    int bit = 1 << (slot - 1);

    if ((emitter_slots_mask & bit) != 0)
        (&particle_sources_pool[-1])[slot].position = *position;
}

/* Set the life of a live emitter slot (slots run 1..32). */
void emitter_life_set(int slot, int life)
{
    int bit = 1 << (slot - 1);

    if ((emitter_slots_mask & bit) != 0)
        (&particle_sources_pool[-1])[slot].life = life;
}

/* Give every particle of a live emitter slot the colour (red, green, blue), each channel jittered by the emitter type's colour spread. */
void emitter_colour_set(int slot, int red, int green, int blue)
{
	struct EmitterType *type;
	struct Emitter *emitter;
	struct Particle *particle;
	int index, jitter, bit;

	bit = 1 << (slot - 1);
	if ((emitter_slots_mask & bit) != 0) {
		emitter = &(&particle_sources_pool[-1])[slot];
		type = &emitter_types[emitter->type];
		particle = emitter->particles;
		for (index = 0; index < emitter->count; particle++, index++) {
			jitter = 0;
			if (type->spread_rgb != 0)
				jitter = spread(&type->spread_rgb);
			particle->r = value_scale_clamp(red, jitter);
			particle->g = value_scale_clamp(green, jitter);
			particle->b = value_scale_clamp(blue, jitter);
		}
	}
}

/* Take the next primitive slot and fill a textured quad for one particle (colour, palette, page, picture box); returns it. */
POLY_FT4 *sprite_primitive_emit(struct EmitterType *type, struct Emitter *emitter, struct Particle *particle, int forced)
{
    POLY_FT4 *primitive = (POLY_FT4 *)NextPrimitive;

    setPolyFT4(NextPrimitive);
    NextPrimitive += sizeof(POLY_FT4);
    if ((sprite_flags & FADES) != 0 || forced != 0)
        particle_colour_fade(particle, primitive, type->colour_step);
    else {
        primitive->r0 = particle->r;
        primitive->g0 = particle->g;
        primitive->b0 = particle->b;
    }
    if ((sprite_flags & TRANSPARENT) != 0 || forced != 0)
        SetSemiTrans(primitive, 1);
    primitive->clut = emitter->clut;
    primitive->tpage = emitter->tpage;
    primitive->u0 = particle->u;
    primitive->v0 = particle->v;
    primitive_uv_box(primitive, emitter->frame_width, emitter->frame_height);
    return primitive;
}

/* Draws and moves the particles of every live emitter.  An emitter ends when its life is over, when the camera is too far
 * away or when the camera goes through the surface of the water. */
void sprite_bank_draw(MATRIX *view)
{
	struct EmitterType *type;
	struct Emitter *emitter;
	int index, scale, depth, range, velocity_x;
	struct Particle *particle;
	u_long flags;
	int above_surface;
	DVECTOR screen_position;
	DVECTOR *screen;
	MATRIX matrix;
	SVECTOR origin;
	VECTOR translation;	/* nothing uses translation and rotation */
	SVECTOR rotation;
	long flag;
	long interpolation;
	int slot;
	int velocity_y, jitter;
	int half_rate;
	int value;	/* the particle's x on the screen, then the random number it drifts by */
	short near;

	if (emitter_slots_mask == 0)
		return;
	if (MainGameData->menu_active != 0)
		return;
	screen = &screen_position;
	for (slot = 0; slot < 32; slot++) {
		if ((((u_long)emitter_slots_mask >> slot) & 1) == 0)
			continue;
		emitter = &particle_sources_pool[slot];
		type = &emitter_types[emitter->type];
		if (emitter->flags & NO_TEXTURE) {
			if (emitter_texture_bind(slot, emitter, type) == 0)
				continue;
		}
		particle = emitter->particles;
		emitter->flags = (emitter->flags & SECOND_FRAME) ? (emitter->flags & ~SECOND_FRAME) : (emitter->flags | SECOND_FRAME);
		flags = type->flags;
		emitter->age++;
		above_surface = CAMERA_ABOVE_SURFACE();
		sprite_flags = flags;
		range = emitter->range;
		half_rate = !above_surface && !(flags & UNDER_WATER);
		if (--emitter->life == -1
		    || ((flags & UNDER_WATER) && CAMERA_ABOVE_SURFACE())
		    || ((flags & ABOVE_WATER) && !CAMERA_ABOVE_SURFACE())
		    || ((emitter->flags & BEGAN_UNDER_WATER) ? CAMERA_ABOVE_SURFACE() : !CAMERA_ABOVE_SURFACE())
		    || ABS(origin.vx = emitter->position.vx - MainGameData->view_position.vx) > range
		    || ABS(origin.vy = emitter->position.vy - MainGameData->view_position.vy) > range
		    || ABS(origin.vz = emitter->position.vz - MainGameData->view_position.vz) > range) {
			emitter_free(slot, emitter, type);
			continue;
		}
		PushMatrix();
		RotTrans(&origin, (VECTOR *)matrix.t, &flag);
		SetRotMatrix(view);
		SetTransMatrix(&matrix);
		depth = RotTransPers(&origin, (long *)screen, &interpolation, &flag) >> 1;
		PopMatrix();
		if (depth != 0) {
			scale = (60 << 12) / depth;
			if ((emitter->flags & NOT_SIZED) && depth >= 401) {
				emitter->flags &= ~NOT_SIZED;
				for (index = 0; index < emitter->count; index++, particle++) {
					particle->w = (scale * particle->w >> 12) + 2;
					particle->h = (scale * particle->h >> 12) + 2;
				}
				particle = emitter->particles;
			}
			depth -= 32;
			near = depth > 0 && depth < 2000;
			for (index = 0; index < emitter->count; particle++, index++) {
				if (particle->delay != 0) {
					particle->delay--;
					continue;
				}
				if (near) {
					POLY_FT4 *primitive;
					int center_y, width, height;

					primitive = sprite_primitive_emit(type, emitter, particle, half_rate);
					value = (scale * particle->x >> 12) + screen->vx;
					if (value > 0) {
						center_y = (scale * particle->y >> 12) + screen->vy;
						if (center_y > 0) {
							if ((sprite_flags & SIZED_BY_DEPTH) || (emitter->flags & NOT_SIZED)) {
								width = (scale * particle->w >> 12) + 2;
								height = (scale * particle->h >> 12) + 2;
							} else {
								width = particle->w;
								height = particle->h;
							}
							if (sprite_flags & SPINS) {
								int angle, cosine, sine;
								int x0, y0, x1, y1, x2, y2, x3, y3;

								angle = particle->angle = particle->angle + particle->spin[0];
								cosine = cosines_array[((angle & 255) + 64) & 255];
								sine = cosines_array[angle & 255];
								y0 = center_y - (cosine * height >> 7);
								x0 = value + (sine * width >> 7);
								y1 = center_y + (sine * height >> 7);
								x1 = value + (cosine * width >> 7);
								y2 = center_y - (sine * height >> 7);
								x2 = value - (cosine * width >> 7);
								if (sprite_flags & TRIANGLES) {
									/* a triangle: the fourth corner repeats the third */
									x3 = x2;
									y3 = y2;
								} else {
									y3 = center_y + (cosine * height >> 7);
									x3 = value - (sine * width >> 7);
								}
								setXY4(primitive, x0, y0, x1, y1, x2, y2, x3, y3);
							} else {
								width >>= 1;
								height >>= 1;
								setXY4(primitive, value - width, center_y - height, value + width, center_y - height, value - width, center_y + height, value + width, center_y + height);
							}
							addPrim(FrameOt + ((depth >> 1) & 2047), primitive);
						}
					}
				}
				if (particle->life != 0 && emitter->age >= particle->life) {
					particle->life = emitter->age + particle->life_span;
					particle->x = type->spread_x ? spread(&type->spread_x) : 0;
					particle->y = type->spread_y ? spread(&type->spread_y) : 0;
					particle->vx = type->spread_vx ? spread(&type->spread_vx) : 0;
					velocity_y = 0;
					if (type->spread_vy != 0) {
						if (type->flags & RISES_FAST) {
							int roll = rand();
							u_long spread_range = type->spread_vy;

							velocity_y = -spread_range - roll % (int)((spread_range >> 1) + 1);
						} else if (type->flags & RISES)
							velocity_y = -(rand() % type->spread_vy);
						else
							velocity_y = spread(&type->spread_vy);
					}
					particle->vy = velocity_y;
					if (type->flags & FADES) {
						jitter = 0;
						if (type->spread_rgb != 0)
							jitter = spread(&type->spread_rgb);
						particle->r = value_scale_clamp(type->r, jitter);
						particle->g = value_scale_clamp(type->g, jitter);
						particle->b = value_scale_clamp(type->b, jitter);
					}
				} else {
					{
						const int velocity = particle->vy;

						if ((velocity < 0 ? -velocity : velocity) < type->max_vy) {
							int next_velocity_y;

							if (CAMERA_ABOVE_SURFACE() || (sprite_flags & UNDER_WATER))
								next_velocity_y = velocity + type->gravity;
							else
								next_velocity_y = velocity;
							particle->vy = next_velocity_y;
						}
					}
					if (half_rate && (MainGameData->frames & 3) == 0) {
						particle->vy = particle->vy >> 1;
						particle->vx = particle->vx >> 1;
					}
					particle->y = particle->y + particle->vy;
					if (sprite_flags & DRIFTS) {
						int x = particle->x;
						int next_x;

						value = rand();
						next_x = (value & 1) ? x : (value & 2) ? x - particle->vx : x + particle->vx;
						particle->x = next_x;
					} else
						particle->x = particle->x + particle->vx;
					velocity_x = particle->vx;
					if (velocity_x != 0 && type->drag != 0) {
						int drag = type->drag;

						if (ABS(velocity_x) < drag)
							particle->vx = 0;
						else if (drag < velocity_x)
							particle->vx = velocity_x - drag;
						else
							particle->vx = velocity_x + drag;
					}
				}
			}
			continue;
		}
		emitter_free(slot, emitter, type);
	}
}

/* Script native: starts an emitter of type arg0 at (arg1, arg2, arg3) with arg4 particles at scale arg5; the result is its slot. */
int gp_emitter_start(void)
{
    VECTOR position;

    position.vx = gp_arg1;
    position.vy = gp_arg2;
    position.vz = gp_arg3;
    gp_thread->result = sprite_spawn(gp_arg0, &position, gp_arg4, gp_arg5);
    return GP_NEXT;
}

/* Script native: sets the colour of emitter slot arg0 to (arg1, arg2, arg3). */
int gp_emitter_colour_set(void)
{
    emitter_colour_set(gp_arg0, gp_arg1, gp_arg2, gp_arg3);
    return GP_NEXT;
}

/* Script native: sets the range of emitter slot arg0 to arg1. */
int gp_emitter_range_set(void)
{
    (&particle_sources_pool[-1])[gp_arg0].range = gp_arg1;
    return GP_NEXT;
}

/* Script native: moves emitter slot arg0 to (arg1, arg2, arg3). */
int gp_emitter_move(void)
{
    VECTOR position;
    position.vx = gp_arg1;
    position.vy = gp_arg2;
    position.vz = gp_arg3;
    emitter_position_set(gp_arg0, &position);
    return GP_NEXT;
}

/* Script native: sets how long emitter slot arg0 still lives to arg1. */
int gp_emitter_life_set(void)
{
    emitter_life_set(gp_arg0, gp_arg1);
    return GP_NEXT;
}

/* Script native: the buttons of pad 1 that are down. */
int gp_pad_1_buttons(void)
{
    gp_thread->result = both_pads[0].buttons;
    return GP_NEXT;
}
