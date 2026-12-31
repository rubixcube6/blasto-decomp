/* level_faces.c: draws the faces of the level's cells: the textured ones far away, and both kinds near the camera, where large faces are cut up.
   blf_emit_g3_far, for the coloured ones far away, stands at the end of mesh.c. */
#include "blasto.h"	/* the shared types and declarations */

/* All three functions were written in assembly from the start, as far as can be seen.  They stand here twice, and TUNE (engine.h) picks one: 0, plain C;
   1, what was shipped. */
#if !TUNE
#include "../engine/gte.h"	/* the GTE's commands, and INLINE_C.H's macros that load and store its registers */
#include "blf_emit.h"	/* what the C versions of the level's drawing functions share */

/* Draws the textured faces of a cell of the level that is far from the camera, or of an entity's model; with two_sided those that are seen from both
   sides.  Called at the same places as blf_emit_g3_far (mesh.c), by DrawBLF once for each kind.  The steps are blf_emit_g3_far's and are explained
   there; only what is its own has a comment here.
   This C is our reconstruction.  It does what the shipped function does, which stands in tuned/blf_emit_gt3_far.h. */
void blf_emit_gt3_far(LevelCell *cell, int two_sided, int camera_y, int sort_offset)
{
	LevelWork *work = (LevelWork *)getScratchAddr(0);
	LevelFace *face, *last;		/* in the loop face is already the next one, and face[-1] the one that is drawn */
	POLY_GT3 *triangle;
	u_char *primitive;		/* the next free one */
	u_long *ordering_table, *list;
	int faces_left, fog_start, wave_time;
	int first, second, third;	/* the corners on the screen, x in the lower half of the word, y in the upper one */
	int farther_back, distance, away, fade;
	u_long fog_colour, first_colour, second_colour, third_colour;
	u_long first_place, second_place, third_place;	/* the corners in the texture, with the palette above the first and the page above the second */
	long turn, depth, corners[3], depths[3];

	KEEP_VALUES();

	/* Behind the coloured faces, 44 bytes each, stand those only collided with, 32 bytes each; then the textured ones, 56 bytes each, and those of them
	   only collided with; then the ones seen from both sides. */
	if (two_sided) {
		faces_left = cell->faces.two_sided_count;
		if (faces_left == 0)
			return;
		face = (LevelFace *)((u_char *)(cell->data + 1) + cell->faces.coloured_count * 44 + cell->faces.coloured_hidden * 32
				     + cell->faces.textured_count * 56 + cell->faces.textured_hidden * 32);
		work->two_sided = 1;
	} else {
		faces_left = cell->faces.textured_count;
		if (faces_left == 0)
			return;
		face = (LevelFace *)((u_char *)(cell->data + 1) + cell->faces.coloured_count * 44 + cell->faces.coloured_hidden * 32);
		KEEP_REACH();
		FIND_FACES_IN_REACH();		/* returns when none is; only these are left out when they are too far above or below the camera */
		work->two_sided = 0;
	}
	FrameFacesDrawnTotal += faces_left;		/* the faces that are left count as drawn; blf_emit_g3_far counts all */

	ordering_table = FrameOt;
	primitive = (u_char *)NextPrimitive;
	fog_start = fog_near_dist;
	fog_colour = work->fog_colour;
	gte_ldv3c(&face->x0);
	do {
		gte_rtpt();
		faces_left--;
		face++;
		if (work->two_sided != 0) {
			turn = 1;
		} else {
			gte_nclip();
			gte_stopz(&turn);
		}
		gte_ldv3c(&face->x0);
		if (turn <= 0)
			continue;

		FIND_MOVEMENT(face - 1);

		GET_CORNERS();
		triangle = (POLY_GT3 *)primitive;
		farther_back = (face[-1].farther_back & 0xF) * 32;
		gte_avsz3();
		wave_time = work->wave_time;
		if (work->under_water != 0)
			WAVER_CORNERS();
		SET_POINTS(triangle, first, second, third);

		gte_stotz(&depth);
		distance = depth;
		ADD_HEIGHT();
		away = distance * 4 - fog_start;

		gte_stsz3c(depths);
		if ((depths[0] - 48 & depths[1] - 48 & depths[2] - 48) < 0)
			continue;
		if (away < -2000) {
			first_colour = WORD(face[-1].colours[0]);
			second_colour = WORD(face[-1].colours[1]);
			third_colour = WORD(face[-1].colours[2]);
			FIND_LIST();
			ADD_TO_LIST(*list, triangle, 9);
			WORD(triangle->r0) = first_colour;
			WORD(triangle->r1) = second_colour;
			WORD(triangle->r2) = third_colour;
		} else {
			FIND_LIST();
			MIX_COLOURS(face[-1].colours, fog_colour);
			ADD_TO_LIST(*list, triangle, 9);
			gte_strgb(&triangle->r2);
		}
		SET_TEXTURE(face - 1);
		primitive = (u_char *)(triangle + 1);
	} while (faces_left != 0);
	NextPrimitive = (unsigned int)primitive;
}
#else
#include "tuned/blf_emit_gt3_far.h"	/* as it was shipped */
#endif

