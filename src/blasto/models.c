/* models.c: the models: loading and freeing a BOF, its faces' textures and sequences, the pose of its joints and the entity as it
   is drawn. */
#include <string.h>	/* strcmp, strcpy */
#include <sys/types.h>	/* u_char & co. for libgte.h */
#include <libgte.h>	/* RotMatrixYXZ, MulMatrix0, PushMatrix */
#include <gtemac.h>	/* gte_SetRotMatrix, gte_ldv0 and the others: the coprocessor's commands */
#include <libgpu.h>	/* POLY_FT4, POLY_GT4, DR_AREA, LoadImage, GetTPage */
#include <libetc.h>	/* getScratchAddr */
#include "blasto.h"	/* the shared types and declarations */
#include "../engine/gpvm.h"	/* gp_thread, the running script thread in $s7 */
#include "../engine/gte.h"	/* gte_*: the GTE's commands as inline instructions */

void profiler_pump(void);
void mesh_emit_g3_unfinished(PlayerEntity *entity);
void mesh_emit_gt3_unfinished(PlayerEntity *entity);

BofHeader *cur_model;	/* the model at work */
short VertexNumbersCount;	/* how many vertices have been numbered */
int pose_baking = 0;		/* set while entity_pose_bake has the joints of a model placed */

/* The profiler: a bar in a colour of its own for each part of a frame, as long as that part takes.  In the finished game its functions
   are empty; the calls are still there. */
void profiler_frame(void)
{
	profiler_pump();
}

/* Unfinished, and nothing calls it. */
void profiler_unfinished_1(void)
{
}

/* Another one. */
void profiler_unfinished_2(void)
{
}

/* Switches the profiler on or off. */
void profiler_init(int on)
{
}

/* Begins a bar of this colour; its number is what ends it. */
int profiler_begin(int red, int green, int blue)
{
}

/* Ends a bar. */
void profiler_end(int number)
{
}

/* Puts the bars into the picture. */
void profiler_draw(void)
{
}

/* Goes on to the next frame. */
void profiler_pump(void)
{
}

/* A vertex of a joint. */
typedef struct {
	short x, y, z, pad_06;
	unsigned short number;	/* in the order the joints are drawn in */
	char pad_0A[2];
} BofVertex;

#define new_numbers ((u_char *)getScratchAddr(0))	/* the new number of each vertex, by its old one */

/* Numbers the vertices of a joint, those beside it and all below them in the order the joints are drawn in, and leaves each
   one's new number in the scratchpad at its old one. */
void bof_vertices_number(BofJoint *joints, BofJoint *joint)
{
	int *vertices;		/* how many the joint has, then they themselves */
	BofVertex *vertex;
	int count;
	int done;

	do {
		vertices = (int *)((char *)cur_model + cur_model->vertices_offset + joint->vertices_offset);
		count = *vertices++;
		vertex = (BofVertex *)vertices;
		for (done = 0; done < count; done++, vertex++) {
			new_numbers[vertex->number] = VertexNumbersCount;
			vertex->number = VertexNumbersCount++;
		}
		if (joint->first_child != 0)
			bof_vertices_number(joints, &joints[joint->first_child]);
	} while ((joint++)->last != 255);
}

/* The bytes a face of each of the 20 kinds takes in a model, and where in it the word with its colour and its GPU command stands. */
int model_face_record_sizes[20] = { 20, 36, 40, 56, 20, 44, 48, 72, 0, 0, 0, 0, 0, 0, 0, 0, 36, 0, 0, 0 };
int model_face_header_offsets[20] = { 16, 32, 16, 32, 16, 40, 16, 40, 0, 0, 0, 0, 0, 0, 0, 0, 32, 0, 0, 0 };

/* 239 is the last one there is room for */
#define new_number(vertex) (new_numbers[vertex] < 240 ? new_numbers[vertex] : 239)

/* Gives the faces of a jointed model the new numbers of their vertices (bof_vertices_number left them in the scratchpad), and
   the textured ones the place of their texture in video memory. */
void bof_vertex_numbers_apply(Model *model)
{
	char *face;
	int kind, count;

	face = (char *)cur_model + cur_model->faces_offset;
	for (kind = 0; kind < 20; kind++) {
		for (count = 0; count < cur_model->face_counts[kind]; count++) {
			switch (kind) {
			case SHAPE_F3:
				break;
			case SHAPE_G3:
				((ShadedFace *)face)->vertices[0] = new_number(((ShadedFace *)face)->vertices[0]);
				((ShadedFace *)face)->vertices[1] = new_number(((ShadedFace *)face)->vertices[1]);
				((ShadedFace *)face)->vertices[2] = new_number(((ShadedFace *)face)->vertices[2]);
				if (mailbox->cheats & CHEAT_SEE_THROUGH)
					((ShadedFace *)face)->colour.cd |= SEMI_TRANSPARENT;
				break;
			case SHAPE_FT3:
				break;
			case SHAPE_GT3:
				((TexturedFace *)face)->vertices[0] = new_number(((TexturedFace *)face)->vertices[0]);
				((TexturedFace *)face)->vertices[1] = new_number(((TexturedFace *)face)->vertices[1]);
				((TexturedFace *)face)->vertices[2] = new_number(((TexturedFace *)face)->vertices[2]);
				((TexturedFace *)face)->u0 = ((TexturedFace *)face)->corners[0].u + model->textures[((TexturedFace *)face)->texture].u;
				((TexturedFace *)face)->v0 = ((TexturedFace *)face)->corners[0].v + model->textures[((TexturedFace *)face)->texture].v;
				((TexturedFace *)face)->u1 = ((TexturedFace *)face)->corners[1].u + model->textures[((TexturedFace *)face)->texture].u;
				((TexturedFace *)face)->v1 = ((TexturedFace *)face)->corners[1].v + model->textures[((TexturedFace *)face)->texture].v;
				((TexturedFace *)face)->u2 = ((TexturedFace *)face)->corners[2].u + model->textures[((TexturedFace *)face)->texture].u;
				((TexturedFace *)face)->v2 = ((TexturedFace *)face)->corners[2].v + model->textures[((TexturedFace *)face)->texture].v;
				((TexturedFace *)face)->texture_page = model->textures[((TexturedFace *)face)->texture].texture_page;
				((TexturedFace *)face)->clut = model->textures[((TexturedFace *)face)->texture].clut;
				if (mailbox->cheats & CHEAT_SEE_THROUGH)
					((TexturedFace *)face)->colour.cd |= SEMI_TRANSPARENT;
				break;
			case SHAPE_MIRROR:
				((ShadedFace *)face)->vertices[0] = new_number(((ShadedFace *)face)->vertices[0]);
				((ShadedFace *)face)->vertices[1] = new_number(((ShadedFace *)face)->vertices[1]);
				((ShadedFace *)face)->vertices[2] = new_number(((ShadedFace *)face)->vertices[2]);
				((ShadedFace *)face)->colour.cd = model_face_codes[SHAPE_MIRROR];
				if (mailbox->cheats & CHEAT_SEE_THROUGH)
					((ShadedFace *)face)->colour.cd |= SEMI_TRANSPARENT;
				break;
			}
			face += model_face_record_sizes[kind];
		}
	}
}

