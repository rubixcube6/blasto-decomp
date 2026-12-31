/* tagged_faces.c: groups of tagged faces: the faces of a level or a model that a script drives.  What the scripts can do
   with them: sounds, textures, colours, movement. */
#include <sys/types.h>	/* u_char, u_short, u_long */
#include <libgte.h>	/* MATRIX, SVECTOR, VECTOR, VectorNormal, rsin */
#include <libgpu.h>	/* GetTPage, GetClut */
#include <libetc.h>	/* getScratchAddr, which the arguments of the scripts need */
#include <stdlib.h>	/* abs */
#include <string.h>	/* strcmp, strncpy */
#include "blasto.h"	/* the shared types and declarations */
#include "../engine/gpvm.h"	/* gp_thread, the running script thread in $s7 */
#include "script_natives.h"	/* gp_player_restore */

HandlePool *tagged_faces_pool = 0;
HandlePool *tagged_face_pool = 0;

TaggedFaces *tagged_faces_list = 0;

/* Unfinished, and nothing calls it. */
void tagged_faces_unfinished(void)
{
}

/* The group of faces of an entity's model (or, when entity is 0, of a cell of the level) with this script and number;
   level 0: of any level. */
TaggedFaces *tagged_faces_find(int name, int number, PlayerEntity *entity, LevelNode *level)
{
	TaggedFaces *faces;

	for (faces = tagged_faces_list; faces != 0; faces = faces->next) {
		if (faces->number == number && faces->name == name && faces->entity == entity
		    && (level == faces->level || level == 0))
			return faces;
	}
	return 0;
}

/* Makes the group of tagged faces with this script name (from 1, in the list of its level or its entity's model) and number,
   and starts its script. */
TaggedFaces *tagged_faces_make(int name, int number, VECTOR *place, LevelCell *cell, PlayerEntity *entity, LevelNode *level)
{
	TaggedFaces *faces;
	FoundExport *found;
	char *script = 0;

	faces = handle_pool_allocate(tagged_faces_pool);
	faces->game = MainGameData;
	if (cell != 0)
		script = level->tag_names[name - 1];
	if (entity != 0)
		script = entity->model->tag_names[name - 1];
	found = gp_export_find_typed(script, "TAGGED");
	if (found != 0)
		gp_thread_allocate(&faces->scripts, found->section, found->index, 0, 0);
	faces->number = number;
	faces->name = name;
	if (place != 0)
		faces->position = *place;
	faces->cell = cell;
	faces->entity = entity;
	faces->cell_loaded = 1;
	faces->sounds = 0;
	faces->level = level;
	faces->next = tagged_faces_list;
	if (tagged_faces_list != 0)
		tagged_faces_list->previous = faces;
	tagged_faces_list = faces;
	if (cell != 0) {
		if ((faces->next_sibling = cell->tagged_groups) != 0)
			faces->next_sibling->previous_sibling = faces;
		cell->tagged_groups = faces;
	}
	if (entity != 0) {
		if ((faces->next_sibling = entity->tagged_groups) != 0)
			faces->next_sibling->previous_sibling = faces;
		entity->tagged_groups = faces;
	}
	return faces;
}

/* What wall_face_get gives without a wall. */
static struct {
	LevelFace face;
	int unused[2];
} no_wall;

/* Script native: starts a sound of the group of faces under the tag argument 2; result = its voice, or -1. */
int gp_faces_sound_start(void)
{
	EntitySound *sound = entity_sound_attach(&driven_faces->sounds, gp_arg0, gp_arg1, gp_arg2);

	if (sound != 0)
		gp_thread->result = sound->voice;
	else
		gp_thread->result = -1;
	return GP_NEXT;
}

/* Script native: result = the voice of the group's sound with the tag argument 0, or 0. */
int gp_faces_sound_find(void)
{
	EntitySound *sound = sound_list_find(driven_faces->sounds, gp_arg0);
	int voice = 0;

	if (sound != 0)
		voice = sound->voice;
	gp_thread->result = voice;
	return GP_NEXT;
}

/* Script native: plays the sound argument 1 of the bank argument 0 as it is heard from the point in arguments 2 to 4. */
int gp_sound_play_at(void)
{
	int x = gp_arg2;
	int y = gp_arg3;
	int z = gp_arg4;
	int bank = gp_arg0;
	int sound = gp_arg1;

	sound_pan_at_position(x, y, z, bank, sound);
	sound_volume_at_position(x, y, z, bank, sound);
	sound_play(bank, sound, -2, -2);
	return GP_NEXT;
}

