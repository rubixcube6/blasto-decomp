/* script_entity.c: script natives of an entity: its threads, what it turns to, aims and looks at, its script bytes, its waypoints, its
   animations and the paths it walks. */
#include "blasto.h"	/* the shared types and declarations */
#include <libetc.h>	/* getScratchAddr */
#include <stdio.h>	/* sprintf */
#include <strings.h>	/* memset, strcmp, strcpy, strncmp, strncpy */
#include <abs.h>	/* ABS */
#include "../engine/gpvm.h"	/* gp_thread, the running script thread in $s7 */

/* Script native: the player stops for an animation (argument 0: its set, argument 1: which) that is played to its end;
   result: 1 when it has begun (player_held_animation_start). */
int gp_player_held_animation_start(void)
{
	gp_thread->result = player_held_animation_start(gp_arg0, gp_arg1);
	return GP_NEXT;
}

/* Script native: the player has come to the last level, which a saved game keeps. */
int gp_last_level_set(void)
{
	mailbox->last_level = 1;
	return GP_NEXT;
}

/* Script native: the same as gp_safe_places_restart, but the result stays as it is. */
int gp_safe_places_restart_2(void)
{
	safe_places_restart();
	return GP_NEXT;
}

/* Script native: wakes the thread that started this one. */
int gp_parent_wake(void)
{
	if (gp_thread->parent != 0)
		gp_thread->parent->woken = 1;
	return GP_NEXT;
}

/* Script native: result = the kind of ground of a face the entity touches (argument 0: which), or -1. */
int gp_touched_ground_get(void)
{
	LevelFace *face = touched_face_get(driven_entity, gp_arg0);

	gp_thread->result = face != 0 ? face->ground & GROUND_KIND : -1;
	return GP_NEXT;
}

/* Script natives that were never written; no script calls them. */
int gp_unfinished_native_245(void) {}
int gp_unfinished_native_244(void) {}
int gp_unfinished_native_243(void) {}
int gp_unfinished_native_242(void) {}

/* Script native: sets flag argument 0 of the entity's level. */
int gp_level_flag_set(void)
{
	u_int number = gp_arg0;

	if (number < 512) {
		if (driven_entity->level != 0 && number != 0)
			driven_entity->level->flags[number] = 1;
	} else {
		debug_hook();
	}
	return GP_NEXT;
}

/* Script native: the entity takes the place and the rotation the world is seen from; result = what the camera does now. */
int gp_view_place_take(void)
{
	GameState *game = MainGameData;
	PlayerEntity *entity = driven_entity;

	entity->rotation.vx = game->view_rotation.vx;
	entity->rotation.vy = game->view_rotation.vy;
	entity->rotation.vz = game->view_rotation.vz;
	entity->position.vx = game->view_position.vx;
	entity->position.vy = game->view_position.vy;
	entity->position.vz = game->view_position.vz;
	gp_thread->result = game->camera->as.camera.view;
	return GP_NEXT;
}

/* Script native: sets flag argument 0 of the level the faces are in. */
int gp_faces_level_flag_set(void)
{
	u_int number = gp_arg0;

	if (number < 512) {
		if (driven_faces->level != 0 && number != 0)
			driven_faces->level->flags[number] = 1;
	} else {
		debug_hook();
	}
	return GP_NEXT;
}

/* Script native: frees every entity of a numbered group (AT_GROUP) whose flag in its level is not set. */
int gp_unset_groups_free(void)
{
	PlayerEntity *entity;
	LevelNode *level;

	if (first_of_levels != 0) {
		for (entity = MainGameData->active_entities; entity != 0; entity = entity->next_active) {
			level = entity->level;
			if (level == 0)
				level = first_of_levels;
			if (entity->group != 0 && level->flags[entity->group] == 0)
				entity_free(entity, 0);
		}
	}
	return GP_NEXT;
}

/* Frees the entities of a group among this one, its siblings and all below them. */
void entity_group_free(PlayerEntity *entity, int group)
{
	while (entity != 0) {
		if (entity->group == group)
			entity_free(entity, 0);
		else if (entity->child != 0)
			entity_group_free(entity->child, group);
		entity = entity->sibling;
	}
}

/* Script native: ends the entities of the group argument 0 and clears the flag of that number in the entity's level. */
int gp_level_flag_entities_end(void)
{
	entity_group_free(MainGameData->entities, gp_arg0);
	if ((u_int)gp_arg0 < 512) {
		if (gp_arg0 != 0 && driven_entity->level != 0)
			driven_entity->level->flags[gp_arg0] = 0;
	} else {
		debug_hook();
	}
	return GP_NEXT;
}

/* Script native: clears flag argument 0 of the entity's level. */
int gp_level_flag_clear(void)
{
	u_int number = gp_arg0;

	if (number < 512) {
		if (number != 0 && driven_entity->level != 0)
			driven_entity->level->flags[number] = 0;
	} else {
		debug_hook();
	}
	return GP_NEXT;
}

/* Script native: clears flag argument 0 of the level the faces are in. */
int gp_faces_level_flag_clear(void)
{
	u_int number = gp_arg0;

	if (number < 512) {
		if (number != 0 && driven_faces->level != 0)
			driven_faces->level->flags[number] = 0;
	} else {
		debug_hook();
	}
	return GP_NEXT;
}

/* Script native: gives the entity what its class says (entity_class_apply). */
int gp_class_apply(void)
{
	entity_class_apply(driven_entity);
	return GP_NEXT;
}

/* Gives an entity the sizes, the damping, the gravity and the health of its class. */
void entity_class_apply(PlayerEntity *entity)
{
	copyVector((SVECTOR *)&entity->width, (SVECTOR *)&entity_classes[entity->class_index].width);
	entity->radius = (entity->height - entity->middle.vy) * 2906 / 4096;
	copyVector(&entity->damping, &entity_classes[entity->class_index].damping);
	entity->gravity = entity_classes[entity->class_index].gravity;
	entity->health = entity_classes[entity->class_index].health;
	entity->contact_damage = entity_classes[entity->class_index].contact_damage;
}

/* Script native: gives entity argument 0 this one's script bytes, the first left out. */
int gp_script_bytes_copy(void)
{
	int number = 1;

	do {
		((PlayerEntity *)gp_arg0)->script_bytes[number] = driven_entity->script_bytes[number];
	} while (number++ < 16);
	return GP_NEXT;
}

/* Script native: puts away what the entity turns to. */
int gp_track_push(void)
{
	gp_stack_push(&gp_thread->return_stack, (int)driven_entity->track.entity, 0);
	gp_stack_push(&gp_thread->return_stack, driven_entity->track.x, 0);
	gp_stack_push(&gp_thread->return_stack, driven_entity->track.y, 0);
	gp_stack_push(&gp_thread->return_stack, driven_entity->track.z, 0);
	return GP_NEXT;
}

/* Script native: the entity turns again to what was put away last. */
int gp_track_pop(void)
{
	driven_entity->track.z = gp_stack_pop(&gp_thread->return_stack);
	driven_entity->track.y = gp_stack_pop(&gp_thread->return_stack);
	driven_entity->track.x = gp_stack_pop(&gp_thread->return_stack);
	driven_entity->track.entity = (PlayerEntity *)gp_stack_pop(&gp_thread->return_stack);
	return GP_NEXT;
}