/* Puts the primitives of a model into the order its joints are drawn in. */
void bof_vertices_in_drawing_order(BofHeader *header, Model *model)
{
	BofJoint *joints;

	cur_model = header;
	VertexNumbersCount = 0;
	joints = (BofJoint *)((char *)header + header->joints_offset);
	bof_vertices_number(joints, joints);
	bof_vertex_numbers_apply(model);
}

/* Puts the textures of a loaded model that are not there yet into video memory; `owner` is 0 for a model with textures of
   its own, else the level whose textures it uses. */
void bof_textures_upload(ModelTexture *textures, void *file, int count, int offset, void *owner)
{
	LevelNode *level = owner;
	ModelTextureUse *records;
	ModelTexture *texture;
	char *pixels;
	int number, columns, place, size;
	RECT rectangle;

	records = (ModelTextureUse *)((char *)file + offset);
	for (number = 0; number < count; number++) {
		if (level != 0)
			texture = &global_texture_list[level->texture_slots[records[number].texture]];
		else
			texture = &textures[records[number].texture];
		if (!(texture->flags & TEXTURE_HAS_PLACE)) {
			texture->flags = texture->flags & ~TEXTURE_HAS_PLACE | TEXTURE_IS_THERE;
			if (level != 0)
				texture->image.clut = clut_allocate_16_colours();
			else
				texture->image.clut = clut_allocate_256_colours();
			texture->image.bits = records[number].bits;
			columns = records[number].width;
			if (vram_allocate(records[number].bits == 4 ? columns >> 1 : columns, records[number].height, &texture->image) == 0) {
				clut_free_slot(texture->image.clut);
				continue;
			}
			texture->texture_page = GetTPage(records[number].bits != 4, 1, texture->image.x & ~63, texture->image.y & ~255);
			texture->clut = GetClut(CLUT_X(texture->image.clut), CLUT_Y(texture->image.clut));
			texture->clut_x = CLUT_X(texture->image.clut);
			texture->clut_y = CLUT_Y(texture->image.clut);
			place = texture->image.x & 63;
			texture->u = records[number].bits == 4 ? place << 2 : place << 1;
			texture->flags |= TEXTURE_HAS_PLACE;
			texture->users = 0;
			texture->v = texture->image.y & 255;
			texture->width = records[number].width;
			texture->height = records[number].height;
			texture->bits = records[number].bits;
			pixels = (char *)(records[number].pixels_offset + (int)&records[number]);
			columns = records[number].width;
			rectangle.w = records[number].bits == 4 ? columns >> 2 : columns >> 1;
			rectangle.h = records[number].height;
			rectangle.x = texture->image.x;
			rectangle.y = texture->image.y;
			LoadImage(&rectangle, (u_long *)pixels);
			rectangle.x = texture->clut_x;
			rectangle.y = texture->clut_y;
			rectangle.w = level != 0 ? 64 : 256;
			rectangle.h = 1;
			size = records[number].width * records[number].height;
			LoadImage(&rectangle, (u_long *)(pixels + (records[number].bits == 4 ? size >> 1 : size)));
		}
		texture->users++;
	}
}

/* Frees a model: its textures in video memory, its file and its record. */
void model_free(Model *model)
{
	ModelTexture *textures;
	int texture;

	if (model->next != 0)
		model->next->previous = model->previous;
	if (model->previous != 0)
		model->previous->next = model->next;
	else
		named_node_list = model->next;
	textures = model->textures;
	if (textures != 0) {
		for (texture = 0; texture < model->texture_count; texture++) {
			if (textures[texture].flags & TEXTURE_HAS_PLACE) {
				vram_free(textures[texture].image.level, textures[texture].image.cell, textures[texture].image.mask);
				clut_free_slot(textures[texture].image.clut);
			}
		}
	}
	if (model->textures != 0)
		heap_free_if_set(model->textures);
	heap_free_if_set(model->jointed);
	handle_pool_free(model_pool, model);
}

/* Makes a loaded model of a .BOF file in memory: copies the file without its textures, which go to video memory, and puts the
   model at the front of the list.  0: the file is of another kind or version, or its name is SHADOW. */
