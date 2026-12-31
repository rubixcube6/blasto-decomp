/* blf_emit.h: what the C versions of the four functions that draw the level's faces share: blf_emit_g3_far (mesh.c), and blf_emit_gt3_far,
   blf_emit_g3_near and blf_emit_gt3_near (level_faces.c).  First the steps of all four, then those of the two that draw near faces.  The shipped
   texts in tuned/ use none of it.  It needs gte.h, which cannot be included twice.
   The steps are macros and use the variables of the function they stand in by name: work, face, faces_left, first, second, third and so on. */
#include <libetc.h>	/* getScratchAddr */
#include <stdlib.h>	/* ABS */

extern long rcossin_tbl[];	/* LIBGTE's table behind rsin and rcos: 4096 angles, the sine in the lower half of the word, the cosine in the upper one */

/* A corner as the GTE takes it: x in the lower half of the first word, y in the upper one, z in the lower half of the second. */
typedef struct Corner {
	int place, depth;
} Corner;

/* What the functions keep in the scratchpad while they draw, at the shipped functions' places. */
typedef struct LevelWork {
	MATRIX camera;		/* while a face is cut up: what the GTE turns and moves the level by */
	int pad_20[3];
	u_long fog_colour;	/* the caller has put it there */
	Corner corners[3];	/* of the piece that is cut up, in the camera's view */
	union {
		Corner middle;	/* of the side that is cut, in the view */
		long third[3];	/* before that: the face's third corner in the view, x, y and z */
	} view;
	u_long first_colour;	/* of the piece that is cut, with the primitive's code */
	Corner next[3];		/* the next face's corners */
	int depth_from, depth_to;	/* of the two ends of the side that was cut last */
	int cuts_left;		/* how many times a piece may still be cut */
	u_long wave_time;	/* for WAVER: the time, 256 a tick */
	int pad_80[2];
	int under_water;	/* not 0: the camera is under water */
	int movement;		/* of a texture that moves: how many dots to the side */
	int two_sided;		/* not 0: the faces are seen from both sides */
	int camera_y;
	int sort_offset;	/* twice the caller's: the lists are counted in half steps */
	int pad_9C;
	int reach;		/* how far above and below the camera the faces are drawn */
} LevelWork;

/* The steps the functions have in common.  They work on the functions' own variables. */

/* What stays the same for all faces. */
#define KEEP_VALUES() do { \
	work->under_water = MainGameData->camera_under_water; \
	work->wave_time = MainGameData->ticks * 256; \
	work->camera_y = camera_y; \
	work->sort_offset = sort_offset * 2; \
} while (0)

/* How far above and below the camera the faces are drawn: 9500, or what the level the player is in says. */
#define KEEP_REACH() do { \
	LevelNode *level = MainGameData->level; \
	int reach = 9500; \
\
	if (level != 0 && level->faces_reach != 0) \
		reach = level->faces_reach; \
	work->reach = reach; \
} while (0)

/* The faces are sorted by the height of their first corner, the highest first; y grows downwards.  Those too far above the camera stand at the start,
   those too far below it at the end; both are left out.  When no face is left, there is nothing to draw: this step returns from the function. */
#define FIND_FACES_IN_REACH() do { \
	while (face->y0 <= work->camera_y - work->reach) { \
		if (--faces_left == 0) \
			return; \
		face++; \
	} \
	last = &face[faces_left - 1]; \
	while (last->y0 >= work->camera_y + work->reach) { \
		if (--faces_left == 0) \
			return; \
		last--; \
	} \
} while (0)

/* Under water the picture wavers: a corner, x and y in one word, moves by up to 8 dots to the side, by the cosine of its height and of the time.
   A wave is 64 lines high and takes 64 ticks.  A corner that passes x = 0 also moves by one line, as in the shipped functions. */
#define WAVER(corner) do { \
	corner += rcossin_tbl[(corner >> 14) * 64 + wave_time >> 2 & 4095] >> 25; \
} while (0)

/* All three corners. */
#define WAVER_CORNERS() do { \
	WAVER(first); \
	WAVER(second); \
	WAVER(third); \
} while (0)

/* The corners on the screen, as the GTE has placed them. */
#define GET_CORNERS() do { \
	gte_stsxy3c(corners); \
	first = corners[0]; \
	second = corners[1]; \
	third = corners[2]; \
} while (0)

/* A face counts as farther away when it is far above or below the middle of the picture: by how much a quarter of the sum of the three y differs from
   96. */
#define ADD_HEIGHT() do { \
	int height = (first + second + third >> 18) - 96; \
\
	distance += ABS(height); \
} while (0)