/* Script native: ends the group's sound with the tag argument 0. */
int gp_faces_sound_stop(void)
{
	entity_sound_remove(&driven_faces->sounds, sound_list_find(driven_faces->sounds, gp_arg0));
	return GP_NEXT;
}

/* Script native: the group's sound with the tag argument 0 is heard from the point in arguments 1 to 3. */
int gp_faces_sound_place(void)
{
	EntitySound *sound = sound_list_find(driven_faces->sounds, gp_argument(0));
	int x, y, z;

	if (sound != 0) {
		x = gp_argument(1);
		y = gp_argument(2);
		z = gp_argument(3);
		sound_pan_at_position(x, y, z, sound->bank, sound->voice);
		sound_volume_at_position(x, y, z, sound->bank, sound->voice);
	}
	return GP_NEXT;
}

/* Frees a group of tagged faces: its scripts, sprites, sounds, faces and textures, and its places in the lists. */
void tagged_faces_free(TaggedFaces *faces)
{
	TaggedFace *face, *next;

	sprite_records_end(faces->sprites);
	sprite_records_end(faces->more_sprites);
	gp_owner_end(&faces->scripts);
	if (faces->sounds != 0)
		entity_sounds_stop(&faces->sounds);
	for (face = faces->faces; face != 0; face = next) {
		next = face->next;
		handle_pool_free(tagged_face_pool, face);
	}
	if (faces->cell != 0) {
		if (faces->next_sibling != 0)
			faces->next_sibling->previous_sibling = faces->previous_sibling;
		if (faces->previous_sibling != 0)
			faces->previous_sibling->next_sibling = faces->next_sibling;
		else
			faces->cell->tagged_groups = faces->next_sibling;
	}
	if (faces->entity != 0) {
		if (faces->next_sibling != 0)
			faces->next_sibling->previous_sibling = faces->previous_sibling;
		if (faces->previous_sibling != 0)
			faces->previous_sibling->next_sibling = faces->next_sibling;
		else
			faces->entity->tagged_groups = faces->next_sibling;
	}
	if (faces->next != 0)
		faces->next->previous = faces->previous;
	if (faces->previous != 0)
		faces->previous->next = faces->next;
	else
		tagged_faces_list = faces->next;
	if (faces->textures != 0)
		texture_list_free(faces->textures, entity_texture_pool);
	handle_pool_free(tagged_faces_pool, faces);
}

/* Adds a face to a group, with what it looks like now; cell 0: it is a model's. */
void tagged_face_add(TaggedFaces *group, int type, LevelFace *face, LevelCell *cell)
{
	TaggedFace *tagged = handle_pool_allocate(tagged_face_pool);
	ModelTexture *texture;
	VECTOR unused;	/* nothing uses it */

	tagged->type = type;
	tagged->face = face;
	tagged->tag = face->tag >> 8;
	tagged->group = group;
	tagged->corners[0] = *(SVECTOR *)&face->x0;
	tagged->corners[1] = *(SVECTOR *)&face->x1;
	tagged->corners[2] = *(SVECTOR *)&face->x2;
	if (type == SHAPE_GT3 && group->level != 0) {
		texture = &global_texture_list[group->level->texture_slots[face->texture]];
		tagged->u0 = face->u0 - texture->u;
		tagged->u1 = face->u1 - texture->u;
		tagged->u2 = face->u2 - texture->u;
		tagged->v0 = face->v0 - texture->v;
		tagged->v1 = face->v1 - texture->v;
		tagged->v2 = face->v2 - texture->v;
	}
	tagged->next = group->faces;
	if (tagged->next != 0)
		tagged->next->previous = tagged;
	group->faces = tagged;
	group->face_count++;
	tagged->cell = cell;
	if (cell != 0) {
		tagged->next_in_cell = cell->tagged_faces;
		if (tagged->next_in_cell != 0)
			tagged->next_in_cell->previous_in_cell = tagged;
		cell->tagged_faces = tagged;
		tagged->position.vx = BLOCK_CORNER(group->level->header->origin_x + cell->x * group->level->header->cell_size_x) - group->level->offset.vx;
		tagged->position.vy = -group->level->offset.vy;
		tagged->position.vz = BLOCK_CORNER(group->level->header->origin_z + cell->z * group->level->header->cell_size_z) - group->level->offset.vz;
	} else {
		tagged->position.vx = tagged->position.vy = tagged->position.vz = 0;
	}
}