Model *bof_load(BofHeader *file, char *name)
{
	BofHeader *header = file;
	Model *model;
	u_char *face;
	int kind, count;
	char message[100];	/* nothing uses it */

	if (strcmp("SHADOW", name) == 0)
		return 0;
	if (header->version != 0x103)
		return 0;
	if (header->magic != 0xBADCAFE)
		return 0;
	model = handle_pool_allocate(model_pool);
	model->last_use = MainGameData->ticks;
	heap_unused_word = 1;
	model->jointed = heap_allocate_clear(header->file_size - header->textures_end, 0, 1);
	heap_unused_word = 0;
	if (model == 0) {
		heap_free_if_set(model);
		return 0;
	}
	memory_copy(model->jointed, header, header->file_size - header->textures_end);
	header = model->jointed;
	model->joint_count = header->joint_count;
	model->next = named_node_list;
	if (named_node_list != 0)
		named_node_list->previous = model;
	named_node_list = model;
	strcpy(model->name, name);
	model->texture_count = header->texture_count;
	if (header->texture_count != 0) {
		model->textures = heap_allocate_array(header->texture_count * sizeof(ModelTexture), 1);
		bof_textures_upload(model->textures, file, header->texture_count, header->textures_offset, 0);
	}
	face = (u_char *)header + header->faces_offset;
	for (kind = 0; kind < 20; kind++) {
		model->face_count += header->face_counts[kind];
		for (count = 0; count < header->face_counts[kind]; count++) {
			(face + model_face_header_offsets[kind])[3] = model_face_codes[kind];
			face += model_face_record_sizes[kind];
		}
	}
	bof_vertices_in_drawing_order(header, model);
	model->vertex_count = VertexNumbersCount;
	return model;
}

/* Makes every face of a model half transparent or not.  `face` starts as the model itself. */
void model_faces_translucent_set(unsigned char *face, int translucent)
{
	int kind, count;

	if (face != 0) {
		BofHeader *model = (BofHeader *)face;

		face += model->faces_offset;
		for (kind = 0; kind < 20; kind++) {
			for (count = 0; count < model->face_counts[kind]; count++) {
				(face + model_face_header_offsets[kind])[3] = model_face_codes[kind] | (translucent & 1) << 1;
				face += model_face_record_sizes[kind];
			}
		}
	}
}

/* The entity's own copy of its model's shaded faces, their colour moved towards (red, green, blue) by amount / 256.
   The copy is made when there is none yet. */
void *entity_faces_tint(PlayerEntity *entity, int translucent, int red, int green, int blue, int amount)
{
	int kinds[3] = { SHAPE_G3, SHAPE_GT3, SHAPE_MIRROR };
	BofHeader *model;
	ShadedFace *from, *to, *faces;
	int place, count, kind, copied, r, g, b;

	model = entity->model->jointed;
	if (model == 0)
		return 0;
	from = (ShadedFace *)((char *)model + model->faces_offset);
	if (entity->second_model != 0) {
		model = entity->second_model->jointed;
		from = (ShadedFace *)((char *)model + entity->model->jointed->faces_offset);
	}
	copied = 0;
	if (entity->shown_face == 0) {
		faces = heap_allocate_clear((model->face_counts[SHAPE_G3] + model->face_counts[SHAPE_GT3] + model->face_counts[SHAPE_MIRROR]) * sizeof(ShadedFace), 0, 1);
		to = faces;
		entity->shown_face = faces;
	} else {
		faces = entity->shown_face;
		to = faces;
		copied = 1;
	}
	for (place = 0; place < 3; place++) {
		kind = kinds[place];
		for (count = 0; count < model->face_counts[kind]; count++) {
			if (!copied) {
				to->vertices[0] = from->vertices[0];
				to->vertices[1] = from->vertices[1];
				to->vertices[2] = from->vertices[2];
				to->normals[0] = from->normals[0];
				to->normals[1] = from->normals[1];
				to->normals[2] = from->normals[2];
			}
			r = from->colour.r;
			g = from->colour.g;
			b = from->colour.b;
			r += (red - r) * amount >> 8;
			g += (green - g) * amount >> 8;
			b += (blue - b) * amount >> 8;
			to->colour.r = r;
			to->colour.g = g;
			to->colour.b = b;
			to->colour.cd = model_face_codes[SHAPE_MIRROR] | (translucent ? SEMI_TRANSPARENT : 0);
			from = (ShadedFace *)((char *)from + model_face_record_sizes[kind]);
			to++;
		}
	}
	return faces;
}

u_long *model_shadow_faces;
int shadow_place_x;
int model_shadow_y;
#define shadow_corner(number, place, right, front) \
	corners[number].vx = right; \
	corners[number].vy = entity->bound_y - entity->position.vy; \
	corners[number].vz = front; \
	gte_ldv0(&corners[number]); \
	gte_rtps(); \
	gte_stsxy(&place)
#define shadow_quad(first, second, third, fourth, top) \
	quad = (POLY_GT4 *)NextPrimitive; \
	setPolyGT4((POLY_GT4 *)NextPrimitive); \
	NextPrimitive += sizeof(POLY_GT4); \
	setRGB0(quad, 40, 40, 40); \
	setRGB1(quad, 40, 40, 40); \
	setRGB2(quad, 40, 40, 40); \
	setRGB3(quad, 40, 40, 40); \
	setUV4(quad, 0, top, 127, top, 0, top + 63, 127, top + 63); \
	WORD(quad->x0) = (first) + (copy & 1) + ((copy & 1) << 16); \
	WORD(quad->x1) = (second) + (copy & 1) + ((copy & 1) << 16); \
	WORD(quad->x2) = (third) + (copy & 1) + ((copy & 1) << 16); \
	WORD(quad->x3) = (fourth) + (copy & 1) + ((copy & 1) << 16); \
	quad->tpage = GetTPage(2, 2, 512, 384); \
	SetSemiTrans(quad, 1); \
	addPrim(&FrameOt[depth], quad)

/* Draws an entity's shadow: two pictures on the floor under it, the back and the front half, that darken what is behind them.
   They come from the corner of video memory at 512, 384, which is drawn anew each frame before them: made black, then what
   shadow_list collects; after it the drawing goes back to the screen. */