/* The list a face goes into: there are 2048, one for every two steps of distance.  The face itself can ask to be put farther back, and so can the
   caller. */
#define FIND_LIST() do { \
	list = &ordering_table[(distance + farther_back) * 2 + 150 + work->sort_offset >> 2 & 2047]; \
} while (0)

/* What the GTE fades the colours of a face to: the fog's colour, or black for a face that is half transparent.  It wants each part 16 times as large. */
#define SET_FADE_TARGET(colours, fog_colour) do { \
	u_long target = (colours)[0].cd & 2 ? 0 : fog_colour; \
\
	gte_ldfcdir(target << 4 & 0xFF0, target >> 4 & 0xFF0, target >> 12 & 0xFF0); \
} while (0)

/* How far a colour fades, from 0 to 4096. */
#define LIMIT_FADE() do { \
	if (fade < 0) \
		fade = 0; \
	if (fade >= 4096) \
		fade = 4096; \
} while (0)

/* The three colours of a face, each faded by the depth of its corner: not at all up to `fog_start`, wholly from 1024 behind it on.  How far the next one
   fades is worked out while the GTE mixes the one before it. */
#define MIX_COLOURS(colours, fog_colour) do { \
	fade = (depths[0] - fog_start) * 4; \
	gte_ldrgb(&(colours)[0]); \
	LIMIT_FADE(); \
	SET_FADE_TARGET(colours, fog_colour); \
	gte_lddp(fade); \
	fade = (depths[1] - fog_start) * 4; \
	gte_dpcs(); \
	LIMIT_FADE(); \
	gte_strgb(&triangle->r0); \
	gte_ldrgb(&(colours)[1]); \
	gte_lddp(fade); \
	fade = (depths[2] - fog_start) * 4; \
	gte_dpcs(); \
	LIMIT_FADE(); \
	gte_strgb(&triangle->r1); \
	gte_ldrgb(&(colours)[2]); \
	gte_lddp(fade); \
	gte_dpcs(); \
} while (0)

/* Some faces have a texture that moves, by the time, 0 to 31 dots to the side. */
#define FIND_MOVEMENT(face) do { \
	work->movement = 0; \
	if ((face)->ground & FACE_TEXTURE_MOVES) \
		work->movement = work->wave_time >> 8 & 31; \
} while (0)

/* The corners of a face in its texture, u and v, with the palette above the first and the page above the second; moved, when the texture moves. */
#define SET_TEXTURE(face) do { \
	int movement = work->movement; \
\
	first_place = WORD((face)->u0) + movement; \
	second_place = WORD((face)->u1) + movement; \
	third_place = WORD((face)->u2) + movement; \
	WORD(triangle->u0) = first_place; \
	WORD(triangle->u1) = second_place; \
	WORD(triangle->u2) = third_place; \
} while (0)

/* The steps of the two functions that draw near faces. */

/* While the GTE works on this face, the corners of `next_face` are kept.  The last time they are what stands behind the faces; nothing uses them
   then. */
#define KEEP_NEXT_CORNERS() do { \
	work->next[0] = *(Corner *)&next_face->x0; \
	work->next[1] = *(Corner *)&next_face->x1; \
	work->next[2] = *(Corner *)&next_face->x2; \
} while (0)

/* Whether a triangle lies wholly on one side of the picture, which is 512 dots wide and 240 lines high: left of it, above it, right of it or below it.
   The corners are x and y in one word, y in the upper half; `right` and `bottom` are the picture's edges, each where that coordinate stands in the word. */
#define BESIDE_PICTURE(first, second, third) \
	((first & second & third & 0x8000) || (first & second & third) < 0 \
	 || ((first << 16) - right | (second << 16) - right | (third << 16) - right) >= 0 \
	 || (first - bottom | second - bottom | third - bottom) >= 0)

/* The length of a side on the screen, squared.  The GTE does the squaring. */
#define MEASURE_SIDE(length, from, to) do { \
	VECTOR side; \
\
	side.vx = (from >> 16) - (to >> 16); \
	side.vy = (short)(from - to); \
	gte_ldlvl(&side); \
	gte_sqr0(); \
	gte_stlvnl(&side); \
	length = side.vx + side.vy; \
} while (0)

/* Looks for a side that is longer than so many dots, and measures no further when it has found one.  Afterwards `length` is above the limit, squared,
   only if there is such a side. */
#define FIND_LONG_SIDE(dots, first, second, third) do { \
	MEASURE_SIDE(length, first, second); \
	if (length <= dots * dots) { \
		MEASURE_SIDE(length, second, third); \
		if (length <= dots * dots) \
			MEASURE_SIDE(length, third, first); \
	} \
} while (0)

