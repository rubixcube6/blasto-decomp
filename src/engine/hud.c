/* hud.c: the sprite effects and sprite list, the entities' plain shadows and the HUD meters. */
#include <sys/types.h>	/* u_long; u_char & co. for libgte.h */
#include <libgte.h>		/* MATRIX, SVECTOR, VECTOR, RotTransPers, SetRotMatrix & co. */
#include <libgpu.h>		/* POLY_FT4 & co., setPolyFT4, setUV4, addPrim, DrawPrim, GetTPage, GetClut */
#include <libetc.h>		/* getScratchAddr */
#include <libapi.h>		/* ResetRCnt, and RCntCNT1 through kernel.h */
#include <string.h>		/* strcpy */
#include <stdlib.h>		/* ABS (through abs.h) */
#include <rand.h>		/* rand */
#include "engine.h"	/* the types and declarations all the programs share */
#include "gpvm.h"	/* gp_thread, the running script thread in $s7 */
#include "gte.h"	/* gte_*: the GTE's commands as inline instructions */

/* The value, or 0 when it is negative, without a branch. */
#define NOT_BELOW_ZERO(value) ((value) & (~(value) >> 31))

void hud_health_tick(void);
SpriteRecord active_sprite_slots[62];	/* the sprites; 62 at most */

SpriteNode *sprite_node_list = 0;
SpriteNode *emblem_sprite = 0;
/* the sprite effect templates effect_spawn copies, by number */
SpriteEffect sprite_effects[40] = {
	{ 2, 2, 5, 5, 12, 0, 0, 0, "PUFF", EFFECT_TRANSPARENT | EFFECT_DIAMOND | EFFECT_GOES | EFFECT_ONCE },
	{ 4, 4, 5, 5, 0, 0, 1, 0, "EXP_16", EFFECT_TRANSPARENT | EFFECT_DIAMOND | EFFECT_GOES | EFFECT_ONCE },
	{ 2, 2, 5, 5, 0, 0, 1, 4, "FIREBALL", EFFECT_TRANSPARENT },
	{ 0, 0, 5, 5, 2, 666, 0, 2, "FLARE", EFFECT_TRANSPARENT | EFFECT_FADES_AT_END | EFFECT_TURNED_BY_PLACE },
	{ 0, 0, 5, 5, 0, 0, 0, 2, "FLARE", EFFECT_TRANSPARENT | EFFECT_TURNED_BY_PLACE },
	{ 0, 0, 5, 5, 19, 6, 0, 2, "FLARE", EFFECT_TRANSPARENT | EFFECT_GOES | EFFECT_TURNED_BY_PLACE | EFFECT_FADES },
	{ 4, 2, 5, 5, 15, 5, 0, -2, "CHARGE", EFFECT_TRANSPARENT | EFFECT_PULSES | EFFECT_TURNS },
	{ 0, 0, 5, 5, 7, 10, 1, 4, "CHARGING", EFFECT_TRANSPARENT | EFFECT_PULSES | EFFECT_TURNS },
	{ 4, 2, 5, 5, 8, 15, 2, -2, "CHARGE", EFFECT_TRANSPARENT | EFFECT_GOES | EFFECT_TURNS | EFFECT_FADES },
	{ 0, 0, 5, 5, 8, 15, 0, 4, "CHARGING", EFFECT_TRANSPARENT | EFFECT_GOES | EFFECT_TURNS | EFFECT_FADES },
	{ 4, 2, 5, 5, 8, 15, 2, 0, "PLASMA", EFFECT_TRANSPARENT | EFFECT_DIAMOND | EFFECT_GOES | EFFECT_FADES },
	{ 2, 2, 5, 5, 6, 666, 1, 5, "BLSTPLAS", EFFECT_TRANSPARENT | EFFECT_TURNED_BY_PLACE | EFFECT_FADES },
	{ 4, 2, 5, 5, 0, 0, 2, 0, "NUKE", EFFECT_TRANSPARENT | EFFECT_STANDS | EFFECT_GOES | EFFECT_ONCE },
	{ 4, 2, 5, 5, 6, 20, 1, 0, "RINGS", EFFECT_TRANSPARENT | EFFECT_DIAMOND | EFFECT_GOES | EFFECT_FADES },
	{ 0, 0, 5, 5, 0, 0, 1, 8, "FLASH", EFFECT_TRANSPARENT | EFFECT_TURNS },
	{ 1, 4, 5, 5, 0, 0, 0, 0, "ZAP", EFFECT_TRANSPARENT },
	{ 4, 2, 5, 5, 6, 666, 2, 0, "NUFIRE", EFFECT_TRANSPARENT | EFFECT_STANDS | EFFECT_GOES | EFFECT_ONCE | EFFECT_FADES },
	{ 0, 0, 5, 5, 7, 666, 0, 0, "NFLASH", EFFECT_TRANSPARENT | EFFECT_STANDS | EFFECT_FADES },
	{ 2, 2, 5, 10, 0, 0, 0, 0, "JET", EFFECT_TRANSPARENT | EFFECT_HANGS },
	{ 4, 2, 5, 5, 0, 0, 0, 0, "JETPUFF", EFFECT_TRANSPARENT | EFFECT_HANGS | EFFECT_GOES | EFFECT_ONCE },
	{ 4, 2, 5, 25, 0, 0, 0, 0, "STEAM1", EFFECT_TRANSPARENT | EFFECT_HANGS },
	{ 2, 2, 5, 5, 0, 0, 0, 0, "STEAM2", EFFECT_TRANSPARENT | EFFECT_HANGS },
	{ 0, 0, 5, 5, 0, 0, 1, 4, "FIREGLOW", EFFECT_TRANSPARENT | EFFECT_TURNS },
	{ 4, 2, 5, 8, 0, 0, 2, 0, "TRANSP", EFFECT_TRANSPARENT | EFFECT_STANDS | EFFECT_GOES | EFFECT_ONCE },
	{ 4, 2, 5, 5, 0, 0, 0, 0, "CLONE", EFFECT_TRANSPARENT | EFFECT_STANDS },
	{ 4, 2, 5, 5, 0, 0, 0, 0, "FORCE", EFFECT_TRANSPARENT | EFFECT_DIAMOND | EFFECT_GOES | EFFECT_ONCE },
	{ 4, 2, 5, 5, 0, 0, 2, 0, "NUKE2", EFFECT_TRANSPARENT | EFFECT_STANDS | EFFECT_GOES | EFFECT_ONCE },
	{ 0, 0, 10, 5, 25, 5, 0, 2, "FLARE", EFFECT_TRANSPARENT | EFFECT_GOES | EFFECT_FADES },
	{ 4, 4, 5, 5, 0, 0, 1, 0, "EXP_16BW", EFFECT_TRANSPARENT | EFFECT_DIAMOND | EFFECT_GOES | EFFECT_ONCE },
	{ 2, 2, 5, 5, 0, 0, 1, 8, "BLSTPLAS", EFFECT_TRANSPARENT | EFFECT_TURNED_BY_PLACE },
	{ 0, 0, 5, 5, 1, 666, 0, -18, "LITNING", EFFECT_TRANSPARENT | EFFECT_TURNS },
	{ 0, 0, 5, 5, 1, 666, 0, 14, "LITNING", EFFECT_TRANSPARENT | EFFECT_TURNS },
	{ 0, 0, 5, 5, 0, 0, 0, 0, "BUBBLE", EFFECT_TRANSPARENT },
	{ 2, 2, 5, 5, 0, 0, 0, 2, "EYEBOT", EFFECT_TRANSPARENT | EFFECT_TURNS },
	{ 2, 2, 5, 5, 0, 0, 0, 2, "EYEBOSS", EFFECT_TRANSPARENT | EFFECT_TURNS },
	{ 2, 2, 5, 5, 0, 0, 0, 2, "SHEIK", EFFECT_TRANSPARENT | EFFECT_TURNS },
	{ 2, 2, 5, 5, 0, 0, 0, 2, "JELLY", EFFECT_TRANSPARENT | EFFECT_TURNS },
	{ 2, 2, 5, 5, 0, 0, 0, 2, "FISH", EFFECT_TRANSPARENT | EFFECT_TURNS },
	{ 2, 2, 5, 5, 0, 0, 0, 2, "TINY", EFFECT_TRANSPARENT | EFFECT_TURNS },
	{ 0, 0, 5, 5, 0, 0, 0, 0, "SHADOW", EFFECT_DARKENS },
};