/* Script native: turns the player, and the heading the player aims from, to the heading argument 0. */
int gp_player_heading_set(void)
{
	aim_base_heading = gp_arg0;
	MainGameData->player->rotation.vy = gp_arg0;
	return GP_NEXT;
}

/* Script native: how fast the entity turns to what it tracks. */
int gp_track_speed_set(void)
{
	driven_entity->track.speed = gp_arg0;
	return GP_NEXT;
}

/* Script native: how fast its aim turns. */
int gp_aim_speed_set(void)
{
	driven_entity->aim.speed = gp_arg0;
	return GP_NEXT;
}

/* Script native: how fast its head turns. */
int gp_look_speed_set(void)
{
	driven_entity->look.speed = gp_arg0;
	return GP_NEXT;
}

/* Script native: where a point of a joint is in the world: argument 0: the joint, arguments 1 to 3: the point, which is
   replaced by its place. */
int gp_joint_point_get(void)
{
	MATRIX matrix;
	SVECTOR point;
	VECTOR place;
	VECTOR *result = &place;
	long flag;

	entity_joint_matrix(driven_entity, &matrix, gp_arg0);
	PushMatrix();
	SetTransMatrix(&matrix);
	SetRotMatrix(&matrix);
	point.vx = gp_arg1;
	point.vy = gp_arg2;
	point.vz = gp_arg3;
	RotTrans(&point, &place, &flag);
	PopMatrix();
	if (gp_arguments[1].kind == ARGUMENT_SHORT)
		*(short *)gp_arguments[1].address = result->vx;
	else
		*(int *)gp_arguments[1].address = result->vx;
	if (gp_arguments[2].kind == ARGUMENT_SHORT)
		*(short *)gp_arguments[2].address = result->vy;
	else
		*(int *)gp_arguments[2].address = result->vy;
	if (gp_arguments[3].kind == ARGUMENT_SHORT)
		*(short *)gp_arguments[3].address = result->vz;
	else
		*(int *)gp_arguments[3].address = result->vz;
	return GP_NEXT;
}

/* Script native: waits until the thread is woken, and leaves it so; result = -1 then, else 0. */
int gp_woken_wait(void)
{
	if ((gp_thread->result = gp_thread->woken) != 0)
		return GP_NEXT;
	return GP_AGAIN;
}

/* Script native: the entity turns to the player. */
int gp_track_player(void)
{
	driven_entity->track.entity = MainGameData->player;
	return GP_NEXT;
}

/* Script native: the entity turns to the entity argument 0. */
int gp_track_entity(void)
{
	driven_entity->track.entity = (PlayerEntity *)gp_arg0;
	return GP_NEXT;
}

/* Script native: the entity turns to the point (arguments 0 to 2). */
int gp_track_point(void)
{
	driven_entity->track.entity = 0;
	driven_entity->track.x = gp_arg0;
	driven_entity->track.y = gp_arg1;
	driven_entity->track.z = gp_arg2;
	return GP_NEXT;
}

/* Script native: the entity turns to a heading (argument 0), or to a pitch and a heading. */
int gp_track_angles(void)
{
	driven_entity->track.entity = (PlayerEntity *)1;
	if (scriptArgumentTotal == 1)
		driven_entity->track.y = gp_arg0;
	else {
		driven_entity->track.x = gp_arg0;
		driven_entity->track.y = gp_arg1;
	}
	return GP_NEXT;
}

/* Script native: the entity turns to where it was spawned. */
int gp_track_home(void)
{
	driven_entity->track.entity = 0;
	driven_entity->track.x = driven_entity->home_position.vx;
	driven_entity->track.y = driven_entity->home_position.vy;
	driven_entity->track.z = driven_entity->home_position.vz;
	return GP_NEXT;
}

/* Script native: the entity turns away from the waypoint in script byte argument 0.  The speed keeps its value: the
   waypoint is read over all four words.  It takes y where z is meant. */
int gp_track_from_waypoint(void)
{
	int speed = driven_entity->track.speed;

	driven_entity->track.entity = 0;
	level_waypoint_read(driven_entity->script_bytes[gp_arg0], &driven_entity->track.x, driven_entity->level, driven_entity);
	driven_entity->track.speed = speed;
	driven_entity->track.y = (5120 - heading_of(driven_entity->position.vx - driven_entity->track.x, driven_entity->position.vy - driven_entity->track.y)) & 4095;
	return GP_NEXT;
}

/* Script native: the joint that turns to what the entity aims at. */
int gp_aim_joint_set(void)
{
	driven_entity->aim_joint = gp_arg0;
	return GP_NEXT;
}

/* Script native: the joint that turns to what it looks at. */
int gp_look_joint_set(void)
{
	driven_entity->look_joint = gp_arg0;
	return GP_NEXT;
}

/* Script native: the joint its body turns by. */
int gp_body_joint_set(void)
{
	driven_entity->body_joint = gp_arg0;
	return GP_NEXT;
}

/* Script native: the number behind the body's joint; nothing reads it. */
int gp_unused_joint_set(void)
{
	driven_entity->unused_joint = gp_arg0;
	return GP_NEXT;
}

/* Script native: the entity aims at the player. */
int gp_aim_player(void)
{
	driven_entity->aim.entity = MainGameData->player;
	return GP_NEXT;
}

/* Script native: the entity aims at the point (arguments 0 to 2). */
int gp_aim_point(void)
{
	driven_entity->aim.entity = 0;
	driven_entity->aim.x = gp_arg0;
	driven_entity->aim.y = gp_arg1;
	driven_entity->aim.z = gp_arg2;
	return GP_NEXT;
}

/* Script native: the entity aims along this heading. */
int gp_aim_heading(void)
{
	driven_entity->aim.entity = (PlayerEntity *)1;
	driven_entity->aim.y = gp_arg0;
	return GP_NEXT;
}

/* Script native: the entity looks at the player. */
int gp_look_player(void)
{
	driven_entity->look.entity = MainGameData->player;
	return GP_NEXT;
}

/* Script native: the entity looks at the point (arguments 0 to 2). */
int gp_look_point(void)
{
	driven_entity->look.entity = 0;
	driven_entity->look.x = gp_arg0;
	driven_entity->look.y = gp_arg1;
	driven_entity->look.z = gp_arg2;
	return GP_NEXT;
}

/* Script native: the entity looks along this heading. */
int gp_look_heading(void)
{
	driven_entity->look.entity = (PlayerEntity *)1;
	driven_entity->look.y = gp_arg0;
	return GP_NEXT;
}

/* Script native: result = the next step from argument 0 to argument 1: a part (argument 2) of what is left, or all of it when
   that is less than 1. */
int gp_approach(void)
{
	int step = (gp_arg1 - gp_arg0) / gp_arg2;

	gp_thread->result = step != 0 ? gp_arg0 + step : gp_arg1;
	return GP_NEXT;
}