void ground_shadow_draw(PlayerEntity *entity, MATRIX *matrix)
{
	RECT area;
	SVECTOR corners[6];
	MATRIX placed, turned;
	SVECTOR rotation, centre;
	VECTOR unused;	/* nothing uses it */
	/* places on the screen, x and y in one word: the entity's own and the six corners' */
	long middle, front_left, front_right, back_left, back_right, side_left, side_right;
	int depth, copy;
	POLY_FT4 *page;
	POLY_GT4 *quad;
	DR_AREA *clip;
	POLY_F4 *black;

	if (MainGameData->menu_active != 0)
		return;
	model_shadow_faces = 0;
	if (MainGameData->player_shadow_shown == 0) {
		entity->shadow_enabled = 0;
		return;
	}
	entity->shadow_enabled = 0;
	PushMatrix();
	gte_SetRotMatrix(&main_view_matrix);
	gte_SetTransMatrix(&main_view_matrix);
	centre.vx = entity->position.vx - MainGameData->view_position.vx;
	centre.vy = entity->position.vy - MainGameData->view_position.vy;
	centre.vz = entity->position.vz - MainGameData->view_position.vz;
	gte_ldv0(&centre);
	gte_rtps();
	gte_stsxy(&middle);
	shadow_place_x = middle & 0xFFFF;
	gte_stsz(&model_shadow_y);
	depth = model_shadow_y + 100 >> 3 & 2047;
	if (depth < 2)
		depth = 2;
	PopMatrix();
	rotation.vx = rotation.vz = 0;
	rotation.vy = MainGameData->view_rotation.vy;
	RotMatrixYXZ(&rotation, &turned);
	MulMatrix0(&main_view_matrix, &turned, &placed);
	placed.t[0] = matrix->t[0];
	placed.t[1] = matrix->t[1];
	placed.t[2] = matrix->t[2];
	PushMatrix();
	gte_SetRotMatrix(&placed);
	gte_SetTransMatrix(&placed);
	page = (POLY_FT4 *)NextPrimitive;
	setPolyFT4((POLY_FT4 *)NextPrimitive);
	setXY4(page, -5, -5, -5, -5, -5, -5, -5, -5);
	page->tpage = getTPage(0, 1, 0, 0);
	addPrim(&FrameOt[depth], page);
	NextPrimitive += sizeof(POLY_FT4);
	shadow_corner(0, front_left, -700, 400);
	shadow_corner(1, front_right, 700, 400);
	shadow_corner(2, back_left, -700, -400);
	shadow_corner(3, back_right, 700, -400);
	shadow_corner(4, side_left, -700, 0);
	shadow_corner(5, side_right, 700, 0);
	for (copy = 0; copy < 1; copy++) {
		shadow_quad(side_left, side_right, back_left, back_right, 192);
		shadow_quad(front_left, front_right, side_left, side_right, 128);
	}
	clip = (DR_AREA *)NextPrimitive;
	NextPrimitive += sizeof(DR_AREA);
	area.x = 0;
	area.y = draw_frame << 8;
	area.w = 512;
	area.h = 256;
	SetDrawArea(clip, &area);
	addPrim(&FrameOt[depth], clip);
	clip = (DR_AREA *)NextPrimitive;
	NextPrimitive += sizeof(DR_AREA);
	area.x = 512;
	area.y = 384;
	area.w = 128;
	area.h = 128;
	SetDrawArea(clip, &area);
	black = (POLY_F4 *)NextPrimitive;
	setPolyF4((POLY_F4 *)NextPrimitive);
	NextPrimitive += sizeof(POLY_F4);
	setXY4(black, 512, 384 - (draw_frame << 8), 641, 384 - (draw_frame << 8),
	    512, 513 - (draw_frame << 8), 641, 513 - (draw_frame << 8));
	setRGB0(black, 0, 0, 0);
	shadow_place_x = (middle >> 1) - 576;
	model_shadow_y = (model_shadow_y >> 3) - (draw_frame << 8) + 448;
	model_shadow_faces = &entity->shadow_list[draw_frame];
	*model_shadow_faces = 0;
	addPrim(&FrameOt[depth], model_shadow_faces);
	addPrim(&FrameOt[depth], black);
	addPrim(&FrameOt[depth], clip);
	PopMatrix();
}

/* A joint's turn around x in a frame.  A frame has eight bits of each turn and of each place, and the rest in the byte behind them;
   a joint that stays at its place has that itself. */
int joint_turn_x_decode(signed char *turns)
{
	return turns[0] << 4 | ((u_char)turns[3] & 7) << 1;
}

/* Its turn around y. */
int joint_turn_y_decode(signed char *turns)
{
	return turns[1] << 4 | (u_char)turns[3] >> 2 & 14;
}

/* Its turn around z. */
int joint_turn_z_decode(signed char *turns)
{
	return turns[2] << 4 | ((u_char)turns[3] >> 6) << 2;
}

/* A joint's place along x, from the frame or its own. */
int joint_place_x_decode(BofJoint *joint, signed char *frame)
{
	if (!(joint->flags & JOINT_STAYS))
		return frame[4] << (((u_char)frame[7] & 3) + 3);
	return joint->place_x;
}

/* Its place along y. */
int joint_place_y_decode(BofJoint *joint, signed char *frame)
{
	if (!(joint->flags & JOINT_STAYS))
		return frame[5] << (((u_char)frame[7] >> 2 & 7) + 3);
	return joint->place_y;
}

/* Its place along z. */
int joint_place_z_decode(BofJoint *joint, signed char *frame)
{
	if (!(joint->flags & JOINT_STAYS))
		return frame[6] << (((u_char)frame[7] >> 5) + 3);
	return joint->place_z;
}

int eye_beneath_sea;			/* -1: the camera is under the water line, 0: over it */

void *next_triangle_record;
int picture_scrolls;
PlayerEntity *ThisPosedEnt;	/* the entity whose joints are placed */
int PoseFraction;		/* how far it is from the frame shown to the next, of 256 */
int CurrentJointNumber;		/* the number of the next joint, from 1 */
SVECTOR *currentVertexPlace;		/* where entity_pose_bake's next vertex goes */
int water_surface_picture_y;
signed char *CurrentFramePointer;	/* the frame shown */
signed char *nextKeyframePointer;	/* and the next */
SVECTOR *bakedModel;	/* entity_pose_bake's vertices */

