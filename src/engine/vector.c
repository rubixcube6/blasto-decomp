/* vector.c: the pan angle, the heading vector, the quad and triangle projections and the vector arithmetic, and seven
   script natives. */
#include <sys/types.h>	/* u_long; u_char & co. for libgte.h */
#include <libgte.h>	/* MATRIX, SVECTOR, VECTOR, RotMatrix, RotTrans, RotTransPers, SquareRoot0, csqrt, ratan2, rsin */
#include <libgpu.h>	/* POLY_FT4, POLY_G4 */
#include <libetc.h>	/* getScratchAddr */
#include <stdlib.h>	/* abs, ABS */
#include "engine.h"	/* the types and declarations all the programs share */
#include "gte.h"	/* gte_*: the GTE's commands as inline instructions */
#include "gpvm.h"	/* gp_thread, the running script thread in $s7 */

/* the view's unit vector (heading_unit_vector) and the frame it was worked out in */
static int heading_cached_x;
static int heading_cached_z;
static int heading_cached_frame;

/* The direction in degrees (0..360) in which a place is seen from the camera; 0: straight ahead, 90: to the right. */
int position_to_pan(int x, int y, int z)
{
    SVECTOR local;
    VECTOR rotated;
    MATRIX matrix;
    long flag;
    int total, depth, side, angle;

    local.vx = x - MainGameData->view_position.vx;
    local.vy = y - MainGameData->view_position.vy;
    local.vz = z - MainGameData->view_position.vz;
    matrix.t[2] = 0;
    matrix.t[1] = 0;
    matrix.t[0] = 0;
    PushMatrix();
    SetRotMatrix(&main_view_matrix);
    SetTransMatrix(&matrix);
    RotTrans(&local, &rotated, &flag);
    PopMatrix();
    side = rotated.vx;
    depth = rotated.vz;
    total = ABS(side) + ABS(depth);
    if (total == 0)
        return 0;
    angle = side * 90 / total;
    if (angle < 0) {
        if (depth < 0)
            angle = 180 - angle;
        else
            angle += 360;
    } else if (depth < 0)
        angle = 180 - angle;
    return angle;
}

/* Script native: the stereo pan angle of the point (arg0, arg1, arg2) as heard from the camera. */
int gp_pan_angle(void)
{
    gp_thread->result = position_to_pan(gp_arg0, gp_arg1, gp_arg2);
    return GP_NEXT;
}

/* The x and z of a unit vector turned by the view's heading, worked out once a frame. */
void heading_unit_vector(int *x, int *z)
{
    SVECTOR rotation;
    MATRIX matrix;
    VECTOR out;
    long flag;

    if (heading_cached_frame == MainGameData->frames) {
        *x = heading_cached_x;
    } else {
        heading_cached_frame = MainGameData->frames;
        PushMatrix();
        rotation.vx = rotation.vz = 0;
        rotation.vy = MainGameData->view_rotation.vy;
        RotMatrix(&rotation, &matrix);
        matrix.t[0] = matrix.t[1] = matrix.t[2] = 0;
        SetRotMatrix(&matrix);
        SetTransMatrix(&matrix);
        rotation.vx = 4096;
        rotation.vy = 0;
        RotTrans(&rotation, &out, &flag);
        PopMatrix();
        heading_cached_x = out.vx;
        heading_cached_z = out.vz;
        *x = out.vx;
    }
    *z = heading_cached_z;
}

/* Projects three vertices and returns the nearest depth, or the third vertex's depth when use_nearest's low half is 0. */
int triangle_project_nearest(char *vertices, int use_nearest)
{
    int depth[4];
    int first, second, third, nearest;
    gte_ldv3c(vertices);
    gte_rtpt();
    if (use_nearest << 16) {
        gte_stsz3c(depth);
        first = depth[0];
        second = depth[1];
        if (first < second) {
            third = depth[2];
            nearest = first;
        } else {
            third = depth[2];
            nearest = second;
        }
        if (third < nearest)
            nearest = third;
        return nearest;
    }
    gte_stsz(&depth[0]);
    return depth[0];
}

/* Projects the fourth corner of a quad, after its first three. */
void quad_fourth_corner_project(SVECTOR *vertices)
{
    gte_ldv0(&vertices[3]);
    gte_rtps();
}