long sprite_slots_low_mask = 0;
long sprite_slots_high_mask = 0;
PlayerEntity *emblem_vehicle = 0;	/* the player's vehicle when the emblem was made; with one the emblem stands higher */

MATRIX main_view_matrix;

/* The live sprite record with slot number `index` (1..62), or 0. */
SpriteRecord *sprite_record_live(index)
int index;
{
    int slot = index & 63;

    if (slot == 0 || slot >= 63)
        return 0;
    if (slot - 1 >= 32) {
        if (((1 << (slot - 33)) & sprite_slots_high_mask) != 0)
            return &active_sprite_slots[slot - 1];
        return 0;
    }
    if (((1 << (slot - 1)) & sprite_slots_low_mask) != 0)
        return &active_sprite_slots[slot - 1];
    return 0;
}

/* Set the 10-bit scale field of sprite record `index`; 0 when the record is not live. */
int sprite_record_scale_set(int index, int scale)
{
    SpriteRecord *record = sprite_record_live(index);

    if (record == 0)
        return 0;
    record->state.bits.scale = scale;
    return 1;
}

/* Releases the texture of every sprite record in use, marks all 62 records free and clears the sprite list. */
void sprite_bank_release(void)
{
    int slot;

    for (slot = 0; slot < 62; slot++) {
        if (slot >= 32 ? (1 << (slot - 32)) & sprite_slots_high_mask : (1 << slot) & sprite_slots_low_mask)
            texture_node_release(texture_node_lookup(sprite_effects[active_sprite_slots[slot].type].texture));
    }
    sprite_slots_low_mask = 0;
    sprite_slots_high_mask = 0;
    sprite_list_free();
    emblem_sprite = 0;
}

/* Sets a quad's texture corners to the sprite's current picture: cell (frame_column, frame_row) of its frame grid. */
void quad_texture_corners_set(SpriteRecord *record, POLY_FT4 *primitive)
{
    int u, v;

    u = record->u_offset + record->frame_width * record->frame_column;
    v = record->v_offset + record->frame_height * record->frame_row;
    setUV4(primitive, u, v, u + record->frame_width - 1, v, u, v + record->frame_height - 1,
           u + record->frame_width - 1, v + record->frame_height - 1);
}

/* Set (on) or clear (off) flag bits of sprite record `index`; 0 when the record is not live. */
int sprite_record_flags_set(short on, int index, u_long mask)
{
    SpriteRecord *record = sprite_record_live(index);

    if (record == 0)
        return 0;
    if (on)
        record->flags |= mask;
    else
        record->flags &= ~mask;
    return 1;
}

/* Hides sprite record `index`, or shows it again. */
int sprite_record_hide(int on, int index)
{
    return (short)sprite_record_flags_set((short)on, index, SPRITE_HIDDEN);
}

/* sprite_record_flags_set for the four record numbers packed in `indices`, one per byte; the OR of the results. */
int sprite_records_flags_set(short on, int indices, u_long mask)
{
    short changed;

    changed = sprite_record_flags_set(on, indices & 0xFF, mask);
    changed |= sprite_record_flags_set(on, indices >> 8 & 0xFF, mask);
    changed |= sprite_record_flags_set(on, indices >> 16 & 0xFF, mask);
    changed |= sprite_record_flags_set(on, indices >> 24 & 0xFF, mask);
    return changed;
}

/* Hides the sprite records listed in `indices`, or shows them again. */
int sprite_records_hide(int on, int indices)
{
    return (short)sprite_records_flags_set((short)on, indices, SPRITE_HIDDEN);
}

/* Ends the sprite records listed in `indices`. */
void sprite_records_end(int indices)
{
    sprite_records_flags_set(1, indices, SPRITE_ENDS);
}

/* Ends sprite record `index`. */
void sprite_record_end(int index)
{
    sprite_record_flags_set(1, index, SPRITE_ENDS);
}

/* Places corner `index` (0-3) of a sprite that lies between its four corners (SPRITE_BY_CORNERS) at (x, y, z);
 * 0 for a bad index or no record. */
int sprite_record_corner_place(handle, index, x, y, z)
int handle, index;
short x, y, z;
{
	SpriteRecord *record;
	GameState *game;
	SVECTOR *corner;

	if (index < 0 || index >= 4)
		return 0;
	record = sprite_record_live(handle);
	if (record == 0)
		return 0;
	game = MainGameData;
	corner = &record->corners[index];
	corner->vx = x - game->view_position.vx;
	corner->vy = y - game->view_position.vy;
	corner->vz = z - game->view_position.vz;
	record->flags |= SPRITE_BY_CORNERS;
	return 1;
}

/* Position of sprite record `index`; 0 when the record is not live. */
VECTOR *sprite_record_position(int index)
{
    SpriteRecord *record = sprite_record_live(index);
    VECTOR *position = 0;

    if (record != 0)
        position = (VECTOR *)&record->x;
    return position;
}

/* Places sprite record `index`, which faces the camera from then on; 0 when the record is not live. */
int sprite_record_position_set(int index, VECTOR *position)
{
    SpriteRecord *record = sprite_record_live(index);

    if (record == 0)
        return 0;
    record->x = position->vx;
    record->y = position->vy;
    record->z = position->vz;
    record->flags &= ~SPRITE_BY_CORNERS;
    return 1;
}

/* The size (sprite_effect_rescale) of sprite record `index`; 0 when the record is not live. */
int sprite_effect_size(int index)
{
    SpriteRecord *record = sprite_record_live(index);
    return record ? (short)record->state.word : 0;
}

/* Rescales sprite effect `index` to `scale` times its template's two factors; 0 when the record is not live. */
int sprite_effect_rescale(int index, int scale)
{
    SpriteRecord *record = sprite_record_live(index);

    if (record == 0)
        return 0;
    record->corners[2].pad = sprite_effects[record->type].scale_x * scale;
    record->corners[3].pad = sprite_effects[record->type].scale_y * scale;
    record->state.bits.value = scale;
    return 1;
}

/* Whether sprite record `index` ends or is gone (then 1). */
int sprite_record_ending(int index)
{
    SpriteRecord *record = sprite_record_live(index);
    return record ? record->flags & (SPRITE_ENDS | SPRITE_FREED) : 1;
}

/* Colours the primitive with the sprite's colour faded toward black by rate * count / 128, never below black. */
void primitive_colour_fade(SpriteRecord *record, int rate, int count, POLY_FT4 *primitive)
{
    int value;
    u_char red, green, blue;

    value = record->red - (rate * record->red * count >> 7);
    red = NOT_BELOW_ZERO(value);
    value = record->green - (rate * record->green * count >> 7);
    green = NOT_BELOW_ZERO(value);
    value = record->blue - (rate * record->blue * count >> 7);
    blue = NOT_BELOW_ZERO(value);
    setRGB0(primitive, red, green, blue);
}

/* Gives a quad the sprite's colour. */
void quad_sprite_colour_set(SpriteRecord *record, POLY_FT4 *primitive)
{
    setRGB0(primitive, record->red, record->green, record->blue);
}