/* The three turns of a joint in a frame: eight bits each and two or three more in the fourth byte. */
#define frame_turn_x(frame) ((frame)[0] << 4 | (signed char)((u_char)(frame)[3] & 7) << 1)
#define frame_turn_y(frame) ((frame)[1] << 4 | (signed char)((u_char)(frame)[3] >> 3 & 7) << 1)
#define frame_turn_z(frame) ((frame)[2] << 4 | (signed char)((u_char)(frame)[3] >> 6) << 2)
#define model_frame(number) ((signed char *)entity->model->jointed + cur_model->frames_offset + cur_model->frame_size * (number))
/* the scratchpad: the joint's turn (then its place), its values in the frame shown and in the next, and where the
   vertices go: their places on the screen, their fog and their depths */
#define frame_now (*(signed char **)getScratchAddr(7))
#define frame_next (*(signed char **)getScratchAddr(2))
#define joint_turn ((SVECTOR *)getScratchAddr(0))
#define screen_out (*(u_long **)getScratchAddr(3))
#define fog_out (*(int **)getScratchAddr(4))
#define depth_out (*(int **)getScratchAddr(5))
#define fog_now (*getScratchAddr(6))	/* always 0: gte_stdp is given its value where it wants its place */

/* Places the joints of a model that hang on one parent, and through itself those that hang on them: each one's turn and
   place come from the frame that is shown and the one after it, or for the joints the player aims and looks with from
   the entity.  Without `matrix` the vertices are projected (or, while entity_pose_bake runs, only turned and kept);
   with it only joint `number` is looked for and its place put there.  Returns whether that was found, else the last
   joint. */
int pose_and_project_joints(MATRIX *place, BofJoint *joints, BofJoint *joint, PlayerEntity *entity, MATRIX *matrix, int number)
{
	MATRIX placed, turn, unused;	/* nothing uses unused, still and unused_too */
	SVECTOR still = {0, 0, 0, 0};
	VECTOR unused_too[3], moved, scale;
	char *vertices;		/* how many the joint has, then they themselves (BofVertex) */
	int found = 0;
	int joint_number, count, done;

	for (;;) {
		if (entity->split_joint > 0 && CurrentJointNumber > entity->split_joint - 1) {
			CurrentFramePointer = model_frame(entity->second_frame >> 8);
			if (entity->whole_frames == 0)
				nextKeyframePointer = model_frame(entity->second_next_frame >> 8);
			else
				nextKeyframePointer = CurrentFramePointer;
			PoseFraction = entity->second_frame & 0xFF;
		} else {
			CurrentFramePointer = model_frame(entity->frame >> 8);
			if (entity->whole_frames == 0)
				nextKeyframePointer = model_frame(entity->next_frame >> 8);
			else
				nextKeyframePointer = CurrentFramePointer;
			PoseFraction = entity->frame & 0xFF;
		}
		frame_now = CurrentFramePointer + joint->frame_offset;
		frame_next = nextKeyframePointer + joint->frame_offset;
		if (ThisPosedEnt->aim_joint >= 64 || ThisPosedEnt->look_joint >= 64 || ThisPosedEnt->body_joint >= 64 || ThisPosedEnt->scaled_joint >= 64)
			joint_number = joint->number;
		else
			joint_number = CurrentJointNumber + 1;
		if (joint_number != ThisPosedEnt->aim_joint && joint_number != ThisPosedEnt->look_joint && joint_number != ThisPosedEnt->body_joint) {
			joint_turn->vx = between(frame_turn_x(frame_now), frame_turn_x(frame_next), PoseFraction);
			joint_turn->vy = between(-frame_turn_y(frame_now), -frame_turn_y(frame_next), PoseFraction);
			joint_turn->vz = between(-frame_turn_z(frame_now), -frame_turn_z(frame_next), PoseFraction);
		} else if (joint_number == ThisPosedEnt->aim_joint) {
			joint_turn->vx = ThisPosedEnt->aim_turn_x;
			joint_turn->vy = -ThisPosedEnt->aim_turn_y;
			joint_turn->vz = -ThisPosedEnt->aim_turn_z;
		} else if (joint_number == ThisPosedEnt->look_joint) {
			joint_turn->vx = between(joint_turn_x_decode(frame_now), joint_turn_x_decode(frame_next), PoseFraction);
			joint_turn->vy = -ThisPosedEnt->look_turn.vy - 79;
			joint_turn->vz = between(-joint_turn_z_decode(frame_now), -joint_turn_z_decode(frame_next), PoseFraction);
		} else {
			joint_turn->vx = ThisPosedEnt->body_turn.vx;
			joint_turn->vy = -ThisPosedEnt->body_turn.vy;
			joint_turn->vz = -ThisPosedEnt->body_turn.vz;
		}
		if (CurrentJointNumber == entity->root_joint + 1) {
			joint_turn->vy = 0;
			RotMatrixZYX(joint_turn, &turn);
			if (joint_number == entity->scaled_joint) {
				scale.vx = entity->joint_scale.vx;
				scale.vy = entity->joint_scale.vy;
				scale.vz = entity->joint_scale.vz;
				ScaleMatrix(&turn, &scale);
			}
			joint_turn->vx = 0;
			if (entity->root_height_fixed == 0)
				joint_turn->vy = between(joint_place_y_decode(joint, frame_now), joint_place_y_decode(joint, frame_next), PoseFraction);
			else
				joint_turn->vy = -220;
			joint_turn->vz = 0;
		} else {
			RotMatrixZYX(joint_turn, &turn);
			if (joint_number == entity->scaled_joint) {
				scale.vx = entity->joint_scale.vx;
				scale.vy = entity->joint_scale.vy;
				scale.vz = entity->joint_scale.vz;
				ScaleMatrix(&turn, &scale);
			}
			joint_turn->vx = between(joint_place_x_decode(joint, frame_now), joint_place_x_decode(joint, frame_next), PoseFraction);
			joint_turn->vy = between(joint_place_y_decode(joint, frame_now), joint_place_y_decode(joint, frame_next), PoseFraction);
			joint_turn->vz = between(joint_place_z_decode(joint, frame_now), joint_place_z_decode(joint, frame_next), PoseFraction);
		}
		gte_ldv0(joint_turn);
		gte_rtv0tr();
		gte_stlvnl(placed.t);
		if (entity->second_model != 0 && matrix == 0)
			vertices = (char *)entity->second_model->jointed + entity->second_model->jointed->vertices_offset + joint->vertices_offset;
		else
			vertices = (char *)cur_model + cur_model->vertices_offset + joint->vertices_offset;
		PushMatrix();
		/* placed = place * turn; what else there is to do is done while the coprocessor works */
		gte_SetRotMatrix(place);
		gte_ldclmv(&turn);
		gte_rtir();
		count = *(int *)vertices;
		vertices += 4;
		gte_stclmv(&placed);
		gte_ldclmv(&turn.m[0][1]);
		gte_rtir();
		done = 0;
		gte_stclmv(&placed.m[0][1]);
		gte_ldclmv(&turn.m[0][2]);
		gte_rtir();
		gte_stclmv(&placed.m[0][2]);
		gte_SetRotMatrix(&placed);
		gte_SetTransMatrix(&placed);
		if (matrix == 0) {
			if (CurrentJointNumber == ThisPosedEnt->gun_joint - 1)
				ThisPosedEnt->gun->matrix = placed;
			if (CurrentJointNumber == ThisPosedEnt->vehicle_joint - 1)
				ThisPosedEnt->vehicle->matrix = placed;
			if (pose_baking == 0) {
				fog_now = 0;
				screen_out -= 3;
				fog_out -= 3;
				depth_out -= 3;
				for (; done < count - 2;) {
					gte_ldv3(vertices, vertices + 12, vertices + 24);
					gte_rtpt();
					vertices += 36;
					done += 3;
					if (fog_now != 0)
						fog_out[0] = fog_out[1] = fog_out[2] = fog_now;
					fog_out += 3;
					depth_out += 3;
					screen_out += 3;
					gte_stsxy3(screen_out, screen_out + 1, screen_out + 2);
					gte_stdp(fog_now);
					gte_stsz3(depth_out, depth_out + 1, depth_out + 2);
				}
				if (fog_now != 0) {
					fog_out[0] = fog_out[1] = fog_out[2] = fog_now;
					fog_out += 3;
				}
				screen_out += 3;
				depth_out += 3;
				screen_out--;
				fog_out--;
				depth_out--;
				for (; done < count; done++) {
					gte_ldv0(vertices);
					gte_rtps();
					screen_out++;
					fog_out++;
					depth_out++;
					gte_stsxy(screen_out);
					gte_stdp(fog_out);
					gte_stsz(depth_out);
					vertices += 12;
				}
				screen_out++;
				fog_out++;
				depth_out++;
			}
			if (pose_baking != 0)
				for (done = 0; done < count; done++, vertices += 12) {
					gte_ldv0(vertices);
					gte_rtv0tr();
					gte_stlvnl(&moved);
					currentVertexPlace->vx = moved.vx;
					currentVertexPlace->vy = moved.vy;
					currentVertexPlace->vz = moved.vz;
					currentVertexPlace++;
				}
		}
		CurrentJointNumber++;
		if (matrix != 0 && (found = CurrentJointNumber == number))
			*matrix = placed;
		if (found == 0 && joint->first_child != 0 && pose_and_project_joints(&placed, joints, joints + joint->first_child, entity, matrix, number))
			found = matrix != 0;
		PopMatrix();
		if (found != 0 || joint->last == 255)
			break;
		joint++;
	}
	return matrix != 0 ? found : (int)joint;
}