/* Gives the group of faces the texture `name` (requested, loading it if needed) on its list of named textures; 0 when
   the texture or a list record cannot be had. */
int tagged_faces_texture_add(TaggedFaces *faces, char *name)
{
	EntityTexture *texture;

	if (name != 0) {
		if (texture_request(name) == 0)
			return 0;
		texture = handle_pool_allocate(entity_texture_pool);
		if (texture != 0) {
			strncpy(texture->name, name, 8);
			texture->next = faces->textures;
			faces->textures = texture;
			return 1;
		}
		texture_node_release(texture_node_lookup(name));
	}
	return 0;
}

/* Script native: gives the group of faces the texture named by argument 0; the result is what tagged_faces_texture_add returns. */
int gp_faces_texture_attach(void)
{
	gp_thread->result = tagged_faces_texture_add(driven_faces, gp_argument_text(0));
	return GP_NEXT;
}

/* Frees a tagged face, and its group when that is empty then and nothing else holds it. */
void tagged_face_free(TaggedFace *face)
{
	face->group->face_count--;
	if (face->cell != 0) {
		if (face->next_in_cell != 0)
			face->next_in_cell->previous_in_cell = face->previous_in_cell;
		if (face->previous_in_cell != 0)
			face->previous_in_cell->next_in_cell = face->next_in_cell;
		else
			face->cell->tagged_faces = face->next_in_cell;
		face->cell = 0;
	}
	if (face->group != 0) {
		if (face->next != 0)
			face->next->previous = face->previous;
		if (face->previous != 0)
			face->previous->next = face->next;
		else
			face->group->faces = face->next;
		if (face->group->faces == 0 && face->group->cell == 0 && face->group->entity == 0)
			tagged_faces_free(face->group);
	}
	handle_pool_free(tagged_face_pool, face);
}

/* Moves and scales a face's own texture: `placing` holds the scales of u and v and how far they move, 4096 for the whole
   texture.  With another texture it does nothing yet. */
void tagged_face_texture_place(TaggedFace *face, TextureImage *image, int *placing)
{
	ModelTexture *texture;
	int last_u, last_v, u, v, size_u, size_v;

	if (image == 0) {
		if (face->group->level != 0) {
			texture = &global_texture_list[face->group->level->texture_slots[face->face->texture]];
			if (!(texture->flags & TEXTURE_HAS_PLACE))
				return;
			last_u = texture->width - 1;
			last_v = texture->height - 1;
		} else if (face->group->entity != 0 && face->group->entity->model != 0 && face->group->entity->model->textures != 0) {
			texture = &face->group->entity->model->textures[face->face->texture];
			last_u = texture->width - 1;
			last_v = texture->height - 1;
		} else {
			return;
		}
		u = texture->image.column + placing[2] * texture->image.width / 4096;
		if (texture->image.bits == 4)
			u *= 2;
		v = texture->image.row + placing[3] * texture->image.height / 4096;
		size_u = (texture->image.bits == 4 ? texture->image.width * 2 - 1 : texture->image.width - 1) * placing[0] / 4096;
		size_v = (texture->image.height - 1) * placing[1] / 4096;
		face->face->u0 = u + size_u * face->u0 / last_u;
		face->face->v0 = v + size_v * face->v0 / last_v;
		face->face->u1 = u + size_u * face->u1 / last_u;
		face->face->v1 = v + size_v * face->v1 / last_v;
		face->face->u2 = u + size_u * face->u2 / last_u;
		face->face->v2 = v + size_v * face->v2 / last_v;
		face->face->texture_page = GetTPage(texture->image.bits != 4, 1, texture->image.x & ~63, texture->image.y & ~255);
		face->face->clut = (texture->image.clut & 0xF00) ? GetClut((texture->image.clut >> 8) * 64 + 704, texture->image.clut & 0xFF)
								 : GetClut(768, texture->image.clut);
	}
}