/* Sets a textured quad's four texture corners to a width x height box from its first corner. */
void primitive_uv_box(POLY_FT4 *primitive, int width, int height)
{
    primitive->u1 = primitive->u0 + width - 1;
    primitive->v2 = primitive->v0 + height - 1;
    primitive->v1 = primitive->v0;
    primitive->u2 = primitive->u0;
    primitive->u3 = primitive->u1;
    primitive->v3 = primitive->v2;
}

/* The smaller of two screen depths. */
static __inline__ long smaller_depth(long first, long second)
{
    return first < second ? first : second;
}

/* Project a quad's four corners into `polygon`; return the nearest depth of the
 * first three when `use_nearest` is set, otherwise the third corner's. */
int quad_project(POLY_G4 *polygon, SVECTOR *vertices, short use_nearest)
{
    long screen_depths[3];
    long depth;

    gte_ldv3c(vertices);
    gte_rtpt();
    if (use_nearest) {
        gte_stsz3c(screen_depths);
        if (screen_depths[0] < screen_depths[1])
            depth = smaller_depth(screen_depths[0], screen_depths[2]);
        else
            depth = smaller_depth(screen_depths[1], screen_depths[2]);
    } else {
        gte_stsz(&screen_depths[0]);
        depth = screen_depths[0];
    }
    gte_stsxy3_g3(polygon);
    gte_ldv0(&vertices[3]);
    gte_rtps();
    gte_stsxy(&polygon->x3);
    return depth;
}

/* Project a quad's four corners into `polygon`; return the nearest depth of the
 * first three when `use_nearest` is set, otherwise the third corner's.  The body
 * is quad_project's over again. */
int quad_project_second(POLY_G4 *polygon, SVECTOR *vertices, short use_nearest)
{
    long screen_depths[3];
    long depth;

    gte_ldv3c(vertices);
    gte_rtpt();
    if (use_nearest) {
        gte_stsz3c(screen_depths);
        if (screen_depths[0] < screen_depths[1])
            depth = smaller_depth(screen_depths[0], screen_depths[2]);
        else
            depth = smaller_depth(screen_depths[1], screen_depths[2]);
    } else {
        gte_stsz(&screen_depths[0]);
        depth = screen_depths[0];
    }
    gte_stsxy3_g3(polygon);
    gte_ldv0(&vertices[3]);
    gte_rtps();
    gte_stsxy(&polygon->x3);
    return depth;
}

/* Projects three vertices into a POLY_G3's screen positions and returns the nearest depth. */
int triangle_project_g3(char *primitive, char *vertices, int nearest, int unused)
{
    int depth[4];
    int first, second, third, smallest, result;

    gte_ldv3c(vertices);
    gte_rtpt();
    if (nearest << 16) {
        gte_stsz3c(depth);
        first = depth[0];
        second = depth[1];
        if (first < second) { third = depth[2]; smallest = first; }
        else                { third = depth[2]; smallest = second; }
        if (third < smallest) smallest = third;
        result = smallest;
    } else {
        gte_stsz(&depth[0]);
        result = depth[0];
    }
    gte_stsxy3_g3(primitive);
    return result;
}

/* The squared length of a vector. */
int vector_length_squared(VECTOR *vector)
{
    int x = vector->vx, y = vector->vy, z = vector->vz;
    return x * x + y * y + z * z;
}

/* The length of a vector. */
int vector_length(VECTOR *vector)
{
    return SquareRoot0(vector->vx * vector->vx + vector->vy * vector->vy + vector->vz * vector->vz);
}

/* Script native: the length of the vector (arg0, arg1, arg2). */
int gp_vector_length(void)
{
    VECTOR vector;
    vector.vx = gp_arg0;
    vector.vy = gp_arg1;
    vector.vz = gp_arg2;
    gp_thread->result = vector_length(&vector);
    return GP_NEXT;
}

/* Scale `vector` to a length of 4096 into `normalized`; returns the original length (0: nothing written). */
int vector_normalize(VECTOR *vector, VECTOR *normalized)
{
    int length = vector_length(vector);
    int scale;

    if (length == 0)
        return 0;
    scale = 4096 / length;
    normalized->vx = vector->vx * scale;
    normalized->vy = vector->vy * scale;
    normalized->vz = vector->vz * scale;
    return length;
}

