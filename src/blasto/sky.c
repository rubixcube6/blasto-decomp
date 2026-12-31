/* sky.c: draws the sky. */
#include "blasto.h"	/* the shared types and declarations */
#include "../engine/gte.h"	/* the GTE's commands, and INLINE_C.H's macros that load and store its registers */

/* sky_dome_emit was written in assembly from the start, as far as can be seen.  It stands here twice, with its two numbers, and TUNE (engine.h) picks
   one: 0, plain C; 1, what was shipped. */
#if !TUNE
/* What the heights of the sky's first two lines start from: nine bits of a number are a height, and next_number makes the next number out of it. */
u_long sky_height_seeds[2] = { 0x492759A0, 0x2F3789EC };

#define HEIGHT(line)	((line) & 0x1FF << 16)		/* 0 to 511, where y stands in the word */
#define IN_SIGHT(depth)	((depth) < 1000 ? 0 : (depth) < 22385)	/* neither too near to be drawn nor too far away */

/* The number for the next point of a line: less itself, turned round by 8 bits. */
static __inline__ u_long next_number(u_long number)
{
	u_long turned = number >> 24;

	turned |= number << 8;
	return number - turned;
}

/* Gives the GTE the point of a line at place and z, as one of the three it works on. */
#define LOAD_POINT(load, line) do { \
	WORD(point.vx) = place + HEIGHT(line); \
	point.vz = z; \
	load(&point); \
} while (0)

/* The texture on a quadrangle: the same 32 by 32 dots on each. */
#define SET_TEXTURE(quad) do { \
	WORD((quad)->u0) = upper_left; \
	WORD((quad)->u1) = lower_left; \
	WORD((quad)->u2) = upper_right; \
	WORD((quad)->u3) = lower_right; \
} while (0)

/* How dark the sky's colour gets at a depth: the darker the farther away, up to 4095.  gte_dpcs then makes the colour. */
#define SET_FADE(depth) do { \
	if (depth > 16380) \
		fade = 4095; \
	else \
		fade = depth >> 2; \
	gte_lddp(fade); \
} while (0)

/* The colour of a point, in its quadrangle and in the one beside it. */
#define SET_COLOUR(own, beside) do { \
	WORD(own) = faded; \
	WORD(beside) = faded; \
} while (0)

/* Draws the sky: a net of 9 rows of 8 quadrangles, each 6000 wide and deep, at the height game->sky.  The heights of its points differ by up to 511, in
   the same way in every frame.  Called by sky_dome_draw (game_frame.c), which has given the GTE the camera's matrix, with the texture's palette and page
   (GetClut, GetTPage), how far the texture has moved, 0 to 31 dots, and the colour with the code of a POLY_GT4.
   This C is our reconstruction.  It takes the way of the shipped function, which stands in tuned/sky.h. */