/* Gives the faces of a list with this tag another texture ("": their own), moved and scaled (4096: as it is); returns how
   many there were. */
int tagged_faces_retexture(TaggedFace *faces, int tag, char *name, int move_u, int move_v, int scale_u, int scale_v)
{
	int placing[4];
	TextureImage *texture;
	int count = 0;

	if (strcmp(name, "") == 0)
		texture = 0;
	else
		texture = texture_node_find(name);
	placing[2] = move_u;
	placing[3] = move_v;
	placing[0] = scale_u;
	placing[1] = scale_v;
	for (; faces != 0; faces = faces->next) {
		if (faces->tag == tag && faces->type == SHAPE_GT3) {
			tagged_face_texture_place(faces, texture, placing);
			count++;
		}
	}
	return count;
}

/* Script native: gives the group's faces with the tag of argument 0 the texture named by argument 1; the others are
   tagged_faces_retexture's.  The result is what it returns. */
int gp_faces_texture_set(void)
{
	gp_thread->result = tagged_faces_retexture(driven_faces->faces, gp_arg0, gp_argument_text(1), gp_arg2, gp_arg3, gp_arg4,
	                               gp_arg5);
	return GP_NEXT;
}

/* Colours the faces of a list with this tag. */
void tagged_faces_colour(TaggedFace *faces, int tag, int red, int green, int blue)
{
	for (; faces != 0; faces = faces->next) {
		if (faces->tag == tag) {
			if (faces->type == SHAPE_G3) {
				faces->face->colours[0].r = red;
				faces->face->colours[0].g = green;
				faces->face->colours[0].b = blue;
				faces->face->colours[1].r = red;
				faces->face->colours[1].g = green;
				faces->face->colours[1].b = blue;
				faces->face->colours[2].r = red;
				faces->face->colours[2].g = green;
				faces->face->colours[2].b = blue;
			}
			if (faces->type == SHAPE_GT3) {
				faces->face->colours[0].r = red;
				faces->face->colours[0].g = green;
				faces->face->colours[0].b = blue;
				faces->face->colours[1].r = red;
				faces->face->colours[1].g = green;
				faces->face->colours[1].b = blue;
				faces->face->colours[2].r = red;
				faces->face->colours[2].g = green;
				faces->face->colours[2].b = blue;
			}
		}
	}
}

/* Script native: colours the group's faces that have the tag argument 0. */
int gp_faces_tint(void)
{
	tagged_faces_colour(driven_faces->faces, gp_arg0, gp_arg1, gp_arg2, gp_arg3);
	return GP_NEXT;
}

/* Script native: colours the group's faces with a tag from argument 0 down to 8 below it with the colour in arguments 1 to
   3, halved for each step down. */
int gp_faces_fade(void)
{
	CVECTOR colour;
	TaggedFace *faces;
	int step;

	for (faces = driven_faces->faces; faces != 0; faces = faces->next) {
		if (faces->tag >= gp_argument(0) - 8 && faces->tag <= gp_argument(0)) {
			step = gp_argument(0) - faces->tag;
			colour.r = gp_argument(1) >> step;
			colour.g = gp_argument(2) >> step;
			colour.b = gp_argument(3) >> step;
			if (faces->type == SHAPE_G3) {
				colour.cd = faces->face->colours[0].cd;
				WORD(faces->face->colours[0]) = WORD(colour);
				WORD(faces->face->colours[1]) = WORD(colour);
				WORD(faces->face->colours[2]) = WORD(colour);
			}
			if (faces->type == SHAPE_GT3) {
				colour.cd = faces->face->colours[0].cd;
				WORD(faces->face->colours[0]) = WORD(colour);
				WORD(faces->face->colours[1]) = WORD(colour);
				WORD(faces->face->colours[2]) = WORD(colour);
			}
		}
	}
	return GP_NEXT;
}

/* Script native: the colour of the group's face with the tag argument 0 goes to the variables of arguments 1 to 3; result: -1
   if the face has one, else 0. */