/* Script native: result = the angle argument 0, turned towards argument 1 by the share argument 2 (4096: all of it). */
int gp_angle_approach(void)
{
	int step = angle_difference(gp_arg1, gp_arg0, 4096) * gp_arg2 / 4096;

	gp_thread->result = step != 0 ? (gp_arg0 + step) & 4095 : gp_arg1;
	return GP_NEXT;
}

/* Script native: result = the square of the entity's distance from the player, as it was at the start of the frame. */
int gp_player_distance_get(void)
{
	gp_thread->result = driven_entity->player_distance_squared;
	return GP_NEXT;
}

/* Script native: result = the square of the distance from where the entity was spawned to the point (arguments 0 to 2). */
int gp_home_to_point_distance(void)
{
	u_char *self = gp_self_pointer;
	VECTOR point;

	point = (VECTOR){gp_arg0, gp_arg1, gp_arg2};
	gp_thread->result = distance_squared_clamped(&((PlayerEntity *)(self - 16))->home_position, &point);
	return GP_NEXT;
}

/* Script native: result = the square of the distance to the waypoint in script byte argument 0. */
int gp_waypoint_distance(void)
{
	Waypoint point;
	u_char *self = gp_self_pointer;

	level_waypoint_read(((PlayerEntity *)(self - 16))->script_bytes[gp_arg0], &point, ((PlayerEntity *)(self - 16))->level, (PlayerEntity *)(self - 16));
	gp_thread->result = distance_squared_clamped((VECTOR *)&point.x, &((PlayerEntity *)(self - 16))->position);
	return GP_NEXT;
}

/* Script native: result = the square of the distance from the point (arguments 0 to 2) to the entity. */
int gp_point_distance(void)
{
	u_char *self = gp_self_pointer;
	VECTOR point;

	point = (VECTOR){gp_arg0, gp_arg1, gp_arg2};
	gp_thread->result = distance_squared_clamped(&point, &((PlayerEntity *)(self - 16))->position);
	return GP_NEXT;
}

/* Script native: result = the square of the distance from the entity argument 0 to this one. */
int gp_entity_distance(void)
{
	gp_thread->result = distance_squared_clamped(&((PlayerEntity *)gp_arg0)->position, &driven_entity->position);
	return GP_NEXT;
}

/* Script native: result = script byte argument 0 of the entity. */
int gp_script_byte_get(void)
{
	gp_thread->result = driven_entity->script_bytes[gp_arg0 & 15];
	return GP_NEXT;
}

/* Script native: sets script byte argument 0 of the entity. */
int gp_script_byte_set(void)
{
	gp_thread->result = driven_entity->script_bytes[gp_arg0 & 15] = gp_arg1;
	return GP_NEXT;
}

/* Script native: result = script byte argument 0 of the entity; with two arguments the first says which entity. */
int gp_entity_script_byte_get(void)
{
	if (scriptArgumentTotal == 1)
		gp_thread->result = driven_entity->script_bytes[gp_arg0 & 15];
	else
		gp_thread->result = ((PlayerEntity *)gp_arg0)->script_bytes[gp_arg1 & 15];
	return GP_NEXT;
}

/* Script native: result = what script byte argument 0 of the entity is set to, argument 1; with three arguments the
   first says which entity. */
int gp_entity_script_byte_set(void)
{
	if (scriptArgumentTotal == 2)
		gp_thread->result = driven_entity->script_bytes[gp_arg0 & 15] = gp_arg1;
	else
		gp_thread->result = ((PlayerEntity *)gp_arg0)->script_bytes[gp_arg1 & 15] = gp_arg2;
	return GP_NEXT;
}

/* Script native: result = x of the waypoint in script byte argument 0. */
int gp_waypoint_x(void)
{
	Waypoint point;

	level_waypoint_read(driven_entity->script_bytes[gp_arg0], &point, driven_entity->level, driven_entity);
	gp_thread->result = point.x;
	return GP_NEXT;
}

/* Script native: result = y of the waypoint in script byte argument 0. */
int gp_waypoint_y(void)
{
	Waypoint point;

	level_waypoint_read(driven_entity->script_bytes[gp_arg0], &point, driven_entity->level, driven_entity);
	gp_thread->result = point.y;
	return GP_NEXT;
}

/* Script native: result = z of the waypoint in script byte argument 0. */
int gp_waypoint_z(void)
{
	Waypoint point;

	level_waypoint_read(driven_entity->script_bytes[gp_arg0], &point, driven_entity->level, driven_entity);
	gp_thread->result = point.z;
	return GP_NEXT;
}

/* Script native: result = flags of the waypoint in script byte argument 0. */
int gp_waypoint_flags(void)
{
	Waypoint point;

	level_waypoint_read(driven_entity->script_bytes[gp_arg0], &point, driven_entity->level, driven_entity);
	gp_thread->result = point.flags;
	return GP_NEXT;
}

/* The place of the world: nothing is moved. */
const VECTOR zero_vector = {0, 0, 0, 0};

/* Script native: result = the heading of a way on the ground: x argument 0, z argument 1; or, with one argument, the way
   from that entity to this one. */
int gp_heading_get(void)
{
	PlayerEntity *entity;

	if (scriptArgumentTotal == 2) {
		gp_thread->result = heading_of(gp_arg0, gp_arg1);
	} else {
		entity = (PlayerEntity *)gp_arg0;
		if (entity == 0)
			gp_thread->result = 0;
		else
			gp_thread->result = heading_of(driven_entity->position.vx - entity->position.vx, driven_entity->position.vz - entity->position.vz);
	}
	return GP_NEXT;
}

/* Script native: the angles of a way (x, y, z: arguments 0, 1, 2) go into arguments 3 (up and down) and 4 (on the ground).
   With arguments 5 and 6 an entity turns there: argument 6 is how much it turns on the ground in one step, the result how many
   steps it takes, and argument 5 becomes the up and down part of one step. */
int gp_getanglexy(void)
{
	VECTOR angle = zero_vector;

	if (scriptArgumentTotal != 7)
		debug_message("ERROR : getanglexy not enough params");
	angle.vx = csqrt(gp_arg0 * gp_arg0 + gp_arg2 * gp_arg2 >> 12);
	angle.vx = heading_of(gp_arg1, angle.vx);
	angle.vy = heading_of(gp_arg0, gp_arg2);
	angle.vx = angle.vx + 2048 & 4095;
	angle.vz = 0;
	gp_result_store(3, angle.vx);
	gp_result_store(4, angle.vy);
	if (scriptArgumentTotal > 5) {
		gp_thread->result = ABS(angle_difference(angle.vy, driven_entity->rotation.vy, 4096) / gp_arg6);
		if (gp_thread->result != 0) {
			gp_result_store(5, angle_difference(driven_entity->rotation.vx, angle.vx, 4096) / gp_thread->result);
		} else {
			gp_result_store(5, 0);
		}
	}
	return GP_NEXT;
}

