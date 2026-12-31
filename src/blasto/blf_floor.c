/* blf_floor.c: the height of the floor at a place in the loaded levels, and the sine tables the moving faces are drawn with. */
#include "blasto.h"	/* the shared types and declarations */
#include "../engine/gpvm.h"	/* gp_thread, the running script thread in $s7 */

/* Never written, like those in blf_emit.c; nothing calls them. */
void blf_emit_unfinished_7(void) {}
void blf_emit_unfinished_8(void) {}
void blf_emit_unfinished_9(void) {}
void blf_emit_unfinished_10(void) {}

/* Never written: the faces of a model that are seen from both sides (entity_faces_draw calls it for them). */
void blf_emit_two_sided_unfinished(void) {}

/* The height of the floor at x, z in the loaded levels: that of the first face with two sides in the cell there; 0xFFFFFF when
   there is none.  Only this one cell is searched, none of those around it. */
int blf_floor_height(int x, int z)
{
	VECTOR place;
	LevelNode *level;
	LevelCell *cell;
	LevelFace *face;
	int cell_x, cell_z, near_x, near_z;
	int distance;
	int place_x, place_z;

	for (distance = 0; distance < 1; distance++)
		for (level = first_of_levels; level != 0; level = level->next) {
			if (level->loaded != LEVEL_LOADED)
				continue;
			place_x = x + level->offset.vx;
			place_z = z + level->offset.vz;
			place.vx = place_x;
			place.vy = 0;
			place.vz = place_z;
			cell_z = (place.vz - level->header->origin_z) / level->header->cell_size_z;
			cell_x = (place.vx - level->header->origin_x) / level->header->cell_size_x;
			for (near_z = cell_z - distance; near_z <= cell_z + distance; near_z++)
				for (near_x = cell_x - distance; near_x <= cell_x + distance; near_x++) {
					cell = level_cell_find(near_x, near_z, level);
					if (cell != 0 && cell->x == near_x && cell->z == near_z
					    && (cell->faces.two_sided_count != 0 || cell->faces.two_sided_hidden != 0)) {
						face = (LevelFace *)((char *)cell->data + sizeof(BlfCell) + cell->faces.coloured_count * sizeof(ColouredFace)
						    + cell->faces.coloured_hidden * HIDDEN_FACE_SIZE + cell->faces.textured_count * sizeof(LevelFace)
						    + cell->faces.textured_hidden * HIDDEN_FACE_SIZE);
						return face->y0 - level->offset.vy;
					}
				}
		}
	return 0xFFFFFF;
}

/* Script native: result = the height of the level's floor at x (argument 0), z (argument 1). */
int gp_floor_height(void)
{
	gp_thread->result = blf_floor_height(gp_arg0, gp_arg1);
	return GP_NEXT;
}

/* Script native: the same as gp_floor_height. */
int gp_floor_height_2(void)
{
	gp_thread->result = blf_floor_height(gp_arg0, gp_arg1);
	return GP_NEXT;
}

/* Fills the two tables the moving faces are drawn with: 128 steps of a sine, 32 of 4096 angle units each. */
void blf_wave_table_init(int amplitude)
{
	int number;
	short wave;

	for (number = 0; number < 128; number++) {
		wave = amplitude * (rsin(number * 32) >> 6);
		wave += wave >> 1;
		wave_lift[number] = wave;
		wave_normals[number].vx = rsin(number * 32) >> 4;
		wave_normals[number].vy = -15000;
		wave_normals[number].vz = 0;
	}
}