#if !TUNE
/* How the two functions for near faces cut a large face up.

   The machine draws no triangle that is wider than 1023 dots or higher than 511 lines, the GTE cannot place a corner farther out than -1024 or 1023, and a
   texture bends the more, the larger its triangle is.  So a large face is cut in two across the middle of its longest side, and each piece again while it
   is still too large, four times at most: 16 pieces.  The corners are first turned into the camera's view; after that the GTE only has to put points of
   the view on the screen. */

/* A POLY_G3 with its corners in an array. */
typedef struct PieceG3 {
	u_long tag;
	struct {
		u_long colour;		/* the first corner's has the primitive's code above it */
		int place;		/* on the screen */
	} corners[3];
} PieceG3;

static PieceG3 *cut_g3(PieceG3 *piece, PieceG3 *next, unsigned int *list);

static PieceG3 *cut_again_g3(PieceG3 *piece, PieceG3 *next, unsigned int *list, Corner *corner)
{
	LevelWork *work = (LevelWork *)getScratchAddr(0);
	Corner replaced, middle;

	CUT_AGAIN(cut_g3);
	return next;
}

/* Cuts a triangle in two across the middle of its longest side and draws both pieces.  The first takes the triangle's place, the second stands at `next`:
   the middle becomes the first one's corner `to` and the second one's corner `from`.  Returns the place behind the last piece. */
static PieceG3 *cut_g3(PieceG3 *piece, PieceG3 *next, unsigned int *list)
{
	LevelWork *work = (LevelWork *)getScratchAddr(0);
	PieceG3 *second;
	Corner *from_corner, *to_corner;	/* the ends of the side, in the view */
	int first_place, second_place, third_place;
	int first_side, second_side, third_side, length;
	int right = 512 << 16, bottom = 240 << 16;
	int from, to, from_place, to_place, from_depth, to_depth, x, place;
	u_long colour;

	MEASURE_SIDES();
	second = next++;

	/* the second piece takes over the end of the longest side and the corner opposite it */
	if (second_side < first_side && third_side < first_side) {
		work->first_colour = piece->corners[0].colour;
		second->corners[1] = piece->corners[1];
		second->corners[2] = piece->corners[2];
		from = 0;
		to = 1;
	} else if (third_side < second_side) {
		work->first_colour = piece->corners[0].colour;
		second->corners[0] = piece->corners[0];
		second->corners[2] = piece->corners[2];
		from = 1;
		to = 2;
	} else {
		from = 2;
		to = 0;
		work->first_colour = piece->corners[0].colour;
		second->corners[0] = piece->corners[0];
		second->corners[1] = piece->corners[1];
	}

	FIND_MIDDLE();
	gte_ldv0(&work->view.middle);
	gte_rtps();

	/* The colour halfway between the two ends, all three parts at once, with the primitive's code above.  The lowest bits of green and blue are left out,
	   or they would run into the part below. */
	colour = work->first_colour >> 24 << 24 | (piece->corners[from].colour & 0xFEFEFF) + (piece->corners[to].colour & 0xFEFEFF) >> 1;
	piece->corners[to].colour = colour;
	second->corners[from].colour = colour;
	gte_stsxy(&piece->corners[to].place);
	gte_stsxy(&second->corners[from].place);

	/* When the first piece is cut again, that leaves its own depths in the scratchpad, and the second piece is judged by them: as in the shipped
	   function. */
	DRAW_PIECE(piece, to_corner, work->depth_to, 400, 6, cut_again_g3);
	DRAW_PIECE(second, from_corner, work->depth_from, 400, 6, cut_again_g3);
	return next;
}