int gp_face_colour_get(void)
{
	CVECTOR colour = {0, 0, 0, 0};
	TaggedFace *face;

	gp_thread->result = 0;
	for (face = driven_faces->faces; face != 0; face = face->next)
		if (face->tag == gp_argument(0)) {
			if (face->type == SHAPE_G3)
				colour = face->face->colours[0];
			if (face->type == SHAPE_GT3)
				colour = face->face->colours[0];
			if (face->type != SHAPE_HIDDEN) {
				gp_thread->result = -1;
				break;
			}
		}
	gp_result_store(1, colour.r)
	gp_result_store(2, colour.g)
	gp_result_store(3, colour.b)
	return GP_NEXT;
}

/* Script native: the middle of all the faces with the wanted tag, into arguments 1, 2 and 3.  The call gives -1,
   or 0 when there is no such face. */
int gp_faces_centre_get(void)
{
	int z = 0, y = 0, x = 0, count = 0, base_z = 0, base_y = 0, base_x = 0;
	int centre_x, centre_y, centre_z;
	TaggedFace *face;

	if (driven_faces->entity) {
		base_x = driven_faces->entity->position.vx;
		base_y = driven_faces->entity->position.vy;
		base_z = driven_faces->entity->position.vz;
	}
	for (face = driven_faces->faces; face; face = face->next) {
		if (face->tag == gp_arg0) {
			centre_x = (face->corners[0].vx + face->corners[1].vx + face->corners[2].vx) / 3;
			centre_y = (face->corners[0].vy + face->corners[1].vy + face->corners[2].vy) / 3;
			centre_z = (face->corners[0].vz + face->corners[1].vz + face->corners[2].vz) / 3;
			x += face->position.vx + centre_x;
			y += face->position.vy + centre_y;
			z += face->position.vz + centre_z;
			count++;
		}
	}
	if (count == 0) {
		gp_thread->result = 0;
		return GP_NEXT;
	}
	gp_result_store(1, base_x + x / count)
	gp_result_store(2, base_y + y / count)
	gp_result_store(3, base_z + z / count)
	gp_thread->result = -1;
	return GP_NEXT;
}

/* Script native: the position of the nth face with the wanted tag, into arguments 2, 3 and 4.  The call gives -1,
   or 0 when there is no such face. */
int gp_face_position_get(void)
{
	int z = 0, y = 0, x = 0, count = 0, base_z = 0, base_y = 0, base_x = 0;
	int centre_x, centre_y, centre_z;
	int skip = gp_arg1;
	TaggedFace *face;

	if (driven_faces->entity) {
		base_x = driven_faces->entity->position.vx;
		base_y = driven_faces->entity->position.vy;
		base_z = driven_faces->entity->position.vz;
	}
	for (face = driven_faces->faces; face; face = face->next) {
		if (face->tag == gp_arg0) {
			if (skip-- == 0) {
				centre_x = (face->corners[0].vx + face->corners[1].vx + face->corners[2].vx) / 3;
				centre_y = (face->corners[0].vy + face->corners[1].vy + face->corners[2].vy) / 3;
				centre_z = (face->corners[0].vz + face->corners[1].vz + face->corners[2].vz) / 3;
				x += face->position.vx + centre_x;
				y += face->position.vy + centre_y;
				z += face->position.vz + centre_z;
				count++;
				break;
			}
		}
	}
	if (count == 0) {
		gp_thread->result = 0;
		return GP_NEXT;
	}
	gp_result_store(2, base_x + x)
	gp_result_store(3, base_y + y)
	gp_result_store(4, base_z + z)
	gp_thread->result = -1;
	return GP_NEXT;
}

/* Script native: rays stop at the group's faces with the tag of argument 0 (argument 1 is not 0) or pass through
   them. */
int gp_faces_passable_set(void)
{
	TaggedFace *face;

	for (face = driven_faces->faces; face != 0; face = face->next) {
		if (face->tag == gp_argument(0)) {
			if (gp_argument(1) != 0)
				face->face->ground &= ~FACE_OPEN;
			else
				face->face->ground |= FACE_OPEN;
		}
	}
	return GP_NEXT;
}

/* Script native: the normal of the group's face with the tag of argument 0 (argument 1: how many of them to skip) goes into the
   variables of arguments 2 to 4; the result is -1 when there is one. */
