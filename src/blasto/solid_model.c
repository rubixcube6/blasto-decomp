/* solid_model.c: models without joints: loading, freeing and drawing them, and what scripts do to their faces; an entity's
   model in one pose; how an entity moves with what it rides; and the pitch and heading of a direction. */
#include <sys/types.h>	/* u_char & co. */
#include <libetc.h>	/* getScratchAddr */
#include <strings.h>	/* strcpy */
#include "blasto.h"	/* the game's shared types and declarations */
#include "../engine/gte.h"	/* the GTE's commands, and INLINE_C.H's macros that load and store its registers */
#include "../engine/gpvm.h"	/* gp_thread, the running script thread in $s7 */

HandlePool *model_pool = 0;
CVECTOR no_colour = { 0, 0, 0, 0 };	/* of the faces gp_faces_fall_apart leaves alone */

/* Unfinished: every frame calls it between the entities and the sprites, and it draws nothing. */
void solid_models_draw_unfinished(void) {}

/* Frees a model without joints that no entity uses: the textures nothing else shows go out of video memory. */
void solid_model_free(Model *model, LevelNode *level)
{
	BloHeader *solid;
	ModelTexture *own, *texture;
	ModelTextureUse *use;
	int number;

	if (model->users == 0 && model->solid != 0) {
		if (level == 0)
			level = level_with_object_find(model->name);
		if (model->next != 0)
			model->next->previous = model->previous;
		if (model->previous != 0)
			model->previous->next = model->next;
		else
			named_node_list = model->next;
		solid = model->solid;
		own = 0;
		use = (ModelTextureUse *)((u_char *)solid + solid->file_end);
		if (solid->shared_textures == 0)
			own = model->textures;
		if (solid->texture_count != 0)
			for (number = 0; number < solid->texture_count; number++) {
				if (solid->shared_textures == 0)
					texture = &own[use[number].texture];
				else
					texture = &global_texture_list[level->texture_slots[use[number].texture]];
				texture->users--;
				if (texture->users == 0 && texture->flags & TEXTURE_HAS_PLACE) {
					vram_free(texture->image.level, texture->image.cell, texture->image.mask);
					if (solid->shared_textures != 0)
						clut_free_slot(texture->image.clut);
					else
						clut_slot_release(texture->image.clut);
					texture->flags &= ~(TEXTURE_IS_THERE | TEXTURE_HAS_PLACE);
				}
			}
		if (model->textures != 0)
			heap_free_if_set(model->textures);
		heap_free_if_set(model->solid);
		handle_pool_free(model_pool, model);
	}
}

/* Makes a loaded model of a .BLO file in memory, a model without joints: copies the file without its textures, puts the model
   at the front of the list and gives its faces their textures, its own or those of the level with its name. */
Model *blo_instantiate(BloHeader *file, char *name)
{
	BloHeader *header = file;
	Model *model;
	LevelFace *textured;
	ModelTexture *texture;
	u_char *face, *code;
	int kind, count;

	model = handle_pool_allocate(model_pool);
	model->last_use = MainGameData->ticks;
	model->solid = heap_allocate_clear(header->file_size - header->textures_size + header->texture_count * sizeof(ModelTexture), 0, 1);
	memory_copy(model->solid, header, header->file_size - header->textures_size + header->texture_count * sizeof(ModelTexture));
	header = model->solid;
	model->next = named_node_list;
	if (named_node_list != 0)
		named_node_list->previous = model;
	named_node_list = model;
	strcpy(model->name, name);
	model->tag_names = (char (*)[8])((u_char *)header + header->textures_offset);
	model->texture_count = header->texture_count;
	if (header->texture_count != 0) {
		if (!header->shared_textures) {
			model->textures = heap_allocate_array(header->texture_count * sizeof(ModelTexture), 1);
			bof_textures_upload(model->textures, file, header->texture_count, header->file_end, 0);
		} else {
			bof_textures_upload(0, file, header->texture_count, header->file_end, level_with_object_find(name));
		}
	}
	face = (u_char *)header + header->faces_offset;
	for (kind = 0; kind < 20; kind++) {
		model->face_count += header->face_counts[kind];
		for (count = 0; count < header->face_counts[kind]; count++) {
			code = face + solid_face_header_offsets[kind];
			code[3] = model_face_codes[kind] | (code[3] & 0x80 ? SEMI_TRANSPARENT : 0);
			if (kind == SHAPE_GT3) {
				textured = (LevelFace *)face;
				if (header->shared_textures)
					texture = &global_texture_list[level_with_object_find(name)->texture_slots[textured->texture]];
				else
					texture = &model->textures[textured->texture];
				textured->u0 += texture->u;
				textured->v0 += texture->v;
				textured->u1 += texture->u;
				textured->v1 += texture->v;
				textured->u2 += texture->u;
				textured->v2 += texture->v;
				textured->texture_page = texture->texture_page;
				textured->clut = texture->clut;
			}
			face_init(face, 1);
			face += face_sizes[kind];
		}
	}
	return model;
}

