/* blf_emit_gt3.c: draws the textured faces of the models that are cut at a height; blf_emit.c draws those with only a colour for each corner. */
#include <stdlib.h>	/* ABS (through abs.h) */
#include "blasto.h"	/* the shared types and declarations */
#include <libetc.h>	/* getScratchAddr */
#include "../engine/gte.h"	/* gte_*: the GTE's commands as inline instructions */
#include "../engine/gpvm.h"	/* gp_thread, the running script thread in $s7 */

ClipHeights model_part;	/* the heights between which the model of now is drawn */

/* A corner of a POLY_GT3. */
typedef struct TexturedCorner {
	u_char r, g, b, code;
	short x, y;
	u_char u, v;
	u_short word;
} TexturedCorner;

/* The three texture coordinates, with the colour table and the texture page. */
#define TEXTURE_CORNERS(primitive, face) \
	WORD(primitive->u0) = WORD(face->u0); \
	WORD(primitive->u1) = WORD(face->u1); \
	WORD(primitive->u2) = WORD(face->u2);

/* As blf_emit_g3, for the faces with a texture, which follow the others of `cell`: a cut side moves the corner's place in the
   texture along with its colour. */
void blf_emit_gt3(LevelCell *cell, int unused_argument)
{
	SVECTOR corners[3], turned[3];	/* of the cut face; as the view has them */
	int order[3];		/* the corner that is outside, then the other two */
	POLY_GT3 whole;		/* only its colours and texture places, for both triangles */
	int part[3];		/* of a side, that is cut off: 4096 is all of it */
	LevelFace *face;
	int x, y, z;
	TexturedCorner *whole_corners, *first_corners = 0;
	int distance, count;
	POLY_GT3 *primitive;
	TexturedCorner *drawn, *moved, *other;
	int side, inside /* a bit for each corner */, inside_count, corner, depth;
	int number;		/* of a corner; before the loops and behind them also what depth is for the two triangles */

	face = (LevelFace *)((char *)(cell->data + 1) + cell->faces.coloured_count * sizeof(ColouredFace) + cell->faces.coloured_hidden * HIDDEN_FACE_SIZE);
	distance = fog_near_dist;
	for (count = cell->faces.textured_count; count > 0; count--, face++) {
		side = -1;	/* 0: it crosses model_part.low, the upper end, 1: model_part.high, the lower end */
		gte_ldv3c(&face->x0);
		gte_rtpt();
		gte_stsz3c(getScratchAddr(4));
		if (CORNER_DEPTH(0) < 128)
			continue;
		if (face->y0 >= model_part.low && face->y1 >= model_part.low && face->y2 >= model_part.low) {
			if (face->y0 <= model_part.high && face->y1 <= model_part.high && face->y2 <= model_part.high) {
				gte_nclip();
				gte_stopz(getScratchAddr(2));
				if (TURN <= 0)
					continue;
				primitive = (POLY_GT3 *)NextPrimitive;
				setPolyGT3((POLY_GT3 *)NextPrimitive);
				NextPrimitive += sizeof(POLY_GT3);
				gte_stsxy3_gt3(primitive);
				TEXTURE_CORNERS(primitive, face)
				gte_avsz3();
				gte_stotz(getScratchAddr(1));
				number = 376 - (primitive->y0 + primitive->y1 + primitive->y2);
				number = SCREEN_DEPTH + (ABS(number) >> 2);
				number += (face->farther_back & 0xF) * 32;
				AWAY = SCREEN_DEPTH * 4 - distance;
				if (AWAY < -1728) {
					WORD(primitive->r0) = WORD(face->colours[0]);
					WORD(primitive->r1) = WORD(face->colours[1]);
					WORD(primitive->r2) = WORD(face->colours[2]);
					addPrim(FrameOt + (number >> 1 & 2047), primitive);
					continue;
				}
				addPrim(FrameOt + (number >> 1 & 2047), primitive);
				FADE_COLOURS(primitive, face, number);
				continue;
			}
			side = 1;
			if (face->y0 > model_part.high + 1728)
				continue;
			inside = 0;
			inside_count = 0;
			if (face->y0 < model_part.high) {
				inside = 1;
				inside_count = 1;
			}
			if (face->y1 < model_part.high) {
				inside += 2;
				inside_count++;
			}
			if (face->y2 < model_part.high) {
				inside += 4;
				inside_count++;
			}
		} else {
			side = 0;
			if (face->y0 < model_part.low - 1728)
				continue;
			inside = 0;
			inside_count = 0;
			if (face->y0 > model_part.low) {
				inside = 1;
				inside_count = 1;
			}
			if (face->y1 > model_part.low) {
				inside += 2;
				inside_count++;
			}
			if (face->y2 > model_part.low) {
				inside += 4;
				inside_count++;
			}
		}
		if (side < 0 || inside_count == 0)
			continue;
		corners[0] = *(SVECTOR *)&face->x0;
		corners[1] = *(SVECTOR *)&face->x1;
		corners[2] = *(SVECTOR *)&face->x2;
		if (inside_count == 1) {
			corner = inside >> 1;
			x = corners[corner].vx;
			y = corners[corner].vy;
			z = corners[corner].vz;
			for (number = 0; number < 3; number++)
				if (number != corner) {
					if (side == 1)
						part[number] = (corners[number].vy - model_part.high << 12) / (corners[number].vy - y | 1);
					else
						part[number] = (model_part.low - corners[number].vy << 12) / (y - corners[number].vy | 1);
					corners[number].vx -= (corners[number].vx - x) * part[number] / 4096;
					corners[number].vz -= (corners[number].vz - z) * part[number] / 4096;
					corners[number].vy = (&model_part.low)[side];
				}
			gte_ldv0(&corners[0]);
			gte_rtv0tr();
			gte_stsv(&corners[0]);
			gte_ldv0(&corners[1]);
			gte_rtv0tr();
			gte_stsv(&corners[1]);
			gte_ldv0(&corners[2]);
			gte_rtv0tr();
			gte_stsv(&corners[2]);
			gte_ldv3c(corners);
			PushMatrix();
			SetRotMatrix(&unit_matrix);
			SetTransMatrix(&unit_matrix);
			gte_rtpt();
			gte_nclip();
			gte_stopz(getScratchAddr(2));
			if (TURN > 0) {
				primitive = (POLY_GT3 *)NextPrimitive;
				setPolyGT3((POLY_GT3 *)NextPrimitive);
				NextPrimitive += sizeof(POLY_GT3);
				gte_stsxy3_gt3(primitive);
				WORD(primitive->r0) = WORD(face->colours[0]);
				WORD(primitive->r1) = WORD(face->colours[1]);
				WORD(primitive->r2) = WORD(face->colours[2]);
				drawn = (TexturedCorner *)&primitive->r0;
				other = &drawn[corner];
				TEXTURE_CORNERS(primitive, face)
				for (number = 0; number < 3; number++)
					if (number != corner) {
						moved = &drawn[number];
						moved->r -= (moved->r - other->r) * part[number] / 4096;
						moved->g -= (moved->g - other->g) * part[number] / 4096;
						moved->b -= (moved->b - other->b) * part[number] / 4096;
						moved->u -= (moved->u - other->u) * part[number] / 4096;
						moved->v -= (moved->v - other->v) * part[number] / 4096;
					}
				gte_avsz3();
				gte_stotz(getScratchAddr(1));
				number = 376 - (primitive->y0 + primitive->y1 + primitive->y2);
				number = SCREEN_DEPTH + (ABS(number) >> 2);
				number += (face->farther_back & 0xF) * 32;
				addPrim(FrameOt + (number >> 1 & 2047), primitive);
				FADE_OWN_COLOURS(primitive, face, number);
			}
			PopMatrix();
		} else {
			WORD(whole.r0) = WORD(face->colours[0]);
			WORD(whole.r1) = WORD(face->colours[1]);
			WORD(whole.r2) = WORD(face->colours[2]);
			whole_corners = (TexturedCorner *)&whole.r0;
			TEXTURE_CORNERS((&whole), face)
			if (!(inside & 1)) {
				order[0] = 0;
				order[1] = 1;
				order[2] = 2;
			}
			if (!(inside & 2)) {
				order[0] = 1;
				order[1] = 0;
				order[2] = 2;
			}
			if (!(inside & 4)) {
				order[0] = 2;
				order[1] = 1;
				order[2] = 0;
			}
			x = corners[order[0]].vx;
			y = corners[order[0]].vy;
			z = corners[order[0]].vz;
			/* first the triangle with the cut on the side to order[1], then the one with that on the side to order[2] */
			for (number = 1; number < 3; number++) {
				primitive = (POLY_GT3 *)NextPrimitive;
				setPolyGT3((POLY_GT3 *)NextPrimitive);
				NextPrimitive += sizeof(POLY_GT3);
				WORD(primitive->r0) = WORD(whole_corners[0].r);
				WORD(primitive->r1) = WORD(whole_corners[1].r);
				WORD(primitive->r2) = WORD(whole_corners[2].r);
				WORD(primitive->u0) = WORD(whole_corners[0].u);
				WORD(primitive->u1) = WORD(whole_corners[1].u);
				WORD(primitive->u2) = WORD(whole_corners[2].u);
				drawn = (TexturedCorner *)&primitive->r0;
				if (number == 2) {
					corners[order[1]].vx = corners[order[0]].vx;
					corners[order[1]].vy = corners[order[0]].vy;
					corners[order[1]].vz = corners[order[0]].vz;
					WORD(drawn[order[1]].r) = WORD(first_corners[order[0]].r);
					*(short *)&drawn[order[1]].u = *(short *)&first_corners[order[0]].u;
				}
				if (side == 1)
					part[0] = (y - model_part.high << 12) / (y - corners[order[number]].vy | 1);
				else
					part[0] = (model_part.low - y << 12) / (corners[order[number]].vy - y | 1);
				corners[order[0]].vx = x + (corners[order[number]].vx - x) * part[0] / 4096;
				corners[order[0]].vz = z + (corners[order[number]].vz - z) * part[0] / 4096;
				corners[order[0]].vy = (&model_part.low)[side];
				gte_ldv0(&corners[0]);
				gte_rtv0tr();
				gte_stsv(&turned[0]);
				gte_ldv0(&corners[1]);
				gte_rtv0tr();
				gte_stsv(&turned[1]);
				gte_ldv0(&corners[2]);
				gte_rtv0tr();
				gte_stsv(&turned[2]);
				PushMatrix();
				SetRotMatrix(&unit_matrix);
				SetTransMatrix(&unit_matrix);
				gte_ldv3c(turned);
				gte_rtpt();
				moved = &drawn[order[0]];
				other = &drawn[order[number]];
				moved->r -= (moved->r - other->r) * part[0] / 4096;
				moved->g -= (moved->g - other->g) * part[0] / 4096;
				moved->b -= (moved->b - other->b) * part[0] / 4096;
				moved->u -= (moved->u - other->u) * part[0] / 4096;
				moved->v -= (moved->v - other->v) * part[0] / 4096;
				if (number == 1) {
					gte_nclip();
					gte_stopz(getScratchAddr(2));
					if (TURN <= 0) {
						PopMatrix();
						break;
					}
					first_corners = drawn;
				}
				gte_stsxy3_gt3(primitive);
				gte_avsz3();
				gte_stotz(getScratchAddr(1));
				depth = 376 - (primitive->y0 + primitive->y1 + primitive->y2);
				primitive->code = face->colours[0].cd;
				depth = SCREEN_DEPTH + (ABS(depth) >> 2);
				depth += (face->farther_back & 0xF) * 32;
				addPrim(FrameOt + (depth >> 1 & 2047), primitive);
				FADE_OWN_COLOURS(primitive, face, depth);
				PopMatrix();
			}
		}
	}
}