int gp_face_normal_get(void)
{
	VECTOR normal, unit;
	VECTOR points[3];
	TaggedFace *face;
	int skip = gp_arg1;

	gp_thread->result = 0;
	for (face = driven_faces->faces; face != 0; face = face->next) {
		if (face->tag == gp_arg0 && skip-- == 0) {
			gp_thread->result = -1;
			points[0].vx = points[0].vy = points[0].vz = 0;
			points[1].vx = face->corners[1].vx - face->corners[0].vx;
			points[1].vy = face->corners[1].vy - face->corners[0].vy;
			points[1].vz = face->corners[1].vz - face->corners[0].vz;
			points[2].vx = face->corners[2].vx - face->corners[0].vx;
			points[2].vy = face->corners[2].vy - face->corners[0].vy;
			points[2].vz = face->corners[2].vz - face->corners[0].vz;
			normal.vx = (points[0].vy - points[1].vy) * (points[0].vz + points[1].vz);
			normal.vy = (points[0].vz - points[1].vz) * (points[0].vx + points[1].vx);
			normal.vz = (points[0].vx - points[1].vx) * (points[0].vy + points[1].vy);
			normal.vx += (points[1].vy - points[2].vy) * (points[1].vz + points[2].vz);
			normal.vy += (points[1].vz - points[2].vz) * (points[1].vx + points[2].vx);
			normal.vz += (points[1].vx - points[2].vx) * (points[1].vy + points[2].vy);
			normal.vx += (points[2].vy - points[0].vy) * (points[2].vz + points[0].vz);
			normal.vy += (points[2].vz - points[0].vz) * (points[2].vx + points[0].vx);
			normal.vz += (points[2].vx - points[0].vx) * (points[2].vy + points[0].vy);
			if (normal.vx < -32768 || normal.vx > 32768 || normal.vy < -32768 || normal.vy > 32768
			    || normal.vz < -32768 || normal.vz > 32768) {
				normal.vx >>= 12;
				normal.vy >>= 12;
				normal.vz >>= 12;
			}
			VectorNormal(&normal, &unit);
			unit.vx = -unit.vx;
			unit.vy = -unit.vy;
			unit.vz = -unit.vz;
			gp_result_store(2, unit.vx)
			gp_result_store(3, unit.vy)
			gp_result_store(4, unit.vz)
			break;
		}
	}
	return GP_NEXT;
}

/* Unfinished script native: no script calls it. */
int gp_unfinished_native_549(void)
{
	return GP_NEXT;
}

/* Script native: one of ten rewards or tricks, by argument 0, with a sound. */
int gp_reward_give(void)
{
	entity_3d_sound_apply(MainGameData->player, AMFX, 58);
	switch (gp_argument(0)) {
	case 0:
	case 1:
		gp_spawn_named(MainGameData, "dnpnuke", "GLOBAL", 0);
		break;
	case 2:
		health_boosted = 1;
		gp_spawn_named(MainGameData, "drawman", "GLOBAL", 0);
		gp_player_restore();
		break;
	case 3:
		gp_spawn_named(MainGameData->player, "casper", "OBJ", 0);
		break;
	case 4:
		gp_spawn_named(MainGameData->player, "bighead", "OBJ", 0);
		entity_3d_sound_apply(MainGameData->player, BL01, 31);
		break;
	case 8:
	case 9:
		button_groups_swapped = !button_groups_swapped;
		if (button_groups_swapped)
			dialogue_command(76, MainGameData->player->rotation.vy);
		break;
	case 6:
		driven_faces->level->flags[180] = 1;
		break;
	case 5:
		player_gun_init();
		break;
	case 7:
		laser_grant();
		break;
	}
	return GP_NEXT;
}

/* Unfinished script native: no script calls it. */
int gp_unfinished_native_547(void)
{
	return GP_NEXT;
}

static const VECTOR still = { 0, 0, 0, 0 };

/* Points the entity's velocity at a place, `speed` long.  The script's result is how many frames it takes to get there; at 0 the
   entity stops and is put there. */