/* Script native: the variables argument 0 and 1 swap their values; result = the first's old one. */
int gp_swap(void)
{
	int first = gp_arg0;
	int second = gp_arg1;

	if (gp_arguments[0].kind == ARGUMENT_SHORT)
		*(short *)gp_arguments[0].address = second;
	else
		*(int *)gp_arguments[0].address = second;
	if (gp_arguments[1].kind == ARGUMENT_SHORT)
		*(short *)gp_arguments[1].address = first;
	else
		*(int *)gp_arguments[1].address = first;
	gp_thread->result = first;
	return GP_NEXT;
}

/* Script native: result = the first living entity whose model's name starts with argument 0 (argument 1 letters), or 0. */
int gp_entity_by_model_start_get(void)
{
	PlayerEntity *entity;

	for (entity = MainGameData->active_entities; entity != 0; entity = entity->next_active) {
		if (entity->model != 0 && entity->dead == 0
		    && strncmp(entity->model->name, gp_argument_text(0), gp_arg1) == 0) {
			gp_thread->result = (int)entity;
			return GP_NEXT;
		}
	}
	gp_thread->result = 0;
	return GP_NEXT;
}

/* Script native: from the entity's waypoint number argument 0 on, finds one of the kind argument 1 that is nearer to the
   player than the entity is to that first waypoint (from waypoint 0 on, any); the result is the first of that kind, 8 when
   there is none. */
int gp_waypoint_find_near_player(void)
{
	VECTOR point;
	VECTOR unused;		/* nothing uses it */
	PlayerEntity *entity = driven_entity;
	int kind = gp_arg1;
	int found = -1;
	int distance;

	gp_thread->result = gp_arg0;
	if (gp_thread->result < 8) {
		level_waypoint_read(entity->script_bytes[gp_thread->result], &point, entity->level, entity);
		if (gp_thread->result == 0)
			distance = 268435455;
		else
			distance = ground_distance_squared_clamped(&point, &entity->position);
		while (gp_thread->result < 8) {
			if (entity->script_bytes[gp_thread->result + 8] == kind) {
				level_waypoint_read(entity->script_bytes[gp_thread->result], &point, entity->level, entity);
				if (found == -1)
					found = gp_thread->result;
				if (ground_distance_squared_clamped(&point, &MainGameData->player->position) < distance) {
					gp_thread->result = found;
					break;
				}
			}
			gp_thread->result++;
		}
	}
	return GP_NEXT;
}

/* Script native: result = the first of script bytes 8 to 15, from argument 0 on, that holds argument 1, or 8. */
int gp_script_byte_find(void)
{
	Waypoint point;	/* nothing uses it */
	int wanted = gp_arg1;
	PlayerEntity *entity = driven_entity;

	for (gp_thread->result = gp_arg0; gp_thread->result < 8; gp_thread->result++)
		if (entity->script_bytes[8 + gp_thread->result] == wanted)
			return GP_NEXT;
	return GP_NEXT;
}

/* The square of the distance from an entity to the player.  What hangs on another entity has its place relative to it. */
int entity_player_distance(PlayerEntity *entity)
{
	VECTOR sum;
	VECTOR place;
	PlayerEntity *parent;

	memset((u_char *)&place, 0, sizeof(place));
	place.vx = entity->position.vx;
	place.vy = entity->position.vy;
	place.vz = entity->position.vz;
	sum = place;
	for (parent = entity->parent; parent != 0; parent = parent->parent) {
		sum.vx += parent->position.vx;
		sum.vy += parent->position.vy;
		sum.vz += parent->position.vz;
	}
	return distance_squared_clamped(&sum, &MainGameData->player->position);
}

/* The square of the distance on the ground from where an entity was spawned to where it is.  Nothing calls it. */
int entity_home_distance(PlayerEntity *entity)
{
	return ground_distance_squared_clamped(&entity->home_position, &entity->position);
}

/* The same from the waypoint in one of its script bytes.  Nothing calls it. */
int entity_waypoint_distance(PlayerEntity *entity, int byte)
{
	Waypoint point;

	level_waypoint_read(entity->script_bytes[byte], &point, entity->level, entity);
	return ground_distance_squared_clamped((VECTOR *)&point.x, &entity->position);
}

/* The next living entity, from this one on, of one of these contact kinds and nearer than this; or 0. */
PlayerEntity *near_entity_find(PlayerEntity *entity, PlayerEntity *other, int contact_kinds, int distance)
{
	PlayerEntity *found;

	for (found = other; found != 0; found = found->next_active)
		if (found != entity && found->dead == 0 && (found->contact_kind & contact_kinds) != 0
		    && distance_squared_clamped(&found->position, &entity->position) < distance)
			return found;
	return 0;
}

/* Script native: frees the entity when it is at least 3000 from the player along every axis; result -1: it did. */
int gp_far_from_player_free(void)
{
	PlayerEntity *entity = driven_entity;
	PlayerEntity *player;
	int x, y, z;

	gp_thread->result = 0;
	player = MainGameData->player;
	x = ABS(entity->position.vx - player->position.vx);
	if (x >= 3000) {
		y = ABS(entity->position.vy - player->position.vy);
		if (y >= 3000) {
			z = ABS(entity->position.vz - player->position.vz);
			if (z >= 3000 && x * x + y * y + z * z > 3000 * 3000) {
				entity_free(entity, 0);
				gp_thread->result = -1;
			}
		}
	}
	return GP_NEXT;
}

/* Script native: the entity dies, which the level keeps; it is spawned again after argument 0 ticks (negative: never). */
int gp_kill(void)
{
	if (driven_entity->death_flag != 0)
		driven_entity->level->flags[driven_entity->death_flag] = 1;
	entity_free_for_ticks(driven_entity, gp_arg0);
	return GP_NEXT;
}

/* Script native: frees the entity. */
int gp_entity_free(void)
{
	entity_free(driven_entity, 0);
	return GP_NEXT;
}

/* Script native: makes an entity at this one's place, of the model argument 0 (argument 2: its number), driven by the script
   argument 1. */
int gp_entity_spawn(void)
{
	char model[32];
	PlayerEntity *entity = driven_entity;

	if (scriptArgumentTotal != 3)
		strcpy(model, gp_argument_text(0));
	else
		sprintf(model, "%s%d", gp_argument_text(0), gp_argument(2));
	gp_thread->result = (int)entity_spawn_at(entity, model, gp_argument_text(1));
	return GP_NEXT;
}

/* Makes an entity that a script drives, at the place of another one (0: none), which it watches. */
PlayerEntity *entity_spawn_at(PlayerEntity *place, char *model, char *script)
{
	PlayerEntity *entity;
	GpThread *thread;

	entity = entity_spawn(0, model);
	entity->watched = place;
	if (place != 0) {
		entity->position.vx = entity->home_position.vx = place->position.vx;
		entity->position.vy = entity->home_position.vy = place->position.vy;
		entity->position.vz = entity->home_position.vz = place->position.vz;
		entity->rotation.vx = place->rotation.vx;
		entity->rotation.vy = place->rotation.vy;
		entity->rotation.vz = place->rotation.vz;
		entity->surface_height = place->surface_height;
	}
	entity->contact_kind = 0;
	entity->think = entity_think_first;
	thread = gp_spawn_named(entity, script, "OBJ", 0);
	if (thread != 0 && entity->model != 0 && entity->model->name != 0)
		strncpy(thread->name, entity->model->name, 8);
	return entity;
}