/* Draws the faces of an entity's model, as if it were a cell of the level: only the part between its two clip heights when it has them, else
   all of it, faded into the distance's colour. */
void entity_faces_draw(PlayerEntity *entity, MATRIX *unused_place)
{
	LevelCell cell;
	VECTOR place;	/* nothing uses it */
	BloHeader *solid;
	int bar, distance, low, high;

	if (MainGameData->solid_models_drawn != 0 && entity != 0) {
		bar = profiler_begin(255, 0, 255);
		solid = entity->model->solid;
		if (entity->baked_pose != 0)
			solid = entity->baked_pose;
		cell.faces.coloured_count = solid->face_counts[SHAPE_G3];
		cell.faces.coloured_hidden = 0;
		cell.faces.textured_count = solid->face_counts[SHAPE_GT3];
		cell.faces.textured_hidden = 0;
		cell.faces.two_sided_count = solid->face_counts[SHAPE_TWO_SIDED];
		cell.faces.two_sided_hidden = 0;
		cell.data = (BlfCell *)((u_char *)solid + solid->faces_offset - sizeof(BlfCell));
		distance = MainGameData->unused_face_limit;
		MainGameData->unused_face_limit = 250000000;
		model_part.low = low = entity->clip_low;
		model_part.high = high = entity->clip_high;
		if (MainGameData->frames >= 20 && MainGameData->next_level == -1) {
			if (low != high) {
				model_part.low = low - entity->position.vy;
				model_part.high = high - entity->position.vy;
				if (solid->face_counts[SHAPE_GT3] != 0)
					blf_emit_gt3(&cell, 0);
				if (solid->face_counts[SHAPE_G3] != 0)
					blf_emit_g3(&cell, 0);
			} else {
				memory_copy(getScratchAddr(11), &distanceColour, 4);
				if (solid->face_counts[SHAPE_G3] != 0)
					blf_emit_g3_far(&cell, 0, 0, entity->sort_offset);
				if (solid->face_counts[SHAPE_GT3] != 0)
					blf_emit_gt3_far(&cell, 0, 0, entity->sort_offset);
				if (solid->face_counts[SHAPE_TWO_SIDED] != 0)
					blf_emit_two_sided_unfinished(&cell, 0, 0, entity->sort_offset);
			}
		}
		MainGameData->unused_face_limit = distance;
		profiler_end(bar);
	}
}

/* Where the faces of a model without joints start. */
#define model_faces_start(face, model) \
	do { \
		(face) = (char *)(model) + (model)->faces_offset; \
	} while (0)

/* Script native: gives every corner of the entity's three-cornered faces the colour in arguments 0 to 2. With an argument 3
   other than 0 all its faces are drawn half transparent too, and with 2 they keep their colours. */