void entity_velocity_to_point(VECTOR *point, int speed)
{
	VECTOR way, small, unit;
	int distance = 0;
	int velocity = 0;

	way.vx = point->vx - driven_entity->position.vx;
	way.vy = point->vy - driven_entity->position.vy;
	way.vz = point->vz - driven_entity->position.vz;
	if (way.vx < -32768 || way.vx > 32768 || way.vy < -32768 || way.vy > 32768 || way.vz < -32768 || way.vz > 32768) {
		small.vx = way.vx >> 12;
		small.vy = way.vy >> 12;
		small.vz = way.vz >> 12;
		VectorNormal(&small, &unit);
	} else {
		VectorNormal(&way, &unit);
	}
	driven_entity->velocity.vx = unit.vx * speed >> 12;
	driven_entity->velocity.vy = unit.vy * speed >> 12;
	driven_entity->velocity.vz = unit.vz * speed >> 12;
	small.vx = abs(driven_entity->velocity.vx);
	small.vy = abs(driven_entity->velocity.vy);
	small.vz = abs(driven_entity->velocity.vz);
	if (small.vx >= small.vy && small.vx >= small.vz) {
		distance = way.vx;
		velocity = driven_entity->velocity.vx;
	} else if (small.vy >= small.vx && small.vy >= small.vz) {
		distance = way.vy;
		velocity = driven_entity->velocity.vy;
	} else if (small.vz >= small.vx && small.vz >= small.vy) {
		distance = way.vz;
		velocity = driven_entity->velocity.vz;
	}
	if (velocity != 0)
		gp_thread->result = distance / velocity;
	if (gp_thread->result < 0)
		gp_thread->result = -gp_thread->result;
	if (gp_thread->result == 0) {
		driven_entity->velocity = still;
		driven_entity->position.vx = point->vx;
		driven_entity->position.vy = point->vy;
		driven_entity->position.vz = point->vz;
	}
}

/* Script native: the entity heads for its model's marker number argument 0, with the speed argument 1. */
int gp_model_marker_approach(void)
{
	int marker = gp_argument(0);
	PlayerEntity *entity = driven_entity;
	BloHeader *solid;

	gp_thread->result = 0;
	entity->velocity.vz = 0;
	entity->velocity.vy = 0;
	entity->velocity.vx = 0;
	if (entity->model != 0 && (solid = entity->model->solid) != 0) {
		if (marker >= solid->marker_count)
			error_report("");
		else {
			marker += solid->first_marker;
			entity_velocity_to_point(&entity->level->markers[marker], gp_argument(1));
		}
	}
	return GP_NEXT;
}

/* Script native: the entity's velocity points to the point (arguments 0 to 2), argument 3 long. */
int gp_velocity_to_point(void)
{
	VECTOR point;

	gp_thread->result = 0;
	driven_entity->velocity.vx = driven_entity->velocity.vy = driven_entity->velocity.vz = 0;
	point.vx = gp_arg0;
	point.vy = gp_arg1;
	point.vz = gp_arg2;
	entity_velocity_to_point(&point, gp_arg3);
	return GP_NEXT;
}

/* Unfinished script native: no script calls it. */
int gp_unfinished_native_546(void)
{
	return GP_NEXT;
}

/* Script native: result = the first level's timing pattern number argument 0. */
int gp_timing_pattern_get(void)
{
	gp_thread->result = first_of_levels->saved->timing_patterns[gp_argument(0)];
	return GP_NEXT;
}

/* Script native: the first level's timing pattern number argument 0 becomes argument 1. */
int gp_timing_pattern_set(void)
{
	first_of_levels->saved->timing_patterns[gp_argument(0)] = gp_argument(1);
	return GP_NEXT;
}

/* Moves the corners of a list's faces with this tag to and fro in waves, over the frames: x by up to 128, z by up to 64. */
void tagged_faces_wobble(TaggedFace *face, int tag)
{
	for (; face != 0; face = face->next) {
		if (face->tag == tag) {
			if (face->type == SHAPE_G3) {
				face->face->x0 = face->corners[0].vx + (rsin((face->corners[0].vz + MainGameData->frames) * 128 & 4095) >> 5);
				face->face->x1 = face->corners[1].vx + (rsin((face->corners[1].vz + MainGameData->frames) * 128 & 4095) >> 5);
				face->face->x2 = face->corners[2].vx + (rsin((face->corners[2].vz + MainGameData->frames) * 128 & 4095) >> 5);
				face->face->z0 = face->corners[0].vz + (rsin(((face->corners[0].vx >> 1) + MainGameData->frames) * 64 & 4095) >> 6);
				face->face->z1 = face->corners[1].vz + (rsin(((face->corners[0].vx >> 1) + MainGameData->frames) * 64 & 4095) >> 6);
				face->face->z2 = face->corners[2].vz + (rsin(((face->corners[0].vx >> 1) + MainGameData->frames) * 64 & 4095) >> 6);
			}
			if (face->type == SHAPE_GT3) {
				face->face->x0 = face->corners[0].vx + (rsin((face->corners[0].vz + MainGameData->frames) * 128 & 4095) >> 5);
				face->face->x1 = face->corners[1].vx + (rsin((face->corners[1].vz + MainGameData->frames) * 128 & 4095) >> 5);
				face->face->x2 = face->corners[2].vx + (rsin((face->corners[2].vz + MainGameData->frames) * 128 & 4095) >> 5);
				face->face->z0 = face->corners[0].vz + (rsin(((face->corners[0].vx >> 1) + MainGameData->frames) * 64 & 4095) >> 6);
				face->face->z1 = face->corners[1].vz + (rsin(((face->corners[0].vx >> 1) + MainGameData->frames) * 64 & 4095) >> 6);
				face->face->z2 = face->corners[2].vz + (rsin(((face->corners[0].vx >> 1) + MainGameData->frames) * 64 & 4095) >> 6);
			}
		}
	}
}