/* Sets a sprite's colour. */
void sprite_colour_set(SpriteRecord *record, int red, int green, int blue)
{
    record->red = red;
    record->blue = blue;
    record->green = green;
}

/* Reads the colour of the sprite with this handle; 0 when there is no such sprite. */
short sprite_colour_get_by_handle(int handle, int *red, int *green, int *blue)
{
    SpriteRecord *record = sprite_record_live(handle);

    if (record == 0)
        return 0;
    *red = record->red;
    *green = record->green;
    *blue = record->blue;
    return 1;
}

/* Sets the colour of the sprite with this handle; 0 when there is no such sprite. */
short sprite_colour_set_by_handle(int handle, int red, int green, int blue)
{
    SpriteRecord *record = sprite_record_live(handle);

    if (record == 0)
        return 0;
    sprite_colour_set(record, red, green, blue);
    return 1;
}

/* Marks sprite record bit `bit` live (two 32-bit masks). */
void sprite_record_bit_live(int bit)
{
    if (bit >= 32)
        sprite_slots_high_mask |= 1 << (bit - 32);
    else
        sprite_slots_low_mask |= 1 << bit;
}

/* Freezes sprite record `index`, or lets it go on; 0 when the record is not live. */
int sprite_record_freeze(int index, int on)
{
    SpriteRecord *record = sprite_record_live(index);

    if (record == 0)
        return 0;
    if ((short)on)
        record->flags |= SPRITE_FROZEN;
    else
        record->flags &= ~SPRITE_FROZEN;
    return 1;
}

/* Script native: sprite_record_freeze(arg0, the low half of arg1). */
int gp_sprite_record_freeze(void)
{
    sprite_record_freeze(gp_arg0, (*(short *)&gp_arg1));
    return GP_NEXT;
}

/* Takes the next textured quad from the primitive area with the sprite's texture page and palette;
 * semi-transparent when the effect asks for it. */
POLY_FT4 *sprite_quad_take(SpriteRecord *record, SpriteEffect *effect)
{
    POLY_FT4 *primitive;

    primitive = (POLY_FT4 *)NextPrimitive;
    setPolyFT4(NextPrimitive);
    primitive->tpage = record->corners[0].pad;
    primitive->clut = record->corners[1].pad;
    NextPrimitive += sizeof(POLY_FT4);
    if (effect->flags & (EFFECT_DARKENS | EFFECT_TRANSPARENT))
        SetSemiTrans(primitive, 1);
    return primitive;
}

/* Gives a sprite its texture page, CLUT and frame size once its texture is loaded.  Until then SPRITE_NO_TEXTURE is set;
 * after 61 tries it ends (EFFECT_GOES) or is hidden. */
short effect_texture_bind(SpriteRecord *record, SpriteEffect *effect, u_long *flags)
{
    TextureImage *texture = texture_node_find(effect->texture);
    int columns, rows, pixels;

    if (texture != 0) {
        record->u_offset = (texture->x & 63) * (texture->bits == 4 ? 4 : 2);
        record->v_offset = texture->y & 255;
        record->corners[0].pad = GetTPage(texture->bits != 4, (effect->flags & EFFECT_DARKENS) != 0 ? 2 : 1,
                                 texture->x & ~63, texture->y & 256);
        record->corners[1].pad = GetClut(CLUT_X(texture->clut), CLUT_Y(texture->clut));
        record->frame_column = 0;
        record->frame_row = 0;
        columns = sprite_effects[record->type].width;
        rows = sprite_effects[record->type].height;
        /* a frame's width in texels: the picture's width (twice it for a 4-bit picture) shared by the columns */
        if (columns > 1) {
            pixels = texture->width;
            record->frame_width = texture->bits == 4 ? pixels * 2 / columns : pixels / columns;
        } else {
            pixels = texture->width;
            record->frame_width = texture->bits == 4 ? pixels * 2 : pixels;
        }
        record->frame_height = rows > 1 ? texture->height / rows : texture->height;
        *flags &= ~SPRITE_NO_TEXTURE;
        record->phase_frames = 0;
        return 1;
    }
    *flags |= SPRITE_NO_TEXTURE;
    if (record->phase_frames++ > 60) {
        if ((effect->flags & EFFECT_GOES) != 0)
            *flags |= SPRITE_ENDS;
        else
            *flags |= SPRITE_HIDDEN;
    }
    return 0;
}

/* Start an effect of `type` at `position` in a free sprite record; returns its handle, 0 when none was started. */
int effect_spawn(int type, VECTOR *position, PlayerEntity *owner)
{
    SpriteEffect *effect = &sprite_effects[type];
    int slot;

    for (slot = 0; slot < 62; slot++) {
        if (!(slot >= 32 ? (1 << (slot - 32)) & sprite_slots_high_mask : (1 << slot) & sprite_slots_low_mask)) {
            SpriteRecord *record = &active_sprite_slots[slot];

            record->type = type;
            record->x = position->vx;
            record->y = position->vy;
            record->z = position->vz;
            if (effect->texture == 0)
                return 0;
            record->state.bits.value = 1;
            record->state.bits.scale = 32;
            record->corners[2].pad = effect->scale_x;
            record->corners[3].pad = effect->scale_y;
            record->flags = (effect->flags & (EFFECT_FADES | EFFECT_PULSES)) ? SPRITE_FADES_OUT : 0;
            if (sprite_effects[record->type].height * sprite_effects[record->type].width < 2 && (effect->flags & EFFECT_FADES_AT_END))
                record->flags |= SPRITE_FADES_OUT;
            record->phase_frames = 0;
            record->owner = owner;
            record->state.bits.tag++;
            record->state.bits.tag &= 3;
            sprite_colour_set(record, 128, 128, 128);
            texture_request(effect->texture);
            effect_texture_bind(record, effect, &record->flags);
            sprite_record_bit_live(slot);
            return (slot + 1) | record->state.bits.tag << 6;
        }
    }
    return 0;
}

/* Queue a draw-mode primitive (blend mode 0..3, else 0) into ordering-table slot `row`. */
void effect_draw_mode_add(int mode, int row)
{
    u_long primitive;

    if ((u_long)mode >= 4)
        mode = 0;
    primitive = NextPrimitive;
    NextPrimitive = primitive + sizeof(DR_MODE);
    SetDrawMode((DR_MODE *)primitive, 1, 1, GetTPage(0, mode, 0, 0) & 0xFFFF, 0);
    addPrim(FrameOt + (row >> 1 & 2047), primitive);
}

/* Marks sprite record bit `bit` free. */
void sprite_record_bit_free(int bit)
{
    if (bit >= 32)
        sprite_slots_high_mask &= ~(1 << (bit - 32));
    else
        sprite_slots_low_mask &= ~(1 << bit);
}

/* Takes a sprite node out of the sprite list, lets go of its texture and frees it. */
void sprite_node_free(SpriteNode *node)
{
    SpriteNode *previous;

    texture_node_release(texture_node_lookup(node->name));
    if (sprite_node_list == node) {
        sprite_node_list = node->next;
        heap_free_if_set(node);
    } else {
        for (previous = sprite_node_list; previous != 0; previous = previous->next) {
            if (previous->next == node)
                break;
        }
        if (previous != 0) {
            previous->next = node->next;
            heap_free_if_set(node);
        }
    }
}

/* Draws the sprite list: one textured quad per node that is not hidden, flat or turned about its centre, with its
   picture cell chosen by the node's frame number, linked into the ordering table at the node's depth. */
