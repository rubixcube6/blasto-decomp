/* mesh.c: drawing the faces of models with joints and their shadows, and the first of the far renderers of level
   geometry. */
#include <sys/types.h>	/* u_char & co. */
#include <libetc.h>	/* getScratchAddr */
#include <r3000.h>	/* EXC_*: the CPU's exception codes */
#include "blasto.h"	/* the project's records and what the other files own */
#include "../engine/gte.h"	/* the GTE's commands, and INLINE_C.H's macros that load and store its registers */
#include "../engine/gpvm.h"	/* gp_thread, the running script thread in $s7 */

/* Three drawing functions were tuned by hand.  Each stands here twice, and TUNE (engine.h) picks one: 0, plain C; 1, what was shipped. */
#if !TUNE
/* What the functions keep in the scratchpad, below the model's points.  Sony's paper on the GTE advises to keep values there. */
typedef struct {
	int shadow_x, shadow_y;		/* the shadow's place on the screen */
	u_long shadow_list;		/* its last triangle, for the next one to point to */
	int pad_c[6];
	POLY_G3 *triangle;		/* only the shipped mesh_emit_g3 and mesh_emit_gt3 put it here, while they make the shadow */
	u_long plain_colour;		/* of a corner beyond the water's surface, with the primitive's code */
	int sort_offset;
	int pad_30[4];
} MeshWork;

#define WORK	((MeshWork *)points - 1)

#define WITH_SHADOW	4096	/* in faces_left, above the count: the model throws a shadow */

/* All bits set when a corner stands higher on the screen than the water's surface, else 0. */
#define HIGHER(point)	((point >> 16) - surface >> 31)

/* The steps the three functions have in common.  They work on the functions' own variables. */

/* What stays the same for all faces: the tint with its transparency bit and the primitive's code, and how much farther back the model is sorted. */
#define KEEP_COLOUR_AND_OFFSET(code) do { \
	WORK->plain_colour = entity->tint & 0x2FFFFFF | (code) << 24; \
	WORK->sort_offset = entity->sort_offset; \
} while (0)

/* Does the model throw a shadow?  Then where, and in front of which list. */
#define SHADOW_BEGIN() do { \
	if (model_shadow_faces != 0) { \
		faces_left |= WITH_SHADOW; \
		WORK->shadow_y = model_shadow_y; \
		WORK->shadow_x = shadow_place_x; \
		WORK->shadow_list = *model_shadow_faces; \
	} \
} while (0)

/* One corner of the shadow, x and y in one word: half the x of the face's corner, and a y made of its depth, because the shadow is the
   model seen from above. */
#define SHADOW_POINT(shadow_point, point, number) do { \
	x = (point << 16 >> 17) - shadow_x; \
	y = vertex_depths[number]; \
	shadow_point = x & 0xFFFF | (-y >> 3) + shadow_y << 16; \
} while (0)

/* Makes the shadow of the face, a flat grey triangle, and puts it in front of the shadow's own list. */
#define SHADOW_TRIANGLE_ADD() do { \
	POLY_F3 *shadow = (POLY_F3 *)primitive; \
	int shadow_x = WORK->shadow_x; \
	int shadow_y = WORK->shadow_y; \
	u_long shadow_first, shadow_second, shadow_third; \
\
	SHADOW_POINT(shadow_first, first, first_number); \
	SHADOW_POINT(shadow_second, second, second_number); \
	SHADOW_POINT(shadow_third, third, third_number); \
	SET_POINTS(shadow, shadow_first, shadow_second, shadow_third); \
	WORD(shadow->r0) = 0x20808080;	/* a POLY_F3's code and a middle grey */ \
	ADD_TO_LIST(WORK->shadow_list, shadow, 4); \
	primitive = (u_char *)(shadow + 1); \
} while (0)

/* The plain colour for the corner whose bit is the lowest in camera_side, when that corner lies beyond the surface.  The next corner's bit follows. */
#define PLAIN_COLOUR(corner) do { \
	u_long on_camera_side = camera_side & 1; \