/* Unfinished script native; it is not among those the scripts can call. */
int gp_faces_unfinished(void)
{
	return GP_NEXT;
}

/* The wall the entity touches, or a face of GROUND_OPEN when it touches none. */
LevelFace *wall_face_get(PlayerEntity *entity)
{
	no_wall.face.ground = GROUND_OPEN;
	if (entity->contact_flags & TOUCH_GROUND)
		return touched_face_get(entity, TOUCHED_FLOOR);
	return &no_wall.face;
}

/* A conveyor under the player's feet pushes it: the script variables CONDIRX, CONDIRY and CONDIRZ, numbered by the
   lower byte of the face's tag, hold the direction.  In a stream (GROUND_STREAM) the push is weaker and makes splashes. */
void player_conveyor_push(PlayerEntity *entity)
{
	VECTOR push = {0, 0, 0, 0};
	SavedVariable *x, *y, *z;
	int tag;

	entity->water_height_given = 0;
	if (wall_face_get(entity)->ground & FACE_TEXTURE_MOVES) {
		tag = wall_face_get(entity)->tag & 0xFF;
		x = saved_variable_find((VariableName *)"CONDIRX", player_level_number, tag);
		y = saved_variable_find((VariableName *)"CONDIRY", player_level_number, tag);
		z = saved_variable_find((VariableName *)"CONDIRZ", player_level_number, tag);
		if (x != 0 && y != 0 && z != 0) {
			push.vx = x->value;
			push.vy = y->value;
			push.vz = z->value;
			if ((touched_face_get(entity, TOUCHED_FLOOR)->ground & GROUND_KIND) == GROUND_STREAM) {
				if ((MainGameData->frames & 3) == 0)
					gp_thread_arguments_push(gp_spawn_named(entity, "splosh", "OBJ", 0), 3, push.vx / 128, push.vy / 128,
					    push.vz / 128);
				entity->velocity.vx += push.vx / 192;
				entity->velocity.vy += push.vy / 192;
				entity->velocity.vz += push.vz / 192;
			} else {
				entity->velocity.vx += push.vx >> 6;
				entity->velocity.vy += push.vy >> 6;
				entity->velocity.vz += push.vz >> 6;
			}
		}
	}
}

/* Script native: the group's faces with the tag argument 0 glow (argument 1: 0 to 128, the brightest in the middle), flicker
   and wobble. */
int gp_faces_glow(void)
{
	int tag = gp_arg0;
	int phase = gp_arg1;
	int frames;

	if (phase <= 64)
		tagged_faces_colour(driven_faces->faces, tag, phase, phase >> 1, phase >> 2);
	else
		tagged_faces_colour(driven_faces->faces, tag, 128 - phase, (128 - phase) >> 1, (128 - phase) >> 2);
	frames = MainGameData->frames;
	tagged_faces_retexture(driven_faces->faces, tag, "", (frames << 9) & 2048, (frames << 8) & 2048, 4096, 4096);
	tagged_faces_wobble(driven_faces->faces, tag);
	return GP_NEXT;
}

/* Script native: result = 250000.  It is not among those the scripts can call. */
int gp_constant_get(void)
{
	gp_thread->result = 250000;
	return GP_NEXT;
}