/* Unfinished: drawing the gouraud faces of a model another way, while GameState.jointed_faces_drawn is 0. */
void mesh_emit_g3_unfinished(PlayerEntity *entity)
{
}

/* The same for the textured faces. */
void mesh_emit_gt3_unfinished(PlayerEntity *entity)
{
}

/* Unfinished, and nothing calls it, nor the next three. */
void pose_drawing_unfinished_1(void)
{
}

/* Another one. */
void pose_drawing_unfinished_2(void)
{
}

/* Another one. */
void pose_drawing_unfinished_3(void)
{
}

/* Another one. */
void pose_drawing_unfinished_4(void)
{
}

/* Where a joint of an entity's model (from 1; 0: the entity itself) is in the world; 0 when its model has no joints. */
int entity_joint_matrix(PlayerEntity *entity, MATRIX *matrix, int joint)
{
	BofHeader *header = entity->model->jointed;
	BofJoint *joints;
	MATRIX place;
	int result;
	int turn;

	if (entity->model == 0)
		return 0;
	cur_model = header;
	CurrentJointNumber = 1;
	ThisPosedEnt = entity;
	joints = (BofJoint *)((char *)header + header->joints_offset);
	PushMatrix();
	if (joint <= 0) {
		if (entity == MainGameData->player) {
			turn = entity->rotation.vy;
			entity->rotation.vy = player_body_turn;
			RotMatrixYXZ(&entity->rotation, matrix);
			entity->rotation.vy = turn;
		} else
			RotMatrixYXZ(&entity->rotation, matrix);
		matrix->t[0] = entity->position.vx;
		matrix->t[1] = entity->position.vy;
		matrix->t[2] = entity->position.vz;
		PopMatrix();
		return 1;
	}
	RotMatrixYXZ(&entity->rotation, &place);
	place.t[0] = entity->position.vx;
	place.t[1] = entity->position.vy;
	place.t[2] = entity->position.vz;
	gte_SetRotMatrix(&place);
	gte_SetTransMatrix(&place);
	result = pose_and_project_joints(&place, joints, joints, entity, matrix, joint);
	PopMatrix();
	return result;
}