int gp_model_tint(void)
{
	CVECTOR colour;
	BloHeader *model;
	char *face;
	int kind, count;

	colour.r = gp_arg0;
	colour.g = gp_arg1;
	colour.b = gp_arg2;
	if (driven_entity != 0 && driven_entity->model != 0) {
		model = driven_entity->baked_pose;
		if (model == 0) {
			model = driven_entity->model->solid;
			if (model == 0)
				return GP_NEXT;
		}
		model_faces_start(face, model);
		for (kind = 0; kind < 20; kind++) {
			for (count = model->face_counts[kind]; count > 0; count--, face += face_sizes[kind]) {
				if (scriptArgumentTotal > 3 && gp_arg3 != 0) {
					((ShadedTriangle *)face)->colours[0].cd |= SEMI_TRANSPARENT;
					if (gp_arg3 == 2)
						continue;
				}
				switch (kind) {
				case SHAPE_G3:
					colour.cd = ((ShadedTriangle *)face)->colours[0].cd;
					WORD(((ShadedTriangle *)face)->colours[0]) = WORD(colour);
					WORD(((ShadedTriangle *)face)->colours[1]) = WORD(colour);
					WORD(((ShadedTriangle *)face)->colours[2]) = WORD(colour);
					break;
				case SHAPE_GT3:
					colour.cd = ((ShadedTriangle *)face)->colours[0].cd;
					WORD(((ShadedTriangle *)face)->colours[0]) = WORD(colour);
					WORD(((ShadedTriangle *)face)->colours[1]) = WORD(colour);
					WORD(((ShadedTriangle *)face)->colours[2]) = WORD(colour);
					break;
				}
			}
		}
	}
	return GP_NEXT;
}

/* The next one of a row of numbers that looks random but is the same in each frame. */
static __inline__ int next_random(int number)
{
	int step = (number >> 3) + 6;

	return number + step + 0xF0F0F0F0;
}

/* Script native: moves the corners of the entity's three-cornered faces; result 1 once all lie on the ground (way 1).
   Argument 0 is the way: 0: shakes them, argument 1 is added to their fall; 1: they fall, argument 1 at a time, down to the
   height in argument 2; 2: they fly in the direction of arguments 2 and 3 and grow dark; 3: as 0 and they grow dark. */