\
	camera_side >>= 1; \
	if (!on_camera_side) \
		WORD(triangle->corner) = plain_colour; \
} while (0)

/* Draws the gouraud faces of a model with joints, and the shadow they throw.  count: how many faces; negative: all the model has.
   This C is our reconstruction.  It takes the way of the shipped function, which was tuned by hand and stands in tuned/mesh_emit_g3.h. */
void mesh_emit_g3(PlayerEntity *entity, int count)
{
	int *points = (int *)getScratchAddr(16);	/* the model's points on the screen, x in the lower half of the word, y in the upper one */
	ShadedFace *face, *next_face;
	int surface;			/* the height of the water's surface on the screen */
	int camera_below;		/* 7: the camera is under water, 0: it is not */
	u_long *sorting_table, *list;
	u_char *primitive;		/* the next free one; unset for a model without faces, as in the shipped function: every caller asks first */
	POLY_G3 *triangle;
	int faces_left;
	u_long first_two;
	int first_number, second_number, third_number;	/* the face's corners: their numbers */
	int first, second, third;			/* and their points */
	u_long camera_side;		/* a bit for each corner, 4, 2 and 1: it is on the camera's side of the surface */
	u_long beyond;			/* the same bits turned: it is beyond the surface */
	long side;
	u_long depth, plain_colour;
	int sort_offset, farther_back;
	int x, y;			/* of a corner of the shadow */

	KEEP_COLOUR_AND_OFFSET(0x30);
	next_face = next_triangle_record;	/* where the function before this one stopped */
	surface = water_surface_picture_y;
	camera_below = eye_beneath_sea & 7;
	sorting_table = FrameOt;

	if (count >= 0)
		faces_left = count;
	else
		faces_left = cur_model->face_counts[SHAPE_G3];
	if (faces_left != 0) {
		MainGameData->faces_drawn += faces_left;
		SHADOW_BEGIN();
		primitive = (u_char *)NextPrimitive;
		do {
			face = next_face;
			first_two = WORD(face->vertices[0]);	/* two numbers at once */
			third_number = face->vertices[2];
			second_number = first_two >> 16;
			first_number = first_two & 0xFFFF;
			first = points[first_number];
			second = points[second_number];
			third = points[third_number];

			/* which side of the face is seen? */
			gte_ldsxy0(first);
			gte_ldsxy1(second);
			gte_ldsxy2(third);
			gte_nclip();
			camera_side = camera_below;
			gte_stopz(&side);
			camera_side ^= HIGHER(first) & 4;
			triangle = (POLY_G3 *)primitive;
			if (side > 0) {		/* the front */
				camera_side ^= HIGHER(second) & 2;
				camera_side ^= HIGHER(third) & 1;

				/* light the three corners */
				gte_ldv3c(face->normals);
				gte_ldrgb(&face->colour);
				depth = vertex_depths[first_number];
				gte_ncct();
				SET_POINTS(triangle, first, second, third);

				/* sort it by the first corner's depth; with a corner beyond the surface it goes farther back */
				sort_offset = WORK->sort_offset;
				beyond = camera_side ^ 7;
				farther_back = -32;
				if (beyond != 0)
					farther_back = 896;
				depth += farther_back + sort_offset;
				list = &sorting_table[depth >> 3 & 2047];
				ADD_TO_LIST(*list, triangle, 6);
				primitive = (u_char *)(triangle + 1);

				if (faces_left & WITH_SHADOW)
					SHADOW_TRIANGLE_ADD();

				/* the lit colours; a corner beyond the surface gets the plain one, the third corner first */
				gte_strgb3_g3(triangle);
				if (beyond != 0) {
					plain_colour = WORK->plain_colour;
					PLAIN_COLOUR(r2);
					PLAIN_COLOUR(r1);
					PLAIN_COLOUR(r0);
				}
			} else if (faces_left & WITH_SHADOW)
				SHADOW_TRIANGLE_ADD();
			faces_left--;
			next_face = face + 1;
		} while (faces_left & WITH_SHADOW - 1);
	}

	/* Without a shadow this writes to address 0, as the shipped function does. */
	*model_shadow_faces = WORK->shadow_list;
	next_triangle_record = next_face;
	NextPrimitive = (unsigned int)primitive;
}
#else
#include "tuned/mesh_emit_g3.h"	/* as it was shipped */
#endif