/* Draws a face that is not cut up.  One whose corners are all nearer than 48 is left out. */
#define DRAW_WHOLE_G3() do { \
	gte_stsz3c(depths); \
	if ((depths[0] - 48 & depths[1] - 48 & depths[2] - 48) < 0) \
		break; \
	COLOUR_WHOLE(6); \
	primitive = (u_char *)(triangle + 1); \
} while (0)

/* Draws the coloured faces of a cell of the level near the camera, and cuts up those with a side longer than 400 dots on the screen.  Called by DrawBLF for
   the cells up to 3400 in front, with the camera's height in the level.  The steps are blf_emit_g3_far's (mesh.c) and are explained there; only what is
   its own has a comment here.
   This C is our reconstruction.  It does what the shipped function does, which stands in tuned/blf_emit_g3_near.h. */
void blf_emit_g3_near(LevelCell *cell, int unused_argument, int camera_y, int sort_offset)
{
	LevelWork *work = (LevelWork *)getScratchAddr(0);
	ColouredFace *face, *next_face, *last;
	POLY_G3 *triangle;
	u_char *primitive;		/* the next free one */
	u_long *ordering_table, *list;
	int faces_left, fog_start, wave_time;
	int first, second, third;	/* the corners on the screen, x in the lower half of the word, y in the upper one */
	int right = 512 << 16, bottom = 240 << 16;
	int farther_back, distance, away, fade, length;
	u_long first_colour, second_colour, third_colour;
	long turn, depth, corners[3], depths[3], turned[3];

	KEEP_VALUES();
	faces_left = cell->faces.coloured_count;
	if (faces_left == 0)
		return;
	FrameFacesDrawnTotal += faces_left;
	face = (ColouredFace *)(cell->data + 1);
	KEEP_REACH();
	FIND_FACES_IN_REACH();		/* returns when none is */

	ordering_table = FrameOt;
	gte_ldv3c(&face->x0);
	primitive = (u_char *)NextPrimitive;
	fog_start = fog_near_dist;
	do {
		next_face = face + 1;
		gte_rtpt();
		KEEP_NEXT_CORNERS();
		gte_nclip();
		faces_left--;
		gte_stopz(&turn);
		if (turn <= 0)
			goto face_done;
		GET_CORNERS();
		triangle = (POLY_G3 *)primitive;

		if (face->ground & FACE_WHOLE) {	/* drawn whole, however large, and also beside the picture */
			farther_back = (face->farther_back & 0xF) * 32;
			gte_avsz3();
			wave_time = work->wave_time;
			if (work->under_water != 0)
				WAVER_CORNERS();
			SET_POINTS(triangle, first, second, third);
			gte_stotz(&depth);
			distance = depth;
			ADD_HEIGHT();
			away = distance * 4 - fog_start;
			FIND_LIST();
			DRAW_WHOLE_G3();
		} else {
			wave_time = work->wave_time;
			if (work->under_water != 0)
				WAVER_CORNERS();
			SET_POINTS(triangle, first, second, third);
			gte_stlvnl(work->view.third);	/* placing the corners has left the third one in the view */
			if (BESIDE_PICTURE(first, second, third))
				goto face_done;
			FIND_LONG_SIDE(400, first, second, third);
			if (length <= 400 * 400) {
				gte_avsz3();
				farther_back = (face->farther_back & 0xF) * 32;
				gte_stotz(&depth);
				distance = depth;
				away = distance * 4 - fog_start;	/* here without the height in the picture */
				ADD_HEIGHT();
				FIND_LIST();
				DRAW_WHOLE_G3();
			} else {
				gte_avsz3();
				work->cuts_left = 3;
				gte_ReadRotMatrix(&work->camera);
				farther_back = (face->farther_back & 0xF) * 32;
				gte_stotz(&depth);
				distance = depth;
				ADD_HEIGHT();
				FIND_LIST();
				KEEP_VIEW();

				/* Left out when all three are nearer than 48; here, too, only the lower 16 bits of the depths count.  The pieces have the face's
				   own colours: they are near, and nothing is faded. */
				if (((short)work->corners[0].depth - 48 & (short)work->corners[1].depth - 48 & (short)work->corners[2].depth - 48) >= 0) {
					gte_SetRotMatrix(&unit_matrix);
					gte_SetTransMatrix(&unit_matrix);
					SET_COLOURS();
					primitive = (u_char *)cut_g3((PieceG3 *)triangle, (PieceG3 *)triangle + 1, list);
				}
				gte_SetRotMatrix(&work->camera);
				gte_SetTransMatrix(&work->camera);
			}
		}

	face_done:
		face = next_face;
		gte_ldv3c(work->next);
	} while (faces_left != 0);
	NextPrimitive = (unsigned int)primitive;
}
#else
#include "tuned/blf_emit_g3_near.h"	/* as it was shipped */
#endif