void sprite_list_draw(void)
{
    SpriteNode *node;
    TextureImage *texture;
    POLY_FT4 *primitive;
    MATRIX matrix;
    SVECTOR angles, corner;
    VECTOR rotated, scale;
    long flag;
    int mode, flags, width, height, cells;
    int pivot_x, pivot_y;
    int cell_column, cell_row, pixels;

    for (node = sprite_node_list; node != 0; node = node->next) {
        if ((node->flags & NODE_HIDDEN) != 0)
            continue;
        texture = texture_node_find(node->name);
        if (texture == 0)
            continue;
        primitive = (POLY_FT4 *)NextPrimitive;
        setPolyFT4(NextPrimitive);
        NextPrimitive += sizeof(POLY_FT4);
        mode = 0;
        if ((node->flags & NODE_BLENDS) != 0) {
            SetSemiTrans(primitive, 1);
            flags = node->flags;
            if ((flags & NODE_BLENDS) != 0) {
                if ((flags & NODE_HALF) == 0) {
                    if ((flags & NODE_ADDS) == 0) {
                        mode = 3;
                        if ((flags & NODE_SUBTRACTS) != 0)
                            mode = 2;
                    } else {
                        mode = 1;
                    }
                }
                if (mode != 0)
                    effect_draw_mode_add(0, node->depth & 2047);
            }
        }
        primitive->tpage = GetTPage(texture->bits != 4, mode, texture->x & ~63, texture->y & 256);
        primitive->clut = GetClut(CLUT_X(texture->clut), CLUT_Y(texture->clut));
        primitive->u0 = (texture->x & 63) * (texture->bits == 4 ? 4 : 2);
        primitive->v0 = texture->y & 255;
        if ((node->flags & NODE_TURNED) == 0) {
            primitive->x0 = node->x;
            primitive->y0 = primitive->y1 = node->y;
            primitive->x1 = node->x + node->width - 1;
            primitive->y2 = node->y + node->height - 1;
            primitive->x2 = node->x;
            primitive->x3 = primitive->x1;
            primitive->y3 = primitive->y2;
        } else {
            pivot_x = node->x + node->half_width;
            pivot_y = node->y + node->half_height;
            PushMatrix();
            angles.vy = 0;
            angles.vx = 0;
            angles.vz = node->angle;
            RotMatrix(&angles, &matrix);
            scale.vy = scale.vx = scale.vz = 4096;
            scale.vx = 8192;	/* twice as wide as high */
            ScaleMatrixL(&matrix, &scale);
            matrix.t[2] = 0;
            matrix.t[1] = 0;
            matrix.t[0] = 0;
            SetRotMatrix(&matrix);
            SetTransMatrix(&matrix);
            corner.vx = -node->half_width;
            corner.vy = -node->half_height;
            RotTrans(&corner, &rotated, &flag);
            primitive->x0 = rotated.vx + pivot_x;
            primitive->y0 = rotated.vy + pivot_y;
            corner.vx = node->width - node->half_width - 1;
            corner.vy = -node->half_height;
            RotTrans(&corner, &rotated, &flag);
            primitive->x1 = rotated.vx + pivot_x;
            primitive->y1 = rotated.vy + pivot_y;
            corner.vx = -node->half_width;
            corner.vy = node->height - node->half_height;
            RotTrans(&corner, &rotated, &flag);
            primitive->x2 = rotated.vx + pivot_x;
            primitive->y2 = rotated.vy + pivot_y;
            corner.vx = node->width - node->half_width;
            corner.vy = node->height - node->half_height;
            RotTrans(&corner, &rotated, &flag);
            primitive->x3 = rotated.vx + pivot_x;
            primitive->y3 = rotated.vy + pivot_y;
            PopMatrix();
        }
        primitive->r0 = node->r;
        primitive->g0 = node->g;
        primitive->b0 = node->b;
        cells = node->rows * node->columns;
        if (cells != 0) {
            if (cells <= node->frame)
                node->frame = 0;
            /* a cell's width in texels: the picture's width (twice it for a 4-bit picture) shared by the columns */
            if (node->columns >= 2) {
                pixels = texture->width;
                width = texture->bits == 4 ? pixels * 2 / node->columns : pixels / node->columns;
            } else {
                pixels = texture->width;
                width = texture->bits == 4 ? pixels * 2 : pixels;
            }
            height = texture->height;
            if (node->rows > 1)
                height = texture->height / node->rows;
            /* the frame's cell in the sheet */
            cell_column = node->frame % node->columns;
            cell_row = node->frame / node->columns;
            primitive->u0 += cell_column * width;
            primitive->v0 += cell_row * height;
            primitive_uv_box(primitive, width, height);	/* the texture box of this cell */
        } else {
            width = node->u_end - node->u_start;
            height = node->v_end - node->v_start;
            if (width == 0) {
                width = texture->width;
                if (texture->bits == 4)
                    width <<= 1;
            }
            if (height == 0)
                height = texture->height;
            primitive->u0 += node->u_start;
            primitive->v0 += node->v_start;
            primitive_uv_box(primitive, width, height);
        }
        addPrim(FrameOt + (node->depth & 2047), primitive);
    }
}

/* Draws the 62 effect sprites: each live record fades in or out, follows its owner or is culled by distance, steps
 * its animation, is darkened with distance and goes into the ordering table, with an optional shadow triangle and
 * one of four quad shapes (the last one wobbles along the cosine curve). */