#if !TUNE
/* Draws the textured faces of a model with joints, and the shadow they throw.  count: how many faces; negative: all the model has.
   Our reconstruction on the way of the shipped function (tuned/mesh_emit_gt3.h).  The steps and the names are mesh_emit_g3's and are explained there;
   only the corners in the texture are its own. */
void mesh_emit_gt3(PlayerEntity *entity, int count)
{
	int *points = (int *)getScratchAddr(16);
	TexturedFace *face, *next_face;
	int surface;
	int camera_below;
	u_long scroll;			/* the entity's two texture movements, 16 bits each */
	u_long *sorting_table, *list;
	u_char *primitive;
	POLY_GT3 *triangle;
	int faces_left;
	u_long first_two;
	int first_number, second_number, third_number;
	int first, second, third;
	u_long camera_side, beyond;
	long side;
	u_long depth, plain_colour;
	int sort_offset, farther_back;
	int x, y;
	u_long first_place, second_place, third_place;	/* the corners in the texture: u and v, and what stands above them */
	int movement;			/* how far this face's texture has moved, u and v */

	KEEP_COLOUR_AND_OFFSET(0x34);
	next_face = next_triangle_record;
	surface = water_surface_picture_y;
	camera_below = eye_beneath_sea & 7;
	scroll = picture_scrolls;
	sorting_table = FrameOt;

	if (count >= 0)
		faces_left = count;
	else
		faces_left = cur_model->face_counts[SHAPE_GT3];
	if (faces_left != 0) {
		MainGameData->faces_drawn += faces_left;
		SHADOW_BEGIN();
		primitive = (u_char *)NextPrimitive;
		do {
			face = next_face;
			first_two = WORD(face->vertices[0]);
			third_number = face->vertices[2];
			second_number = first_two >> 16;
			first_number = first_two & 0xFFFF;
			first = points[first_number];
			second = points[second_number];
			third = points[third_number];

			/* which side of the face is seen? */
			gte_ldsxy0(first);
			gte_ldsxy1(second);
			gte_ldsxy2(third);
			gte_nclip();
			camera_side = camera_below;
			gte_stopz(&side);
			camera_side ^= HIGHER(first) & 4;
			triangle = (POLY_GT3 *)primitive;
			if (side > 0) {		/* the front */
				camera_side ^= HIGHER(second) & 2;
				camera_side ^= HIGHER(third) & 1;

				/* light the three corners */
				gte_ldv3c(face->normals);
				gte_ldrgb(&face->colour);
				depth = vertex_depths[first_number];
				gte_ncct();
				SET_POINTS(triangle, first, second, third);

				/* sort it by the first corner's depth; with a corner beyond the surface it goes farther back */
				sort_offset = WORK->sort_offset;
				beyond = camera_side ^ 7;
				farther_back = -32;
				if (beyond != 0)
					farther_back = 896;
				depth += farther_back + sort_offset;
				list = &sorting_table[depth >> 3 & 2047];
				ADD_TO_LIST(*list, triangle, 9);
				primitive = (u_char *)(triangle + 1);

				if (faces_left & WITH_SHADOW)
					SHADOW_TRIANGLE_ADD();
				gte_strgb3_gt3(triangle);

				/* the corners in the texture, moved along when the texture moves; the third one first, because it also says which movement */
				third_place = WORD(face->u2);
				first_place = WORD(face->u0);
				movement = third_place >> 16;	/* face->texture_movement */
				second_place = WORD(face->u1);
				if (movement != 0) {
					movement = scroll >> 16 * (movement - 1) & 0xFFFF;
					first_place += movement;
					second_place += movement;
					third_place += movement;
				}
				WORD(triangle->u0) = first_place;
				WORD(triangle->u1) = second_place;
				WORD(triangle->u2) = third_place;

				/* a corner beyond the surface gets the plain colour, the third corner first */
				if (beyond != 0) {
					plain_colour = WORK->plain_colour;
					PLAIN_COLOUR(r2);
					PLAIN_COLOUR(r1);
					PLAIN_COLOUR(r0);
				}
			} else if (faces_left & WITH_SHADOW)
				SHADOW_TRIANGLE_ADD();
			faces_left--;
			next_face = face + 1;
		} while (faces_left & WITH_SHADOW - 1);
	}

	/* Without a shadow this writes to address 0, as the shipped function does. */
	*model_shadow_faces = WORK->shadow_list;
	next_triangle_record = next_face;
	NextPrimitive = (unsigned int)primitive;
}
#else
#include "tuned/mesh_emit_gt3.h"	/* as it was shipped */
#endif