#if !TUNE
/* A POLY_GT3 with its corners in an array. */
typedef struct PieceGT3 {
	u_long tag;
	struct {
		u_long colour;		/* the first corner's has the primitive's code above it */
		int place;		/* on the screen */
		short texture;		/* the place in the texture, u in the lower half, v in the upper one */
		u_short page;		/* the first corner's is the palette, the second's the texture page */
	} corners[3];
} PieceGT3;

static PieceGT3 *cut_gt3(PieceGT3 *piece, PieceGT3 *next, unsigned int *list);

static PieceGT3 *cut_again_gt3(PieceGT3 *piece, PieceGT3 *next, unsigned int *list, Corner *corner)
{
	LevelWork *work = (LevelWork *)getScratchAddr(0);
	Corner replaced, middle;

	CUT_AGAIN(cut_gt3);
	return next;
}

/* cut_g3 for a textured triangle. */
static PieceGT3 *cut_gt3(PieceGT3 *piece, PieceGT3 *next, unsigned int *list)
{
	LevelWork *work = (LevelWork *)getScratchAddr(0);
	PieceGT3 *second;
	Corner *from_corner, *to_corner;	/* the ends of the side, in the view */
	int first_place, second_place, third_place;
	int first_side, second_side, third_side, length;
	int right = 512 << 16, bottom = 240 << 16;
	int from, to, from_place, to_place, from_depth, to_depth, x, place;
	int texture, u, v;
	u_long colour, first_texture, second_texture, third_texture, from_texture, to_texture;

	MEASURE_SIDES();
	second = next++;

	if (second_side < first_side && third_side < first_side) {
		work->first_colour = piece->corners[0].colour;
		second->corners[1].colour = piece->corners[1].colour;
		second->corners[2].colour = piece->corners[2].colour;
		second->corners[1].place = piece->corners[1].place;
		second->corners[2].place = piece->corners[2].place;
		from = 0;
		to = 1;
	} else if (third_side < second_side) {
		work->first_colour = piece->corners[0].colour;
		second->corners[0].colour = piece->corners[0].colour;
		second->corners[2].colour = piece->corners[2].colour;
		second->corners[0].place = piece->corners[0].place;
		second->corners[2].place = piece->corners[2].place;
		from = 1;
		to = 2;
	} else {
		from = 2;
		to = 0;
		work->first_colour = piece->corners[0].colour;
		second->corners[0].colour = piece->corners[0].colour;
		second->corners[1].colour = piece->corners[1].colour;
		second->corners[0].place = piece->corners[0].place;
		second->corners[1].place = piece->corners[1].place;
	}

	FIND_MIDDLE();
	gte_ldv0(&work->view.middle);
	gte_rtps();

	colour = work->first_colour >> 24 << 24 | (piece->corners[from].colour & 0xFEFEFF) + (piece->corners[to].colour & 0xFEFEFF) >> 1;
	piece->corners[to].colour = colour;
	second->corners[from].colour = colour;

	/* the palette and the page stay with the corner's number, so all three corners take theirs over */
	first_texture = WORD(piece->corners[0].texture);
	second_texture = WORD(piece->corners[1].texture);
	third_texture = WORD(piece->corners[2].texture);
	WORD(second->corners[0].texture) = first_texture;
	WORD(second->corners[1].texture) = second_texture;
	WORD(second->corners[2].texture) = third_texture;

	/* The middle in the texture.  A slip of the shipped function: u and v are read as one signed number, so when only one of the two ends lies in the
	   page's lower half, from line 128 on, its sign takes the middle half a page off. */
	from_texture = piece->corners[from].texture;
	to_texture = piece->corners[to].texture;
	u = (from_texture & 0xFF) + (to_texture & 0xFF) >> 1 & 0xFF;
	v = (from_texture >> 8) + (to_texture >> 8) >> 1;
	texture = v << 8 | u;
	piece->corners[to].texture = texture;
	second->corners[from].texture = texture;
	gte_stsxy(&piece->corners[to].place);
	gte_stsxy(&second->corners[from].place);

	DRAW_PIECE(piece, to_corner, work->depth_to, 200, 9, cut_again_gt3);
	DRAW_PIECE(second, from_corner, work->depth_from, 200, 9, cut_again_gt3);
	return next;
}