void sky_dome_emit(int clut, int page, int scroll, int colour)
{
	unsigned int *list;
	POLY_GT4 *quad;
	u_char *primitive;			/* the next free one */
	u_long upper_left, lower_left, upper_right, lower_right;	/* the texture's corners: u and v, above the first the palette, above the second the page */
	u_long this_line, next_line, start_of_next;	/* the numbers for the heights of a row's two lines */
	u_long place;				/* x in the lower half of the word, the sky's height in the upper one */
	int z, rows, turns, fade;
	SVECTOR point;
	long first_depth, second_depth, third_depth;	/* of the three points the GTE has worked on */
	u_long faded;				/* the colour it has made */

	gte_ldfcdir(0, 0, 0);			/* what is far away gets dark */
	upper_left = (clut << 16) + scroll;
	lower_left = (page << 16 | 32 << 8) + scroll;
	upper_right = 32 + scroll;
	lower_right = (32 << 8 | 32) + scroll;
	this_line = sky_height_seeds[0];
	next_line = sky_height_seeds[1];
	primitive = (u_char *)NextPrimitive;
	z = -30000;

	for (rows = 9; rows != 0; rows--) {
		start_of_next = next_line;
		turns = 3;
		place = MainGameData->sky << 16 | -24000 & 0xFFFF;
		primitive += sizeof(POLY_GT4);	/* a row's first quadrangle also writes to the one before it, which nothing draws */
		list = &FrameOt[1982];	/* where sky_dome_draw puts the texture's window */
		gte_ldrgb(&colour);

		/* A turn has six points: 0, 2 and 4 on this line, 1, 3 and 5 on the next one, so z goes there and back.  They make two quadrangles, and the
		   last two of them make a third one with the first two of the next turn.  Each point also goes into the quadrangles beside it, drawn or not. */
		do {
			quad = (POLY_GT4 *)primitive;

			/* points 0, 1 and 2 */
			LOAD_POINT(gte_ldv0, this_line);
			z += 6000;
			LOAD_POINT(gte_ldv1, next_line);
			place += 6000;
			z -= 6000;
			LOAD_POINT(gte_ldv2, this_line);
			z += 6000;
			gte_rtpt();

			/* the first quadrangle: its fourth corner is point 3, which comes with the second one */
			SET_TEXTURE(quad);
			gte_stsz3(&first_depth, &second_depth, &third_depth);
			if (IN_SIGHT(first_depth)) {
				ADD_TO_LIST(*list, quad, 12);
				gte_stsxy3_gt4(quad);
			}
			gte_stsxy3(&quad[-1].x2, &quad[-1].x3, &quad[1].x0);

			/* the colours of the three points: each is written while the GTE makes the next one */
			SET_FADE(first_depth);
			gte_dpcs();
			gte_strgb(&faded);
			SET_FADE(second_depth);
			SET_COLOUR(quad->r0, quad[-1].r2);
			gte_dpcs();
			gte_strgb(&faded);
			SET_FADE(third_depth);
			SET_COLOUR(quad->r1, quad[-1].r3);
			gte_dpcs();
			gte_strgb(&faded);
			SET_COLOUR(quad->r2, quad[1].r0);

			/* points 3, 4 and 5 */
			LOAD_POINT(gte_ldv0, next_line);
			place += 6000;
			z -= 6000;
			LOAD_POINT(gte_ldv1, this_line);
			z += 6000;
			LOAD_POINT(gte_ldv2, next_line);
			z -= 6000;
			place += 6000;
			gte_rtpt();

			/* the second quadrangle: its first corner is point 2, whose depth is still there */
			quad++;
			if (IN_SIGHT(third_depth)) {
				SET_TEXTURE(quad);
				ADD_TO_LIST(*list, quad, 12);
				gte_stsxy3(&quad->x1, &quad->x2, &quad->x3);
			}
			gte_stsxy3(&quad[-1].x3, &quad[1].x0, &quad[1].x1);
			gte_stsz3(&first_depth, &second_depth, &third_depth);

			/* their colours, and the numbers for the next turn */
			SET_FADE(first_depth);
			gte_dpcs();
			this_line = next_number(this_line);
			gte_strgb(&faded);
			SET_FADE(second_depth);
			SET_COLOUR(quad->r1, quad[-1].r3);
			gte_dpcs();
			next_line = next_number(next_line);
			gte_strgb(&faded);
			SET_FADE(third_depth);
			SET_COLOUR(quad->r2, quad[1].r0);
			gte_dpcs();
			gte_strgb(&faded);
			SET_COLOUR(quad->r3, quad[1].r1);

			/* the third one, which the next turn completes: the last turn of a row has none */
			quad++;
			turns--;
			if (turns != 0 && IN_SIGHT(third_depth)) {
				ADD_TO_LIST(*list, quad, 12);
				SET_TEXTURE(quad);
			}
			primitive = (u_char *)(quad + 1);
		} while (turns != 0);

		this_line = start_of_next;	/* this row's far line is the next row's near one */
		z += 6000;
	}
	NextPrimitive = (unsigned int)primitive;
}
#else
#include "tuned/sky_dome_emit.h"	/* as it was shipped */
#endif