/* Script native: moves the entity by its velocity; argument 0: what stops it. */
int gp_move(void)
{
	entity_move(driven_entity, gp_arg0, 0);
	return GP_NEXT;
}

/* Script native: moves the entity by its velocity; argument 0: what it can bump into. */
int gp_move_and_react(void)
{
	entity_move(driven_entity, gp_arg0, entity_contact_react);
	return GP_NEXT;
}

/* Script native: the entity's velocity points along these three angles, argument 3 long. */
int gp_velocity_set(void)
{
	velocity_from_angles(driven_entity, gp_arg0, gp_arg1, gp_arg2, gp_arg3);
	return GP_NEXT;
}

/* Script native: puts the point argument 3 / argument 4 of the way from the vector argument 1 to argument 2 into argument
   0. */
int gp_vector_between(void)
{
	VECTOR *result = gp_arguments[0].address;
	VECTOR *from = gp_arguments[1].address;
	VECTOR *to = gp_arguments[2].address;
	int part = gp_arg3;
	int whole = gp_arg4;

	result->vx = from->vx + (to->vx - from->vx) * part / whole;
	result->vy = from->vy + (to->vy - from->vy) * part / whole;
	result->vz = from->vz + (to->vz - from->vz) * part / whole;
	return GP_NEXT;
}

/* Turns a vector by these angles. */
int vector_turn(VECTOR *turned, SVECTOR *vector, SVECTOR *rotation)
{
	MATRIX matrix;
	VECTOR translation = zero_vector;

	RotMatrixYXZ(rotation, &matrix);
	PushMatrix();
	TransMatrix(&matrix, &translation);
	ApplyMatrix(&matrix, vector, turned);
	PopMatrix();
	return 0;
}

/* Script native: turns a place by the angles 0, 1, 2: the entity's offset, or arguments 3, 4, 5, which then take the result; with
   a seventh argument it is scaled by that / 4096. */
int gp_offset_turn(void)
{
	MATRIX matrix;
	SVECTOR angles, place;
	VECTOR turned;
	PlayerEntity *entity;

	angles.vx = gp_arg0;
	angles.vy = gp_arg1;
	angles.vz = gp_arg2;
	entity = driven_entity;
	if (scriptArgumentTotal >= 4) {
		place.vx = gp_arg3;
		place.vy = gp_arg4;
		place.vz = gp_arg5;
	} else {
		place.vx = entity->offset.vx;
		place.vy = entity->offset.vy;
		place.vz = entity->offset.vz;
	}
	RotMatrixYXZ(&angles, &matrix);
	PushMatrix();
	ApplyMatrix(&matrix, &place, &turned);
	PopMatrix();
	if (scriptArgumentTotal == 7) {
		turned.vx = turned.vx * gp_argument(6) / 4096;
		turned.vy = turned.vy * gp_argument(6) / 4096;
		turned.vz = turned.vz * gp_argument(6) / 4096;
	}
	if (scriptArgumentTotal >= 4) {
		gp_result_store(3, turned.vx)
		gp_result_store(4, turned.vy)
		gp_result_store(5, turned.vz)
	} else {
		entity->offset.vx = turned.vx;
		entity->offset.vy = turned.vy;
		entity->offset.vz = turned.vz;
	}
	gp_thread->result = 1;
	return GP_NEXT;
}

/* Script native: result = the heading from the player to the entity. */
int gp_heading_from_player(void)
{
	gp_thread->result = heading_of(driven_entity->position.vx - MainGameData->player->position.vx,
				       driven_entity->position.vz - MainGameData->player->position.vz);
	return GP_NEXT;
}

/* Script native: result = the player's x. */
int gp_player_x(void)
{
	gp_thread->result = MainGameData->player->position.vx;
	return GP_NEXT;
}

/* Script native: result = the player's y. */
int gp_player_y(void)
{
	gp_thread->result = MainGameData->player->position.vy;
	return GP_NEXT;
}

/* Script native: result = the player's z. */
int gp_player_z(void)
{
	gp_thread->result = MainGameData->player->position.vz;
	return GP_NEXT;
}

/* Script native: result = where the player faces. */
int gp_player_heading(void)
{
	gp_thread->result = MainGameData->player->rotation.vy;
	return GP_NEXT;
}

/* Script native of a model: makes all its faces translucent (argument 0: 1) or not (0). */
int gp_model_translucent_set(void)
{
	model_faces_translucent_set((u_char *)driven_model->jointed, gp_arg0);
	gp_thread->result = 1;
	return GP_NEXT;
}

/* Script native 147: unfinished; its variable has no use. */
int gp_unfinished_native_147(void)
{
	SVECTOR unused;

	return GP_NEXT;
}

/* Script native: gives the entity an animation set and its variant; waits until it is there. */
int gp_animation_set(void)
{
	if ((gp_thread->result = player_animation_set_change(driven_entity, gp_arg0, gp_arg1)) != 0)
		return GP_NEXT;
	return GP_AGAIN;
}

/* Script native: until the animation ends, how far the entity feels: argument 0, but argument 1 in the five frames from
   each marked one of its class. */
int gp_probe_reach_animate(void)
{
	short marker;
	int frame;
	int number;

	if (driven_entity->animation_state == ANIMATION_ENDED) {
		if (scriptArgumentTotal == 2)
			driven_entity->probe_reach = gp_argument(0);
		return GP_NEXT;
	}
	if (scriptArgumentTotal == 2) {
		driven_entity->probe_reach = gp_argument(0);
		frame = driven_entity->frame >> 8;
		for (number = 0; number < 8; number++) {
			marker = entity_classes[driven_entity->class_index].markers[number] % 1000;
			if (marker <= 0)
				break;
			if (frame >= marker && frame < marker + 5)
				driven_entity->probe_reach = gp_argument(1);
		}
	}
	return GP_AGAIN;
}

/* Script native: waits while the entity goes over to its animation (animation_blend): until that begins. */
int gp_animation_blend_wait(void)
{
	if (driven_entity->animation_state != ANIMATION_BLENDS)
		return GP_NEXT;
	return GP_AGAIN;
}

/* Script native: waits until the player is nearer than argument 0 (a square); it looks every fifth frame. */
int gp_player_near_wait(void)
{
	PlayerEntity *entity;
	PlayerEntity *parent;
	VECTOR sum;
	VECTOR place;

	if (gp_thread->sleep_time++ < 4)
		return GP_AGAIN;
	gp_thread->sleep_time = 0;
	entity = driven_entity;
	memset((u_char *)&place, 0, sizeof(place));
	place.vx = entity->position.vx;
	place.vy = entity->position.vy;
	place.vz = entity->position.vz;
	sum = place;
	for (parent = entity->parent; parent != 0; parent = parent->parent) {
		sum.vx += parent->position.vx;
		sum.vy += parent->position.vy;
		sum.vz += parent->position.vz;
	}
	if (distance_squared_clamped(&sum, &MainGameData->player->position) < gp_arg0)
		return GP_WAIT;
	return GP_AGAIN;
}