#define DRAW_WHOLE_GT3() do { \
	gte_stsz3c(depths); \
	if ((depths[0] - 48 & depths[1] - 48 & depths[2] - 48) < 0) \
		break; \
	SET_TEXTURE(face); \
	COLOUR_WHOLE(9); \
	primitive = (u_char *)(triangle + 1); \
} while (0)

/* Draws the textured faces of a cell of the level near the camera, and cuts up those with a side longer than 200 dots on the screen; with two_sided those that
   are seen from both sides.  Called at the same places as blf_emit_g3_near, by DrawBLF once for each kind.  The steps are blf_emit_gt3_far's and
   blf_emit_g3_near's and are explained there.
   This C is our reconstruction.  It does what the shipped function does, which stands in tuned/blf_emit_gt3_near.h. */
void blf_emit_gt3_near(LevelCell *cell, int two_sided, int camera_y, int sort_offset)
{
	LevelWork *work = (LevelWork *)getScratchAddr(0);
	LevelFace *face, *next_face, *last;
	POLY_GT3 *triangle;
	u_char *primitive;		/* the next free one */
	u_long *ordering_table, *list;
	int faces_left, fog_start, wave_time;
	int first, second, third;	/* the corners on the screen, x in the lower half of the word, y in the upper one */
	int right = 512 << 16, bottom = 240 << 16;
	int farther_back, distance, away, fade, length;
	u_long first_colour, second_colour, third_colour;
	u_long first_place, second_place, third_place;	/* the corners in the texture, with the palette above the first and the page above the second */
	long turn, depth, corners[3], depths[3], turned[3];

	KEEP_VALUES();

	/* where the two kinds stand in the cell: see blf_emit_gt3_far */
	if (two_sided) {
		faces_left = cell->faces.two_sided_count;
		if (faces_left == 0)
			return;
		face = (LevelFace *)((u_char *)(cell->data + 1) + cell->faces.coloured_count * 44 + cell->faces.coloured_hidden * 32
				     + cell->faces.textured_count * 56 + cell->faces.textured_hidden * 32);
		work->two_sided = 1;
	} else {
		faces_left = cell->faces.textured_count;
		if (faces_left == 0)
			return;
		face = (LevelFace *)((u_char *)(cell->data + 1) + cell->faces.coloured_count * 44 + cell->faces.coloured_hidden * 32);
		KEEP_REACH();
		FIND_FACES_IN_REACH();		/* returns when none is; only these are left out when they are too far above or below the camera */
		work->two_sided = 0;
	}
	FrameFacesDrawnTotal += faces_left;

	gte_ldv3c(&face->x0);
	ordering_table = FrameOt;
	primitive = (u_char *)NextPrimitive;
	fog_start = fog_near_dist;
	do {
		next_face = face + 1;
		gte_rtpt();
		KEEP_NEXT_CORNERS();
		faces_left--;
		if (work->two_sided != 0) {
			turn = 1;
		} else {
			gte_nclip();
			gte_stopz(&turn);
		}
		FIND_MOVEMENT(face);
		if (turn <= 0)
			goto face_done;
		GET_CORNERS();
		triangle = (POLY_GT3 *)primitive;

		if (face->ground & FACE_WHOLE) {
			farther_back = (face->farther_back & 0xF) * 32;
			gte_avsz3();
			wave_time = work->wave_time;
			if (work->under_water != 0)
				WAVER_CORNERS();
			SET_POINTS(triangle, first, second, third);
			gte_stotz(&depth);
			distance = depth;
			ADD_HEIGHT();
			away = distance * 4 - fog_start;
			FIND_LIST();
			DRAW_WHOLE_GT3();
		} else {
			wave_time = work->wave_time;
			if (work->under_water != 0)
				WAVER_CORNERS();
			SET_POINTS(triangle, first, second, third);
			gte_stlvnl(work->view.third);
			if (BESIDE_PICTURE(first, second, third))
				goto face_done;
			FIND_LONG_SIDE(200, first, second, third);
			if (length <= 200 * 200) {
				gte_avsz3();
				farther_back = (face->farther_back & 0xF) * 32;
				gte_stotz(&depth);
				distance = depth;
				away = distance * 4 - fog_start;
				ADD_HEIGHT();
				FIND_LIST();
				DRAW_WHOLE_GT3();
			} else {
				gte_avsz3();
				work->cuts_left = 3;
				gte_ReadRotMatrix(&work->camera);
				farther_back = (face->farther_back & 0xF) * 32;
				gte_stotz(&depth);
				distance = depth;
				ADD_HEIGHT();
				FIND_LIST();
				KEEP_VIEW();

				if (((short)work->corners[0].depth - 48 & (short)work->corners[1].depth - 48 & (short)work->corners[2].depth - 48) >= 0) {
					gte_SetRotMatrix(&unit_matrix);
					gte_SetTransMatrix(&unit_matrix);
					SET_COLOURS();
					SET_TEXTURE(face);
					primitive = (u_char *)cut_gt3((PieceGT3 *)triangle, (PieceGT3 *)triangle + 1, list);
				}
				gte_SetRotMatrix(&work->camera);
				gte_SetTransMatrix(&work->camera);
			}
		}

	face_done:
		face = next_face;
		gte_ldv3c(work->next);
	} while (faces_left != 0);
	NextPrimitive = (unsigned int)primitive;
}
#else
#include "tuned/blf_emit_gt3_near.h"	/* as it was shipped */
#endif