void sprite_frame_draw(MATRIX *view)
{
	SpriteRecord *record;
	SpriteEffect *effect;
	POLY_FT4 *primitive;
	POLY_FT3 *shadow;
	u_long effect_flags;
	short frozen;
	int slot;
	long depth;
	int scale, width, height;
	int screen_x, screen_y;
	int phase, sine, cosine;
	int columns, rows;
	DVECTOR screen;
	MATRIX matrix;	/* nothing uses it */
	SVECTOR position;
	VECTOR distance;
	u_long flags;
	long scratch;	/* RotTransPers's interpolation, later the wobble mode */
	long flag;

	sprite_list_draw();
	hud_health_tick();
	if (MainGameData->menu_active != 0)
		return;
	PushMatrix();
	for (slot = 0; slot < 62; slot++) {
		if (!(slot >= 32 ? (1 << (slot - 32)) & sprite_slots_high_mask : (1 << slot) & sprite_slots_low_mask))
			continue;
		record = &active_sprite_slots[slot];
		effect = &sprite_effects[record->type];
		flags = record->flags;
		effect_flags = effect->flags;
		if (flags & SPRITE_FREED) {
			if (effect->texture != 0)
				texture_node_release(texture_node_lookup(effect->texture));
			sprite_record_bit_free(slot);
		} else if (flags & SPRITE_ENDS)
			flags |= SPRITE_FREED;
		else if (!(flags & SPRITE_HIDDEN)
		    && (!(flags & SPRITE_NO_TEXTURE) || effect_texture_bind(record, &sprite_effects[record->type], &flags) != 0)) {
			record->phase_frames++;
			primitive = sprite_quad_take(record, effect);
			frozen = flags & (SPRITE_LAST_PICTURE | SPRITE_FROZEN);
			if (!frozen && (flags & SPRITE_FADES_OUT)) {
				primitive_colour_fade(record, effect->fade_rate, record->phase_frames, primitive);
				if (record->phase_frames >= effect->fade_time) {
					if (effect_flags & EFFECT_PULSES)
						flags |= SPRITE_FADES_IN;
					record->phase_frames = 0;
					flags &= ~SPRITE_FADES_OUT;
					if ((effect_flags & (EFFECT_FADES | EFFECT_FADES_AT_END)) && (effect_flags & EFFECT_GOES))
						flags |= SPRITE_ENDS;
				}
			} else if (!frozen && (flags & SPRITE_FADES_IN)) {
				primitive_colour_fade(record, effect->fade_rate, effect->fade_time - record->phase_frames, primitive);
				if (record->phase_frames >= effect->fade_time) {
					record->phase_frames = 0;
					flags |= SPRITE_FADES_OUT;
					flags &= ~SPRITE_FADES_IN;
				}
			} else
				quad_sprite_colour_set(record, primitive);
			if (record->owner == 0 && !(flags & SPRITE_BY_CORNERS)
			    && (ABS(distance.vx = record->x - MainGameData->view_position.vx) > 12000
				|| ABS(distance.vy = record->y - MainGameData->view_position.vy) > 12000
				|| ABS(distance.vz = record->z - MainGameData->view_position.vz) > 12000)) {
				if (effect_flags & EFFECT_GOES)
					flags |= SPRITE_ENDS;
			} else if (record->owner == 0 || record->owner->on_screen != 0) {
				if (record->owner != 0) {
					position.vx = record->x;
					position.vy = record->y;
					position.vz = record->z;
					SetRotMatrix(&record->owner->matrix);
					SetTransMatrix(&record->owner->matrix);
					depth = RotTransPers(&position, (long *)&screen, &scratch, &flag);
				} else if (flags & SPRITE_BY_CORNERS) {
					SetRotMatrix(view);
					SetTransMatrix(view);
					depth = quad_project((POLY_G4 *)primitive, record->corners, 0) >> 2;
				} else {
					SetRotMatrix(view);
					depth = world_to_screen((VECTOR *)&record->x, 0, (long *)&screen);
				}
				rows = sprite_effects[record->type].height;
				columns = sprite_effects[record->type].width;
				if (rows * columns < 2) {
					if ((effect_flags & (EFFECT_ONCE | EFFECT_GOES)) == (EFFECT_ONCE | EFFECT_GOES) && effect->fade_time == 0)
						flags |= SPRITE_ENDS;
				} else if (!frozen
				    && (effect->frame_rate == 0 || MainGameData->frames % effect->frame_rate == 0)
				    && ++record->frame_column >= columns) {
					record->frame_column = 0;
					if (++record->frame_row >= rows) {
						if (effect_flags & EFFECT_ONCE) {
							record->frame_column = columns - 1;
							record->frame_row = rows - 1;
							flags |= SPRITE_LAST_PICTURE;
							if (effect_flags & EFFECT_FADES_AT_END) {
								if (!(flags & SPRITE_FADES_OUT)) {
									flags |= SPRITE_FADES_OUT;
									record->phase_frames = 0;
								}
							} else if (effect_flags & EFFECT_GOES) {
								flags |= SPRITE_ENDS;
								depth = -1;
							}
						} else
							record->frame_row = 0;
					}
				}
				quad_texture_corners_set(record, primitive);
				if (depth + 50 > record->state.bits.scale)
					depth -= record->state.bits.scale;
				else if (depth > 50)
					depth = 50;
				if (depth > 50 && depth < 2000) {
					if (depth > 1488) {
						gte_SetFarColor(0, 0, 0);
						gte_ldrgb(&primitive->r0);
						gte_lddp((depth - 1488) * 8);
						gte_dpcs();
						gte_strgb(&primitive->r0);
						if (!(flags & (SPRITE_FADES_OUT | SPRITE_FADES_IN)))
							flags |= SPRITE_FAR;
					}
					if (effect_flags & EFFECT_DARKENS) {
						shadow = (POLY_FT3 *)NextPrimitive;
						setPolyFT3((POLY_FT3 *)NextPrimitive);
						NextPrimitive += sizeof(POLY_FT3);
						shadow->tpage = GetTPage(0, 1, 0, 0);
						setXY3(shadow, -10, -10, -10, -10, -10, -10);
						SetSemiTrans(shadow, 1);
						addPrim(FrameOt + ((depth >> 1) & 2047), shadow);
					}
					if (flags & SPRITE_BY_CORNERS)
						addPrim(FrameOt + ((depth >> 1) & 2047), primitive);
					else if ((screen_x = screen.vx) < 1000 && (screen_y = screen.vy) < 1000) {
						scale = 245760 / depth;
						width = (scale * record->corners[2].pad >> 12) + 1;
						height = (scale * record->corners[3].pad >> 12) + 1;
						if (effect_flags & EFFECT_HANGS)
							setXY4(primitive, screen_x - width, screen_y, screen_x + width, screen_y, screen_x - width, screen_y + height, screen_x + width, screen_y + height);
						else if (effect_flags & EFFECT_STANDS)
							setXY4(primitive, screen_x - width, screen_y - height, screen_x + width, screen_y - height, screen_x - width, screen_y, screen_x + width, screen_y);
						else if (effect_flags & EFFECT_DIAMOND)
							setXY4(primitive, screen_x - width, screen_y, screen_x, screen_y - height, screen_x, screen_y + height, screen_x + width, screen_y);
						else if ((scratch = effect_flags & (EFFECT_TURNED_BY_PLACE | EFFECT_TURNS)) != 0) {
							if (scratch == EFFECT_TURNED_BY_PLACE) {
								phase = screen_x >> effect->wobble;
								sine = cosines_array[phase & 0xFF];
							} else {
								record->wobble_phase += effect->wobble;
								phase = record->wobble_phase;
								sine = cosines_array[phase & 0xFF];
							}
							cosine = cosines_array[(phase + 64) & 0xFF];
							setXY4(primitive, screen_x - (sine * width >> 7) + 1, screen_y - (cosine * height >> 7),
							       screen_x + (cosine * width >> 7), screen_y - (sine * height >> 7),
							       screen_x - (cosine * width >> 7) + 1, screen_y + (sine * height >> 7),
							       screen_x + (sine * width >> 7), screen_y + (cosine * height >> 7));
						} else
							setXY4(primitive, screen_x - width, screen_y - height, screen_x + width, screen_y - height, screen_x - width, screen_y + height, screen_x + width, screen_y + height);
						addPrim(FrameOt + ((depth >> 1) & 2047), primitive);
					}
				}
			}
		}
		record->flags = flags;
	}
	PopMatrix();
}

/* Script native: sets the colour of the sprite named by arg0 to (arg1, arg2, arg3); the result is 0 when there is none. */
int gp_sprite_colour_set(void)
{
    gp_thread->result = sprite_colour_set_by_handle(gp_arg0, gp_arg1, gp_arg2, gp_arg3);
    return GP_NEXT;
}

/* Script native: reads the colour of the sprite named by the first argument into the variables of the next three,
 * each written as a short or a word as its variable is; the result is 1 if the sprite exists. */
int gp_sprite_colour_get(void)
{
    int red, green, blue;

    gp_thread->result = sprite_colour_get_by_handle(gp_arg0, &red, &green, &blue);
    if (gp_arguments[1].kind == ARGUMENT_SHORT)
        *(short *)gp_arguments[1].address = red;
    else
        *(int *)gp_arguments[1].address = red;
    if (gp_arguments[2].kind == ARGUMENT_SHORT)
        *(short *)gp_arguments[2].address = green;
    else
        *(int *)gp_arguments[2].address = green;
    if (gp_arguments[3].kind == ARGUMENT_SHORT)
        *(short *)gp_arguments[3].address = blue;
    else
        *(int *)gp_arguments[3].address = blue;
    return GP_NEXT;
}

/* Script native: ends the sprite records listed in arg0. */
int gp_sprite_records_end(void)
{
    sprite_records_end(gp_arg0);
    return GP_NEXT;
}

/* Script native: ends sprite record arg0. */
int gp_sprite_record_end(void)
{
    sprite_record_end(gp_arg0);
    return GP_NEXT;
}

/* Script native: hides sprite record arg1, or shows it again (arg0: 0). */
int gp_sprite_record_hide(void)
{
    gp_thread->result = (short)sprite_record_hide((*(short *)&gp_arg0), gp_arg1);
    return GP_NEXT;
}