/* Script native: waits until the entity is nearer than argument 0 (a square), on the ground, to where it was spawned; it looks
   every fifth frame. */
int gp_home_near_wait(void)
{
	if (gp_thread->sleep_time++ < 4)
		return GP_AGAIN;
	gp_thread->sleep_time = 0;
	if (ground_distance_squared_clamped(&driven_entity->home_position, &driven_entity->position) < gp_arg0)
		return GP_WAIT;
	return GP_AGAIN;
}

/* Is the entity nearer than distance, on the ground, to the waypoint in one of its script bytes? */
static __inline__ int waypoint_is_near(PlayerEntity *entity, int byte, int distance)
{
	Waypoint point;

	level_waypoint_read(entity->script_bytes[byte], &point, entity->level, entity);
	return ground_distance_squared_clamped((VECTOR *)&point, &entity->position) < distance * distance;
}

/* Script native: waits until the entity is near the waypoint in script byte argument 0: nearer than argument 2, or 280 when it is
   not given. */
int gp_waypoint_wait(void)
{
	Waypoint point;	/* nothing uses it */
	int distance = 280;

	if (scriptArgumentTotal == 3)
		distance = gp_argument(2);
	if (waypoint_is_near(driven_entity, gp_argument(0), distance))
		return GP_NEXT;
	return GP_AGAIN;
}

/* Script native 140: never written; no script calls it. */
int gp_unfinished_native_140(void) {}

/* Script native: result = the square of the entity's speed, as the scripts use it: one prints it as 'speed', another asks whether the
   entity is nearer to a waypoint than it goes in a frame (gp_waypoint_distance).  Unfinished: it is always the square of 200. */
int gp_speed_squared(void)
{
	gp_thread->result = 200 * 200;
	return GP_NEXT;
}

/* Script native: puts away which animation the entity plays. */
int gp_animation_push(void)
{
	gp_stack_push(&gp_thread->return_stack, driven_entity->animation, 0);
	return GP_NEXT;
}

/* Script native: the entity goes back to the animation that was put away last. */
int gp_animation_pop(void)
{
	gp_thread->result = animation_blend_again(driven_entity, gp_stack_pop(&gp_thread->return_stack));
	return GP_NEXT;
}

/* Script native: the entity's velocity points forward, turned by arguments 0 (up) and 1, argument 2 long. */
int gp_velocity_set_forward(void)
{
	probe_ray_set(gp_arg0, (gp_arg1 + driven_entity->rotation.vy) & 4095, 0, gp_arg2, &driven_entity->velocity);
	gp_thread->result = 1;
	return GP_NEXT;
}

/* Script native: the entity goes over from the pose it is in to animation argument 0 (animation_blend), at the rate argument 1 (else 0). */
int gp_animation_blend(void)
{
	if (scriptArgumentTotal >= 2)
		driven_entity->animation_rate = gp_arg1;
	else
		driven_entity->animation_rate = 0;
	gp_thread->result = animation_blend(driven_entity, gp_arg0);
	return GP_NEXT;
}

/* Script native: the entity starts animation argument 0 at once (animation_start), at the rate argument 1 (else 0). */
int gp_animation_start(void)
{
	if (scriptArgumentTotal >= 2)
		driven_entity->animation_rate = gp_arg1;
	else
		driven_entity->animation_rate = 0;
	gp_thread->result = animation_start(driven_entity, gp_arg0);
	return GP_NEXT;
}

/* Script native: the same as gp_animation_blend, also when it is the animation that plays. */
int gp_animation_blend_again(void)
{
	if (scriptArgumentTotal >= 2)
		driven_entity->animation_rate = gp_arg1;
	else
		driven_entity->animation_rate = 0;
	gp_thread->result = animation_blend_again(driven_entity, gp_arg0);
	return GP_NEXT;
}

/* Script native: the same as gp_animation_start, also when it is the animation that plays. */
int gp_animation_start_again(void)
{
	if (scriptArgumentTotal >= 2)
		driven_entity->animation_rate = gp_arg1;
	else
		driven_entity->animation_rate = 0;
	gp_thread->result = animation_start_again(driven_entity, gp_arg0);
	return GP_NEXT;
}

/* Script native: moves the entity on in animation argument 0, to its end. */
int gp_animation_step(void)
{
	int first = entity_animation_first_frame(driven_entity, gp_arg0);
	int last = entity_animation_last_frame(driven_entity, gp_arg0);

	gp_thread->result = animation_frames_step(driven_entity, first, last, gp_arg1, gp_arg2, 0);
	return GP_NEXT;
}

/* Script native: one frame of the animation from frame argument 0 to argument 1. */
int gp_animate(void)
{
	gp_thread->result = animation_frames_step(driven_entity, gp_arg0, gp_arg1, gp_arg2, gp_arg3, 0);
	return GP_NEXT;
}

/* Script native: moves the entity on in animation argument 0, round and round. */
int gp_animation_step_round(void)
{
	int first = entity_animation_first_frame(driven_entity, gp_arg0);
	int last = entity_animation_last_frame(driven_entity, gp_arg0);

	gp_thread->result = animation_frames_step(driven_entity, first, last, gp_arg1, gp_arg2, 1);
	return GP_NEXT;
}

/* Script native: the same as gp_animate, round and round. */
int gp_animate_loop(void)
{
	gp_thread->result = animation_frames_step(driven_entity, gp_arg0, gp_arg1, gp_arg2, gp_arg3, 1);
	return GP_NEXT;
}

/* Script native: result = the heading of a way on the ground: x argument 0, z argument 1. */
int gp_heading_of_way(void)
{
	gp_thread->result = heading_of(gp_arg0, gp_arg1);
	return GP_NEXT;
}

/* Script native: result = the heading from the point (argument 0, argument 1) to the entity. */
int gp_heading_from_point(void)
{
	gp_thread->result = heading_of(driven_entity->position.vx - gp_arg0, driven_entity->position.vz - gp_arg1);
	return GP_NEXT;
}

/* Script native: pushes the entity so that it reaches the place 0, 1, 2 at the speed 3; the result is how many frames that
   takes. */
int gp_seek(void)
{
	PlayerEntity *entity = driven_entity;
	VECTOR place = {gp_arg0, gp_arg1, gp_arg2};
	int frames;

	frames = csqrt(distance_squared_clamped(&place, &entity->position) >> 12) / gp_arg3;
	entity->velocity.vx += (gp_arg0 - entity->position.vx) / frames;
	entity->velocity.vy += (gp_arg1 - entity->position.vy) / frames;
	entity->velocity.vz += (gp_arg2 - entity->position.vz) / frames;
	gp_thread->result = frames;
	return GP_NEXT;
}

/* Script native: result = the length of the vector (argument 0, argument 1). */
int gp_length(void)
{
	gp_thread->result = csqrt((gp_arg0 * gp_arg0 + gp_arg1 * gp_arg1) >> 12);
	return GP_NEXT;
}