/* Scales a vector in place to the given length; the result is its old length, or 0 for a zero vector (left as it is). */
int vector_scale_to(VECTOR *vector, int length)
{
	int magnitude, scale;

	magnitude = vector_length(vector);
	if (magnitude == 0)
		return 0;
	scale = (length << 12) / magnitude;
	vector->vx *= scale;
	vector->vy *= scale;
	vector->vz *= scale;
	vector->vx >>= 12;
	vector->vy >>= 12;
	vector->vz >>= 12;
	return magnitude;
}

/* The vector from `from` to `to`, into `difference`. */
void vector_difference(VECTOR *from, VECTOR *to, VECTOR *difference)
{
    difference->vx = to->vx - from->vx;
    difference->vy = to->vy - from->vy;
    difference->vz = to->vz - from->vz;
}

/* Writes the vector from `from` to `to` into `difference` and scales it to `length`. */
void vector_difference_scaled(VECTOR *from, VECTOR *to, VECTOR *difference, int length)
{
    vector_difference(from, to, difference);
    vector_scale_to(difference, length);
}

/* Where a place of the world, moved by `offset` when there is one, is on the screen; returns its depth, halved. */
int world_to_screen(VECTOR *position, SVECTOR *offset, long *screen)
{
    MATRIX matrix;
    SVECTOR local;
    long scratch, depth;
    int world, view, delta;

    SetTransMatrix(&main_view_matrix);
    world = position->vx;
    view = MainGameData->view_position.vx;
    if (offset != 0)
        delta = world + offset->vx - view;
    else
        delta = world - view;
    local.vx = delta;
    world = position->vy;
    view = MainGameData->view_position.vy;
    if (offset != 0)
        delta = world + offset->vy - view;
    else
        delta = world - view;
    local.vy = delta;
    {
        int depth_world = position->vz;
        int depth_view = MainGameData->view_position.vz;
        if (offset != 0)
            delta = depth_world + offset->vz - depth_view;
        else
            delta = depth_world - depth_view;
    }
    local.vz = delta;
    RotTrans(&local, (VECTOR *)matrix.t, &scratch);
    SetTransMatrix(&matrix);
    return RotTransPers(&local, screen, &depth, &scratch) >> 1;
}

/* Script native: the sine of angle arg0. */
int gp_sine(void)
{
    gp_thread->result = rsin(gp_arg0 & 0xFFF);
    return GP_NEXT;
}

/* Script native: the sine of angle arg0, less 2048. */
int gp_sine_less_2048(void)
{
    gp_thread->result = rsin(gp_arg0 & 0xFFF) - 2048;
    return GP_NEXT;
}

/* Script native: turns the entity the way it moves. */
int gp_face_xz_direction(void)
{
    PlayerEntity *entity = driven_entity;

    entity->rotation.vy = ratan2(entity->velocity.vx, entity->velocity.vz);
    return GP_NEXT;
}

/* Script native: the squared distance from (arg0, arg1, arg2) to the player. */
int gp_player_distance_squared(void)
{
    PlayerEntity *player = MainGameData->player;
    int delta_x = gp_arg0 - player->position.vx;
    int delta_y = gp_arg1 - player->position.vy;
    int delta_z = gp_arg2 - player->position.vz;
    gp_thread->result = delta_x * delta_x + delta_y * delta_y + delta_z * delta_z;
    return GP_NEXT;
}

/* Script native: scales the vector in arg0..arg2 to length arg3, writing each part back to its variable; the result is the old length. */
int gp_vector_scale(void)
{
    VECTOR vector;
    vector.vx = gp_arg0;
    vector.vy = gp_arg1;
    vector.vz = gp_arg2;
    gp_thread->result = vector_scale_to(&vector, gp_arg3);
    gp_result_store(0, vector.vx)
    gp_result_store(1, vector.vy)
    gp_result_store(2, vector.vz)
    return GP_NEXT;
}

/* Script native: the square root of arg0. */
int gp_square_root(void)
{
    gp_thread->result = csqrt(gp_arg0);
    return GP_NEXT;
}