/* Keeps a corner the GTE has turned into the camera's view.  Only the lower 16 bits of x and y are kept, as in the shipped functions, so a corner more
   than 32767 away comes out on the other side.  In the game's files only 48 faces of the level JET2CIT are that long, and by a mistake: the level is
   higher up than 16 bits can say, and their upper corners stand 65536 too low in the file.  They are meant to be 2289 to 4579 high. */
#define KEEP_CORNER(corner, turned) do { \
	(corner).place = (turned)[0] & 0xFFFF | (turned)[1] << 16; \
	(corner).depth = (turned)[2]; \
} while (0)

/* The three corners in the camera's view.  The GTE has just placed them on the screen: the third one is still there in the view (work->view.third), the
   other two as they stand in the level, to be turned now. */
#define KEEP_VIEW() do { \
	gte_rtv0tr(); \
	KEEP_CORNER(work->corners[2], work->view.third); \
	gte_stlvnl(turned); \
	gte_rtv1tr(); \
	KEEP_CORNER(work->corners[0], turned); \
	gte_stlvnl(turned); \
	KEEP_CORNER(work->corners[1], turned); \
} while (0)

/* A face's own colours. */
#define SET_COLOURS() do { \
	first_colour = WORD(face->colours[0]); \
	second_colour = WORD(face->colours[1]); \
	third_colour = WORD(face->colours[2]); \
	WORD(triangle->r0) = first_colour; \
	WORD(triangle->r1) = second_colour; \
	WORD(triangle->r2) = third_colour; \
} while (0)

/* Puts a face that is not cut up into the list and gives it its colours: its own when it is well before the place where fading starts, or else faded
   ones. */
#define COLOUR_WHOLE(size) do { \
	ADD_TO_LIST(*list, triangle, size); \
	if (away < -2000) { \
		SET_COLOURS(); \
	} else { \
		MIX_COLOURS(face->colours, work->fog_colour); \
		gte_strgb(&triangle->r2); \
	} \
} while (0)

/* The steps of the cutting.  The text of cut_g3 (level_faces.c) tells how they follow one another. */

/* The three sides of a triangle. */
#define MEASURE_SIDES() do { \
	first_place = piece->corners[0].place; \
	second_place = piece->corners[1].place; \
	third_place = piece->corners[2].place; \
	MEASURE_SIDE(first_side, first_place, second_place); \
	MEASURE_SIDE(second_side, second_place, third_place); \
	MEASURE_SIDE(third_side, third_place, first_place); \
} while (0)

/* The middle of the side between the corners `from` and `to`, in the view.  The sum of the two x, too, keeps its lower 16 bits only, as in the shipped
   functions. */
#define FIND_MIDDLE() do { \
	from_corner = &work->corners[from]; \
	from_place = from_corner->place; \
	from_depth = from_corner->depth; \
	to_corner = &work->corners[to]; \
	to_place = to_corner->place; \
	to_depth = to_corner->depth; \
	x = (from_place << 16) + (to_place << 16) >> 1; \
	place = (u_long)x >> 16 | (from_place >> 16) + (to_place >> 16) >> 1 << 16; \
	work->depth_from = from_depth; \
	work->depth_to = to_depth; \
	work->view.middle.place = place; \
	work->view.middle.depth = from_depth + to_depth >> 1; \
} while (0)

/* Puts a piece into the list, or cuts it again when a side is still longer than so many dots.  The middle of the cut stands for its corner `corner`, and
   `lost_depth` is the depth of the end of the side which it has replaced.  A piece well behind the camera or beside the picture is left out. */
#define DRAW_PIECE(piece, corner, lost_depth, dots, size, cut_again) do { \
	first_place = (piece)->corners[0].place; \
	second_place = (piece)->corners[1].place; \
	third_place = (piece)->corners[2].place; \
	if (lost_depth + work->view.middle.depth >> 1 < -200) \
		break; \
	if (work->cuts_left != 0) { \
		if (BESIDE_PICTURE(first_place, second_place, third_place)) \
			break; \
		FIND_LONG_SIDE(dots, first_place, second_place, third_place); \
		if (length > dots * dots) { \
			next = cut_again(piece, next, list, corner); \
			break; \
		} \
	} \
	ADD_TO_LIST(*list, piece, size); \
} while (0)

/* Cuts a piece again.  The middle of the last cut takes the place of the corner it stands for, and comes back with that corner for the other piece. */
#define CUT_AGAIN(cut) do { \
	work->cuts_left--; \
	replaced = *corner; \
	middle = work->view.middle; \
	*corner = middle; \
	next = cut(piece, next, list); \
	work->view.middle = middle; \
	*corner = replaced; \
	work->cuts_left++; \
} while (0)