/* Script native: result = the way from argument 0 to argument 1 on a circle of argument 2. */
int gp_angle_difference(void)
{
	int circle = gp_arg2;

	gp_thread->result = gp_arg1 - gp_arg0;
	if (gp_thread->result > circle / 2)
		gp_thread->result -= circle;
	if (gp_thread->result < -circle / 2)
		gp_thread->result += circle;
	return GP_NEXT;
}

/* Script native: at frame argument 0 or 1 of its animation the entity fires a laser beam. */
int gp_laser_fire(void)
{
	int frame = driven_entity->frame >> 8;

	if (frame == gp_arg0 || frame == gp_arg1) {
		driven_entity->other = entity_spawn_at(driven_entity, "LASER", "laser");
		driven_entity->other->position.vy = driven_entity->position.vy - 450;
		driven_entity->other->contact_kind = KIND_SHOT;
	}
	return GP_NEXT;
}

/* Script native: result = the last frame of the entity's model. */
int gp_model_last_frame(void)
{
	gp_thread->result = driven_entity->model->jointed->frame_count - 1;
	return GP_NEXT;
}

/* Script native: result = is argument 0 the name of the entity's model (its first argument 1 letters)? */
int gp_model_is(void)
{
	if (scriptArgumentTotal == 2)
		gp_thread->result = strncmp(gp_argument_text(0), driven_entity->model->name, gp_arg1) == 0;
	else
		gp_thread->result = strcmp(gp_argument_text(0), driven_entity->model->name) == 0;
	return GP_NEXT;
}

/* Script native: marks babe number argument 0 as freed (1) or not (0). */
int gp_babe_set(void)
{
	gp_thread->result = MainGameData->babes[gp_arg0] = gp_arg1;
	babes_and_enemies_count();
	return GP_NEXT;
}

/* Script native: result = 1 if babe number argument 0 is freed. */
int gp_babe_get(void)
{
	gp_thread->result = MainGameData->babes[gp_arg0];
	return GP_NEXT;
}

/* Script native: the entity acts by its behaviour bits every frame. */
int gp_think_on(void)
{
	driven_entity->think = entity_think_first;
	gp_thread->result = 0;
	return GP_NEXT;
}

/* Script native: takes gp_think_on back, unless the entity has started to act. */
int gp_think_off(void)
{
	if (driven_entity->think == entity_think_first)
		driven_entity->think = 0;
	gp_thread->result = 0;
	return GP_NEXT;
}

/* Script native: the entity's behaviour bits are argument 0. */
int gp_behaviour_set(void)
{
	driven_entity->behaviour = gp_thread->result = gp_arg0;
	return GP_NEXT;
}

/* Script native: adds behaviour bits, and lets the entity act by them. */
int gp_behaviour_add(void)
{
	driven_entity->think = entity_think_first;
	driven_entity->behaviour = gp_thread->result = driven_entity->behaviour | gp_arg0;
	return GP_NEXT;
}

/* Script native: takes behaviour bits away. */
int gp_behaviour_remove(void)
{
	driven_entity->behaviour = gp_thread->result = driven_entity->behaviour & ~gp_arg0;
	return GP_NEXT;
}

/* Script native: forgets the player's safe places; the first new one is where the player is. */
int gp_safe_places_restart(void)
{
	gp_thread->result = safe_places_restart();
	return GP_NEXT;
}

/* Script native: the entity's size. */
int gp_size_set(void)
{
	driven_entity->width = gp_arg0;
	driven_entity->height = gp_arg1;
	driven_entity->ray_radius = gp_arg2;
	gp_thread->result = 1;
	return GP_NEXT;
}

/* Script native: where the entity's middle is, from its place. */
int gp_middle_set(void)
{
	driven_entity->middle.vx = gp_arg0;
	driven_entity->middle.vy = gp_arg1;
	driven_entity->middle.vz = gp_arg2;
	gp_thread->result = 1;
	return GP_NEXT;
}

/* Script native: how fast the entity's velocity fades along each axis. */
int gp_damping_set(void)
{
	driven_entity->damping.vx = gp_arg0;
	driven_entity->damping.vy = gp_arg1;
	driven_entity->damping.vz = gp_arg2;
	gp_thread->result = 1;
	return GP_NEXT;
}

/* Script native: how fast the entity falls. */
int gp_gravity_set(void)
{
	gp_thread->result = driven_entity->gravity = gp_arg0;
	return GP_NEXT;
}

/* Script native: what stops the entity when it moves (entity_move). */
int gp_probe_mask_set(void)
{
	gp_thread->result = driven_entity->probe_mask = gp_arg0;
	return GP_NEXT;
}

/* Script native: result = the entity itself. */
int gp_self(void)
{
	gp_thread->result = (int)driven_entity;
	return GP_NEXT;
}

/* Script native: the same as gp_player_animations_load. */
int gp_player_animations_load_2(void)
{
	gp_thread->result = player_animation_set_request(gp_arg0, gp_arg1);
	return GP_NEXT;
}

/* Script native: says whether the player's animation set argument 0 is in use (argument 1): while it is, no other is read into
   its place. */
int gp_animation_slot_in_use_set(void)
{
	gp_thread->result = animation_set_in_use_set(gp_arg0, gp_arg1);
	return GP_NEXT;
}

/* Script native: result = is the player's animation set argument 0 in use? */
int gp_animation_slot_in_use_get(void)
{
	gp_thread->result = animation_set_in_use_get(gp_arg0);
	return GP_NEXT;
}

/* Script native: the player's animation set argument 0 is in use from now on; result = was it before? */
int gp_animation_slot_take(void)
{
	gp_thread->result = animation_set_claim(gp_arg0);
	return GP_NEXT;
}

/* Script native: the player's animation set argument 0 is no longer in use; result = was it before? */
int gp_animation_slot_release(void)
{
	gp_thread->result = animation_set_release(gp_arg0);
	return GP_NEXT;
}

/* Script native: asks for a set of the player's animations (argument 0: which, argument 1: its number, player_animation_set_request). */
int gp_player_animations_load(void)
{
	gp_thread->result = player_animation_set_request(gp_arg0, gp_arg1);
	return GP_NEXT;
}

/* Script native: sets a word of the entity that nothing reads. */
int gp_unused_word_reset(void)
{
	gp_thread->result = unused_word_reset(driven_entity);
	return GP_NEXT;
}

/* Script native: the same as gp_animation_set, but it does not wait; result: 1 when the set is there (player_animation_set_change). */
int gp_animation_set_try(void)
{
	gp_thread->result = player_animation_set_change(driven_entity, gp_arg0, gp_arg1);
	return GP_NEXT;
}

/* Script native: result = the set of animations the player gets, by the way the player moves and what the player holds. */
int gp_player_animations_choose(void)
{
	int set;

	switch (MainGameData->mode) {
	case MODE_SWIM:
		set = 3;
		break;
	case MODE_RIDE:
		set = 2;
		break;
	default:
		set = MainGameData->player->companion != 0;
		break;
	}
	player_animation_set_request(set, 0);
	player_animation_set_change(MainGameData->player, set, 0);
	gp_thread->result = set;
	return GP_NEXT;
}