/* Never written; nothing calls it. */
void mesh_drawing_unfinished_1(void) {}

/* Never written either. */
void mesh_drawing_unfinished_2(void) {}

/* The exceptions the debugger is to catch, as a mask with one bit for each of the CPU's exception codes: a call into
   SN's debug monitor, which takes the mask in $a0 (no PsyQ header names this one; LIBSN.H has 1024 and 1031). */
#define CATCH_EXCEPTION(code) (1 << ((code) >> CAUSE_EXCSHIFT))
#define debugger_exceptions(mask) { asm("li $4,%0" : : "i" (mask) : "$4"); asm("break 1030"); }

/* Let the debugger catch the three TLB exceptions and breakpoints.  Nothing calls it. */
void debugger_exceptions_set(void)
{
    debugger_exceptions(CATCH_EXCEPTION(EXC_MOD) | CATCH_EXCEPTION(EXC_RMISS) | CATCH_EXCEPTION(EXC_WMISS) |
                        CATCH_EXCEPTION(EXC_BREAK));
}

#if !TUNE
/* Which place of the picture of the surroundings a corner shows: the way its normal points, once the model and the camera have turned it, says so.
   x and y, each from -32767 to 32767, become places in arc_cosines, and the angles found there become u and, in the second byte, v, each 0 to 127. */
static __inline__ int mirrored_place(int x, int y)
{
	int u, v;

	x = (x >> 5) - 1024;
	u = arc_cosines[(-x & 2047) / 2];
	y = (y >> 5) - 1024;
	v = arc_cosines[(-y & 2047) / 2];

	return u >> 5 & 0xFF | v << 3 & 0xFF00;
}

/* Writes a corner's place in the picture, worked out from the normal the GTE has turned.  above: what the corner's word holds above the place. */
#define PICTURE_PLACE(corner, above) \
	do { \
		WORD(triangle->corner) = mirrored_place(turned_x, turned_y) | (above) << 16; \
	} while (0)

/* Draws the faces of a model with joints that mirror their surroundings, and the shadow they throw.  count: how many faces; negative: all
   the model has.  Such a face is not lit; it shows a picture of the surroundings (ENVIRO.TIM).
   Our reconstruction on the way of the shipped function (tuned/draw_env_mapped.h).  The steps and the names are mesh_emit_g3's and are explained there;
   only the corners' places in the picture are its own. */