/* Script native: hides the sprite records listed in arg1, or shows them again (arg0: 0). */
int gp_sprite_records_hide(void)
{
    gp_thread->result = (short)sprite_records_hide((*(short *)&gp_arg0), gp_arg1);
    return GP_NEXT;
}

/* Script native: reads the position of the sprite named by the first argument into the variables of the next three,
 * each written as a short or a word as its variable is; the result is the sprite's position record, 0 if none. */
int gp_sprite_record_position_get(void)
{
    VECTOR *position = sprite_record_position(gp_arg0);
    gp_thread->result = (int)position;
    if (position) {
        if (gp_arguments[1].kind == ARGUMENT_SHORT)
            *(short *)gp_arguments[1].address = position->vx;
        else
            *(int *)gp_arguments[1].address = position->vx;
        if (gp_arguments[2].kind == ARGUMENT_SHORT)
            *(short *)gp_arguments[2].address = position->vy;
        else
            *(int *)gp_arguments[2].address = position->vy;
        if (gp_arguments[3].kind == ARGUMENT_SHORT)
            *(short *)gp_arguments[3].address = position->vz;
        else
            *(int *)gp_arguments[3].address = position->vz;
    }
    return GP_NEXT;
}

/* Script native: moves sprite record arg0 to (arg1, arg2, arg3); the result is 0 when the record is not live. */
int gp_sprite_record_position_set(void)
{
    VECTOR position;
    position.vx = gp_arg1;
    position.vy = gp_arg2;
    position.vz = gp_arg3;
    gp_thread->result = (short)sprite_record_position_set(gp_arg0, &position);
    return GP_NEXT;
}

/* Script native: rescales sprite effect arg0 to arg1 times its template's factors (sprite_effect_rescale). */
int gp_sprite_effect_rescale(void)
{
    gp_thread->result = (short)sprite_effect_rescale(gp_arg0, gp_arg1);
    return GP_NEXT;
}

/* Script native: sets the scale field of sprite record arg0 to arg1. */
int gp_sprite_record_scale_set(void)
{
    gp_thread->result = (short)sprite_record_scale_set(gp_arg0, gp_arg1);
    return GP_NEXT;
}

/* Script native: the size of sprite record arg0 (sprite_effect_size). */
int gp_sprite_effect_size(void)
{
    int value;
    value = sprite_effect_size(gp_arg0);
    gp_thread->result = value;
    return GP_NEXT;
}

/* Script native: whether sprite record arg0 ends or is gone. */
int gp_sprite_record_ending(void)
{
    int flags = (short)sprite_record_ending(gp_arg0);
    gp_thread->result = flags;
    return GP_NEXT;
}

/* Script native: spawn sprite effect arg0 at (arg1, arg2, arg3), owned by the calling object when
 * arg4 is set. */
int gp_effect_spawn(void)
{
    VECTOR position;

    position.vx = gp_arg1;
    position.vy = gp_arg2;
    position.vz = gp_arg3;
    gp_thread->result = effect_spawn(gp_arg0, &position, gp_arg4 ? driven_entity : 0);
    return GP_NEXT;
}

/* Script native: draws the entity's steam jet, textured quads 800 units tall, each wider than the one below it, from script_vectors[0] up to the entity;
   when argument 0 is 0 it dies down from its lower end.  The script thread gets back how many quads it has (15 when the texture is not loaded). */
int gp_steam_effect(void)
{
    PlayerEntity *self = (PlayerEntity *)(gp_self_pointer - 16);
    TextureImage *texture;
    POLY_FT4 *primitive;
    SVECTOR corner[4];
    int sine, cosine;
    int sort, step;
    u_short tpage, clut;
    int u_base, v_base;
    u_long frame_width, frame_height;
    u_long pixels;
    int x, z, bottom, top, length, spread_x, spread_z;
    int phase, depth;
    int offset;

    texture = texture_node_find("STEAM1");
    if (texture == 0) {
        gp_thread->result = 15;
        return GP_NEXT;
    }
    u_base = (texture->x & 63) * (texture->bits == 4 ? 4 : 2);
    v_base = texture->y & 255;
    tpage = GetTPage(texture->bits != 4, 1, texture->x & ~63, texture->y & 256);
    clut = GetClut(CLUT_X(texture->clut), CLUT_Y(texture->clut));
    pixels = texture->width;
    if (texture->bits == 4)
        frame_width = pixels;
    else
        frame_width = pixels >> 1;
    frame_height = texture->height >> 1;
    x = self->position.vx - MainGameData->view_position.vx;
    z = self->position.vz - MainGameData->view_position.vz;
    heading_unit_vector(&sine, &cosine);
    offset = sine * 135 >> 12;
    corner[0].vx = x - offset;
    corner[1].vx = x + offset;
    offset = sine * 100 >> 12;
    corner[2].vx = x - offset;
    corner[3].vx = x + offset;
    offset = cosine * 135 >> 12;
    corner[0].vz = z - offset;
    corner[1].vz = z + offset;
    offset = cosine * 100 >> 12;
    corner[2].vz = z - offset;
    corner[3].vz = z + offset;
    bottom = self->script_vectors[0].vy - MainGameData->view_position.vy - 800;
    spread_x = sine * 35 >> 12;
    spread_z = cosine * 35 >> 12;
    if (gp_arg0 == 0) {
        phase = self->as.steam.pieces_full - self->as.steam.pieces_left;
        bottom -= phase * 800;
    } else {
        phase = 0;
    }
    PushMatrix();
    SetTransMatrix(&main_view_matrix);
    SetRotMatrix(&main_view_matrix);
    top = self->position.vy + (self->height >> 1) - MainGameData->view_position.vy;
    length = bottom - top;
    if (length < 800)
        length = 800;
    step = 80000 / length;
    sort = 0;
    for (; top < bottom + 800; phase++) {
        primitive = (POLY_FT4 *)NextPrimitive;
        setPolyFT4((POLY_FT4 *)NextPrimitive);
        NextPrimitive += sizeof(POLY_FT4);
        setRGB0(primitive, 128, 128, 128);
        primitive->tpage = tpage;
        primitive->clut = clut;
        SetSemiTrans(primitive, 1);
        corner[0].vy = corner[1].vy = bottom < top ? top : bottom;
        corner[2].vy = corner[3].vy = bottom + 800;
        bottom -= 800;
        depth = quad_project((POLY_G4 *)primitive, corner, 0) >> 2;
        if (depth != 0) {
            corner[0].vx -= spread_x;
            corner[1].vx += spread_x;
            corner[2].vx -= spread_x;
            corner[3].vx += spread_x;
            corner[0].vz -= spread_z;
            corner[1].vz += spread_z;
            corner[2].vz -= spread_z;
            corner[3].vz += spread_z;
            primitive->u0 = u_base + frame_width * ((MainGameData->frames + phase) & 1);
            primitive->v0 = v_base + frame_height * (((MainGameData->frames + phase) & 3) >> 1);
            primitive_uv_box(primitive, frame_width, frame_height);
            addPrim(FrameOt + (((depth + sort) >> 1) & 2047), primitive);
            sort += step;
        }
    }
    PopMatrix();
    gp_thread->result = phase;
    return GP_NEXT;
}

/* Makes a sprite node showing the named texture, white, at the head of the sprite list; 0 when there is no memory,
 * the name is too long or the texture cannot be requested. */
SpriteNode *sprite_node_new(char *name)
{
	SpriteNode *node;

	node = heap_allocate_clear(sizeof(SpriteNode), 0, 1);
	if (node == 0)
		return 0;
	if (strlen(name) < sizeof(node->name)) {
		memory_fill(node, 0, sizeof(SpriteNode));
		strcpy(node->name, name);
		if (texture_request(node->name) != 0) {
			node->r = node->g = node->b = 128;
			node->next = sprite_node_list;
			sprite_node_list = node;
			return node;
		}
	}
	heap_free_if_set(node);
	return 0;
}