/* Draws an entity whose model has joints: finds how high the picture is cut off (a water line), projects the joints, then
   draws the shadow and the faces. */
void entity_pose_draw(PlayerEntity *entity, MATRIX *place)
{
	BofHeader *model = entity->model->jointed;
	BofJoint *joints;
	MATRIX turn, turned, unused;	/* nothing uses unused */
	SVECTOR line;
	DVECTOR screen;
	int count;

	model_timing_num = profiler_begin(200, 0, 0);
	picture_scrolls = (u_char)entity->first_shift_u | (u_char)entity->first_shift_v << 8 | (u_char)entity->second_shift_u << 16 | (u_char)entity->second_shift_v << 24;
	if (entity->water_height_given != 0)
		water_surface_picture_y = entity->water_height;
	if (entity->water_height_given == 0 && (MainGameData->camera_above_water == 0 || !(entity->behaviour & ACT_SWIM)
	    || (water_surface_picture_y = entity->surface_height) > 100000)) {
		water_surface_picture_y = 100000;
		eye_beneath_sea = 0;
	} else {
		PushMatrix();
		gte_SetRotMatrix(&main_view_matrix);
		gte_SetTransMatrix(&main_view_matrix);
		line.vx = entity->position.vx - MainGameData->view_position.vx;
		line.vy = water_surface_picture_y - MainGameData->view_position.vy;
		line.vz = entity->position.vz - MainGameData->view_position.vz;
		if (line.vy < 0)
			eye_beneath_sea = -1;
		else
			eye_beneath_sea = 0;
		gte_ldv0(&line);
		gte_rtps();
		gte_stsxy(&screen);
		water_surface_picture_y = screen.vy;
		PopMatrix();
	}
	if (MainGameData->entities_drawn == 0) {
		profiler_end(model_timing_num);
		return;
	}
	CurrentJointNumber = 1;
	ThisPosedEnt = entity;
	screen_out = getScratchAddr(16);
	fog_out = vertex_fog;
	depth_out = vertex_depths;
	cur_model = entity->model->jointed;
	joints = (BofJoint *)((char *)model + cur_model->joints_offset);
	PushMatrix();
	pose_and_project_joints(place, joints, joints, entity, 0, 0);
	PopMatrix();
	profiler_end(model_timing_num);
	model_shadow_faces = 0;
	if ((entity == MainGameData->player && entity->companion == 0) || entity == MainGameData->player->companion) {
		if (MainGameData->player->companion != 0)
			MainGameData->player->companion->bound_y = MainGameData->player->bound_y;
		ground_shadow_draw(entity, place);
	}
	shadow_profile_number = profiler_begin(100, 100, 0);
	if (entity->second_model != 0) {
		next_triangle_record = (char *)entity->second_model->jointed + entity->model->jointed->faces_offset;
		cur_model = entity->second_model->jointed;
	} else
		next_triangle_record = (char *)entity->model->jointed + entity->model->jointed->faces_offset;
	if (entity->other_faces != 0)
		next_triangle_record = entity->other_faces;
	if (entity->face_shown == 0) {
		if (MainGameData->jointed_faces_drawn != 0) {
			if (cur_model->face_counts[SHAPE_G3] != 0)
				mesh_emit_g3(entity, -1);
			if (cur_model->face_counts[SHAPE_GT3] != 0)
				mesh_emit_gt3(entity, -1);
		} else {
			if (cur_model->face_counts[SHAPE_G3] != 0)
				mesh_emit_g3_unfinished(entity);
			if (cur_model->face_counts[SHAPE_GT3] != 0)
				mesh_emit_gt3_unfinished(entity);
		}
		if (cur_model->face_counts[SHAPE_MIRROR] != 0) {
			PushMatrix();
			turn.t[0] = turn.t[1] = turn.t[2] = 0;
			RotMatrixYXZ(&entity->rotation, &turn);
			MulMatrix0(&turn, &main_view_matrix, &turned);
			MulMatrix0(&turned, &main_view_matrix, &turn);
			gte_SetRotMatrix(&turn);
			gte_SetTransMatrix(&turn);
			/* A slip: the count is left out.  What stands in its place is negative, so all the faces are drawn. */
			draw_env_mapped(entity);
			PopMatrix();
		}
	} else {
		PushMatrix();
		turn.t[0] = turn.t[1] = turn.t[2] = 0;
		RotMatrixYXZ(&entity->rotation, &turn);
		MulMatrix0(&turn, &main_view_matrix, &turned);
		MulMatrix0(&turned, &main_view_matrix, &turn);
		gte_SetRotMatrix(&turn);
		gte_SetTransMatrix(&turn);
		next_triangle_record = entity->shown_face;
		count = cur_model->face_counts[SHAPE_GT3] + cur_model->face_counts[SHAPE_G3] + cur_model->face_counts[SHAPE_MIRROR];
		if (count != 0)
			draw_env_mapped(entity, count);
		PopMatrix();
	}
	profiler_end(shadow_profile_number);
}

/* Gives an entity a model without joints that has the faces of its jointed one as they are in its pose now, so that what
   works on such models (gp_faces_fall_apart, entity_faces_draw) can work on it. */