void draw_env_mapped(PlayerEntity *entity, int count)
{
	int *points = (int *)getScratchAddr(16);
	ShadedFace *face, *next_face;
	int surface;
	int camera_below;
	u_long *sorting_table, *list;
	u_char *primitive;
	POLY_GT3 *triangle;
	int faces_left;
	u_long first_two;
	int first_number, second_number, third_number;
	int first, second, third;
	u_long camera_side, beyond;
	long side;
	u_long depth, plain_colour;
	int sort_offset, farther_back;
	int x, y;
	long turned_x, turned_y;	/* a corner's normal, as the GTE has turned it */
	u_long colour;			/* the face's own, the same for every corner */

	KEEP_COLOUR_AND_OFFSET(0x34);
	next_face = next_triangle_record;
	surface = water_surface_picture_y;
	camera_below = eye_beneath_sea & 7;
	sorting_table = FrameOt;

	if (count >= 0)
		faces_left = count;
	else
		faces_left = cur_model->face_counts[SHAPE_MIRROR];
	if (faces_left != 0) {
		MainGameData->faces_drawn += faces_left;
		SHADOW_BEGIN();
		primitive = (u_char *)NextPrimitive;
		do {
			face = next_face;
			first_two = WORD(face->vertices[0]);
			third_number = face->vertices[2];
			second_number = first_two >> 16;
			first_number = first_two & 0xFFFF;
			first = points[first_number];
			second = points[second_number];
			third = points[third_number];

			/* which side of the face is seen? */
			gte_ldsxy0(first);
			gte_ldsxy1(second);
			gte_ldsxy2(third);
			gte_nclip();
			camera_side = camera_below;
			gte_stopz(&side);
			camera_side ^= HIGHER(first) & 4;
			triangle = (POLY_GT3 *)primitive;
			if (side > 0) {		/* the front */
				camera_side ^= HIGHER(second) & 2;
				camera_side ^= HIGHER(third) & 1;

				/* The GTE turns the normals of the three corners one after another.  The rest of the work is done meanwhile, so the steps for the
				   corners stand between it. */
				gte_ldv0(&face->normals[0]);
				WORD(triangle->x1) = second;
				WORD(triangle->x2) = third;
				gte_rt();

				/* sort it by the first corner's depth; with a corner beyond the surface it goes farther back */
				sort_offset = WORK->sort_offset;
				beyond = camera_side ^ 7;
				farther_back = -32;
				if (beyond != 0)
					farther_back = 896;
				depth = vertex_depths[first_number] + farther_back + sort_offset;
				list = &sorting_table[depth >> 3 & 2047];
				ADD_TO_LIST(*list, triangle, 9);

				gte_stlvnl0(&turned_x);
				gte_stlvnl1(&turned_y);
				colour = WORD(face->colour);
				WORD(triangle->r1) = colour;
				WORD(triangle->r2) = colour;
				gte_ldv0(&face->normals[1]);
				gte_rt();
				/* above the first corner's place stands the picture's palette, above the second one's its page */
				PICTURE_PLACE(u0, getClut(768, 1));
				WORD(triangle->x0) = first;
				WORD(triangle->r0) = colour;

				gte_stlvnl0(&turned_x);
				gte_stlvnl1(&turned_y);
				gte_ldv0(&face->normals[2]);
				primitive = (u_char *)(triangle + 1);
				gte_rt();
				PICTURE_PLACE(u1, getTPage(1, 1, 512, 256));

				/* a corner beyond the surface gets the plain colour, the third corner first */
				if (beyond != 0) {
					plain_colour = WORK->plain_colour;
					PLAIN_COLOUR(r2);
					PLAIN_COLOUR(r1);
					PLAIN_COLOUR(r0);
				}

				gte_stlvnl0(&turned_x);
				gte_stlvnl1(&turned_y);
				PICTURE_PLACE(u2, 0);
			}

			/* the shadow, also of a face seen from behind */
			if (faces_left & WITH_SHADOW)
				SHADOW_TRIANGLE_ADD();
			faces_left--;
			next_face = face + 1;
		} while (faces_left & WITH_SHADOW - 1);
	}

	/* Without a shadow this writes to address 0, as the shipped function does. */
	*model_shadow_faces = WORK->shadow_list;
	next_triangle_record = next_face;
	NextPrimitive = (unsigned int)primitive;
}
#else
#include "tuned/draw_env_mapped.h"	/* as it was shipped */
#endif

/* blf_emit_g3_far was written in assembly from the start, as far as can be seen.  It stands here twice, and TUNE (engine.h) picks one: 0, plain C;
   1, what was shipped. */