int gp_faces_fall_apart(void)
{
	int random = 0x12345678;
	int all_down = 1;
	SVECTOR unused;	/* nothing uses it */
	MATRIX rotation, back;
	SVECTOR direction;
	VECTOR way;
	BloHeader *model;
	char *face;
	SVECTOR *first, *second, *third;
	CVECTOR *first_colour, *second_colour, *third_colour;
	int kind, count, darker;

	if (driven_entity != 0 && driven_entity->model != 0) {
		model = driven_entity->baked_pose;
		if (model == 0) {
			model = driven_entity->model->solid;
			if (model == 0)
				return GP_NEXT;
		}
		model_faces_start(face, model);
		gte_SetFarColor(0, 0, 0);
		darker = gp_arg1 << 2;
		if (gp_arg0 == 2)
			darker = gp_arg1 << 4;
		if (darker < 0)
			darker = 0;
		if (darker > 4096)
			darker = 4096;
		if (gp_arg0 == 2) {
			PushMatrix();
			RotMatrix(&driven_entity->rotation, &rotation);
			back.m[0][0] = rotation.m[0][0];
			back.m[0][1] = rotation.m[1][0];
			back.m[0][2] = rotation.m[2][0];
			back.m[1][0] = rotation.m[0][1];
			back.m[1][1] = rotation.m[1][1];
			back.m[1][2] = rotation.m[2][1];
			back.m[2][0] = rotation.m[0][2];
			back.m[2][1] = rotation.m[1][2];
			back.m[2][2] = rotation.m[2][2];
			back.t[0] = back.t[1] = back.t[2] = 0;
			gte_SetRotMatrix(&back);
			gte_SetTransMatrix(&back);
			direction.vx = gp_arg2;
			direction.vy = 0;
			direction.vz = gp_arg3;
			gte_ldv0(&direction);
			gte_rtv0tr();
			gte_stlvnl(&way);
			PopMatrix();
		}
		for (kind = 0; kind < 20; kind++) {
			for (count = model->face_counts[kind]; count > 0; count--) {
				switch (kind) {
				case SHAPE_G3:
					first = &((ShadedTriangle *)face)->corners[0];
					second = &((ShadedTriangle *)face)->corners[1];
					third = &((ShadedTriangle *)face)->corners[2];
					first_colour = &((ShadedTriangle *)face)->colours[2];
					second_colour = &((ShadedTriangle *)face)->colours[1];
					third_colour = &((ShadedTriangle *)face)->colours[0];
					face += sizeof(ShadedTriangle);
					break;
				case SHAPE_GT3:
					first = &((ShadedTriangle *)face)->corners[0];
					second = &((ShadedTriangle *)face)->corners[1];
					third = &((ShadedTriangle *)face)->corners[2];
					first_colour = &((ShadedTriangle *)face)->colours[2];
					second_colour = &((ShadedTriangle *)face)->colours[1];
					third_colour = &((ShadedTriangle *)face)->colours[0];
					face += sizeof(TexturedTriangle);
					break;
				default:
					first = second = third = 0;
					first_colour = second_colour = third_colour = &no_colour;
					break;
				}
				switch (gp_arg0) {
				case 3:
					gte_ldrgb3(first_colour, second_colour, third_colour);
					gte_lddp(darker);
					gte_dpct();
					gte_strgb3(first_colour, second_colour, third_colour);
					/* and shakes them */
				case 0:
					random = next_random(random);
					first->vx += (random & 255) - 128;
					second->vx += (random & 255) - 128;
					third->vx += (random & 255) - 128;
					random = next_random(random);
					first->vy += (random & 255) - 128 + gp_arg1;
					second->vy += (random & 255) - 128 + gp_arg1;
					third->vy += (random & 255) - 128 + gp_arg1;
					random = next_random(random);
					first->vz += (random & 255) - 128;
					second->vz += (random & 255) - 128;
					third->vz += (random & 255) - 128;
					break;
				case 1:
					random = next_random(random);
					first->vy += (random & 127) + gp_arg1;
					second->vy += (random & 127) + gp_arg1;
					third->vy += (random & 127) + gp_arg1;
					if (first->vy > gp_arg2)
						first->vy = gp_arg2;
					else
						all_down = 0;
					if (second->vy > gp_arg2)
						second->vy = gp_arg2;
					else
						all_down = 0;
					if (third->vy > gp_arg2)
						third->vy = gp_arg2;
					else
						all_down = 0;
					break;
				case 2:
					gte_ldrgb3(first_colour, second_colour, third_colour);
					gte_lddp(darker);
					gte_dpct();
					gte_strgb3(first_colour, second_colour, third_colour);
					first->vx += way.vx;
					second->vx += way.vx;
					third->vx += way.vx;
					first->vz += way.vz;
					second->vz += way.vz;
					third->vz += way.vz;
					random = next_random(random);
					first->vy += (random & 63) - 16 + gp_arg1;
					second->vy += (random & 63) - 16 + gp_arg1;
					third->vy += (random & 63) - 16 + gp_arg1;
					break;
				}
			}
		}
		gp_thread->result = all_down;
	}
	return GP_NEXT;
}

/* Frees the entity's model in one pose: it is drawn by its joints again. */
void baked_pose_free(PlayerEntity *entity)
{
	if (entity->baked_pose != 0)
		heap_free_if_set(entity->baked_pose);
	entity->baked_pose = 0;
	entity->sort_offset = 0;
}

/* Script native: the entity is drawn by its joints again (gp_pose_bake). */
int gp_baked_pose_free(void)
{
	baked_pose_free(driven_entity);
	return GP_NEXT;
}

/* What an entity rides carries it along: how far it moved and turned since the last frame goes into delta; ridden 0: it rides
 * nothing now. */