/* Script natives that were never written.  Only one script calls three of them, with the joints 5, 6 and 7 of a zombie's limb:
   113 (joint, 1200, a height, 1200, 1) when it begins to move, 114 when it stops, 115 (joint) just before it is torn off. */
int gp_unfinished_native_115(void) { return GP_NEXT; }
int gp_unfinished_native_114(void) { return GP_NEXT; }
int gp_unfinished_native_118(void) { return GP_NEXT; }
int gp_unfinished_native_119(void) { return GP_NEXT; }
int gp_unfinished_native_116(void) { return GP_NEXT; }
int gp_unfinished_native_117(void) { return GP_NEXT; }
int gp_unfinished_native_113(void) { return GP_NEXT; }

/* Gives an entity a colour, and makes it translucent or not. */
void entity_tint_set(PlayerEntity *entity, u_char red, u_char green, u_char blue, u_char translucent)
{
	int tint = red | green << 8 | blue << 16;

	entity->tint = tint;
	if (translucent)
		entity->tint = tint | 0x2000000;
}

/* Script native: the entity's colour: red, green, blue; argument 3: translucent. */
int gp_tint_set(void)
{
	entity_tint_set(driven_entity, gp_arg0, gp_arg1, gp_arg2, gp_arg3);
	return GP_NEXT;
}

/* Where the camera stands from the player, from now on: how far up (an angle), its heading, its height and its distance. */
void camera_mode_set(int pitch, int heading, int height, int unused, int distance)
{
	GameState *game = MainGameData;

	game->camera_mode.pitch = pitch;
	game->camera_mode.heading = heading;
	game->camera_mode.height = height;
	game->camera_mode.distance = distance;
}

/* The camera goes where it is wanted. */
int camera_mode_accept(void)
{
	GameState *game = MainGameData;

	game->camera_mode.pitch = game->wanted_camera.pitch;
	game->camera_mode.heading = game->wanted_camera.heading;
	game->camera_mode.height = game->wanted_camera.height;
	game->camera_mode.distance = game->wanted_camera.distance;
	game->camera->as.camera.unused_accept = 0;
	return 1;
}

/* Where the camera is wanted next, as camera_mode_set.  A camera that stands where it was wanted last goes there at once. */
int camera_mode_want(int pitch, int heading, int height, int distance)
{
	int reached = 0;

	if (MainGameData->camera_mode.pitch == MainGameData->wanted_camera.pitch
	    && MainGameData->camera_mode.heading == MainGameData->wanted_camera.heading
	    && MainGameData->camera_mode.height == MainGameData->wanted_camera.height
	    && MainGameData->camera_mode.distance == MainGameData->wanted_camera.distance)
		reached = 1;
	MainGameData->wanted_camera.pitch = pitch;
	MainGameData->wanted_camera.heading = heading;
	MainGameData->wanted_camera.height = height;
	MainGameData->wanted_camera.distance = distance;
	if (reached)
		camera_mode_accept();
	return 1;
}

/* Script native: where the camera stands from the player: how far up (an angle), its heading, its height, a number nothing
   uses, its distance; result = the first of them until now. */
int gp_camera_mode_set(void)
{
	gp_thread->result = MainGameData->camera_mode.pitch;
	camera_mode_set(gp_arg0, gp_arg1, gp_arg2, gp_arg3, gp_arg4);
	return GP_NEXT;
}

/* Script native: the camera goes back to where the game wants it. */
int gp_camera_mode_accept(void)
{
	camera_mode_accept();
	return GP_NEXT;
}

/* How fast the camera follows, in 4096ths of the way that is left: its view, its own rotation, its place and what it looks at. */
void camera_speeds_set(int view, int rotation, int place, int look_at)
{
	GameState *game = MainGameData;

	game->camera_speeds[0] = view;
	game->camera_speeds[1] = rotation;
	game->camera_speeds[2] = place;
	game->camera_speeds[3] = look_at;
}

/* The camera's usual speeds. */
void camera_speeds_reset(void)
{
	MainGameData->camera_speeds[0] = 1024;
	MainGameData->camera_speeds[1] = 3072;
	MainGameData->camera_speeds[2] = 1024;
	MainGameData->camera_speeds[3] = 256;
}

/* Script native: how fast the camera follows (camera_speeds_set). */
int gp_camera_speeds_set(void)
{
	camera_speeds_set(gp_arg0, gp_arg1, gp_arg2, gp_arg3);
	return GP_NEXT;
}

/* Script native: the camera follows at its usual speeds again. */
int gp_camera_speeds_reset(void)
{
	camera_speeds_reset();
	return GP_NEXT;
}

/* Script native: the camera watches the entity; result = what the camera did until now. */
int gp_camera_watch(void)
{
	gp_thread->result = MainGameData->camera->as.camera.view;
	MainGameData->camera->as.camera.view = VIEW_OTHER;
	MainGameData->camera->other = driven_entity;
	return GP_NEXT;
}

/* Script native: the camera follows the player again (after gp_camera_watch); result = what it did until now. */
int gp_camera_player_follow(void)
{
	gp_thread->result = MainGameData->camera->as.camera.view;
	camera_player_follow();
	return GP_NEXT;
}

/* The camera follows the player again, from where what it looked at stands. */
void camera_player_follow(void)
{
	GameState *game = MainGameData;

	game->camera->watched = game->player;
	game->view_position.vx = game->camera->position.vx = game->camera->other->position.vx;
	game->view_position.vy = game->camera->position.vy = game->camera->other->position.vy;
	game->view_position.vz = game->camera->position.vz = game->camera->other->position.vz;
	chase_distance_for_camera.vz = game->camera_mode.distance;
	last_game_mode = -1;
	game->camera->other = 0;
	game->camera->as.camera.view = VIEW_BEHIND;
}

/* A script native that is not in the table of natives: result = 0. */
int gp_result_zero(void)
{
	gp_thread->result = 0;
	return GP_NEXT;
}

/* Script native, never written: the scripts of the player's jet pack call it with 1 and 0. */
int gp_jet_pack_set(void) {}

/* Takes health from an entity, and tells its scripts who did it: EVENT_HIT, or EVENT_KILLED when none is left. */
int entity_damage(PlayerEntity *entity, PlayerEntity *attacker, int damage)
{
	entity->health -= damage;
	if (entity == MainGameData->player)
		entity->contact_flags |= TOUCH_HURT_NEXT | TOUCH_HURT;
	gp_event_post(entity, entity->health > 0 ? EVENT_HIT : EVENT_KILLED, (int)attacker);
	gp_thread->result = driven_entity->health;
	return GP_NEXT;
}

/* Script native: takes argument 0 of the entity's health; argument 1: who did it (itself without it). */
int gp_damage(void)
{
	u_char *self = gp_self_pointer;

	if (scriptArgumentTotal == 2)
		entity_damage((PlayerEntity *)(self - 16), (PlayerEntity *)gp_arg1, gp_arg0);
	else
		entity_damage((PlayerEntity *)(self - 16), (PlayerEntity *)(self - 16), gp_arg0);
	return GP_NEXT;
}