void entity_pose_bake(PlayerEntity *entity, int unused)
{
	BofHeader *header = entity->model->jointed;
	MATRIX place;
	SVECTOR still = {0, 0, 0, 0};
	int kinds[] = { SHAPE_G3, SHAPE_MIRROR, SHAPE_GT3, 0 };
	BofJoint *joints;
	BloHeader *solid;
	char *faces, *from, *to;
	int kind, size, count, order;

	if (entity == 0 || entity->model == 0 || entity->model->jointed == 0)
		return;
	cur_model = entity->model->jointed;
	joints = (BofJoint *)((char *)header + cur_model->joints_offset);
	RotMatrix(&still, &place);
	place.t[0] = place.t[1] = place.t[2] = 0;
	gte_SetRotMatrix(&place);
	gte_SetTransMatrix(&place);
	pose_baking = 1;
	currentVertexPlace = bakedModel = heap_allocate_clear(2048, 0, 1);
	CurrentJointNumber = 1;
	ThisPosedEnt = entity;
	screen_out = getScratchAddr(16);
	fog_out = vertex_fog;
	depth_out = vertex_depths;
	PushMatrix();
	pose_and_project_joints(&place, joints, joints, entity, 0, 0);
	PopMatrix();
	pose_baking = 0;
	if (entity->second_model != 0) {
		from = (char *)entity->second_model->jointed + entity->model->jointed->faces_offset;
		cur_model = entity->second_model->jointed;
	} else
		from = (char *)entity->model->jointed + entity->model->jointed->faces_offset;
	if (entity->other_faces != 0)
		from = entity->other_faces;
	size = 0;
	for (kind = 0; kind < 20; kind++) {
		if (kind == SHAPE_MIRROR)
			size += cur_model->face_counts[SHAPE_MIRROR] * face_sizes[SHAPE_G3];
		else
			size += cur_model->face_counts[kind] * face_sizes[kind];
	}
	entity->baked_pose = solid = heap_allocate_array(size + sizeof(BloHeader), 1);
	to = (char *)(solid + 1);
	memory_fill(solid->face_counts, 0, sizeof(solid->face_counts));
	solid->face_counts[SHAPE_G3] = cur_model->face_counts[SHAPE_G3] + cur_model->face_counts[SHAPE_MIRROR];
	solid->face_counts[SHAPE_GT3] = cur_model->face_counts[SHAPE_GT3];
	solid->faces_offset = sizeof(BloHeader);
	faces = from;
	for (order = 0; (kind = kinds[order]) != 0; order++) {
		from = faces;
		for (kind = 0; kind < kinds[order]; kind++)
			from += cur_model->face_counts[kind] * model_face_record_sizes[kind];
		for (count = cur_model->face_counts[kind]; count > 0; count--) {
			switch (kind) {
			case SHAPE_MIRROR:
				((ShadedTriangle *)to)->corners[0] = bakedModel[((ShadedFace *)from)->vertices[0]];
				((ShadedTriangle *)to)->corners[1] = bakedModel[((ShadedFace *)from)->vertices[1]];
				((ShadedTriangle *)to)->corners[2] = bakedModel[((ShadedFace *)from)->vertices[2]];
				((ShadedTriangle *)to)->corners[0].pad = 0;
				((ShadedTriangle *)to)->corners[1].pad = 0;
				((ShadedTriangle *)to)->corners[2].pad = 0;
				((ShadedTriangle *)to)->colours[0] = ((ShadedFace *)from)->colour;
				((ShadedTriangle *)to)->colours[0].cd = model_face_codes[SHAPE_G3];
				((ShadedTriangle *)to)->colours[1] = ((ShadedTriangle *)to)->colours[2] = ((ShadedTriangle *)to)->colours[0];
				to += sizeof(ShadedTriangle);
				from += sizeof(ShadedFace);
				break;
			case SHAPE_G3:
				((ShadedTriangle *)to)->corners[0] = bakedModel[((ShadedFace *)from)->vertices[0]];
				((ShadedTriangle *)to)->corners[1] = bakedModel[((ShadedFace *)from)->vertices[1]];
				((ShadedTriangle *)to)->corners[2] = bakedModel[((ShadedFace *)from)->vertices[2]];
				((ShadedTriangle *)to)->corners[0].pad = 0;
				((ShadedTriangle *)to)->corners[1].pad = 0;
				((ShadedTriangle *)to)->corners[2].pad = 0;
				((ShadedTriangle *)to)->colours[0] = ((ShadedTriangle *)to)->colours[1] = ((ShadedTriangle *)to)->colours[2] = ((ShadedFace *)from)->colour;
				to += sizeof(ShadedTriangle);
				from += sizeof(ShadedFace);
				break;
			case SHAPE_GT3:
				((TexturedTriangle *)to)->shaded.corners[0] = bakedModel[((TexturedFace *)from)->vertices[0]];
				((TexturedTriangle *)to)->shaded.corners[1] = bakedModel[((TexturedFace *)from)->vertices[1]];
				((TexturedTriangle *)to)->shaded.corners[2] = bakedModel[((TexturedFace *)from)->vertices[2]];
				((TexturedTriangle *)to)->shaded.corners[0].pad = 0;
				((TexturedTriangle *)to)->shaded.corners[1].pad = 0;
				((TexturedTriangle *)to)->shaded.corners[2].pad = 0;
				((TexturedTriangle *)to)->shaded.colours[0] = ((TexturedTriangle *)to)->shaded.colours[1] = ((TexturedTriangle *)to)->shaded.colours[2] = ((TexturedFace *)from)->colour;
				((TexturedTriangle *)to)->texture[0] = WORD(((TexturedFace *)from)->u0);
				((TexturedTriangle *)to)->texture[1] = WORD(((TexturedFace *)from)->u1);
				((TexturedTriangle *)to)->texture[2] = WORD(((TexturedFace *)from)->u2);
				to += sizeof(TexturedTriangle);
				from += sizeof(TexturedFace);
				break;
			default:
				heap_free_if_set(bakedModel);
				return;
			}
		}
	}
	heap_free_if_set(bakedModel);
}

/* Script native: the entity stops where it is and is drawn as it stands from now on (entity_pose_bake), unless it is already: scripts then
   colour it and let it fall apart when it is frozen, burnt or blown up. */
int gp_pose_bake(void)
{
	if (driven_entity->baked_pose != 0)
		return GP_NEXT;
	entity_pose_bake(driven_entity, 0);
	driven_entity->passable = -1;
	driven_entity->sort_offset = -64;
	return GP_NEXT;
}