/* Frees a sprite node, if there is one. */
int sprite_node_free_value(SpriteNode *node)
{
    if (node)
        sprite_node_free(node);
    return 1;
}

/* Frees every node of the sprite list. */
void sprite_list_free(void)
{
    SpriteNode *node = sprite_node_list;
    while (node) {
        sprite_node_free_value(node);
        node = node->next;
    }
}

/* Script native: show (non-zero), update (2) or remove (0) the BLASTO emblem of the heads-up display. */
int gp_blasto_emblem(void)
{
    int mode = gp_arg0;
    SpriteNode *node;
    int y;
    PlayerEntity *player;

    if (MainGameData->lives >= 0) {
        menu_font_select(menu_font.slot, 1, 4096, 1, 1, 1);
        if (mode == 2) {
            text_draw(262, emblem_vehicle ? 189 : 204, "X %d", MainGameData->lives);
        } else if (mode != 0) {
            node = sprite_node_new("BLASTO");
            node->x = 224;
            player = MainGameData->player;
            emblem_sprite = node;
            emblem_vehicle = player->vehicle;
            y = emblem_vehicle ? 185 : 200;
            node->width = 32;
            node->height = 20;
            node->y = y;
            node->flags = NODE_ADDS;
        } else if (emblem_sprite != 0) {
            sprite_node_free_value(emblem_sprite);
            emblem_sprite = 0;
        }
    }
    return GP_NEXT;
}

/* Script native: a new sprite node for the picture named by the first argument's text. */
int gp_sprite_node_new(void)
{
    gp_thread->result = (int)sprite_node_new((char *)getScratchAddr(3));	/* the first argument's text */
    return GP_NEXT;
}

/* Script native: a new sprite node for the VORTEX picture, at depth 1947, turned and added to what is behind it. */
int gp_vortex_sprite_new(void)
{
    SpriteNode *node;
    node = sprite_node_new("VORTEX");
    gp_thread->result = (int)node;
    node->depth = 1947;
    node->flags = NODE_TURNED | NODE_ADDS;
    return GP_NEXT;
}

/* Script native: make sprite node arg0 a square of side arg1 centred on the 512x240 screen, with angle arg2
 * and the packed colour arg3. */
int gp_sprite_square(void)
{
    SpriteNode *node = (SpriteNode *)gp_arg0;
    int size = gp_arg1;
    int angle = gp_arg2;
    CVECTOR colour;

    *(u_long *)&colour = gp_arg3;
    node->angle = angle;
    node->width = node->height = size;
    size >>= 1;
    node->x = 256 - size;
    node->y = 120 - size;
    node->half_width = node->half_height = size;
    node->r = colour.r;
    node->g = colour.g;
    node->b = colour.b;
    return GP_NEXT;
}

/* Script native: frees sprite node arg0. */
int gp_sprite_node_free(void)
{
    sprite_node_free_value((SpriteNode *)gp_arg0);
    return GP_NEXT;
}

/* Script native: a flat quad covering the whole 512x240 screen in the given colour (argument 3 non-zero: semi-transparent). */
int gp_screen_quad(void)
{
    POLY_F4 *primitive = (POLY_F4 *)NextPrimitive;

    setPolyF4(NextPrimitive);
    NextPrimitive += sizeof(POLY_F4);
    primitive->r0 = gp_arg0;
    primitive->g0 = gp_arg1;
    primitive->b0 = gp_arg2;
    if (gp_arg3)
        setSemiTrans(primitive, 1);
    primitive->x0 = primitive->y0 = 0;
    primitive->x1 = 512;
    primitive->y1 = 0;
    primitive->x2 = 0;
    primitive->y2 = 240;
    primitive->x3 = 512;
    primitive->y3 = 240;
    addPrim(FrameOt + 8, primitive);
    return GP_NEXT;
}

/* Bubbles 100 below the level face under an entity (y grows downwards), and grey and bluish smoke on it. */
void surface_bubbles_spawn(PlayerEntity *entity, VECTOR *position, int count)
{
	position->vx = entity->position.vx;
	position->vy = entity->position.vy;
	position->vz = entity->position.vz;
	position->vy = entity->surface_height + 100;
	emitter_colour_set(sprite_spawn(26, position, count, 0), 55, 55, 55);
	position->vy -= 100;
	emitter_colour_set(sprite_spawn(27, position, 4, 0), 30, 30, 30);
	emitter_colour_set(sprite_spawn(27, position, 4, 0), 25, 25, 50);
}

/* What rises from an entity that dies: 2 and 7: smoke, 6: red smoke in one frame, 8: bubbles; nothing for the other kinds. */
void death_effect_emit(PlayerEntity *entity, int kind)
{
    VECTOR position;

    switch (kind) {
    case 8:
        if ((MainGameData->frames & 7) == 0)
            surface_bubbles_spawn(entity, &position, 16);
        break;
    case 2:
    case 7:
        if ((MainGameData->frames & 7) == 0) {
            position.vx = entity->position.vx;
            position.vy = entity->position.vy;
            position.vz = entity->position.vz;
            position.vx += (rand() % 6 - 3) * 70;
            position.vz += (rand() % 6 - 3) * 70;
            sprite_spawn(5, &position, 8, 0);
            sprite_spawn(10, &position, 8, 0);
        }
        break;
    case 6:
        entity->position.vy -= 350;
        emitter_colour_set(sprite_spawn(2, &entity->position, 64, 0), 150, 0, 0);
        entity->position.vy += 350;
        emitter_colour_set(sprite_spawn(2, &entity->position, 64, 0), 150, 0, 0);
        break;
    }
}

/* Lays an entity's plain shadow, the SHADOW effect, on the floor below it, or hides it; spawns it first when it is due (666). */
void shadow_effect_update(PlayerEntity *entity)
{
    int shadow = entity->shadow_effect;
    int reach = entity->shadow_size + (entity->shadow_size >> 1);

    if (shadow == 666) {
        entity->shadow_effect = effect_spawn(39, &entity->position, 0);
        if (entity->shadow_effect == 0)
            entity->shadow_effect = shadow;
        else
            sprite_colour_set_by_handle(entity->shadow_effect, 60, 60, 60);
        return;
    }
    if (shadow != 0) {
        if (entity->shadow_enabled != 0 && entity->hidden == 0) {
            sprite_record_hide(0, shadow);
            sprite_record_corner_place(entity->shadow_effect, 0, (short)(entity->position.vx + reach), (short)entity->bound_y, (short)(entity->position.vz + reach));
            sprite_record_corner_place(entity->shadow_effect, 1, (short)(entity->position.vx + reach), (short)entity->bound_y, (short)(entity->position.vz - reach));
            sprite_record_corner_place(entity->shadow_effect, 2, (short)(entity->position.vx - reach), (short)entity->bound_y, (short)(entity->position.vz + reach));
            sprite_record_corner_place(entity->shadow_effect, 3, (short)(entity->position.vx - reach), (short)entity->bound_y, (short)(entity->position.vz - reach));
            sprite_record_scale_set(entity->shadow_effect, reach >> 3);
        } else {
            sprite_record_hide(1, entity->shadow_effect);
        }
    }
}

int health_bar_timer = 0;
int hud_bars_pinned = 0;

/* Draws a bar of `level` units (up to 20), two mirrored halves of the bar texture over a dimmed copy of themselves.
   Returns 1 when nothing may be drawn now, else 0. */