void rider_delta_add(PlayerEntity *rider, PlayerEntity *ridden, VECTOR *delta)
{
	MATRIX matrix;
	SVECTOR turn;
	VECTOR moved;
	long flag;

	if (rider->ride_frozen != 0)
		ridden = 0;
	if (ridden != 0 && rider->ridden == ridden) {
		delta->vx = ridden->position.vx - rider->ridden_position.vx;
		delta->vy = ridden->position.vy - rider->ridden_position.vy;
		delta->vz = ridden->position.vz - rider->ridden_position.vz;
		turn.vx = ridden->rotation.vx - rider->ridden_rotation.vx;
		turn.vy = ridden->rotation.vy - rider->ridden_rotation.vy;
		turn.vz = ridden->rotation.vz - rider->ridden_rotation.vz;
		rider->rotation.vy = turn.vy + rider->rotation.vy & 4095;
		if (rider == MainGameData->player)
			aim_base_heading = aim_base_heading + turn.vy & 4095;
		RotMatrixYXZ(&turn, &matrix);
		matrix.t[0] = matrix.t[1] = matrix.t[2] = 0;
		PushMatrix();
		SetRotMatrix(&matrix);
		SetTransMatrix(&matrix);
		RotTrans(&rider->ride_offset, &moved, &flag);
		PopMatrix();
		delta->vx += moved.vx - rider->ride_offset.vx;
		delta->vy += moved.vy - rider->ride_offset.vy;
		delta->vz += moved.vz - rider->ride_offset.vz;
		rider->safe_position.vx += moved.vx - rider->ride_offset.vx;
		rider->safe_position.vy += moved.vy - rider->ride_offset.vy;
		rider->safe_position.vz += moved.vz - rider->ride_offset.vz;
	}
	if ((rider->ridden = ridden) != 0) {
		rider->ridden_position = ridden->position;
		rider->ridden_rotation = ridden->rotation;
		rider->ride_offset.vx = rider->position.vx + delta->vx - ridden->position.vx;
		rider->ride_offset.vy = rider->position.vy + delta->vy - ridden->position.vy;
		rider->ride_offset.vz = rider->position.vz + delta->vz - ridden->position.vz;
	}
	if (ridden != 0 && ridden->flags & ENTITY_CARRIES_NOBODY)
		delta->vx = delta->vy = delta->vz = 0;
}

/* Script native: result = a word of the file of the entity's solid model, 0 without one. */
int gp_solid_word_get(void)
{
	if (driven_entity != 0 && driven_entity->model != 0 && driven_entity->model->solid != 0)
		gp_thread->result = driven_entity->model->solid->unused_word;
	else
		gp_thread->result = 0;
	return GP_NEXT;
}

/* The direction a matrix turns this vector to, as a pitch (the size of its y over 4, negative) and a heading. */
void matrix_direction_angles(MATRIX *matrix, short *pitch, short *heading, SVECTOR *direction)
{
	VECTOR turned;
	MATRIX view;
	long flag;
	int size;

	PushMatrix();
	SetRotMatrix(matrix);
	view.t[0] = view.t[1] = view.t[2] = 0;
	SetTransMatrix(&view);
	RotTrans(direction, &turned, &flag);
	PopMatrix();
	if (turned.vy > 0)
		size = turned.vy;
	else
		size = -turned.vy;
	*pitch = -(size >> 2);
	*heading = ratan2(turned.vx, turned.vz);
}

/* A direction vector as a pitch (the size of its normalized y, over 4) and a heading. */
void vector_angles(VECTOR *vector, short *pitch, short *heading)
{
	VECTOR normalized;
	unsigned int size;

	vector_normalize(vector, &normalized);
	if (normalized.vy > 0)
		size = normalized.vy;
	else
		size = -normalized.vy;
	*pitch = size >> 2;
	*heading = ratan2(normalized.vx, normalized.vz);
}

/* The direction of a matrix's z axis (matrix_direction_angles). */
void matrix_forward_angles(MATRIX *matrix, short *pitch, short *heading)
{
	SVECTOR axis = { 0, 0, 4096 };

	matrix_direction_angles(matrix, pitch, heading, &axis);
}

/* The direction of a matrix's y axis. */
void matrix_up_angles(MATRIX *matrix, short *pitch, short *heading)
{
	SVECTOR axis = { 0, 4096, 0 };

	matrix_direction_angles(matrix, pitch, heading, &axis);
}