#if !TUNE
#include "blf_emit.h"	/* what the C versions of the level's drawing functions share */

/* Draws the coloured faces of a cell of the level that is far from the camera, or of an entity's model.  Far away nothing has to be cut up, which
   blf_emit_g3_near does with large faces, so this is the shorter one.  Called by DrawBLF for the cells more than 3400 in front, or for all while
   game->every_cell_drawn is set, with the camera's height in the level, and by entity_faces_draw (solid_model.c) with how much farther back the entity's faces are
   sorted.  The caller has given the GTE the matrix and put the fog's colour in the scratchpad.
   This C is our reconstruction.  It does what the shipped function does, which stands in tuned/blf_emit_g3_far.h. */
void blf_emit_g3_far(LevelCell *cell, int unused_argument, int camera_y, int sort_offset)
{
	LevelWork *work = (LevelWork *)getScratchAddr(0);
	ColouredFace *face, *last;	/* in the loop face is already the next one, and face[-1] the one that is drawn */
	POLY_G3 *triangle;
	u_char *primitive;		/* the next free one */
	u_long *ordering_table, *list;
	int faces_left, fog_start, wave_time;
	int first, second, third;	/* the corners on the screen, x in the lower half of the word, y in the upper one */
	int farther_back, distance, away, fade;
	u_long fog_colour, first_colour, second_colour, third_colour;
	long turn, depth, corners[3], depths[3];

	KEEP_VALUES();
	faces_left = cell->faces.coloured_count;
	if (faces_left == 0)
		return;
	FrameFacesDrawnTotal += faces_left;		/* all faces count as drawn, also those left out below */
	face = (ColouredFace *)(cell->data + 1);
	KEEP_REACH();
	FIND_FACES_IN_REACH();		/* returns when none is */

	ordering_table = FrameOt;
	primitive = (u_char *)NextPrimitive;
	fog_start = fog_near_dist;
	fog_colour = work->fog_colour;
	gte_ldv3c(&face->x0);
	do {
		/* While the GTE works on this face, the corners of the next one are loaded.  The last time they are what stands behind the faces; nothing uses
		   them then. */
		gte_rtpt();
		faces_left--;
		face++;
		gte_nclip();
		gte_stopz(&turn);
		gte_ldv3c(&face->x0);
		if (turn <= 0)			/* seen from behind */
			continue;

		GET_CORNERS();
		triangle = (POLY_G3 *)primitive;
		farther_back = (face[-1].farther_back & 0xF) * 32;
		gte_avsz3();
		wave_time = work->wave_time;
		if (work->under_water != 0)
			WAVER_CORNERS();
		SET_POINTS(triangle, first, second, third);

		/* how far away the face counts: a quarter of the mean depth of its corners, and more by its height in the picture */
		gte_stotz(&depth);
		distance = depth;
		ADD_HEIGHT();
		away = distance * 4 - fog_start;

		gte_stsz3c(depths);
		if ((depths[0] - 48 & depths[1] - 48 & depths[2] - 48) < 0)	/* all three nearer than 48: too near */
			continue;
		if (away < -2000) {		/* well before the place where fading starts */
			first_colour = WORD(face[-1].colours[0]);
			second_colour = WORD(face[-1].colours[1]);
			third_colour = WORD(face[-1].colours[2]);
			FIND_LIST();
			ADD_TO_LIST(*list, triangle, 6);
			WORD(triangle->r0) = first_colour;
			WORD(triangle->r1) = second_colour;
			WORD(triangle->r2) = third_colour;
		} else {
			FIND_LIST();
			MIX_COLOURS(face[-1].colours, fog_colour);
			ADD_TO_LIST(*list, triangle, 6);
			gte_strgb(&triangle->r2);
		}
		primitive = (u_char *)(triangle + 1);
	} while (faces_left != 0);
	NextPrimitive = (unsigned int)primitive;
}
#else
#include "tuned/blf_emit_g3_far.h"	/* as it was shipped */
#endif