int hud_bar_draw(int level, int y, int shift, u_char *colour)
{
    TextureImage *texture;
    POLY_FT4 *left, *right, *left_shadow, *right_shadow;
    u_short u_base;
    u_short v_base;
    u_short tpage, clut;
    int x, width, height, shade;

    if (MainGameData->player->flags & ENTITY_UNMARKED)
        return 1;
    if (MainGameData->title_level != 0)
        return 1;
    if (MainGameData->menu_active != 0)
        return 1;
    if (level <= 0)
        return 0;
    if (level > 20)
        level = 20;
    texture = texture_node_find("HEALTH");
    if (texture == 0)
        return 1;
    u_base = (texture->x & 63) * (texture->bits == 4 ? 4 : 2);
    v_base = texture->y & 255;
    tpage = GetTPage(texture->bits != 4, 1, texture->x & ~63, texture->y & 256);
    clut = GetClut(CLUT_X(texture->clut), CLUT_Y(texture->clut));
    width = level * 3;
    x = 191 + (20 - level) * 3;
    height = (texture->height >> shift) - 1;
    left = (POLY_FT4 *)NextPrimitive;
    setPolyFT4((POLY_FT4 *)NextPrimitive);
    NextPrimitive += sizeof(POLY_FT4);
    right = (POLY_FT4 *)NextPrimitive;
    setPolyFT4((POLY_FT4 *)NextPrimitive);
    NextPrimitive += sizeof(POLY_FT4);
    left->tpage = right->tpage = tpage;
    left->clut = right->clut = clut;
    setXYWH(left, x, y, width, height);
    right->u3 = right->u1 = left->u0 = left->u2 = u_base + 60 - width;
    left->u1 = left->u3 = right->u0 = right->u2 = u_base + 60;
    left->v0 = left->v1 = right->v0 = right->v1 = v_base;
    left->v2 = left->v3 = right->v2 = right->v3 = texture->height + v_base - 1;
    setXYWH(right, x + width, y, width, height);
    setRGB0(left, colour[0], colour[1], colour[2]);
    setRGB0(right, colour[0], colour[1], colour[2]);
    SetSemiTrans(left, 1);
    SetSemiTrans(right, 1);
    addPrim(FrameOt, left);
    addPrim(FrameOt, right);
    left_shadow = (POLY_FT4 *)NextPrimitive;
    setPolyFT4((POLY_FT4 *)NextPrimitive);
    NextPrimitive += sizeof(POLY_FT4);
    right_shadow = (POLY_FT4 *)NextPrimitive;
    setPolyFT4((POLY_FT4 *)NextPrimitive);
    NextPrimitive += sizeof(POLY_FT4);
    *left_shadow = *left;
    *right_shadow = *right;
    right_shadow->tpage = left_shadow->tpage =
        GetTPage(texture->bits != 4, 2, texture->x & ~63, texture->y & 256);
    shade = (colour[0] + colour[1] + colour[2]) / 3;
    setRGB0(left_shadow, shade, shade, shade);
    setRGB0(right_shadow, shade, shade, shade);
    setXYWH(left_shadow, x - 1, y + 1, width, height);
    setXYWH(right_shadow, x + width - 1, y + 1, width, height);
    addPrim(FrameOt, left_shadow);
    addPrim(FrameOt, right_shadow);
    return 0;
}

int health_shown = 6000;

/* Draw the health bar: ease the shown health toward the real value, run the fade timer and colour the bar by remaining health. */
void hud_health_tick(void)
{
#define player_health (MainGameData->player->health)
    u_char storage[4];
    u_char *colour = storage;
    int bar, remaining, timer, red, green;

    if (health_shown != player_health)
        health_bar_timer = 70;
    if (player_health < 0)
        player_health = 0;
    if (player_health - health_shown > 100)
        health_shown += 100;
    else
        health_shown = player_health;
    if (MainGameData->menu_active != 0)
        health_bar_timer = 10;
    else if (hud_bars_pinned != 0)
        health_bar_timer = 70;
    else {
        timer = health_bar_timer;
        if (timer == 0 || health_shown == 0)
            return;
        health_bar_timer = timer - 1;
    }
    bar = (health_shown * 10 >> 12) + 1;
    if (bar <= 0)
        return;
    if (health_shown > 6000) {
        colour[0] = 0;
        colour[1] = 100;
        colour[2] = 25;
    } else {
        remaining = 15 - bar;
        if (health_bar_timer + 1 < 10)
            red = (health_bar_timer * 3681 >> 12) * remaining;
        else
            red = remaining * 9;
        colour[0] = red;
        if (health_bar_timer + 1 < 10)
            green = (health_bar_timer * 2863 >> 12) * bar;
        else
            green = bar * 7;
        colour[1] = green;
        colour[2] = green * 2;
    }
    if (bar == 1)
        health_bar_timer = 35;
    if (hud_bar_draw(bar, 206, 0, (u_char *)colour) != 0)
        health_bar_timer = 0;
#undef player_health
}

int meter_last_frame = 0;
int meter_last_value = 0;
int meter_timer = 0;

/* Draw a percentage bar for `value` of `maximum` while its fade timer runs; the bar colour runs from red to green with the percentage. */
void hud_meter_tick(int value, int maximum)
{
    u_char colour[4];
    int percent, bar, fade, inverse, timer;

    if (meter_last_frame != MainGameData->frames - 1 || value != meter_last_value)
        meter_timer = 75;
    timer = meter_timer;
    meter_last_frame = MainGameData->frames;
    meter_last_value = value;
    if (timer == 0 || maximum == 0)
        return;
    if (hud_bars_pinned == 0)
        meter_timer = timer - 1;
    percent = value * 100 / maximum;
    if (percent > 100)
        percent = 100;
    bar = percent * 800 >> 12;
    if (bar == 0 && value != 0)
        bar = 1;
    fade = meter_timer < 10 ? meter_timer * 10 : 100;
    inverse = 100 - percent;
    colour[0] = (u_long)(fade * (inverse * 4800 >> 12)) * 5 >> 9;
    colour[1] = 0;
    colour[2] = (u_long)(fade * (percent * 4800 >> 12)) * 5 >> 9;
    if (hud_bar_draw(bar, 24, 1, (u_char *)colour) != 0)
        meter_timer = 0;
}

/* Script native: steps the first HUD meter toward arg0 out of arg1. */
int gp_hud_meter_tick(void)
{
    hud_meter_tick(gp_arg0, gp_arg1);
    return GP_NEXT;
}

u_char second_meter_colour[4] = { 30, 30, 128, 0 };
int meter2_shown = 0;

/* Moves the second HUD meter towards `value`, at most 100 a frame, and draws it. */
void hud_meter2_tick(int value)
{
	int level;

	if (value - meter2_shown > 100)
		meter2_shown += 100;
	else
		meter2_shown = value;
	level = (meter2_shown * 40 >> 12) + 1;
	if (level > 20)
		level = 20;
	hud_bar_draw(level, 202, 1, second_meter_colour);
}

u_char third_meter_colour[4] = { 100, 100, 66, 0 };
int meter3_shown = 0;

/* As hud_meter2_tick for the third meter, which the player's state can hide. */
void hud_meter3_tick(int value)
{
	GameState *game;
	int level;

	game = MainGameData;
	if (game->player->flags & ENTITY_UNMARKED)
		return;
	if (game->title_level)
		return;
	if (value - meter3_shown > 100)
		meter3_shown += 100;
	else
		meter3_shown = value;
	level = (meter3_shown * 27 >> 12) + 1;
	if (level > 20)
		level = 20;
	hud_bar_draw(level, 202, 1, third_meter_colour);
}

/* Script native: steps the second HUD meter toward the game's second_meter_value. */
int gp_hud_meter2_tick(void)
{
    hud_meter2_tick(MainGameData->second_meter_value);
    return GP_NEXT;
}
