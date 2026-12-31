/* player.c: the player and every other entity, tick by tick: the camera, what the player's body does on the ground, in water
   and on rides, the contact with other entities, and the default behaviour of an entity (senses, turning, animation events). */

#include <stdlib.h>	/* rand, ABS (through abs.h) */
#include <string.h>	/* strcmp, memset */
#include "blasto.h"	/* the shared types and declarations */
#include <libetc.h>	/* the buttons of the pad (PADL1, ...) */
#include "../engine/gpvm.h"	/* gp_thread, the running script thread in $s7 */

void player_clip_home(void);
void player_clip_set(int animation);
void player_clip_set_at_once(int animation);
void sense_event_post(PlayerEntity *entity, int contacts, int contact, int event);
int player_pad_actions(PlayerEntity *entity);

#define NO_PIT_FLOOR 0x0FFFFFFF	/* rideHeightBefore: the player is not in the air on the ride */
#define MOST_DISTANCE_SQUARED (32767 * 32767)	/* two places too far from each other to count in an int */

static int player_held_animation_timer;
static SVECTOR last_direction;	/* vy: CameraFollowAngles's when camera_mode_tick last ran */
static int player_starting;	/* player_environment_tick's: 1 while the first animation of a level runs */
static int water_turn_ticks;	/* under water: frames down may be held before cross turns the player round */
static int climb_heading;	/* across the wall the player climbs */
int rideHeightBefore;	/* the height the player had on the ride last, or NO_PIT_FLOOR */
int player_was_on_ground;	/* 1: in the frame before the player stood on the level itself, not on an entity */
int last_safe_ground;	/* the height of the last safe place; nothing reads it */
SVECTOR CameraFollowAngles, target_camera_rotation;	/* how the camera is turned, and how it shall be */
short side_velocity;	/* the speed of a stroke to the side, in water and on the ride */
int no_fall_before;	/* before this frame nothing pulls the player down */
short time_of_stroke;	/* the frames of a stroke on the ride: above 0 for L2, below for R2 */

int camera_shake = 0;
int player_hazard_voice_timer = 0;
int last_game_mode = MODE_FOOT;
int ticks_under_water = 0;
int player_standing = 0;
int player_walking = 0;	/* 1: slowly (R1, or the stick not all the way) */
int player_last_animation = 0;	/* in the frame before */
int player_low_ceiling = 0;
int player_unused_word = 0;	/* nothing uses it */
int player_hazard = 0;
int player_hazard_grace = 0;	/* frames nothing hurts the player */
int player_jumping = 0;
int player_ground_heading = 0;	/* when the player last stood on the ground; only written */
int player_ground_step = 0;	/* frame_step then */
int player_fall_start_y = 0;
int player_jump_again = 0;	/* cross was pressed again in the air */
int player_held_animation = 0;
int player_restart_pending = 0;
int player_falling_ticks = 0;
int player_airborne = 0;
int used_face = 0;	/* the face in front of the player when triangle was pressed: its number (level_ray_test), */
LevelNode *used_level = 0;	/* its level */
int used_cell_x = 0;	/* and its cell */
int used_cell_z = 0;
int player_idle_unused = 0;	/* only cleared */
int idle_animation_number = 0;	/* which of the 9 idle animations comes next */
int player_idle_ticks = 0;
int aim_base_heading = 0;
int player_body_turn = 0;
int last_body_turn = 0;	/* player_body_turn in the frame before */
int body_turn_ticks = 0;	/* frames it has not changed */
int player_turning = 0;	/* 1: the feet follow the body's turn */
int player_hurt_animation_ticks = 0;
int animation_to_return_to = 0;

int breadcrumb_index = 0;
int breadcrumb_age = 0;

int camera_view_to_return_to = -128;	/* when the view from the eyes ends */
int entities_thinking = 0;

/* The way a face looks: turned with the entity whose face it is, or as it stands when it is one of the level's. */
void face_normal_get(VECTOR *normal, PlayerEntity *entity, PlayerEntity *owner, LevelFace *face)
{
	if (face != 0) {
		if (owner != 0) {
			SVECTOR vector = {face->normal_x, face->normal_y, face->normal_z};

			vector_turn(normal, &vector, &owner->rotation);
		} else {
			normal->vx = face->normal_x;
			normal->vy = face->normal_y;
			normal->vz = face->normal_z;
		}
	}
}

/* Loads the player's first animation set and, once it is there (1), starts an animation of it. */
int player_first_set_start(int animation)
{
	int result;

	player_animation_set_request(0, 0);
	result = player_animation_set_change(MainGameData->player, 0, 0);
	if (result == 1)
		animation_blend_again(MainGameData->player, animation);
	return result;
}

/* The player goes over to its first animation: on foot it stands, in water it swims at the surface. */
void player_clip_home(void)
{
	animation_blend(MainGameData->player, 0);
}

/* The player goes over to an animation of the set that is loaded. */
void player_clip_set(int animation)
{
	animation_blend(MainGameData->player, animation);
}

/* The same without a transition: the player stands as in the first frame at once. */
void player_clip_set_at_once(int animation)
{
	animation_start(MainGameData->player, animation);
}

/* Keeps a number between two limits; returns it. */
int number_clamp(int *number, int lowest, int highest)
{
	if (*number > highest)
		*number = highest;
	if (*number < lowest)
		*number = lowest;
	return *number;
}

/* Notes a contact or a sense (a bit of `contacts`) of the entity and tells its scripts, unless it had it in the frame before. */
void sense_event_post(PlayerEntity *entity, int contacts, int contact, int event)
{
	if (!(contacts & contact))
		gp_event_post(entity, event, 0);
	entity->contacts |= contact;
}

/* In shallow water the player loses two fifths of the speed each frame, and a third of the step. */
void player_slow_down(void)
{
	if (MainGameData->mode == MODE_WADE) {
		MainGameData->player->velocity.vx = MainGameData->player->velocity.vx * 2500 / 4096;
		MainGameData->player->velocity.vz = MainGameData->player->velocity.vz * 2500 / 4096;
		MainGameData->player->probe_reach = MainGameData->player->probe_reach * 2800 / 4096;
	}
}

/* Calls the scripts of the tagged faces this face belongs to, with the upper byte of its tag, the entity's place and the entity. */
TaggedFaces *tagged_face_scripts_call(PlayerEntity *entity, LevelFace *face)
{
	TaggedFaces *faces = tagged_faces_find(face->ground >> 10, face->tag & 0xFF, 0, 0);

	if (faces != 0) {
		face_script_data[0] = face->tag >> 8;
		face_script_data[1] = entity->position.vx;
		face_script_data[2] = entity->position.vy;
		face_script_data[3] = entity->position.vz;
		face_script_data[4] = (int)entity;
		call_frame_push(&faces->scripts, 0, -1, face_script_data, 5);
	}
	return faces;
}

/* Puts an entity whose floor is more than 1500 below it, or that has none, back where it last stood safely; returns whether it did. */
int player_safe_place_return(PlayerEntity *entity)
{
	LevelFace *face = touched_face_get(entity, TOUCHED_OTHER_FLOOR);

	if (entity->other_floor_face > 0 && ground_surface_normal.vy < 700)
		face = 0;
	if (entity->bound_y - entity->position.vy > 1500 || face == 0) {
		entity->velocity.vx = entity->velocity.vz = 0;
		entity->velocity.vy = entity->gravity;
		entity->position.vx = entity->safe_position.vx;
		entity->position.vy = entity->safe_position.vy;
		entity->position.vz = entity->safe_position.vz;
		entity->bound_y = entity->safe_position.vy;
		entity->contact_flags |= TOUCH_GROUND;
		return 1;
	}
	return 0;
}

/* Keeps the place of an entity that stands on firm ground as the next of the 16 safe ones. */
int player_safe_place_keep(PlayerEntity *entity)
{
	LevelFace *face = touched_face_get(entity, TOUCHED_FLOOR);
	int ground = 0;

	if (player_held_animation == 0) {
		if (MainGameData->mode != MODE_SWIM) {
			if (entity->velocity.vy <= 0 || face == 0 || entity->floor_entity != 0 || sliding_floor_normal.vy <= 2048
			    || entity->contact_flags & TOUCH_WALLS)
				return;
			ground = face->ground & GROUND_KIND;
		}
		if (ground != 6 && ground != 4 && ground != GROUND_DEADLY && ground != GROUND_CEILING && ground != GROUND_EDGE) {
			copyVector((VECTOR *)&MainGameData->safe_places[MainGameData->safe_place], &entity->position);
			MainGameData->safe_places[MainGameData->safe_place].used = 1;
			MainGameData->safe_place = (MainGameData->safe_place + 1) & 15;
			last_safe_ground = entity->position.vy;
		}
	}
}

/* Gives the oldest safe place and stops the entity; without one, the place where the level starts again, and 0. */
int player_safe_place_get(PlayerEntity *entity, VECTOR *place)
{
	int age, index;

	for (age = 0; age < 16; age++) {
		index = (MainGameData->safe_place + age) & 15;
		if (MainGameData->safe_places[index].used != 0) {
			if (place != 0) {
				place->vx = MainGameData->safe_places[index].x;
				place->vy = MainGameData->safe_places[index].y;
				place->vz = MainGameData->safe_places[index].z;
			}
			entity->velocity.vx = entity->velocity.vy = entity->velocity.vz = 0;
			entity->probe_reach = 0;
			entity->frame_step = 0;
			entity->contact_flags &= ~TOUCH_WALLS;
			return 1;
		}
	}
	if (place != 0)
		*place = MainGameData->restart_position;
	return 0;
}

/* Script native: forgets where the player last stood. */
int gp_safe_places_clear(void)
{
	int index;

	MainGameData->safe_place = 0;
	for (index = 0; index < 16; index++)
		MainGameData->safe_places[index].x = MainGameData->safe_places[index].y =
			MainGameData->safe_places[index].z = MainGameData->safe_places[index].used = 0;
	return GP_NEXT;
}

/* Forgets the safe places; the first new one is where the player is. */
int safe_places_restart(void)
{
	int index;

	MainGameData->safe_place = 0;
	for (index = 0; index < 16; index++)
		MainGameData->safe_places[index].x = MainGameData->safe_places[index].y =
			MainGameData->safe_places[index].z = MainGameData->safe_places[index].used = 0;
	copyVector((VECTOR *)&MainGameData->safe_places[MainGameData->safe_place], &MainGameData->player->position);
	MainGameData->safe_places[MainGameData->safe_place].used = 1;
	MainGameData->safe_place = (MainGameData->safe_place + 1) & 15;
	return 1;
}

/* Puts the player back into the game after a death or a new level: at the safe place when the kind of death asks for it, or at
   the restart in FORT1; still, whole, with its first gun and its animations; what waits for the restart goes on. */
void player_state_reset(int death_kind)
{
	VECTOR place;
	LevelNode *level;
	int set;

	if (MainGameData->level_over == 0)
		MainGameData->next_level = MainGameData->level_number;
	player_hazard_voice_timer = 0;
	player_restart_pending = 1;
	if (MainGameData->player->companion == 0 && MainGameData->player->vehicle != 0 && rideHeightBefore != NO_PIT_FLOOR) {
		if (MainGameData->player->vehicle->as.vehicle.fuel < 1500)
			MainGameData->player->vehicle->as.vehicle.fuel = 1500;
		MainGameData->player->position.vy = MainGameData->player->safe_position.vy = rideHeightBefore;
	} else if (player_safe_place_get(MainGameData->player, &place) && death_kind & (DEATH_BODY_GONE | DEATH_FALL | DEATH_PLAIN | DEATH_SQUASHED) && MainGameData->mode != MODE_SWIM) {
		MainGameData->player->safe_position.vx = place.vx;
		MainGameData->player->safe_position.vy = place.vy;
		MainGameData->player->safe_position.vz = place.vz;
		MainGameData->player->position.vx = place.vx;
		MainGameData->player->position.vy = place.vy;
		MainGameData->player->position.vz = place.vz;
	}
	if (MainGameData->player->vehicle != 0) {
		int found = 0;

		for (level = first_of_levels; level != 0; level = level->next)
			if (level->loaded == LEVEL_LOADED && strcmp(level_names[level->number], "FORT1") == 0)
				found = 1;
		if (found) {
			MainGameData->player->vehicle->as.vehicle.fuel = 750;
			MainGameData->player->position = MainGameData->restart_position;
		}
	}
	player_fall_start_y = MainGameData->player->position.vy;
	MainGameData->player->hidden = 0;
	MainGameData->player->joint_scale.vx = MainGameData->player->joint_scale.vy = MainGameData->player->joint_scale.vz = 0;
	MainGameData->player->scaled_joint = 0;
	no_fall_before = MainGameData->frames + 30;
	MainGameData->player->gravity = 0;
	MainGameData->player->frame_step = MainGameData->player->probe_reach = 0;
	player_low_ceiling = 0;
	player_held_animation = 0;
	MainGameData->player->velocity.vx = MainGameData->player->velocity.vz = 0;
	MainGameData->player->velocity.vy = 1;
	camera_mode_accept();
	camera_speeds_reset();
	MainGameData->player_locked = 0;
	player_gun_init();
	if (MainGameData->player->extra_set_played == 1) {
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
	}
	player_clip_set_at_once(0);
	last_game_mode = -1;
}

/* A deadly floor has the player: a script plays the death. */
void player_death_trigger(void)
{
	player_held_animation_start(0, -80);
	gp_spawn_named(MainGameData->player, "blashto", "OBJ", 0);
}

/* Loads an animation set and starts its animation `variant`; instead sends the player back to the safe place, or plays the
   animation given of the first set, when that did not work. */
int player_animation_set_start(PlayerEntity *entity, int set, int variant, int animation)
{
	int number = variant;
	int result;

	if (set < 5)
		number = 0;
	player_animation_set_request(set, number);
	result = player_animation_set_change(entity, set, number);
	switch (result) {
	case 1:
		animation_blend_again(entity, variant);
		break;
	case -1:
		player_first_set_start(animation);
		break;
	case -2:
		player_first_set_start(animation);
		break;
	case 0:
		player_clip_home();
		entity->position = entity->safe_position;
		break;
	}
	return result;
}

int player_held_animation_retries = 0;	/* how often a refused one is asked for again */

/* Stops the player for an animation that has to be played to its end; a negative one only counts how long it has been asked for. */
int player_held_animation_start(int set, int variant)
{
	int result = 0;

	if (MainGameData->level_over == 0) {
		if (player_held_animation == 0) {
			MainGameData->player->split_joint = 0;
			MainGameData->player->velocity.vx = MainGameData->player->velocity.vz =
				MainGameData->player->probe_reach = MainGameData->player->frame_step = 0;
			MainGameData->player->rotation.vx = MainGameData->player->rotation.vz = 0;
			MainGameData->player_locked = 1;
			MainGameData->player->as.player.animation_frames = 0;
			player_held_animation = set << 8 | (variant & 0xFF);
			MainGameData->player->flags |= ENTITY_UNMARKED;
			if (variant >= 0)
				result = player_animation_set_start(MainGameData->player, MainGameData->player->companion != 0 ? 1 : set, variant, 15);
			else
				player_held_animation_retries = variant;
			return result;
		}
		if (variant < 0 && player_held_animation_retries == -1)
			player_held_animation_retries = variant;
		if (player_held_animation_retries < -1) {
			player_held_animation_retries++;
			if (player_held_animation_retries >= -1) {
				debug_hook();
				player_death_show(DEATH_PLAIN);
				player_held_animation_retries = 0;
			}
		}
	}
	return variant;
}

/* While an animation holds the player: starts it again when the player has another one, and after 120 frames shows the death. */
void player_held_animation_tick(void)
{
	int held = player_held_animation;
	int set = held >> 8;
	int variant = held & 0xFF;

	if (held == 0)
		player_held_animation_timer = 120;
	else
		player_held_animation_timer--;
	if (set == 0 && MainGameData->player->companion != 0)
		set = 1;
	if (!(variant & 0x80) && player_held_animation != 0
	    && (set != (MainGameData->player->last_animation_set & 0xFFFF) || variant != MainGameData->player->animation)) {
		player_held_animation = 0;
		player_held_animation_start(set, variant);
	}
	if (player_held_animation_timer <= 0)
		player_death_show(DEATH_PLAIN);
}

/* Hurts the player when something does (player_hazard), with a voice every 15 frames; the vehicle of a dead player disappears
   in smoke; then starts the animation of what happened to the player, or its death. */
void player_hazard_tick(PlayerEntity *entity, int set, int variant)
{
	VECTOR position;
	SVECTOR offset;
	int damage = 0;

	if ((entity->health <= 0 || player_hazard != 0 || entity->contact_flags & TOUCH_HURT) && !MainGameData->player_invulnerable
	    && player_held_animation == 0) {
		switch (player_hazard) {
		case HAZARD_DEADLY_WALL:
			damage += 8000;
			if (--player_hazard_voice_timer < 0) {
				hurt_voice_play(WEAPON_ENEMY_FLAME, entity->health - damage);
				player_hazard_voice_timer = 15;
			}
			break;
		case HAZARD_DEADLY_GROUND:
		case HAZARD_HURTING_GROUND:
			damage += 300;
			if (--player_hazard_voice_timer < 0) {
				hurt_voice_play(WEAPON_ENEMY_FLAME, entity->health - damage);
				player_hazard_voice_timer = 15;
			}
			break;
		}
		if (MainGameData->level_over == 0)
			entity->health -= damage;
		if (entity->health <= 0 && entity->vehicle != 0 && !entity->vehicle->hidden) {
			offset.vx = 0;
			offset.vy = -495;
			offset.vz = -65;
			joint_point_place(entity, &offset, 1, &position, 0);
			entity->vehicle->hidden = 1;
			emitter_colour_set(sprite_spawn(8, &position, 8, 0), 140, 140, 140);
			sprite_effect_rescale(effect_spawn(1, &position, 0), 47);
			sound_play(AMFX, 3, -2, -2);
		}
		if ((entity->contact_flags & (TOUCH_BELOW | TOUCH_CRUSHED)) == (TOUCH_BELOW | TOUCH_CRUSHED)) {
			if (MainGameData->mode == MODE_FOOT) {
				player_held_animation_start(0, 5);
				sound_play(BL01, 39, -2, -2);
			} else {
				player_held_animation_start(set, variant);
			}
		} else if (entity->health > 0) {
			if (player_hurt_animation_ticks > 10 && entity->second_animation != 14 && entity->animation != 8)
				second_animation_blend(entity, 14);
		} else if (player_hazard == 0 || MainGameData->mode != MODE_FOOT) {
			player_held_animation_start(set, variant);
		} else {
			switch (player_hazard) {
			case HAZARD_DEADLY_GROUND:
				player_death_trigger();
				death_effect_emit(entity, 2);
				break;
			case HAZARD_DEADLY_WALL:
				player_death_trigger();
				death_effect_emit(entity, 7);
				break;
			case HAZARD_HURTING_GROUND:
				player_held_animation_start(0, 15);
				break;
			}
		}
	}
}

/* From the second angle to the first by the shorter way, where `period` is a whole turn. */
int angle_difference(int first, int second, int period)
{
	int difference = first - second;

	if (difference > period / 2)
		difference -= period;
	if (difference < -period / 2)
		difference += period;
	return difference;
}

/* One frame of the entities: those that push others move, then those that think on their own, then each remembers where it
   is, measures how far away the player and the camera are and thinks; the ones that died go. */
void entities_tick(PlayerEntity *list)
{
	PlayerEntity *entity;
	int bar;

	entities_thinking = 0;
	bar = profiler_begin(200, 0, 0);
	for (entity = list; entity != 0; entity = entity->next_active)
		if (entity->contact_kind & KIND_ANY_SHOT && entity->think != entity_think_default && entity->probe_mask != 0
		    && entity->dead == 0)
			entity_move_frame(entity, entity->probe_mask, 0);
	profiler_end(bar);
	bar = profiler_begin(30, 30, 200);
	for (entity = list; entity != 0; entity = entity->next_active)
		if (entity->think == entity_think_default && entity->dead == 0) {
			moving_entity = entity;
			entity_move_frame(entity, entity->probe_mask, entity_contact_react);
		}
	profiler_end(bar);
	bar = profiler_begin(255, 255, 0);
	for (; list != 0; list = list->next_active) {
		if (list->culled & 2) {
			list->safe_position.vx = list->position.vx;
			list->safe_position.vy = list->position.vy;
			list->safe_position.vz = list->position.vz;
			list->culled &= ~2;
		} else if (list->home_position.vy == NO_HOME_YET) {
			list->home_position.vx = list->position.vx;
			list->home_position.vy = list->position.vy;
			list->home_position.vz = list->position.vz;
		}
		if (list->dead == 0) {
			list->player_distance_squared = entity_player_distance(list);
			list->last_distance_squared = list->distance_squared;
			list->distance_squared = distance_squared_clamped(&list->position, &MainGameData->camera->position);
			if (list->think != 0) {
				entities_thinking++;
				moving_entity = list;
				list->think(list);
			}
		} else
			entity_free(list, 1);
	}
	profiler_end(bar);
}

/* The square of the distance between two places; one side of 26700 or more gives the most there is. */
int distance_squared_clamped(VECTOR *first, VECTOR *second)
{
	if (ABS(first->vx - second->vx) >= 26700 || ABS(first->vy - second->vy) >= 26700 || ABS(first->vz - second->vz) >= 26700)
		return MOST_DISTANCE_SQUARED;
	return (first->vx - second->vx) * (first->vx - second->vx) + (first->vy - second->vy) * (first->vy - second->vy)
	    + (first->vz - second->vz) * (first->vz - second->vz);
}

/* The same on the ground, without the height. */
int ground_distance_squared_clamped(VECTOR *first, VECTOR *second)
{
	if (ABS(first->vx - second->vx) > 32767 || ABS(first->vz - second->vz) > 32767)
		return MOST_DISTANCE_SQUARED;
	return (first->vx - second->vx) * (first->vx - second->vx) + (first->vz - second->vz) * (first->vz - second->vz);
}

/* The heading (0 to 4095) of the direction x, z. */
int heading_of(int x, int z)
{
	int heading;

	if (z == 0)
		return x < 0 ? 1024 : 3072;
	x <<= 12;
	heading = z > 0 ? 2048 : 0;
	heading += catan(x / z);
	if (heading < 0)
		heading += 4096;
	return heading;
}

/* The entity's velocity points along these three angles, `length` long. */
void velocity_from_angles(PlayerEntity *entity, int pitch, int yaw, int roll, int length)
{
	probe_ray_set(pitch, yaw, roll, length, &entity->velocity);
}

/* A number on its way to a target: `rate` 4096ths of the rest (4096: all of it). */
int number_approach(int value, int target, int rate)
{
	return value + (target - value) * rate / 4096;
}

/* The same for an angle, by the shorter way; when the step comes to nothing it is there. */
unsigned int angle_approach(int angle, unsigned int target, int rate)
{
	int step = angle_difference(target, angle, 4096) * rate / 4096;

	if (step != 0)
		return (angle + step) & 4095;
	return target;
}

/* The same for a place, with one rate along the ground and another up and down. */
void vector_approach(VECTOR *result, VECTOR *value, VECTOR *target, int ground_rate, int height_rate)
{
	result->vx = number_approach(value->vx, target->vx, ground_rate);
	result->vy = number_approach(value->vy, target->vy, height_rate);
	result->vz = number_approach(value->vz, target->vz, ground_rate);
}

/* The same into short numbers. */
void short_vector_approach(SVECTOR *result, SVECTOR *value, VECTOR *target, int ground_rate, int height_rate)
{
	result->vx = number_approach(value->vx, target->vx, ground_rate);
	result->vy = number_approach(value->vy, target->vy, height_rate);
	result->vz = number_approach(value->vz, target->vz, ground_rate);
}

/* The same for the three angles of a direction. */
void angles_approach(SVECTOR *result, SVECTOR *value, SVECTOR *target, int rate)
{
	result->vx = angle_approach(value->vx, target->vx, rate);
	result->vy = angle_approach(value->vy, target->vy, rate);
	result->vz = angle_approach(value->vz, target->vz, rate);
}

/* The camera while the player aims: it takes the heading of what the camera watches, or the aim's own, and tilts so that the
   player stays in view; when the player is nearer than the camera's distance it goes up. */
void camera_aim_drive(PlayerEntity *entity)
{
	int distance, reach;

	follow_turn_rates[0] = MainGameData->camera_speeds[0];
	rates_of_camera_heading[0] = MainGameData->camera_speeds[1];
	target_camera_rotation.vx = 0;
	target_camera_rotation.vz = 0;
	if (MainGameData->player->animation != 32) {
		CameraFollowAngles.vy = target_camera_rotation.vy = MainGameData->camera_takes_heading ? entity->watched->rotation.vy : aim_base_heading;
		CameraFollowAngles.vz = target_camera_rotation.vz = entity->watched->rotation.vz;
		distance = csqrt(((entity->position.vx - desired_camera_place.vx) * (entity->position.vx - desired_camera_place.vx)
		    + (entity->position.vz - desired_camera_place.vz) * (entity->position.vz - desired_camera_place.vz)) >> 12);
		CameraFollowAngles.vx = (6144 - heading_of(desired_camera_place.vy - entity->position.vy, distance + 1200)) & 4095;
		CameraFollowAngles.vx = (CameraFollowAngles.vx + MainGameData->camera_mode.pitch - 146) & 4095;
		reach = ABS(chase_distance_for_camera.vz * 2000 / 4096);
		if (distance < reach)
			chase_distance_for_camera.vy = number_approach(chase_distance_for_camera.vy,
			    MainGameData->camera_mode.height - (reach - distance), 512);
	} else {
		CameraFollowAngles.vy = target_camera_rotation.vy = MainGameData->camera_takes_heading ? entity->watched->rotation.vy : aim_base_heading;
		chase_distance_for_camera.vz = -1464;
	}
	CameraFollowAngles.vy = target_camera_rotation.vy = (CameraFollowAngles.vy + MainGameData->camera_mode.heading) & 4095;
}

VECTOR camera_wait = {0, 0, 0, 0};	/* frames the camera does not follow whom it watches, vx: along the ground, vy: up */

/* Starts the camera behind the player, where the player is. */
void camera_start(PlayerEntity *camera)
{
	camera->as.camera.view = VIEW_BEHIND;
	camera->as.camera.unused_start = 13;
	camera->watched = MainGameData->player;
	camera->think = camera_mode_tick;
	camera_wait.vx = camera_wait.vy = camera_wait.vz = 0;
	camera_mode_want(80, 0, -1000, -1610);
	camera_mode_accept();
	camera_speeds_reset();
	MainGameData->view_position.vx = camera->watched->position.vx;
	MainGameData->view_position.vy = camera->watched->position.vy;
	MainGameData->view_position.vz = camera->watched->position.vz;
	camera->probe_mask = PROBE_RAY | PROBE_NEAR;
	camera->behaviour |= ACT_SWIM;
	camera->radius = 200;
	if (MainGameData->player != 0)
		camera->surface_height = MainGameData->player->surface_height;
	camera->think(camera);
}

static VECTOR last_view_position;	/* where the camera was when camera_mode_tick last ran */

/* What the camera does each frame (its think function).  Its view (VIEW_SIDE ...) says how it looks at the entity it watches.  It
   keeps at least 300 below or 1250 above the level face at surface_height.  While it stands still against the same wall it goes
   back to the last safe place.  view_position follows it, with a shake (camera_shake) that halves every second frame. */
void camera_mode_tick(PlayerEntity *camera)
{
	MATRIX turn;
	VECTOR offset = {0, 0, 0, 0};
	SVECTOR unused_place = {0, -2867200 / MainGameData->view_scale.vy, -100};	/* nothing uses these two */
	SVECTOR unused_turn = {0, 0, 0, 0};
	static int still_face = 0, last_face = 0;	/* the wall it touched in the frame before the last, and in the last */
	int floor, pitch, moved, rate;

	floor = blf_floor_height(camera->position.vx, camera->position.vz);
	if (floor >= FAR_BELOW) {
		if (MainGameData->mode == MODE_SWIM)
			camera->surface_height = -FAR_BELOW;
		else
			camera->surface_height = FAR_BELOW;
	} else
		camera->surface_height = floor;
	if (camera->surface_height < camera->position.vy) {
		if (!(camera->contacts & SENSE_IN_WATER))
			gp_event_post(camera, EVENT_IN_WATER, 0);
		camera->contacts = (camera->contacts | SENSE_IN_WATER) & ~SENSE_OUT_OF_WATER;
	} else {
		if (!(camera->contacts & SENSE_OUT_OF_WATER))
			gp_event_post(camera, EVENT_OUT_OF_WATER, 0);
		camera->contacts = (camera->contacts | SENSE_OUT_OF_WATER) & ~SENSE_IN_WATER;
	}
	if (camera->as.camera.view != VIEW_STAYS) {
		if (camera_wait.vx > 0) {
			camera_wait.vx--;
		} else {
			desired_camera_place.vx = camera->watched->position.vx;
			desired_camera_place.vz = camera->watched->position.vz;
		}
		if (camera_wait.vy > 0)
			camera_wait.vy--;
		else
			desired_camera_place.vy = camera->watched->position.vy - camera->watched->height;
	}
	camera_move_rate[0] = MainGameData->camera_speeds[2];
	camera_move_rate[1] = MainGameData->camera_speeds[2] / 2;
	speeds_for_camera_distance[0] = MainGameData->camera_speeds[3];
	chase_distance_for_camera.vx = 0;
	chase_distance_for_camera.vy = MainGameData->camera_mode.height;
	chase_distance_for_camera.vz = MainGameData->camera_mode.distance;
	if (camera->as.camera.view == VIEW_OTHER)
		camera->watched = camera->other;
	else
		camera->watched = MainGameData->player;
	switch (camera->as.camera.view) {
	case VIEW_SIDE:
		target_camera_rotation.vy = CameraFollowAngles.vy = (aim_base_heading + 1024) & 4095;
		camera_aim_drive(camera);
		break;
	case VIEW_BEHIND:
		pitch = MainGameData->camera_mode.pitch;
		if (camera_wait.vy == 0 && MainGameData->player->velocity.vy > 50)
			MainGameData->camera_mode.pitch = pitch - (MainGameData->player->velocity.vy - 50) * 7000 / 4096;
		camera_aim_drive(camera);
		CameraFollowAngles.vz = target_camera_rotation.vz = 0;
		MainGameData->camera_mode.pitch = pitch;
		break;
	case VIEW_LEFT:
		target_camera_rotation.vy = CameraFollowAngles.vy = (aim_base_heading - 341) & 4095;
		camera_aim_drive(camera);
		break;
	case VIEW_AROUND:
		CameraFollowAngles.vy = target_camera_rotation.vy = (CameraFollowAngles.vy + 34) & 4095;
		camera_aim_drive(camera);
		break;
	case VIEW_TURNED:
		target_camera_rotation.vy = CameraFollowAngles.vy = (aim_base_heading + held_view[1]) & 4095;
		target_camera_rotation.vz = CameraFollowAngles.vz = held_view[2] & 4095;
		chase_distance_for_camera.vz = held_view[3];
		CameraFollowAngles.vx = held_view[0] & 4095;
		target_camera_rotation.vx = (CameraFollowAngles.vx + 310) & 4095;
		break;
	case VIEW_EYES:
		if (MainGameData->mode != MODE_CLING && MainGameData->right_x == 0 && MainGameData->right_y == 0)
			crosshair_draw();
		CameraFollowAngles.vz = target_camera_rotation.vz = 0;
		chase_distance_for_camera.vy = -1000;
		break;
	case VIEW_SWIM:
		desired_camera_place.vy = camera->watched->position.vy - (camera->watched->height >> 1);
		follow_turn_rates[0] = MainGameData->camera_speeds[0];
		rates_of_camera_heading[0] = MainGameData->camera_speeds[1];
		CameraFollowAngles.vx = target_camera_rotation.vx = (camera->watched->rotation.vx + MainGameData->camera_mode.pitch) & 4095;
		target_camera_rotation.vz = 0;
		CameraFollowAngles.vy = target_camera_rotation.vy = aim_base_heading;
		CameraFollowAngles.vz = target_camera_rotation.vz = camera->watched->rotation.vz;
		break;
	case VIEW_HELD:
		CameraFollowAngles.vy = target_camera_rotation.vy = (CameraFollowAngles.vy + 34) & 4095;
		camera->watched->rotation.vy = camera->as.camera.held_heading;
		camera->watched->aim_turn_y = 0;
		camera->watched->body_turn.vy = 0;
		camera_aim_drive(camera);
		break;
	case VIEW_OTHER:
		if (camera->other != 0) {
			if (camera->other->dead != 0) {
				if (camera->watched != MainGameData->player)
					camera_player_follow();
				return;
			}
			if (camera->other->as.watched.turn_part == 0)
				rate = 4096;
			else
				rate = 4096 / camera->other->as.watched.turn_part;
			angles_approach(&MainGameData->view_rotation, &MainGameData->view_rotation,
			              &camera->other->rotation, rate);
			if (camera->other->as.watched.move_part == 0)
				rate = 4096;
			else
				rate = 4096 / camera->other->as.watched.move_part;
			vector_approach(&MainGameData->view_position, &MainGameData->view_position, &camera->other->position, rate, rate);
			camera->position.vx = camera->other->position.vx;
			camera->position.vy = camera->other->position.vy;
			camera->position.vz = camera->other->position.vz;
			chase_distance_for_camera.vz = MainGameData->camera_mode.distance;
			return;
		}
		camera->watched = MainGameData->player;
		MainGameData->camera->as.camera.view = VIEW_BEHIND;
		return;
	case VIEW_HEAD:
		chase_distance_for_camera.vy = 110;
		desired_camera_place.vy -= 110;
		MainGameData->player->rotation.vx = 0;
		camera_aim_drive(camera);
		break;
	case VIEW_STAYS_2:
	case VIEW_STAYS:
		camera_aim_drive(camera);
		break;
	}
	short_vector_approach(&MainGameData->camera_distance, &MainGameData->camera_distance,
	               &chase_distance_for_camera, speeds_for_camera_distance[0], speeds_for_camera_distance[0]);
	angles_approach(&MainGameData->view_rotation, &MainGameData->view_rotation,
	              &CameraFollowAngles, follow_turn_rates[0]);
	angles_approach(&camera->rotation, &camera->rotation, &target_camera_rotation, rates_of_camera_heading[0]);
	RotMatrixYXZ(&camera->rotation, &turn);
	TransMatrix(&turn, &offset);
	ApplyMatrix(&turn, &MainGameData->camera_distance, &camera->velocity);
	camera->position.vx = desired_camera_place.vx;
	camera->position.vy = desired_camera_place.vy;
	camera->position.vz = desired_camera_place.vz;
	entity_move_frame(camera, camera->probe_mask, 0);
	if (MainGameData->camera_return_on != 0) {
		moved = 0;
		if (player_held_animation != 0)
			still_face = 0;
		if (last_view_position.vx != desired_camera_place.vx || last_view_position.vy != desired_camera_place.vy
		    || last_view_position.vz != desired_camera_place.vz || last_direction.vy != CameraFollowAngles.vy)
			moved = 1;
		if (still_face != 0 && last_face == 0 && camera->wall_face == still_face && !moved) {
			camera->position = camera->safe_position;
		} else {
			still_face = last_face;
			last_face = camera->wall_face;
		}
		last_view_position = desired_camera_place;
		last_direction.vy = CameraFollowAngles.vy;
	}
	if (camera->position.vy <= camera->surface_height + 300 && camera->position.vy >= camera->surface_height - 1000) {
		camera_move_rate[0] = 2048;
		if (camera->position.vy > camera->surface_height)
			camera->position.vy = camera->surface_height + 300;
		else
			camera->position.vy = camera->surface_height - 1250;
	}
	vector_approach(&MainGameData->view_position, &MainGameData->view_position, &camera->position,
	              camera_move_rate[0], camera_move_rate[1]);
	MainGameData->camera_above_water = 1;
	if (camera->position.vy > camera->surface_height)
		MainGameData->camera_above_water = 0;
	if (MainGameData->frames & 1)
		MainGameData->view_position.vy += camera_shake * camera_move_rate[1] / 4096;
	else {
		MainGameData->view_position.vy -= camera_shake * camera_move_rate[1] / 4096;
		camera_shake /= 2;
	}
}

/* The heading a face looks to. */
int heading_of_face(LevelFace *face)
{
	return heading_of(face->normal_x, face->normal_z);
}

/* Does a place (the player's, or its safe one) lie in the level: no more than 5000 outside its cells, 2000 above them or 10000
 * below them (y grows downwards)? With a jet pack whose fuel has run out: always. The limit of the height stands in both branches. */
int place_in_level(LevelNode *level, VECTOR *place)
{
	BlfHeader *header = level->header;

	if (MainGameData->player->vehicle) {
		if (MainGameData->player->vehicle->as.vehicle.fuel <= 0)
			return 1;
		if (place->vy > header->origin_y - level->offset.vy + header->cells_y * header->cell_size_y + 10000)
			return 0;
	} else {
		if (place->vy > header->origin_y - level->offset.vy + header->cells_y * header->cell_size_y + 10000)
			return 0;
	}
	if (place->vx < header->origin_x - level->offset.vx - 5000)
		return 0;
	if (place->vy < header->origin_y - level->offset.vy - 2000)
		return 0;
	if (place->vz < header->origin_z - level->offset.vz - 5000)
		return 0;
	if (place->vx > header->origin_x - level->offset.vx + header->cells_x * header->cell_size_x + 5000)
		return 0;
	if (place->vz > header->origin_z - level->offset.vz + header->cells_z * header->cell_size_z + 5000)
		return 0;
	return 1;
}

/* how far a stick turns something in a frame */
#define STICK_TURN(value) ((value) * 1806 >> 12)
/* a button that went down this frame */
#define PRESSED(button) (both_pads[0].buttons & (button) && !(last_joypad_buttons[0].buttons & (button)))

/* The player's frame before the pad's own actions: the ground's effects, the water, the crushing ceiling, the change to another way
   to move (MODE_FOOT ...), the view the right stick turns, and the gun. */
void player_environment_tick(PlayerEntity *entity)
{
	LevelFace *face;
	LevelNode *level;
	GpThread *ripples;
	int ground, inside, safe_inside, height, set, turn, up, difference, pitch, distance, other_turn, shot, swapped;

	player_held_animation_tick();

	/* what it stands on: GROUND_HURTS hurts at once, GROUND_DEADLY for ten frames as long as it is below, FACE_CAMERA_LOW brings the camera down */
	face = touched_face_get(entity, TOUCHED_FLOOR);
	if (face) {
		ground = face->ground & GROUND_KIND;
		if (ground == GROUND_HURTS)
			player_hazard = HAZARD_HURTING_GROUND;
		if (ground == GROUND_DEADLY)
			player_hazard_grace = 10;
		if (face->ground & FACE_CAMERA_LOW)
			camera_mode_want(80, 0, -200, -1610);
		else
			camera_mode_want(80, 0, -1000, -1610);
	}
	if (player_hazard_grace > 0) {
		player_hazard_grace--;
		face = touched_face_get(entity, TOUCHED_OTHER_FLOOR);
		if (face && (face->ground & GROUND_KIND) == GROUND_DEADLY)
			player_hazard = HAZARD_DEADLY_GROUND;
	}
	player_airborne = 0;
	player_last_animation = entity->animation;
	player_hurt_animation_ticks++;
	player_safe_place_keep(entity);
	if (entity->contact_flags & TOUCH_GROUND)
		player_starting = 0;
	if (MainGameData->frames < 20)
		player_starting = 1;
	if (player_starting)
		MainGameData->fall_forgiven = 1;

	/* out of every loaded level, but its safe place is in one: back to it */
	inside = 0;
	safe_inside = 0;
	for (level = first_of_levels; level; level = level->next) {
		if (level->loaded) {
			if (place_in_level(level, &MainGameData->player->position))
				inside = 1;
			if (place_in_level(level, &MainGameData->player->safe_position))
				safe_inside = 1;
		}
	}
	debug_hook();
	if (!inside && safe_inside) {
		debug_hook();
		if (entity != MainGameData->camera)
			entity->position = entity->safe_position;
	}

	/* both second shoulder buttons: fly up, where that is allowed */
	if ((both_pads[0].buttons & (PADL2 | PADR2)) == (PADL2 | PADR2) && MainGameData->flying_allowed) {
		entity->velocity.vy = -150;
		both_pads[0].buttons &= ~(PADL2 | PADR2);
	}

	/* the water's surface; without any it is far below, or far above for a player who is under water */
	if (!player_held_animation && !player_low_ceiling && !MainGameData->player_locked) {
		height = blf_floor_height(entity->position.vx, entity->position.vz);
		if (height >= FAR_BELOW) {
			if (MainGameData->mode == MODE_SWIM)
				entity->surface_height = -FAR_BELOW;
			else
				entity->surface_height = FAR_BELOW;
		} else
			entity->surface_height = height;
		if (entity->companion && entity->other_floor_face && (touched_face_get(entity, TOUCHED_OTHER_FLOOR)->ground & GROUND_KIND) == GROUND_EDGE) {
			sound_play(level_enemy_bank(), 37, -2, -2);
			if (!player_jumping) {
				if (entity->animation != 14)
					player_clip_set(14);
				entity->position.vy = entity->safe_position.vy;
			}
			entity->position.vx = entity->safe_position.vx;
			entity->position.vz = entity->safe_position.vz;
		}
	}

	if (entity->surface_height < entity->position.vy - 266 && !player_held_animation && !player_low_ceiling
	    && MainGameData->mode != MODE_CLING) {
		if (entity->surface_height > entity->position.vy - 400) {
			MainGameData->mode = MODE_WADE;
			ticks_under_water = 0;
			sense_event_post(entity, entity->contacts, SENSE_IN_WATER, EVENT_IN_WATER);
			entity->contacts &= ~SENSE_OUT_OF_WATER;
		} else {
			MainGameData->mode = MODE_SWIM;
			ticks_under_water++;
			sense_event_post(entity, entity->contacts, SENSE_IN_WATER, EVENT_IN_WATER);
			entity->contacts &= ~SENSE_OUT_OF_WATER;
		}
	} else {
		if (MainGameData->mode == MODE_WADE)
			MainGameData->mode = MODE_FOOT;
		ticks_under_water = 0;
		sense_event_post(entity, entity->contacts, SENSE_OUT_OF_WATER, EVENT_OUT_OF_WATER);
		entity->contacts &= ~SENSE_IN_WATER;
	}
	if (entity->surface_height < entity->bound_y)
		MainGameData->player_shadow_shown = 0;
	else
		MainGameData->player_shadow_shown = 1;
	entity_tint_set(entity, 0, 0, 0, 0);

	/* a ceiling comes down on it, or it runs at its usual pace */
	if (player_low_ceiling) {
		player_animation_set_request(13, 0);
		if (MainGameData->frame_step_limit > 70)
			MainGameData->frame_step_limit = MainGameData->frame_step_limit * 3700 / 4096;
		if (player_low_ceiling < 416) {
			entity->velocity.vx = entity->velocity.vz = 0;
			entity->probe_reach = 0;
			MainGameData->frame_step_limit = 0;
		}
		entity->surface_height = entity->position.vy - (entity->height / 4 * 4 - player_low_ceiling);
		if (!MainGameData->player_locked) {
			if (PRESSED(PADRdown)) {
				entity->velocity.vy = -4;
				entity->as.player.animation_frames = 10;
				entity->as.player.jump_frames = 0;
				entity->as.player.jump_speed = 0;
				player_clip_set(20);
			} else {
				if (!MainGameData->level_over)
					entity->velocity.vy = 16;
				else if (entity->velocity.vy > 0)
					entity->velocity.vy = 0;
				player_clip_set(21);
			}
		}
		if (player_low_ceiling < entity->height / 4 && !player_held_animation) {
			sound_play(BL01, 38, -2, -2);
			hurt_voice_play(-1, 0);
			if (entity->companion) {
				player_held_animation_start(0, 10);
				entity->velocity.vy = 0;
				entity->gravity = 0;
			} else
				player_held_animation_start(13, 0);
			player_low_ceiling = 16777215;
			rideHeightBefore = entity->position.vy - 6000;
		}
	} else if (entity->companion)
		MainGameData->frame_step_limit = 308;
	else if (MainGameData->mode == MODE_SWIM)
		MainGameData->frame_step_limit = 240;
	else if (MainGameData->mode == MODE_RIDE)
		MainGameData->frame_step_limit = 308;
	else
		MainGameData->frame_step_limit = 281;

	/* another way to move: its animations, then the camera and the first animation; if they are not there yet, the old one stays */
	if (MainGameData->mode != last_game_mode && !player_held_animation && !MainGameData->player_locked) {
		if (MainGameData->mode == MODE_FOOT && entity->companion)
			set = 1;
		else
			set = animation_set_of_mode[MainGameData->mode];
		player_animation_set_request(set, 0);
		swapped = player_animation_set_change(entity, set, 0) == 1;
		if (swapped) {
			if (MainGameData->mode == MODE_SWIM) {
				if (entity->vehicle)
					gp_event_post(entity->vehicle, EVENT_DEFLECTED, 0);
				camera_mode_accept();
				camera_speeds_reset();
			}
			if (last_game_mode == MODE_SWIM) {
				ripples = gp_thread_find(entity->scripts.threads, "ripples");
				gp_event_post(entity, EVENT_AT_SURFACE, 0);
				if (ripples)
					gp_thread_free(ripples);
				camera_mode_accept();
				camera_speeds_reset();
			}
			switch (MainGameData->mode) {
			case MODE_WADE:
				if (MainGameData->camera->as.camera.view != VIEW_TURNED)
					MainGameData->camera->as.camera.view = VIEW_BEHIND;
				if (entity->contact_flags & TOUCH_GROUND)
					player_clip_home();
				else
					player_clip_set(21);
				break;
			case MODE_FOOT:
			case MODE_FOOT_2:
				if (MainGameData->camera->as.camera.view != VIEW_TURNED)
					MainGameData->camera->as.camera.view = VIEW_BEHIND;
				if (last_game_mode != MODE_WADE) {
					if (last_game_mode != MODE_CLING) {
						if (entity->contact_flags & TOUCH_GROUND)
							player_clip_home();
						else
							player_clip_set(21);
					}
				} else if (entity->contact_flags & TOUCH_GROUND)
					player_clip_home();
				break;
			case MODE_CLING:
				gp_event_post(entity, EVENT_OUT_OF_WATER, 0);
				if (MainGameData->camera->as.camera.view != VIEW_TURNED)
					MainGameData->camera->as.camera.view = VIEW_BEHIND;
				animation_to_return_to = -1;
				if (last_game_mode == MODE_SWIM || last_game_mode == MODE_WADE)
					player_clip_set(34);
				else
					player_clip_set(33);
				break;
			case MODE_RIDE:
				gp_event_post(entity, EVENT_OUT_OF_WATER, 0);
				time_of_stroke = 0;
				side_velocity = 0;
				ride_pitch_now[0] = 2048;
				if (MainGameData->camera->as.camera.view != VIEW_TURNED)
					MainGameData->camera->as.camera.view = VIEW_BEHIND;
				player_clip_set(0);
				dialogue_command(74, MainGameData->player->rotation.vy);
				break;
			case MODE_SWIM:
				if (!MainGameData->player_locked)
					MainGameData->camera->as.camera.view = VIEW_SWIM;
				time_of_stroke = 0;
				side_velocity = 0;
				gp_spawn_named(entity, "splash", "OBJ", 0);
				sound_play(level_common_bank(), 34, -1, -2);
				if (entity->surface_height + 1000 < entity->position.vy)
					player_clip_set(7);
				else
					player_clip_set(0);
				break;
			}
		} else {
			if (MainGameData->mode == MODE_SWIM)
				entity->velocity.vy /= 3;
			MainGameData->mode = last_game_mode;
		}
	}
	last_game_mode = MainGameData->mode;

	/* VIEW_TURNED: the view stays as it was turned, VIEW_EYES: it is turned by hand; the view before comes back after them */
	if (MainGameData->player_locked && MainGameData->camera->as.camera.view == VIEW_TURNED)
		MainGameData->camera->as.camera.view = camera_view_to_return_to;
	if (!MainGameData->player_locked) {
		if (both_pads[0].buttons & PADL1 || MainGameData->right_x
		    || (MainGameData->right_y && MainGameData->camera->as.camera.view != VIEW_OTHER)) {
			if (MainGameData->camera->as.camera.view == VIEW_TURNED && PRESSED(PADL1))
				MainGameData->camera->as.camera.view = camera_view_to_return_to;
			if (MainGameData->camera->as.camera.view != VIEW_TURNED) {
				if (MainGameData->camera->as.camera.view != VIEW_EYES) {
					camera_view_to_return_to = MainGameData->camera->as.camera.view;
					MainGameData->camera->as.camera.view = VIEW_EYES;
				}
				if (both_pads[0].buttons & PADL1) {
					up = -STICK_TURN(MainGameData->left_y);
					turn = STICK_TURN(MainGameData->left_x);
					if (both_pads[0].buttons & PADLleft)
						turn -= 56;
					if (both_pads[0].buttons & PADLright)
						turn += 56;
					if (both_pads[0].buttons & PADLup)
						up -= 56;
					if (both_pads[0].buttons & PADLdown)
						up += 56;
				} else {
					up = -STICK_TURN(MainGameData->right_y);
					turn = STICK_TURN(MainGameData->right_x);
				}
				/* no more than a quarter turn away from where the player looks */
				difference = angle_difference(entity->rotation.vy, CameraFollowAngles.vy, 4096);
				if ((turn < 0 && difference < 1024) || (turn > 0 && difference >= -1023))
					CameraFollowAngles.vy += turn;
				if (MainGameData->mode != MODE_SWIM) {
					pitch = angle_difference(0, (CameraFollowAngles.vx + MainGameData->camera_mode.pitch - 318) & 4095, 4096);
					if (!player_jumping && MainGameData->mode != MODE_CLING)
						player_clip_home();
				} else if (entity->animation == 9 || entity->animation == 0 || entity->animation == 13
					   || entity->animation == 14)
					pitch = angle_difference(3812, (CameraFollowAngles.vx + MainGameData->camera_mode.pitch) & 4095, 4096);
				else
					pitch = angle_difference((entity->rotation.vx - 1706) & 4095,
							  (CameraFollowAngles.vx + MainGameData->camera_mode.pitch) & 4095, 4096);
				/* up and down between 170 and 967; from outside, a quarter of the way to the nearer limit */
				if (pitch < 170 || pitch > 967) {
					distance = ABS(turn = angle_difference(pitch, 967, 4096) / 4);
					if (ABS(other_turn = angle_difference(pitch, 170, 4096) / 4) < distance)
						turn = other_turn;
					CameraFollowAngles.vx += turn;
				}
				if ((up < 0 && pitch < 967) || (up > 0 && pitch > 170))
					CameraFollowAngles.vx += up;
				target_camera_rotation.vx = ((CameraFollowAngles.vx &= 4095) + 310) & 4095;
				target_camera_rotation.vy = CameraFollowAngles.vy &= 4095;
			}
		} else if (MainGameData->camera->as.camera.view == VIEW_EYES)
			MainGameData->camera->as.camera.view = camera_view_to_return_to;

		if (PRESSED(PADj) || (both_pads[0].buttons & PADL1 && (PRESSED(PADL2) || PRESSED(PADi)))) {
			if (MainGameData->camera->as.camera.view != VIEW_TURNED) {
				MainGameData->camera->as.camera.view = VIEW_TURNED;
				held_view[0] = CameraFollowAngles.vx & 4095;
				held_view[1] = (CameraFollowAngles.vy - aim_base_heading) & 4095;
				held_view[2] = (CameraFollowAngles.vz - entity->rotation.vz) & 4095;
				held_view[3] = chase_distance_for_camera.vz;
			} else
				MainGameData->camera->as.camera.view = camera_view_to_return_to;
		}

		/* the gun */
		if (!MainGameData->player_locked && MainGameData->mode != MODE_CLING
		    && ((entity->animation != 7 && entity->animation != 8
			 && (MainGameData->mode == MODE_FOOT || MainGameData->mode == MODE_WADE))
			|| (entity->animation != 10 && entity->animation != 12 && MainGameData->mode == MODE_SWIM)
			|| MainGameData->mode == MODE_RIDE)) {
			shot = weapon_charge_step();
			if (shot) {
				if (player_standing && !entity->companion)
					entity->split_joint = 14;
				else
					entity->split_joint = 28;
				player_shot_spawn(shot);
				second_animation_start_again(entity, 12);
			}
		}
	}
	player_pad_actions(entity);
}

/* What the pad does to the player each frame, by the way to move (mode).  Left and right turn aim_base_heading, up and down give
   frame_step, the speed of the animation, from which player_motion_tick makes the speed over the ground.  The view from the eyes
   (VIEW_EYES) takes the pad away from it.  Always gives 0. */
int player_pad_actions(PlayerEntity *entity)
{
	int result = 0;
	int turn, step;

	if (MainGameData->mode != MODE_RIDE && MainGameData->mode != MODE_SWIM)
		probe_ray_set(entity->rotation.vx, entity->rotation.vy, entity->rotation.vz, entity->probe_reach, &entity->velocity);
	if (!MainGameData->player_locked) {
		if (MainGameData->mode != MODE_CLING) {
			VECTOR start, ray = {0, 0, 0, 0};

			/* triangle: uses the face in front */
			if (MainGameData->mode != MODE_SWIM && !(last_joypad_buttons[0].buttons & PADRup) && both_pads[0].buttons & PADRup) {
				probe_ray_set(entity->rotation.vx, player_body_turn, entity->rotation.vz, entity->ray_radius + 30, &ray);
				start.vx = entity->position.vx;
				start.vy = entity->position.vy - 460;
				start.vz = entity->position.vz;
				used_face = level_ray_test(&start, &ray, RAY_WALL, 0);
				if (used_face) {
					LevelFace *face = cell_face_find(LastLevel, hit_cell_x, hit_cell_z, used_face);

					used_level = LastLevel;
					used_cell_x = hit_cell_x;
					used_cell_z = hit_cell_z;
					if (face->ground >> 10 && tagged_faces_find(face->ground >> 10, face->tag & 0xFF, 0, 0))
						player_clip_set_at_once(7);
				}
				if (entity->companion && entity->animation != 7)
					chicken_egg_drop();
			}
			/* square: hits who is near */
			if ((player_standing || MainGameData->mode == MODE_SWIM) && both_pads[0].buttons & PADRleft) {
				if (((MainGameData->mode == MODE_FOOT && entity->animation != 8) || (entity->animation == 8 && entity->animation_state == ANIMATION_ENDED))
				    && near_entity_find(entity, MainGameData->active_entities, KIND_ENEMY, 490000)) {
					entity->contact_damage = 200;
					player_clip_set(8);
					both_pads[0].buttons &= ~PADRleft;
				}
				if (((MainGameData->mode == MODE_SWIM && entity->animation != 12) || (entity->animation == 12 && entity->animation_state == ANIMATION_ENDED))
				    && near_entity_find(entity, MainGameData->active_entities, KIND_ENEMY, 640000)) {
					entity->contact_damage = 200;
					player_clip_set(12);
					both_pads[0].buttons &= ~PADRleft;
				}
			}
		}

		entity->gravity = 0;
		entity->root_height_fixed = 0;
		switch (MainGameData->mode) {
		case MODE_FOOT:
		case MODE_FOOT_2:
		case MODE_WADE:
			turn = 0;
			entity->damping.vx = 512;
			entity->damping.vy = 4096;
			entity->damping.vz = 512;
			if (MainGameData->frames > no_fall_before || entity->floor_face) {
				no_fall_before = MainGameData->frames;
				entity->gravity = 12;
			}
			player_walking = 0;
			if (MainGameData->camera->as.camera.view != VIEW_EYES) {
				int fast, slow;

				if (entity->companion) {
					fast = 90;
					slow = 45;
				} else {
					fast = 70;
					slow = 45;
				}
				step = MainGameData->left_x;
				if (step) {
					step = step * 1806 >> 12;
					if (entity->probe_reach)
						turn = -step;
					if (entity->animation != 22)
						aim_base_heading = (aim_base_heading + step) & 4095;
					if (player_standing && !player_turning && !entity->frame_step) {
						int animation = 23;

						if (step > 0)
							animation = 24;
						player_clip_set_at_once(animation);
					}
				}
				if (both_pads[0].buttons & PADLleft) {
					step = entity->probe_reach ? slow / 10 : fast / 10;
					if (last_joypad_buttons[0].buttons & PADLleft) {
						if (++entity->as.player.turn_frames > 10)
							entity->as.player.turn_frames = 10;
					} else
						entity->as.player.turn_frames = 1;
					step *= entity->as.player.turn_frames;
					if (entity->animation != 22)
						aim_base_heading = (aim_base_heading - step) & 4095;
					if (player_standing && !player_turning && !entity->frame_step)
						player_clip_set_at_once(23);
					if (entity->probe_reach) {
						if (player_walking)
							turn = entity->as.player.turn_frames * 4;
						else
							turn = entity->as.player.turn_frames * 8;
					}
				} else if (both_pads[0].buttons & PADLright) {
					step = entity->probe_reach ? slow / 10 : fast / 10;
					if (last_joypad_buttons[0].buttons & PADLright) {
						if (++entity->as.player.turn_frames > 10)
							entity->as.player.turn_frames = 10;
					} else
						entity->as.player.turn_frames = 1;
					step *= entity->as.player.turn_frames;
					if (entity->animation != 22)
						aim_base_heading = (aim_base_heading + step) & 4095;
					if (player_standing && !player_turning && !entity->frame_step)
						player_clip_set_at_once(24);
					if (entity->probe_reach) {
						if (player_walking)
							turn = -(entity->as.player.turn_frames * 4);
						else
							turn = -(entity->as.player.turn_frames * 8);
					}
				}
				if (both_pads[0].buttons & PADR1)
					player_walking = 1;
				if (MainGameData->left_y > 40 && MainGameData->left_y < 120)
					player_walking = 1;
				if (!(both_pads[0].buttons & PADL1) && entity->contact_flags & TOUCH_GROUND && !player_held_animation && !player_jumping) {
					if (both_pads[0].buttons & PADL2)
						player_clip_set(player_walking ? 26 : 28);
					else if (both_pads[0].buttons & PADR2)
						player_clip_set(player_walking ? 27 : 29);
				}
			}
			entity->rotation.vz = angle_difference(entity->rotation.vz, turn, 4096) * 2000 / 4096;
			entity->rotation.vx = 0;
			entity->middle.vy = 0;
			if (entity->as.player.jump_frames > 0)
				entity->as.player.jump_frames--;
			if (entity->contact_flags & TOUCH_GROUND && ABS(sliding_floor_normal.vy) > 2048
			    && (!entity->companion || (touched_face_get(entity, TOUCHED_FLOOR)->ground & GROUND_KIND) != 4))
				entity->as.player.jump_frames = 4;
			if (!(entity->contact_flags & TOUCH_GROUND))
				player_airborne = 1;
			else
				camera_wait.vy = 0;
			/* cross: jumps, higher with a running start; pressed again in the air it opens the ride */
			if (both_pads[0].buttons & PADRdown) {
				if (entity->as.player.jump_frames > 0 && entity->as.player.jump_speed == 0) {
					if (!(last_joypad_buttons[0].buttons & PADRdown)) {
						if (entity->companion) {
							if (camera_wait.vy == 0 && entity->vehicle == 0)
								camera_wait.vy = 36;
							entity->as.player.jump_speed = -75;
						} else {
							if (camera_wait.vy == 0 && entity->vehicle == 0)
								camera_wait.vy = 25;
							entity->as.player.jump_speed = -60;
						}
						entity->as.player.animation_frames = 0;
						if (!player_jumping && entity->frame_step > 0)
							player_clip_set(17);
						else
							player_clip_set(20);
					}
				} else {
					if (entity->as.player.animation_frames == 3) {
						if (entity->companion)
							entity->as.player.jump_speed -= 45;
						else
							entity->as.player.jump_speed -= 30;
					}
					if (!(last_joypad_buttons[0].buttons & PADRdown))
						player_jump_again = 1;
				}
			} else
				player_jump_again = 0;
			if (MainGameData->camera->as.camera.view != VIEW_EYES) {
				if (player_jumping) {
					if (ABS(player_ground_step - entity->frame_step) < 4096 || MainGameData->flying_allowed) {
						if (both_pads[0].buttons & PADLup || MainGameData->left_y > 40)
							entity->frame_step += 85;
						else if (both_pads[0].buttons & PADLdown || MainGameData->left_y < -40)
							entity->frame_step -= 85;
						else
							entity->frame_step = 0;
					}
				} else {
					if (both_pads[0].buttons & PADLup)
						entity->frame_step += 85;
					else if (both_pads[0].buttons & PADLdown)
						entity->frame_step -= 85;
					else
						entity->frame_step = 0;
					if (ABS(MainGameData->left_y) > 40)
						entity->frame_step = MainGameData->left_y * 1152000 / 524288 << player_walking;
				}
			}
			switch (MainGameData->edge_stopping) {
			case EDGES_NEVER_STOP:
				player_was_on_ground = 0;
				break;
			case EDGES_STOP_WALKING:
				if (entity->animation != 3)
					player_was_on_ground = 0;
				break;
			case EDGES_STOP:
				break;
			}
			if (player_was_on_ground && !player_jumping && entity->animation == 17 && !MainGameData->fall_forgiven
			    && !MainGameData->edge_return_off) {
				if (entity->frame_step > 0) {
					if (player_safe_place_return(entity))
						player_clip_set(2);
					if (entity->animation == 2 && entity->last_animation_set == 0
					    && entity->frame >> 8 < entity_animation_last_frame(entity, 2) - 5)
						entity->frame_step = 0;
				} else {
					if (entity->frame_step == 0)
						player_safe_place_return(entity);
					if (entity->animation == 2 && entity->last_animation_set == 0)
						player_clip_home();
				}
				if (entity->floor_entity)
					player_was_on_ground = 0;
			} else {
				player_was_on_ground = 0;
				if (entity->floor_face && !entity->floor_entity)
					player_was_on_ground = 1;
			}
			if (MainGameData->camera->as.camera.view != VIEW_EYES && (both_pads[0].buttons & PADLdown || MainGameData->left_y < -40)
			    && both_pads[0].buttons & PADRdown && !(last_joypad_buttons[0].buttons & PADRdown) && entity->animation != 32
			    && !player_jumping) {
				if (entity->companion) {
					if (player_first_set_start(32)) {
						entity->height = 800;
						gp_event_post(entity->companion, EVENT_TOUCHED, (int)entity);
						entity->companion = 0;
					}
				} else
					player_clip_set(32);
			}
			if (entity->position.vy - entity->bound_y < -250 && !player_held_animation && !player_jumping && entity->animation != 32
			    && !player_low_ceiling && ++player_falling_ticks > 4) {
				player_clip_set(21);
				player_jumping = 1;
				player_falling_ticks = 0;
			}
			break;

		case MODE_SWIM:
			entity->damping.vx = entity->damping.vy = entity->damping.vz = 2560;
			entity->rotation.vz = 0;
			player_fall_start_y = entity->position.vy;
			if (MainGameData->camera->as.camera.view != VIEW_EYES) {
				if (!(last_joypad_buttons[0].buttons & PADRup) && both_pads[0].buttons & PADRup) {
					VECTOR start, ray = {0, 0, 0, 0};

					if (entity->animation == 0 || entity->animation == 9)
						probe_ray_set(entity->rotation.vx, entity->rotation.vy, entity->rotation.vz, entity->ray_radius + 100, &ray);
					else
						probe_ray_set(entity->rotation.vx + 1024, entity->rotation.vy, entity->rotation.vz, entity->ray_radius + 100,
							      &ray);
					start.vx = entity->position.vx;
					start.vy = entity->position.vy;
					start.vz = entity->position.vz;
					used_face = level_ray_test(&start, &ray, RAY_WALL, 0);
					if (used_face) {
						LevelFace *face = cell_face_find(LastLevel, hit_cell_x, hit_cell_z, used_face);

						used_level = LastLevel;
						used_cell_x = hit_cell_x;
						used_cell_z = hit_cell_z;
						if (face->ground >> 10 && tagged_faces_find(face->ground >> 10, face->tag & 0xFF, 0, 0))
							player_clip_set_at_once(10);
					}
				}
				step = MainGameData->left_x / 3;
				if (step)
					aim_base_heading = (aim_base_heading + step) & 4095;
				if (MainGameData->camera->as.camera.view != VIEW_EYES) {
					if (both_pads[0].buttons & PADLleft)
						aim_base_heading = (aim_base_heading - 40) & 4095;
					if (both_pads[0].buttons & PADLright)
						aim_base_heading = (aim_base_heading + 40) & 4095;
				}
			}
			entity->middle.vy = entity->height / 2;
			if (entity->animation == 9 || entity->animation == 0 || entity->animation == 13 || entity->animation == 14) {
				gp_event_post(entity, EVENT_AT_SURFACE, 0);
				entity->middle.vy = 0;
				entity->gravity = 0;
				if (MainGameData->camera->as.camera.view != VIEW_EYES) {
					if (both_pads[0].buttons & PADRup)
						entity->animation_state = ANIMATION_RUNS;
					if (entity->surface_height + 400 < entity->position.vy) {
						if (both_pads[0].buttons & PADL2) {
							if (entity->animation != 13) {
								if (!(last_joypad_buttons[0].buttons & PADL2)) {
									entity_3d_sound_apply(entity, AMFX, 41);
									side_velocity = 100;
								} else
									side_velocity = 40;
								player_clip_set(13);
							}
						} else if (both_pads[0].buttons & PADR2) {
							if (entity->animation != 14) {
								if (!(last_joypad_buttons[0].buttons & PADR2)) {
									entity_3d_sound_apply(entity, AMFX, 41);
									side_velocity = -100;
								} else
									side_velocity = -40;
								player_clip_set(14);
							}
						}
					}
					if ((both_pads[0].buttons & (PADLup | PADRdown) && MainGameData->camera->as.camera.view != VIEW_EYES)
					    || MainGameData->left_y > 80) {
						LevelFace *face;

						if (entity->contact_flags & (TOUCH_WALL_LEFT | TOUCH_WALL_RIGHT | TOUCH_WALL_BEHIND) || entity->wall_face) {
							VECTOR start = {0, 0, 0, 0}, ray = {0, 400, 0, 0};

							/* both branches are the same */
							if (entity->animation == 0)
								probe_ray_set(0, entity->rotation.vy, 0, entity->ray_radius + 100, &start);
							else
								probe_ray_set(0, entity->rotation.vy, 0, entity->ray_radius + 100, &start);
							start.vx = entity->position.vx + start.vx;
							start.vy = entity->surface_height - 300;
							start.vz = entity->position.vz + start.vz;
							face = (LevelFace *)level_ray_test(&start, &ray, RAY_FLOOR, 0);	/* still its number */
							if (face) {
								face = cell_face_find(LastLevel, hit_cell_x, hit_cell_z, (int)face);
								if (face->normal_y < 2900)
									face = 0;
							}
						} else
							face = 0;
						if (face) {
							int top, above;

							entity->rotation.vx = 0;
							top = (face->y0 + face->y1 + face->y2) / 3;
							above = level_under_player->offset.vy - 750;
							entity->position.vy = top - above;
							entity->frame_step = 256;
							entity->probe_reach = 256;
							entity->as.player.jump_speed = 0;
							entity->velocity.vx = entity->velocity.vy = entity->velocity.vz = 0;
							MainGameData->mode = MODE_CLING;
							entity_3d_sound_apply(entity, AMFX, 40);
							ambient_line_play();
							return result;
						}
						entity->frame_step += 8;
					} else if (both_pads[0].buttons & PADLdown && MainGameData->camera->as.camera.view != VIEW_EYES)
						entity->frame_step -= 8;
					else
						entity->frame_step /= 2;
					if (MainGameData->left_y)
						entity->frame_step = MainGameData->left_y;
					number_clamp(&entity->frame_step, -188, 188);
					if ((both_pads[0].buttons & (PADRdown | PADL2 | PADR2)) == PADRdown
					    && (entity->animation != 0 || entity->animation_state == ANIMATION_RUNS)) {
						entity->rotation.vx -= 204;
						entity->frame_step += 128;
					} else {
						int pitch = entity->rotation.vx;

						if (ABS(pitch) > 45) {
							entity->rotation.vx = angle_difference(pitch, 0, 4096) >= 0 ? pitch - 45 : pitch + 45;
						} else
							entity->rotation.vx = 0;
					}
				} else
					entity->frame_step /= 2;
				entity->rotation.vx &= 4095;
				probe_ray_set(0, entity->rotation.vy, entity->rotation.vz, entity->probe_reach, &entity->velocity);
			} else {
				gp_event_post(entity, EVENT_UNDER_WATER, 0);
				if (entity->rotation.vx == 0)
					entity->rotation.vx = 4084;
				if (MainGameData->camera->as.camera.view != VIEW_EYES) {
					if (entity->surface_height + 400 < entity->position.vy) {
						if (both_pads[0].buttons & PADL2) {
							if (entity->animation != 16) {
								if (!(last_joypad_buttons[0].buttons & PADL2)) {
									entity_3d_sound_apply(entity, AMFX, 41);
									side_velocity = 110;
								} else
									side_velocity = 40;
								player_clip_set(16);
							}
						} else if (both_pads[0].buttons & PADR2) {
							if (entity->animation != 17) {
								if (!(last_joypad_buttons[0].buttons & PADR2)) {
									entity_3d_sound_apply(entity, AMFX, 41);
									side_velocity = -110;
								} else
									side_velocity = -40;
								player_clip_set(17);
							}
						}
					}
					if (!(both_pads[0].buttons & PADLdown) || MainGameData->left_y < -40)
						water_turn_ticks = 3;
					else if (water_turn_ticks)
						water_turn_ticks--;
					if (((water_turn_ticks && both_pads[0].buttons & PADLdown) || MainGameData->left_y < -40)
					    && both_pads[0].buttons & PADRdown && !(last_joypad_buttons[0].buttons & PADRdown)
					    && entity->animation != 5)
						player_clip_set(5);
					if (entity->animation != 5) {
						if (both_pads[0].buttons & PADLup) {
							entity->rotation.vx -= 56;
							if (entity->rotation.vx < 2161)
								entity->rotation.vx = 2161;
						} else if (both_pads[0].buttons & PADLdown) {
							entity->rotation.vx += 34;
							if (entity->rotation.vx > 4084)
								entity->rotation.vx = 4084;
						}
					}
					if (both_pads[0].buttons & PADRdown) {
						if (both_pads[0].buttons & PADR1)
							entity->frame_step = entity->frame_step * 2025 / 4096;
						else
							entity->frame_step += 8;
						player_walking = 0;
					} else {
						if (both_pads[0].buttons & PADR1)
							entity->frame_step = entity->frame_step * 2025 / 4096;
						else
							entity->frame_step = entity->frame_step * 4050 / 4096;
						player_walking = 1;
						if (entity->surface_height + 800 > entity->position.vy) {
							if (entity->rotation.vx > 2730)
								entity->rotation.vx += 11;
							entity->gravity = -2;
						}
					}
					if (MainGameData->left_y > 0) {
						entity->rotation.vx -= MainGameData->left_y * 48 / 128;
						if (entity->rotation.vx < 2161)
							entity->rotation.vx = 2161;
					} else {
						entity->rotation.vx -= MainGameData->left_y * 48 / 128;
						if (entity->rotation.vx > 4084)
							entity->rotation.vx = 4084;
					}
				} else
					entity->frame_step /= 2;
				entity->gravity = 0;
				entity->rotation.vx &= 4095;
				probe_ray_set((entity->rotation.vx + 1024) & 4095, entity->rotation.vy, entity->rotation.vz, entity->probe_reach,
					      &entity->velocity);
			}
			break;

		case MODE_CLING:
			entity->damping.vx = 512;
			entity->damping.vy = 4096;
			entity->damping.vz = 512;
			entity->rotation.vz = 0;
			entity->rotation.vx = 0;
			entity->middle.vy = 0;
			entity->root_height_fixed = 1;
			if (MainGameData->camera->as.camera.view != VIEW_EYES) {
				if (MainGameData->left_y > 100 || (both_pads[0].buttons & (PADLup | PADLright | PADLleft)) == PADLup
				    || (both_pads[0].buttons & PADRdown && !(last_joypad_buttons[0].buttons & PADRdown))) {
					ambient_line_play();
					player_clip_set(34);
					entity->probe_reach = 0;
					entity->frame_step = 0;
					entity->as.player.jump_speed = 0;
					entity->velocity.vx = entity->velocity.vy = entity->velocity.vz = 0;
				}
				if (entity->animation == 33 && entity->animation_state == ANIMATION_RUNS) {
					if ((MainGameData->left_x < 0 || both_pads[0].buttons & (PADLleft | PADL2)) && animation_to_return_to != 35) {
						animation_to_return_to = -1;
						player_clip_set_at_once(35);
					}
					if ((MainGameData->left_x > 0 || both_pads[0].buttons & (PADLright | PADR2)) && animation_to_return_to != 36) {
						animation_to_return_to = -1;
						player_clip_set_at_once(36);
					}
				}
				if (MainGameData->left_y < -100
				    || (both_pads[0].buttons & (PADLleft | PADLdown | PADLright)) == PADLdown
				    || (entity->bound_y - entity->position.vy < 100 && entity->animation != 34)) {
					MainGameData->mode = MODE_FOOT;
					entity->as.player.animation_frames = 0;
					player_clip_set_at_once(20);
					entity->frame_step = 0;
					entity->as.player.jump_speed = 0;
					entity->velocity.vx = entity->velocity.vy = entity->velocity.vz = 0;
					probe_ray_set(0, entity->rotation.vy, 0, -200, &entity->velocity);
				}
			}
			break;

		case MODE_RIDE: {
			int speed = entity->velocity.vx * entity->velocity.vx + entity->velocity.vz * entity->velocity.vz;
			int slowed = 0, left, right, pitch, direction;

			entity->damping.vx = entity->damping.vy = entity->damping.vz = 3800;
			if (!player_held_animation)
				rideHeightBefore = entity->position.vy;
			left = right = 0;
			step = MainGameData->left_x / 3;
			if (step)
				aim_base_heading = (aim_base_heading + step) & 4095;
			if (MainGameData->camera->as.camera.view != VIEW_EYES) {
				if (both_pads[0].buttons & PADLleft)
					aim_base_heading = (aim_base_heading - 40) & 4095;
				if (both_pads[0].buttons & PADLright)
					aim_base_heading = (aim_base_heading + 40) & 4095;
				if (both_pads[0].buttons & PADLup) {
					ride_pitch_now[0] -= 91;
					if (ride_pitch_now[0] < 432)
						ride_pitch_now[0] = 432;
					if (speed < 3600)
						probe_ray_set(0, entity->rotation.vy, 0, 8, &entity->velocity);
					right = left = 7;
				} else if (both_pads[0].buttons & PADLdown) {
					ride_pitch_now[0] += 91;
					if (ride_pitch_now[0] > 3072)
						ride_pitch_now[0] = 3072;
					if (speed < 3600)
						probe_ray_set(2048, entity->rotation.vy, 0, 8, &entity->velocity);
					right = left = 7;
				} else if (both_pads[0].buttons & PADR1 || ride_pitch_now[0] < 1024)
					ride_pitch_now[0] -= angle_difference(ride_pitch_now[0], 1024, 4096) / 6;
				else if (!(both_pads[0].buttons & PADRdown))
					ride_pitch_now[0] -= angle_difference(ride_pitch_now[0], 2048, 4096) / 8;
				if (MainGameData->left_y)
					ride_pitch_now[0] = (2048 - MainGameData->left_y * 8) & 4095;
				if (time_of_stroke == 0) {
					if (both_pads[0].buttons & PADL2) {
						side_velocity = 130;
						time_of_stroke = 23;
						slowed = 11;
					} else if (both_pads[0].buttons & PADR2) {
						side_velocity = -130;
						time_of_stroke = -23;
						slowed = 11;
					}
				} else {
					if (time_of_stroke == 1 && !(both_pads[0].buttons & PADL2)) {
						side_velocity = 0;
						time_of_stroke = 0;
					}
					if (time_of_stroke == -1 && !(both_pads[0].buttons & PADR2)) {
						side_velocity = 0;
						time_of_stroke = 0;
					}
					if (time_of_stroke < 0 && (both_pads[0].buttons & (PADL2 | PADR2)) == PADL2) {
						side_velocity = 0;
						time_of_stroke = 0;
					}
					if (time_of_stroke > 0 && (both_pads[0].buttons & (PADL2 | PADR2)) == PADR2) {
						side_velocity = 0;
						time_of_stroke = 0;
					}
					slowed = 11;
					if (time_of_stroke < 0) {
						entity->velocity.vx = entity->velocity.vz = 0;
						probe_ray_set(0, (entity->rotation.vy - 1024) & 4095, entity->rotation.vz, side_velocity, &entity->velocity);
						side_velocity = -65 - (-side_velocity - 65) * 3850 / 4096;
						if (time_of_stroke < -1)
							time_of_stroke++;
						left = 9;
						right = 6;
					} else if (time_of_stroke > 0) {
						entity->velocity.vx = entity->velocity.vz = 0;
						probe_ray_set(0, (entity->rotation.vy - 1024) & 4095, entity->rotation.vz, side_velocity, &entity->velocity);
						side_velocity = (side_velocity - 65) * 3850 / 4096 + 65;
						if (time_of_stroke > 1)
							time_of_stroke--;
						left = 6;
						right = 9;
					}
				}
				if (both_pads[0].buttons & (PADL1 | PADR1)) {
					entity->as.player.turn_frames--;
					if (entity->gravity > 0)
						entity->gravity--;
					if (side_velocity == 0 && !(both_pads[0].buttons & PADRdown))
						entity->velocity.vx = entity->velocity.vz = 0;
					if (both_pads[0].buttons & PADRdown && speed < 4900 && entity->velocity.vy >= -69) {
						if (left + right == 0)
							left = right = 15;
						if (both_pads[0].buttons & PADLdown)
							probe_ray_set(2048, entity->rotation.vy, entity->rotation.vz, 15, &entity->velocity);
						else
							probe_ray_set(2048, entity->rotation.vy, entity->rotation.vz, -15, &entity->velocity);
					} else {
						entity->velocity.vy = entity->velocity.vy * 3600 / 4096;
						if (left + right == 0)
							left = right = 7;
					}
					if (both_pads[0].buttons & PADRdown)
						pitch = 0;
					else
						pitch = (ride_pitch_now[0] - 1536) * 2000 / 4096 & 4095;
				} else {
					if (both_pads[0].buttons & PADRdown) {
						entity->gravity = 0;
						if (ride_pitch_now[0] < 1024 && entity->velocity.vy > 0)
							entity->velocity.vy /= 2;
						if (entity->velocity.vy >= -70 && speed < 3600) {
							probe_ray_set((ride_pitch_now[0] + 1024) & 4095, entity->rotation.vy, entity->rotation.vz, -20,
								      &entity->velocity);
							if (entity->velocity.vy < -70)
								entity->velocity.vy = -70;
						}
						if (left + right == 0)
							left = right = 10;
					} else
						entity->gravity = 11 - slowed;
					pitch = (ride_pitch_now[0] - 2048) * 1000 / 4096 & 4095;
				}
				entity->rotation.vx = (entity->rotation.vx - angle_difference(entity->rotation.vx, pitch, 4096) / 3) & 4095;
				entity->rotation.vz = 0;
				direction = (heading_of(entity->velocity.vx, entity->velocity.vz) - entity->rotation.vy) & 4095;
				if (speed > 1600 || ABS(entity->velocity.vy) > 30) {
					if (entity->velocity.vy * entity->velocity.vy < speed) {
						if (direction > 512 && direction < 1536)
							player_clip_set(12);
						else if (direction > 1536 && direction < 2560) {
							if (entity->animation_state == ANIMATION_RUNS)
								player_clip_set(5);
						} else if (direction > 2560 && direction < 3584)
							player_clip_set(11);
						else if (entity->animation_state == ANIMATION_RUNS)
							player_clip_set(6);
					} else if (entity->velocity.vy > 0) {
						if (entity->animation_state == ANIMATION_RUNS)
							player_clip_set(4);
						if (left + right == 0)
							left = right = 3;
					} else if (entity->animation_state == ANIMATION_RUNS)
						player_clip_set(3);
				} else if (entity->animation_state == ANIMATION_RUNS)
					player_clip_set(0);
				if (entity->vehicle) {
					if (left > 0)
						entity->vehicle->as.vehicle.left_thrust = number_approach(entity->vehicle->as.vehicle.left_thrust, left, 2000);
					if (right > 0)
						entity->vehicle->as.vehicle.right_thrust = number_approach(entity->vehicle->as.vehicle.right_thrust, right, 2000);
				}
				if (entity->vehicle == 0 || entity->contact_flags & TOUCH_GROUND) {
					rideHeightBefore = NO_PIT_FLOOR;
					entity->as.player.turn_frames = 0;
					player_clip_home();
					MainGameData->mode = MODE_FOOT;
				}
			} else {
				entity->as.player.turn_frames--;
				if (entity->gravity > 0)
					entity->gravity--;
				entity->velocity.vy = entity->velocity.vy * 3600 / 4096;
				entity->vehicle->as.vehicle.left_thrust = number_approach(entity->vehicle->as.vehicle.left_thrust, 5, 2000);
				entity->vehicle->as.vehicle.right_thrust = number_approach(entity->vehicle->as.vehicle.right_thrust, 5, 2000);
			}
			break;
		}
		}
	}
	return result;
}

/* the sound of a step on the ground the player stands on; kind: STEP_LEFT ... */
#define FOOTSTEP(kind) { \
		int bank = level_common_bank(); \
\
		footstep_sound_play(0, bank, ground_kind_get(entity) | (kind)); \
	}

/* The player's animation each frame: where the body turns, the second animation (hit, shooting), then what the current one does:
   its speed over the ground, its sounds, and which one comes after it.  The numbers of the animations are those of the set of the
   way to move (mode).  At the end the head and body turn towards where the player looks. */
int player_motion_tick(PlayerEntity *entity)
{
	static int climb_ticks = 0;	/* frames the wall climbed on may be missing */
	int last, turn;

	number_clamp(&entity->frame_step, -MainGameData->frame_step_limit, MainGameData->frame_step_limit);
	player_jumping = 0;
	switch (MainGameData->mode) {
	case MODE_SWIM:
		if (entity->extra_set_played == 1 || MainGameData->player_locked) {
			entity->aim_joint = 0;
			entity->body_joint = 0;
			player_body_turn = aim_base_heading;
		} else {
			if (MainGameData->camera->as.camera.view != VIEW_EYES) {
				entity->body_joint = 0;
				entity->aim_joint = 0;
			} else {
				entity->aim_joint = 19;
				entity->frame_step = 0;
				if (entity->animation_state == ANIMATION_RUNS)
					entity->body_joint = 15;
			}
			body_turn_ticks = 0;
			player_turning = 0;
			turn = angle_difference(aim_base_heading, entity->rotation.vy, 4096);
			entity->rotation.vy = (entity->rotation.vy + turn / 3) & 4095;
		}
		turn = angle_difference(aim_base_heading, player_body_turn, 4096);
		if (turn)
			player_body_turn = (player_body_turn + turn) & 4095;
		else
			player_body_turn = aim_base_heading;
		break;

	case MODE_FOOT:
	case MODE_FOOT_2:
	case MODE_WADE:
	case MODE_CLING:
		if (entity->extra_set_played == 1 || MainGameData->player_locked)
			player_body_turn = aim_base_heading;
		else
			switch (entity->animation) {
			case 23:
			case 24:
				entity->aim_joint = 19;
				entity->body_joint = 15;
				if (body_turn_ticks > 30 || ABS(angle_difference(aim_base_heading, entity->rotation.vy, 4096)) > 341) {
					if (!player_turning) {
						body_turn_ticks = 0;
						player_turning = 1;
					}
				}
				if (last_body_turn != player_body_turn)
					body_turn_ticks = 0;
				else
					body_turn_ticks++;
				last_body_turn = player_body_turn;
				break;
			case 32:
				body_turn_ticks = 0;
				player_turning = 0;
				aim_base_heading = entity->rotation.vy;
				turn = angle_difference(aim_base_heading, entity->rotation.vy, 4096);
				entity->rotation.vy = (entity->rotation.vy + turn / 3) & 4095;
				break;
			default:
				if (MainGameData->camera->as.camera.view != VIEW_EYES) {
					if (entity->animation_state == ANIMATION_RUNS) {
						if (entity->animation == 0)
							entity->body_joint = 15;
						else
							entity->body_joint = 0;
					}
					entity->aim_joint = 19;
				} else {
					entity->aim_joint = 19;
					entity->frame_step = 0;
					if (entity->animation_state == ANIMATION_RUNS)
						entity->body_joint = 15;
				}
				/* falls through */
			case 31:
				body_turn_ticks = 0;
				player_turning = 0;
				turn = angle_difference(aim_base_heading, entity->rotation.vy, 4096);
				entity->rotation.vy = (entity->rotation.vy + turn / 3) & 4095;
				break;
			}
		turn = angle_difference(aim_base_heading, player_body_turn, 4096);
		if (turn)
			player_body_turn = (player_body_turn + turn) & 4095;
		else
			player_body_turn = aim_base_heading;
		break;

	case MODE_RIDE:
		entity->body_joint = 15;
		if (MainGameData->camera->as.camera.view != VIEW_EYES)
			entity->body_joint = 0;
		else
			entity->aim_joint = 19;
		body_turn_ticks = 0;
		entity->rotation.vy = (entity->rotation.vy + angle_difference(aim_base_heading, entity->rotation.vy, 4096) / 4) & 4095;
		turn = angle_difference(aim_base_heading, player_body_turn, 4096);
		if (turn)
			player_body_turn = (player_body_turn + turn) & 4095;
		else
			player_body_turn = aim_base_heading;
		break;
	}

	/* the second animation, from split_joint on */
	if (!player_standing) {
		player_idle_unused = 0;
		player_idle_ticks = 0;
	}
	switch (entity->second_animation) {
	case 0:
		entity->split_joint = 0;
		entity->second_frame = entity->frame;
		entity->second_next_frame = entity->next_frame;
		break;
	case 14:
		player_idle_ticks = 0;
		player_hurt_animation_ticks = 0;
		entity->split_joint = 14;
		if (second_animation_step_round(entity, 14, 256, 256) == ANIMATION_ENDED) {
			entity->split_joint = 0;
			second_animation_start(entity, 0);
		}
		break;
	case 12:
		player_idle_ticks = 0;
		if (second_animation_step_round(entity, 12, 281, 256) == ANIMATION_ENDED) {
			entity->split_joint = 0;
			second_animation_start(entity, 0);
		}
		break;
	case 13:
		player_idle_ticks = 0;
		if (player_standing && !entity->companion)
			entity->split_joint = 14;
		else
			entity->split_joint = 28;
		if (second_animation_step_round(entity, 13, 281, 256) == ANIMATION_ENDED) {
			entity->split_joint = 0;
			second_animation_start(entity, 0);
		}
		break;
	}
	player_standing = 0;
	if (!player_held_animation)
		entity->scale.vy = 4096;

	switch (MainGameData->mode) {
	case MODE_FOOT:
	case MODE_FOOT_2:
	case MODE_WADE:
	case MODE_CLING:
		if (entity->extra_set_played == 1 || (entity->last_animation_set & 0xFFFF) == 4)
			player_special_animation_tick(entity);
		else
			switch (entity->animation) {
			case 0:	/* stands, or turns on the spot */
			case 23:
			case 24:
				last = entity->frame;
				entity->probe_reach = 0;
				player_standing = 1;
				if (player_turning) {
					int angle;

					if (entity->animation == 23) {
						animation_step(entity, 23, 128, 64);
						if (entity->companion) {
							animation_marker_play(0, last, entity->frame, 595, entity, STEP_LEFT);
							animation_marker_play(0, last, entity->frame, 599, entity, STEP_RIGHT);
						} else {
							animation_marker_play(0, last, entity->frame, 91, entity, STEP_RIGHT);
							animation_marker_play(1, last, entity->frame, 94, entity, STEP_LEFT);
							animation_marker_play(0, last, entity->frame, 98, entity, STEP_RIGHT);
							animation_marker_play(1, last, entity->frame, 101, entity, STEP_LEFT);
						}
					}
					if (entity->animation == 24) {
						animation_step(entity, 24, 128, 64);
						if (entity->companion) {
							animation_marker_play(0, last, entity->frame, 612, entity, STEP_LEFT);
							animation_marker_play(0, last, entity->frame, 616, entity, STEP_RIGHT);
						} else {
							animation_marker_play(0, last, entity->frame, 187, entity, STEP_RIGHT);
							animation_marker_play(1, last, entity->frame, 190, entity, STEP_LEFT);
							animation_marker_play(0, last, entity->frame, 195, entity, STEP_RIGHT);
							animation_marker_play(1, last, entity->frame, 198, entity, STEP_LEFT);
						}
					}
					angle = angle_difference(aim_base_heading, entity->rotation.vy, 4096);
					if (entity->animation_state == ANIMATION_ENDED || ABS(angle) < 113) {
						FOOTSTEP(STEP_LEFT)
						player_clip_home();
						player_turning = 0;
					}
					if (angle < -512)
						entity->rotation.vy = (aim_base_heading + 512) & 4095;
					if (angle > 512)
						entity->rotation.vy = (aim_base_heading - 512) & 4095;
				} else {
					animation_step(entity, 0, 128, 42);
					if (entity->animation_state == ANIMATION_ENDED && !entity->companion && MainGameData->camera->as.camera.view != VIEW_EYES
					    && player_idle_ticks++ > 60 && !MainGameData->player_locked && cd_queue_empty(0, 0, 0)) {
						int loaded;

						player_animation_set_request(11, idle_animation_number);
						loaded = player_animation_set_change(entity, 11, idle_animation_number);
						if (loaded) {
							if (loaded == 1)
								animation_blend_again(entity, idle_animation_number);
							player_idle_ticks = 0;
							idle_animation_number = rand() % 9;
						}
					}
				}
				if (entity->animation_state == ANIMATION_RUNS)
					entity->as.player.jump_speed = 0;
				if ((entity->contact_flags & TOUCH_WALLS) == TOUCH_WALL_AHEAD && entity->frame_step > 0 && !player_low_ceiling) {
					LevelFace *wall = touched_face_get(entity, TOUCHED_WALL);

					touched_face_get(entity, TOUCHED_FLOOR);
					if (wall->normal_y > 2800 || sliding_floor_normal.vy < 2800)
						wall = 0;
					if (MainGameData->mode == MODE_WADE) {
						VECTOR start = {0, 0, 0, 0}, ray = {0, 400, 0, 0};
						LevelFace *face;

						probe_ray_set(entity->rotation.vx, entity->rotation.vy, entity->rotation.vz, entity->ray_radius - 120,
							      &start);
						start.vx = entity->position.vx + start.vx;
						start.vy = entity->surface_height - 300;
						start.vz = entity->position.vz + start.vz;
						face = (LevelFace *)level_ray_test(&start, &ray, RAY_FLOOR, 0);	/* still its number */
						if (face) {
							face = cell_face_find(LastLevel, hit_cell_x, hit_cell_z, (int)face);
							if (face->normal_y < 2900)
								face = 0;
						}
						if (face) {
							int top, above;

							entity->rotation.vx = 0;
							top = (face->y0 + face->y1 + face->y2) / 3;
							above = level_under_player->offset.vy - 750;
							entity->position.vy = top - above;
							entity->frame_step = 256;
							entity->probe_reach = 256;
							entity->as.player.jump_speed = 0;
							entity->velocity.vx = entity->velocity.vy = entity->velocity.vz = 0;
							MainGameData->mode = MODE_CLING;
							ambient_line_play();
						} else if (wall)
							player_clip_set(9);
					} else if (wall)
						player_clip_set(9);
				} else if (entity->frame_step > 0) {
					if (MainGameData->mode == MODE_WADE)
						player_clip_set(30);
					else if (player_walking)
						player_clip_set(3);
					else
						player_clip_set(4);
				}
				if (entity->frame_step < 0)
					player_clip_set(MainGameData->left_y < -115 ? 6 : 31);
				break;

			case 7:	/* uses a face */
				entity->probe_reach = 0;
				animation_step(entity, 7, 128, 64);
				if (used_face) {
					LevelFace *face = cell_face_find(used_level, used_cell_x, used_cell_z, used_face);
					int reached;

					turn = angle_difference(aim_base_heading & 4095, (heading_of_face(face) + 2048) & 4095, 4096);
					aim_base_heading = (aim_base_heading - turn / 4) & 4095;
					if (entity->companion)
						reached = entity->animation_state == ANIMATION_ENDED;
					else
						reached = entity->frame == (entity_animation_first_frame(entity, 7) + 5) << 8;
					if (reached)
						tagged_face_scripts_call(entity, face);
				}
				if (entity->animation_state == ANIMATION_ENDED)
					player_clip_home();
				break;

			case 9:	/* climbs a wall */
				last = entity->frame;
				if (entity->animation_state == ANIMATION_NEW)
					climb_heading = (heading_of_face(touched_face_get(entity, TOUCHED_WALL)) + 2048) & 4095;
				if (entity->wall_face || entity->animation_state == ANIMATION_NEW)
					climb_ticks = 6;
				else
					climb_ticks--;
				if (entity->wall_face) {
					entity->probe_reach = entity->frame_step / 5;
					aim_base_heading -= angle_difference(aim_base_heading & 4095, climb_heading, 4096) / 4;
					if (entity->animation_state == ANIMATION_ENDED)
						tagged_face_scripts_call(entity, touched_face_get(entity, TOUCHED_WALL));
				} else if (climb_ticks > 3)
					entity->probe_reach = entity->frame_step / 5;
				else
					entity->probe_reach /= 2;
				animation_step(entity, 9, 128, 64);
				if (MainGameData->frames & 1 && entity->wall_face && !entity->wall_entity) {
					entity->position.vx = entity->safe_position.vx;
					entity->position.vy = entity->safe_position.vy;
					entity->position.vz = entity->safe_position.vz;
				}
				if (entity->animation_state == ANIMATION_RUNS && (entity->frame_step <= 0 || climb_ticks == 0))
					player_clip_home();
				animation_marker_play(1, last, entity->frame, 383, entity, STEP_LEFT);
				animation_marker_play(0, last, entity->frame, 393, entity, STEP_RIGHT);
				break;

			case 8:	/* hits */
				last = entity->frame;
				entity->split_joint = 0;
				animation_step(entity, 8, 256, 64);
				animation_marker_play(1, last, entity->frame, 215, (PlayerEntity *)AMFX, 53);
				animation_marker_play(0, last, entity->frame, 222, (PlayerEntity *)AMFX, 53);
				if (entity->animation_state == ANIMATION_ENDED)
					player_clip_home();
				break;

			case 3:	/* starts to walk */
				entity->probe_reach = entity->frame_step / 10;
				last = entity->frame;
				animation_step(entity, 3, 128, 128);
				if (entity->frame_step <= 0 || entity->wall_face)
					player_clip_home();
				animation_marker_play(1, last, entity->frame, 913, entity, STEP_LEFT);
				if (entity->animation_state == ANIMATION_ENDED)
					player_clip_set_at_once(11);
				break;

			case 4:	/* starts to run */
				entity->probe_reach = entity->frame_step / 5;
				last = entity->frame;
				animation_step(entity, 4, 128, 128);
				if (entity->frame_step <= 0 || entity->wall_face)
					player_clip_home();
				animation_marker_play(1, last, entity->frame, 920, entity, STEP_LEFT);
				if (entity->animation_state == ANIMATION_ENDED)
					player_clip_set_at_once(16);
				break;

			case 5:	/* is squashed */
				entity->scale.vy /= 2;
				entity->position = entity->safe_position;
				entity->probe_reach = 0;
				entity->frame_step = 0;
				animation_step_round(entity, 5, 128, 42);
				if (entity->as.player.animation_frames++ > 30)
					player_death_show(DEATH_SQUASHED);
				break;

			case 31:	/* steps back */
				if (both_pads[0].buttons & PADLdown && !(last_joypad_buttons[0].buttons & PADLdown))
					player_clip_set(6);
				if (entity->frame >> 8 >= entity_animation_first_frame(entity, 31) + 6 && entity->frame_step >= 0) {
					player_clip_home();
					entity->probe_reach = 0;
				}
				last = entity->frame;
				entity->probe_reach = -18;
				if (animation_step(entity, 31, 256, 256) == ANIMATION_ENDED) {
					player_clip_home();
					entity->probe_reach = 0;
				}
				player_slow_down();
				if (entity->bound_y - entity->position.vy > 200) {
					player_clip_set(21);
					player_ground_step = 8192;
					entity->velocity.vx = entity->velocity.vz = 0;
					entity->probe_reach = 0;
					entity->frame_step = 0;
				}
				animation_marker_play(1, last, entity->frame, entity_animation_first_frame(entity, 31) + 10, entity, STEP_LEFT);
				animation_marker_play(1, last, entity->frame, entity_animation_first_frame(entity, 31) + 13, entity, STEP_RIGHT);
				break;

			case 6:	/* jumps back */
				last = entity->frame;
				player_jumping = 1;
				if (entity->companion) {
					if (animation_step(entity, 31, 256, 256) == ANIMATION_ENDED) {
						player_clip_home();
						entity->probe_reach = 0;
					} else
						entity->probe_reach = -51;
				} else if (animation_step(entity, 6, 256, 256) == ANIMATION_ENDED && entity->frame_step >= 0)
					player_clip_home();
				animation_marker_play(1, last, entity->frame, entity_animation_first_frame(entity, 6) + 9, entity, STEP_LEFT);
				player_slow_down();
				if (entity->bound_y - entity->position.vy > 200) {
					player_clip_set(21);
					player_ground_step = 8192;
					entity->velocity.vx = entity->velocity.vz = 0;
					entity->probe_reach = 0;
					entity->frame_step = 0;
				}
				break;

			case 32:	/* gets off */
				if (animation_step(entity, 32, 256, 256) == ANIMATION_ENDED) {
					if (entity->contact_flags & TOUCH_GROUND)
						FOOTSTEP(STEP_LANDING)
					player_clip_home();
					if (entity->companion) {
						entity->companion = 0;
						entity->last_animation_set = 0;
					}
				}
				player_slow_down();
				if (entity->frame >> 8 >= entity_animation_first_frame(entity, 32) + 24 && !(entity->contact_flags & TOUCH_GROUND)) {
					player_clip_set(21);
					if (entity->companion) {
						entity->companion = 0;
						entity->last_animation_set = 0;
					}
				}
				break;

			case 20:	/* jumps */
				if (entity->as.player.animation_frames < 5)
					entity->velocity.vy = entity->as.player.jump_speed;
				else if (entity->vehicle && player_jump_again && !entity->companion && entity->vehicle->as.vehicle.fuel > 0) {
					MainGameData->mode = MODE_RIDE;
					break;
				}
				entity->as.player.animation_frames++;
				player_jumping = 1;
				entity->probe_reach = entity->frame_step / 4;
				if (animation_step_round(entity, 20, 256, 256) == ANIMATION_ENDED || (entity->as.player.animation_frames > 5 && entity->contact_flags & TOUCH_GROUND)) {
					player_clip_set_at_once(21);
					entity->as.player.animation_frames = 0;
				}
				break;

			case 21:	/* falls */
				if (entity->vehicle && !entity->companion && entity->vehicle->as.vehicle.fuel > 0) {
					int fallen = entity->position.vy - player_fall_start_y;

					if ((MainGameData->level_over ? fallen > 10000000 : fallen > 6000) || player_jump_again) {
						MainGameData->mode = MODE_RIDE;
						break;
					}
				}
				player_jumping = 1;
				entity->probe_reach = entity->frame_step / 4;
				last = entity->frame;
				animation_step(entity, 21, 256, 128);
				if (++entity->as.player.animation_frames != 1 && entity->contact_flags & TOUCH_GROUND) {
					if (entity->velocity.vy > 0) {
						if (!player_low_ceiling) {
							FOOTSTEP(STEP_LANDING)
							if (entity->frame_step > 0) {
								player_clip_set(player_walking ? 11 : 16);
								entity->as.player.jump_speed = 0;
								entity->as.player.animation_frames = 0;
							} else
								player_clip_set_at_once(22);
						}
					} else
						entity->velocity.vy = -entity->velocity.vy;
					if (!player_held_animation && !MainGameData->fall_forgiven) {
						int fallen = entity->position.vy - player_fall_start_y;

						if (MainGameData->level_over ? fallen > 10000000 : fallen > 6000) {
							sound_play(BL01, 39, -2, -2);
							player_held_animation_start(0, 10);
						}
					}
				}
				if (!player_held_animation && !MainGameData->fall_forgiven) {
					int fallen = entity->position.vy - player_fall_start_y;

					if (MainGameData->level_over ? fallen > 100011000 : fallen > 7000)
						player_held_animation_start(0, 25);
				} else
					player_fall_start_y = entity->position.vy;
				MainGameData->fall_forgiven = 0;
				animation_marker_play(1, last, entity->frame, 141, entity, STEP_LANDING);
				break;

			case 22:	/* lands */
				entity->probe_reach = 0;
				player_ground_step = entity->frame_step;
				if (animation_step_round(entity, 22, 256, 256) == ANIMATION_ENDED || entity->frame_step > 0) {
					if (entity->frame_step > 0) {
						if (player_walking)
							player_clip_set(11);
						else
							player_clip_set(16);
					} else
						player_clip_home();
					entity->velocity.vy = 1;
					entity->as.player.jump_speed = 0;
					entity->as.player.animation_frames = 0;
				}
				if (entity->frame > entity_animation_first_frame(entity, 22) + 5)
					entity->as.player.jump_speed = 0;
				break;

			case 17:	/* jumps while moving */
				if (entity->as.player.animation_frames < 5)
					entity->velocity.vy = entity->as.player.jump_speed;
				else if (entity->vehicle && player_jump_again && !entity->companion && entity->vehicle->as.vehicle.fuel > 0) {
					MainGameData->mode = MODE_RIDE;
					break;
				}
				player_jumping = 1;
				entity->probe_reach = entity->frame_step / 4;
				entity->as.player.animation_frames++;
				if (animation_step_round(entity, 17, 256, 128) == ANIMATION_ENDED) {
					player_clip_set(18);
					entity->as.player.animation_frames = 0;
				}
				break;

			case 18:	/* falls while moving */
				if (entity->vehicle && !entity->companion && entity->vehicle->as.vehicle.fuel > 0) {
					int fallen = entity->position.vy - player_fall_start_y;

					if ((MainGameData->level_over ? fallen > 10000000 : fallen > 6000) || player_jump_again) {
						MainGameData->mode = MODE_RIDE;
						break;
					}
				}
				player_jumping = 1;
				entity->probe_reach = entity->frame_step / 4;
				animation_step_round(entity, 18, 256, 128);
				if (entity->as.player.animation_frames++ >= 0 && entity->contact_flags & TOUCH_GROUND) {
					if (entity->velocity.vy > 0) {
						FOOTSTEP(STEP_LANDING)
						if (entity->frame_step > 0) {
							player_clip_set_at_once(player_walking ? 11 : 16);
							entity->as.player.jump_speed = 0;
							entity->as.player.animation_frames = 0;
						} else
							player_clip_set(19);
					} else
						entity->velocity.vy = -entity->velocity.vy;
					if (!player_held_animation && !MainGameData->fall_forgiven) {
						int fallen = entity->position.vy - player_fall_start_y;

						if (MainGameData->level_over ? fallen > 10000000 : fallen > 6000) {
							sound_play(BL01, 39, -2, -2);
							player_held_animation_start(0, 10);
						}
					} else
						player_fall_start_y = entity->position.vy;
					MainGameData->fall_forgiven = 0;
				}
				if (!player_held_animation && !MainGameData->fall_forgiven) {
					int fallen = entity->position.vy - player_fall_start_y;

					if (MainGameData->level_over ? fallen > 100011000 : fallen > 7000)
						player_held_animation_start(0, 25);
				} else
					player_fall_start_y = entity->position.vy;
				MainGameData->fall_forgiven = 0;
				break;

			case 19:	/* lands while moving */
				entity->probe_reach = 0;
				player_ground_step = entity->frame_step;
				if (animation_step_round(entity, 19, 256, 128) == ANIMATION_ENDED || entity->frame_step > 0) {
					if (entity->frame_step > 0) {
						if (player_walking)
							player_clip_set(11);
						else
							player_clip_set(16);
					} else
						player_clip_home();
					entity->velocity.vy = 1;
					entity->as.player.jump_speed = 0;
					entity->as.player.animation_frames = 0;
				}
				if (entity->frame > entity_animation_first_frame(entity, 19) + 5)
					entity->as.player.jump_speed = 0;
				break;

			case 14:	/* on the companion: stops at an edge */
				entity->probe_reach = entity->frame_step / 10;
				if (animation_step_round(entity, 14, 128, 256) == ANIMATION_ENDED)
					player_clip_home();
				player_turning = 0;
				break;

			case 15: {	/* dies */
				int rate = entity->companion ? 25 : 256;

				entity->probe_reach = entity->frame_step / 10;
				MainGameData->player_locked = 1;
				last = entity->frame;
				if (animation_step_round(entity, 15, 128, rate) == ANIMATION_ENDED) {
					if (entity->contact_flags & TOUCH_GROUND) {
						player_held_animation = 0;
						player_held_animation_start(0, 10);
					} else {
						MainGameData->camera->as.camera.view = VIEW_STAYS;
						camera_mode_set(-150, 0, -1500, 0, -1500);
					}
				}
				if (entity->as.player.animation_frames++ >= 30)
					player_death_show(DEATH_PLAIN);
				animation_marker_play(1, last, entity->frame, 277, entity, STEP_LEFT);
				player_turning = 0;
				break;
			}

			case 10: {	/* lies dead */
				int rate = entity->companion ? 25 : 256;

				entity->as.player.animation_frames++;
				if (entity->animation_state == ANIMATION_NEW)
					FOOTSTEP(STEP_FALL)
				MainGameData->player_locked = 1;
				entity->frame_step = 0;
				entity->probe_reach = 0;
				entity->velocity.vy = 0;
				MainGameData->camera->as.camera.view = VIEW_STAYS;
				camera_mode_set(-150, 0, -1500, 0, -1500);
				if (animation_step_round(entity, 10, 128, rate) == ANIMATION_ENDED && entity->as.player.animation_frames < 30)
					player_death_show(DEATH_FALL);
				if (entity->as.player.animation_frames >= 30)
					player_death_show(DEATH_PLAIN);
				player_turning = 0;
				break;
			}

			case 25:	/* falls to death */
				entity->velocity.vy = 200;
				player_airborne = 1;
				MainGameData->camera->as.camera.view = VIEW_STAYS;
				camera_mode_set(-150, 0, -1500, 0, -1500);
				if (entity->animation_state == ANIMATION_NEW)
					dialogue_voice_play();
				if (animation_step(entity, 25, 256, 64) == ANIMATION_ENDED)
					player_death_show(DEATH_FALL);
				if (entity->contact_flags & TOUCH_GROUND && !player_low_ceiling) {
					if (voice_playing)
						xa_stop();
					sound_play(BL01, 39, -2, -2);
					player_held_animation = 0;
					player_held_animation_start(0, 10);
				}
				if (entity->as.player.animation_frames++ >= 30)
					player_death_show(DEATH_PLAIN);
				break;

			case 30: {	/* wades */
				short waist;

				entity->probe_reach = entity->frame_step / 10;
				animation_step(entity, 30, entity->frame_step, 85);
				if (entity->animation_state == ANIMATION_RUNS)
					entity->as.player.jump_speed = 0;
				if (entity->frame_step <= 0 || entity->wall_face)
					player_clip_home();
				waist = entity->height / 3;
				if (entity->position.vy - waist <= entity->surface_height)
					MainGameData->mode = MODE_FOOT;
				break;
			}

			case 26:	/* a step to the left */
				entity->probe_reach = 0;
				if (animation_step(entity, 26, 256, 128) == ANIMATION_ENDED) {
					FOOTSTEP(STEP_LEFT)
					player_clip_home();
				}
				player_slow_down();
				player_safe_place_return(entity);
				break;

			case 27:	/* to the right */
				entity->probe_reach = 0;
				if (animation_step(entity, 27, 256, 128) == ANIMATION_ENDED) {
					FOOTSTEP(STEP_RIGHT)
					player_clip_home();
				}
				player_slow_down();
				player_safe_place_return(entity);
				break;

			case 28:	/* faster to the left */
				entity->probe_reach = 0;
				if (animation_step(entity, 28, 256, 128) == ANIMATION_ENDED) {
					FOOTSTEP(STEP_LEFT)
					player_clip_home();
				}
				player_slow_down();
				player_safe_place_return(entity);
				break;

			case 29:	/* and to the right */
				entity->probe_reach = 0;
				if (animation_step(entity, 29, 256, 128) == ANIMATION_ENDED) {
					FOOTSTEP(STEP_RIGHT)
					player_clip_home();
				}
				player_slow_down();
				player_safe_place_return(entity);
				break;

			case 2:	/* stops at an edge */
				entity->probe_reach = entity->frame_step;
				if (animation_step(entity, 2, 256, 64) == ANIMATION_ENDED) {
					player_clip_home();
					player_was_on_ground = 0;
				}
				if (entity->frame_step < 0 || entity->wall_face)
					player_clip_home();
				break;

			case 16:	/* runs */
				entity->probe_reach = entity->frame_step / 5;
				last = entity->frame;
				animation_step(entity, 16, entity->frame_step, 85);
				if (entity->animation_state == ANIMATION_RUNS)
					entity->as.player.jump_speed = 0;
				if (entity->companion) {
					animation_marker_play(1, last, entity->frame, 507, entity, STEP_LEFT);
					animation_marker_play(0, last, entity->frame, 493, entity, STEP_RIGHT);
				} else {
					animation_marker_play(1, last, entity->frame, 18, entity, STEP_LEFT);
					animation_marker_play(0, last, entity->frame, 30, entity, STEP_RIGHT);
				}
				if (entity->frame_step <= 0 || entity->wall_face)
					player_clip_home();
				if (player_walking)
					player_clip_set(11);
				if (entity->surface_height < entity->position.vy - 266) {
					MainGameData->mode = MODE_WADE;
					player_clip_set(30);
				}
				break;

			case 11:	/* walks */
				entity->probe_reach = entity->frame_step / 10;
				last = entity->frame;
				animation_step(entity, 11, entity->frame_step / 2, 85);
				if (entity->animation_state == ANIMATION_RUNS)
					entity->as.player.jump_speed = 0;
				if (entity->companion) {
					animation_marker_play(0, last, entity->frame, 472, entity, STEP_RIGHT);
					animation_marker_play(1, last, entity->frame, 478, entity, STEP_LEFT);
				} else {
					animation_marker_play(1, last, entity->frame, 1, entity, STEP_LEFT);
					animation_marker_play(0, last, entity->frame, 9, entity, STEP_RIGHT);
				}
				if (entity->frame_step <= 0 || entity->wall_face)
					player_clip_home();
				if (!player_walking)
					player_clip_set(16);
				break;

			case 34:	/* climbs up */
				last = entity->frame;
				entity->velocity.vy = 0;
				entity->probe_reach = 5;
				if (animation_step_round(entity, 34, 128, 85) == ANIMATION_ENDED) {
					last_game_mode = MODE_FOOT;
					MainGameData->mode = MODE_FOOT;
					player_clip_set_at_once(0);
				}
				animation_marker_play(0, last, entity->frame, 234, entity, STEP_LEFT);
				animation_marker_play(1, last, entity->frame, 240, entity, STEP_RIGHT);
				break;

			case 33: {	/* hangs on an edge */
				int fallen;

				player_jumping = 1;
				entity->velocity.vy = 0;
				animation_step(entity, 33, 128, 64);
				fallen = entity->position.vy - player_fall_start_y;
				if (MainGameData->level_over ? fallen > 10000000 : fallen > 6000)
					player_held_animation_start(0, 25);
				player_falling_ticks = 100;
				player_ground_heading = aim_base_heading;
				player_ground_step = entity->frame_step;
				player_fall_start_y = entity->position.vy;
				break;
			}

			case 35:	/* to the left along it */
				player_jumping = 1;
				entity->velocity.vy = 0;
				if (animation_step_round(entity, 35, 128, 128) == ANIMATION_ENDED)
					player_clip_set(33);
				break;

			case 36:	/* and to the right */
				player_jumping = 1;
				entity->velocity.vy = 0;
				if (animation_step_round(entity, 36, 128, 128) == ANIMATION_ENDED)
					player_clip_set(33);
				break;
			}
		if (MainGameData->mode == MODE_CLING)
			player_hazard_tick(entity, 0, 25);
		else
			player_hazard_tick(entity, 0, 15);
		break;

	case MODE_SWIM:
		if (entity->animation == 13 || entity->animation == 14)
			ticks_under_water = 0;
		if (MainGameData->camera->as.camera.view == VIEW_EYES)
			ticks_under_water = 61;
		if ((entity->rotation.vx > 113 && entity->rotation.vx < 2958)
		    || (entity->animation != 9 && entity->animation != 0 && entity->animation != 13 && entity->animation != 14
			&& ticks_under_water > 60))
			camera_mode_set(1024, 0, -200, 100, -1500);
		else
			camera_mode_set((-300 - entity->rotation.vx) & 4095, 0, -300, 100, -2000);
		camera_speeds_set(1024, 1024, 1024, 256);
		entity->body_joint = 0;
		switch (entity->animation) {
		case 0: {	/* floats at the surface */
			int level = entity->surface_height + (short)(entity->height / 3) * 2;
			VECTOR place = {entity->position.vx, entity->surface_height, entity->position.vz};

			if (player_last_animation && entity->velocity.vy < 76) {
				entity->velocity.vy = 0;
				entity->position.vy = level;
			}
			entity->probe_reach = entity->frame_step / 10;
			entity->body_joint = 15;
			if (player_last_animation != entity->animation)
				gp_spawn_named(entity, "ripples", "OBJ", 0);
			animation_step(entity, 0, 128, 32);
			if (entity->rotation.vx > 1820 && entity->rotation.vx < 2503) {
				entity->velocity.vy += 8;
				player_clip_set(2);
			}
			if (entity->surface_height + entity->height < entity->position.vy) {
				player_clip_set(8);
				entity->frame_step += 256;
			}
			if (entity->position.vy + 15 < level)
				MainGameData->mode = MODE_FOOT;
			break;
		}

		case 7:	/* stays where it is under water */
			entity->probe_reach = entity->frame_step / 10;
			animation_step(entity, 7, 128, 32);
			if (entity->frame_step > 0)
				player_clip_set(1);
			if (entity->surface_height >= entity->position.vy - entity->height / 2) {
				entity->frame_step = 0;
				player_clip_set(0);
			}
			break;

		case 11:
			entity->frame_step = 0;
			entity->probe_reach = 0;
			animation_step(entity, 11, 128, 32);
			break;

		case 9:
			entity->probe_reach = entity->frame_step / 10;
			animation_step(entity, 9, 128, 32);
			break;

		case 1:	/* swims */
			entity->probe_reach = entity->frame_step / 10;
			last = entity->frame;
			if (animation_step(entity, 1, 128, 42) == ANIMATION_ENDED && player_walking)
				player_clip_set(8);
			if (entity->frame_step <= 0)
				player_clip_set(7);
			if (entity->rotation.vx > 796 && entity->rotation.vx < 2616)
				player_clip_set(2);
			if (entity->surface_height >= entity->position.vy - entity->height / 2) {
				entity->frame_step = 0;
				player_clip_set(0);
			}
			animation_marker_play(1, last, entity->frame, 515, (PlayerEntity *)AMFX, 40);
			animation_marker_play(1, last, entity->frame, 509, (PlayerEntity *)AMFX, 40);
			animation_marker_play(1, last, entity->frame, 520, (PlayerEntity *)AMFX, 40);
			break;

		case 2:	/* straight down */
			entity->probe_reach = entity->frame_step / 10;
			last = entity->frame;
			animation_step(entity, 2, 128, 42);
			if (entity->frame_step <= 0)
				player_clip_set(7);
			if (entity->rotation.vx < 796 || entity->rotation.vx > 2616)
				player_clip_set(1);
			if (entity->surface_height >= entity->position.vy - entity->height / 2) {
				entity->frame_step = 0;
				player_clip_set(0);
			}
			animation_marker_play(1, last, entity->frame, 491, (PlayerEntity *)AMFX, 41);
			break;

		case 8:	/* slowly */
			entity->probe_reach = entity->frame_step / 10;
			animation_step(entity, 8, entity->frame_step + 20, 32);
			if (entity->frame_step <= 0)
				player_clip_set(7);
			if (entity->rotation.vx > 796 && entity->rotation.vx < 2616)
				player_clip_set(2);
			else if (!player_walking)
				player_clip_set(1);
			if (entity->surface_height >= entity->position.vy - entity->height / 2) {
				entity->frame_step = 0;
				player_clip_set(0);
			}
			break;

		case 5:	/* turns round */
			aim_base_heading = (aim_base_heading - 93) & 4095;
			entity->probe_reach = entity->frame_step / 5;
			last = entity->frame;
			if (animation_step(entity, 5, 128, 128) == ANIMATION_ENDED)
				player_clip_set(7);
			animation_marker_play(1, last, entity->frame, 531, (PlayerEntity *)AMFX, 41);
			break;

		case 3:
			entity->probe_reach = entity->frame_step / 10;
			if (animation_step_round(entity, 3, 128, 256) == ANIMATION_ENDED)
				player_clip_set(7);
			player_turning = 0;
			break;

		case 4:	/* dies */
			if (animation_step_round(entity, 4, 128, 256) == ANIMATION_ENDED)
				player_death_show(DEATH_IN_WATER);
			player_turning = 0;
			break;

		case 10:	/* uses a face */
			entity->probe_reach = 0;
			animation_step(entity, 10, 128, 64);
			if (entity->frame == (entity_animation_first_frame(entity, 10) + 9) << 8 && used_face)
				tagged_face_scripts_call(entity, cell_face_find(used_level, used_cell_x, used_cell_z,
										 used_face));
			if (entity->animation_state == ANIMATION_ENDED)
				player_clip_set(7);
			break;

		case 12:	/* hits */
			last = entity->frame;
			animation_step(entity, 12, 256, 64);
			animation_marker_play(1, last, entity->frame, 233, (PlayerEntity *)AMFX, 53);
			animation_marker_play(0, last, entity->frame, 238, (PlayerEntity *)AMFX, 53);
			if (entity->animation_state == ANIMATION_ENDED) {
				if (entity->surface_height + 800 > entity->position.vy)
					player_clip_set(0);
				else
					player_clip_set(7);
			}
			break;

		case 13:	/* a stroke to the left at the surface */
			entity->velocity.vx = entity->velocity.vy = entity->velocity.vz = 0;
			entity->probe_reach = 0;
			entity->gravity = 0;
			probe_ray_set(0, (entity->rotation.vy - 1024) & 4095, entity->rotation.vz, side_velocity, &entity->velocity);
			side_velocity = (side_velocity - 40) * 3800 / 4096 + 40;
			if (animation_step(entity, 13, 128, 64) == ANIMATION_ENDED || entity->surface_height + 400 > entity->position.vy)
				player_clip_set(0);
			break;

		case 14:	/* to the right */
			entity->velocity.vx = entity->velocity.vy = entity->velocity.vz = 0;
			entity->probe_reach = 0;
			entity->gravity = 0;
			probe_ray_set(0, (entity->rotation.vy - 1024) & 4095, entity->rotation.vz, side_velocity, &entity->velocity);
			side_velocity = -40 - (-side_velocity - 40) * 3800 / 4096;
			if (animation_step(entity, 14, 128, 64) == ANIMATION_ENDED || entity->surface_height + 400 > entity->position.vy)
				player_clip_set(0);
			break;

		case 16:	/* the same under water: to the left */
			entity->velocity.vx = entity->velocity.vy = entity->velocity.vz = 0;
			entity->probe_reach = 0;
			entity->gravity = 0;
			probe_ray_set(0, (entity->rotation.vy - 1024) & 4095, entity->rotation.vz, side_velocity, &entity->velocity);
			side_velocity = (side_velocity - 40) * 3800 / 4096 + 40;
			if (animation_step(entity, 16, 128, 64) == ANIMATION_ENDED || entity->surface_height + 400 > entity->position.vy)
				player_clip_set(7);
			break;

		case 17:	/* to the right */
			entity->velocity.vx = entity->velocity.vy = entity->velocity.vz = 0;
			entity->probe_reach = 0;
			entity->gravity = 0;
			probe_ray_set(0, (entity->rotation.vy - 1024) & 4095, entity->rotation.vz, side_velocity, &entity->velocity);
			side_velocity = -40 - (-side_velocity - 40) * 3800 / 4096;
			if (animation_step(entity, 17, 128, 64) == ANIMATION_ENDED || entity->surface_height + 400 > entity->position.vy)
				player_clip_set(7);
			break;
		}
		player_hazard_tick(entity, 3, 4);
		break;

	case MODE_RIDE:
		if (entity->extra_set_played == 1 || (entity->last_animation_set & 0xFFFF) == 4)
			player_special_animation_tick(entity);
		else if (entity->animation == 15) {
			if (entity->animation_state == ANIMATION_NEW) {
				VECTOR place = entity->position;

				entity->hidden = 1;
				place.vy -= 200;
				emitter_colour_set(sprite_spawn(8, &place, 12, 0), 50, 50, 150);
				place.vy -= 200;
				emitter_colour_set(sprite_spawn(8, &place, 12, 0), 150, 50, 50);
				sprite_spawn(2, &place, 16, 0);
				sprite_effect_rescale(effect_spawn(28, &place, 0), 90);
			}
			if (animation_step_round(entity, 15, 128, 32) == ANIMATION_ENDED)
				player_death_show(DEATH_PLAIN);
			player_turning = 0;
		} else
			animation_step(entity, entity->animation, 128, 32);
		player_hazard_tick(entity, 2, 15);
		break;
	}

	if (entity->contact_flags & TOUCH_GROUND) {
		player_falling_ticks = 0;
		player_ground_heading = aim_base_heading;
		player_ground_step = entity->frame_step;
		player_fall_start_y = entity->position.vy;
	}
	if (MainGameData->mode == MODE_CLING) {
		entity->body_joint = 0;
		entity->aim_joint = 0;
	}
	/* from the eyes the head follows the view, otherwise the way the player aims */
	if (MainGameData->camera->as.camera.view == VIEW_EYES) {
		int pitch, heading;

		pitch = angle_difference(CameraFollowAngles.vx, entity->rotation.vx, 4096);
		heading = angle_difference(CameraFollowAngles.vy, entity->rotation.vy, 4096);
		number_clamp(&pitch, -910, 910);
		number_clamp(&heading, -910, 910);
		entity->body_turn.vx += angle_difference((pitch + 300) & 4095, entity->body_turn.vx, 4096) / 4;
		entity->body_turn.vy += angle_difference(-heading & 4095, entity->body_turn.vy, 4096) / 2;
		entity->body_turn.vz += angle_difference(0, entity->body_turn.vz, 4096) / 4;
		entity->aim_turn_y += angle_difference((entity->rotation.vy - entity->body_turn.vy - CameraFollowAngles.vy) & 4095, entity->aim_turn_y, 4096) / 5;
	} else {
		entity->body_turn.vx += angle_difference(0, entity->body_turn.vx, 4096) / 4;
		entity->body_turn.vy += angle_difference((entity->rotation.vy - player_body_turn) & 4095, entity->body_turn.vy, 4096) / 2;
		entity->body_turn.vz += angle_difference(0, entity->body_turn.vz, 4096) / 4;
		entity->aim_turn_y += angle_difference((entity->rotation.vy - entity->body_turn.vy - aim_base_heading) & 4095, entity->aim_turn_y, 4096) / 5;
	}
	entity->body_turn.vx &= 4095;
	entity->body_turn.vy &= 4095;
	entity->body_turn.vz &= 4095;
	entity->aim_turn_y &= 4095;
	return 0;
}

static int surface_height_kept;	/* the water's surface before the player died; the death raises it to the player */
static int player_unused_static_1;	/* nothing uses these three */
static int player_unused_static_2;
static int player_unused_static_3;

int player_hurt_frame = 0;
int player_contact_frame = 0;

/* Plays the player's animations of the sets that hold it in place: the idle ones (set 11, with the sounds of the steps they take),
   the deaths (13; behind the last frame the level starts again) and those of 4 and 10. */
int player_special_animation_tick(PlayerEntity *entity)
{
	VECTOR place;	/* nothing uses it */
	int last_state, last_time;

	switch (entity->animation_set & 0xFFFF) {
	case 11:
		last_state = entity->animation_state;
		last_time = entity->frame;
		player_standing = 1;
		animation_step_round(entity, entity->animation, 128, 64);
		if (entity->frame_step != 0 || both_pads[0].buttons != 0 || entity->animation_state == ANIMATION_ENDED
		    || MainGameData->camera->as.camera.view != VIEW_BEHIND || (last_state == ANIMATION_NEW && player_idle_ticks != 0) || last_state == ANIMATION_ENDED)
			player_first_set_start(0);
		player_safe_place_return(entity);
		if (player_idle_ticks == 0)
			player_idle_ticks = 1;
		switch (entity->animation) {
		case 1:
		case 3:
		case 4:
			break;
		case 2:
			animation_marker_play(0, last_time, entity->frame, 810, (PlayerEntity *)AMFX, 12);
			animation_marker_play(0, last_time, entity->frame, 814, (PlayerEntity *)AMFX, 12);
			animation_marker_play(0, last_time, entity->frame, 818, (PlayerEntity *)AMFX, 12);
			animation_marker_play(0, last_time, entity->frame, 822, (PlayerEntity *)AMFX, 12);
			break;
		case 5:
			animation_marker_play(0, last_time, entity->frame, 813, entity, STEP_LEFT);
			animation_marker_play(0, last_time, entity->frame, 847, entity, STEP_RIGHT);
			animation_marker_play(0, last_time, entity->frame, 850, entity, STEP_LEFT);
			break;
		case 6:
			animation_marker_play(0, last_time, entity->frame, 811, entity, STEP_RIGHT);
			animation_marker_play(0, last_time, entity->frame, 818, entity, STEP_RIGHT);
			animation_marker_play(0, last_time, entity->frame, 825, entity, STEP_RIGHT);
			animation_marker_play(0, last_time, entity->frame, 831, entity, STEP_RIGHT);
			animation_marker_play(0, last_time, entity->frame, 838, entity, STEP_RIGHT);
			animation_marker_play(0, last_time, entity->frame, 845, entity, STEP_RIGHT);
			animation_marker_play(0, last_time, entity->frame, 851, entity, STEP_RIGHT);
			break;
		case 7:
			animation_marker_play(0, last_time, entity->frame, 812, entity, STEP_LEFT);
			animation_marker_play(0, last_time, entity->frame, 818, entity, STEP_RIGHT);
			animation_marker_play(0, last_time, entity->frame, 824, entity, STEP_LEFT);
			animation_marker_play(0, last_time, entity->frame, 830, entity, STEP_RIGHT);
			animation_marker_play(0, last_time, entity->frame, 836, entity, STEP_LEFT);
			animation_marker_play(0, last_time, entity->frame, 842, entity, STEP_RIGHT);
			animation_marker_play(0, last_time, entity->frame, 848, entity, STEP_LEFT);
			animation_marker_play(0, last_time, entity->frame, 850, entity, STEP_RIGHT);
			break;
		case 8:
			animation_marker_play(0, last_time, entity->frame, 812, entity, STEP_RIGHT);
			animation_marker_play(0, last_time, entity->frame, 822, entity, STEP_RIGHT);
			animation_marker_play(0, last_time, entity->frame, 826, entity, STEP_RIGHT);
			break;
		}
		break;
	case 13:
		MainGameData->player_locked = 1;
		entity->probe_reach = 0;
		entity->frame_step = 0;
		entity->position.vy = entity->safe_position.vy;
		if (entity->animation != 0) {
			if (entity->surface_height != entity->position.vy)
				surface_height_kept = entity->surface_height;
			entity->surface_height = entity->position.vy;
		}
		aim_base_heading = entity->rotation.vy;
		if (entity->animation == 1)
			death_effect_emit(entity, 3);
		if (animation_step_round(entity, entity->animation, 128, 64) == ANIMATION_ENDED) {
			if (entity->animation != 2) {
				entity->scale.vy = 0;
				entity->hidden = 1;
			}
			entity->surface_height = surface_height_kept;
			player_death_show(DEATH_PLAIN);
		}
		break;
	case 4:
	case 10:
		entity->frame_step = 0;
		aim_base_heading = entity->rotation.vy;
		if (entity->animation_rate == 1)
			animation_step_round(entity, entity->animation, class_animation_rate(entity, entity->animation),
			              class_animation_flags(entity, entity->animation));
		else
			animation_step(entity, entity->animation, class_animation_rate(entity, entity->animation),
			          class_animation_flags(entity, entity->animation));
		break;
	default:
		animation_step_round(entity, entity->animation, 128, 64);
		break;
	}
	return 1;
}

/* Makes an entity the player, where the level begins; health it has is kept. */
void player_start(PlayerEntity *entity)
{
	int health = entity->health;

	entity->position.vz = PlayerStartPositionZ;
	entity->position.vx = PlayerStartPositionX;
	entity_class_apply(entity);
	if (health != 0)
		entity->health = health;
	rideHeightBefore = NO_PIT_FLOOR;
	no_fall_before = MainGameData->frames + 20;
	entity->gravity = 0;
	entity->contact_kind = KIND_PLAYER;
	entity->behaviour |= ACT_SWIM;
	MainGameData->unused_start_value = -1;
	MainGameData->unused_start_value_2 = 95;
	MainGameData->unused_start_value_3 = 1500;
	MainGameData->unused_start_value_2 = 45;
	MainGameData->unused_start_value_3 = 3800;
	MainGameData->unused_start_value_4 = 512;
	MainGameData->camera_return_on = 2;
	MainGameData->unused_start_value = 320;
	MainGameData->unused_start_value_2 = 120;
	MainGameData->unused_start_value_3 = 500;
	MainGameData->unused_start_value_4 = 500;
	entity->think = player_think;
	entity->think(entity);
	shadow_effect_spawn(entity);
	entity->shadow_enabled = 0;
}

/* What the player does when it touches an entity (`mode` 0: damage and falls, the scripts of the entity hear of it, a vehicle is
   mounted), and whether it passes through it (`mode` 1: the result).  Damage counts once in three frames. */
int player_contact_react(PlayerEntity *player, PlayerEntity *hit, int mode)
{
	int damage = 0;
	int vulnerable;

	if (MainGameData->frames < player_contact_frame)
		player_hurt_frame = 0;
	player_contact_frame = MainGameData->frames;
	vulnerable = MainGameData->level_over == 0 && !MainGameData->player_invulnerable && !MainGameData->player_locked
	             && player_hurt_frame < MainGameData->frames;
	switch (mode) {
	case 0:
		if (hit->dead)
			return 0;
		switch (hit->contact_kind) {
		case KIND_ENEMY_SHOT:
		case KIND_BLAST:
		case KIND_LIVE_TARGET:
			if (hit->contact_damage != 0 && player->contact_kind != KIND_SHOT) {
				if ((hit->weapon & 0xFF) == WEAPON_PISTOL || (hit->weapon & 0xFF) == WEAPON_LIGHTNING || (hit->weapon & 0xFF) == WEAPON_BOLT) {
					if (MainGameData->player_invulnerable) {
						gp_event_post(hit, EVENT_DEFLECTED, (int)player);
						gp_spawn_named(player, "ricoSnd", "OBJ", 0);
					}
					hit->as.shot.trail_length--;
				}
				if (!MainGameData->player_invulnerable && hit->contact_damage > 1) {
					hit_react(player, hit, vulnerable);
					damage = hit->contact_damage;
				}
				gp_event_post(hit, EVENT_HIT, (int)player);
				hit->velocity.vx = hit->velocity.vy = hit->velocity.vz = hit->probe_reach = 0;
				player->contact_flags |= TOUCH_HURT_NEXT | TOUCH_HURT;
			}
			break;
		case KIND_ENEMY:
			if (hit->contact_damage != 0 && player->contact_kind != KIND_SHOT) {
				player->contact_flags |= TOUCH_HURT;
				damage = hit->contact_damage;
			}
			break;
		case KIND_HARMFUL:
		case KIND_HEAVY:
		case KIND_TARGET:
			if (hit->contact_damage != 0) {
				player->contact_flags |= TOUCH_HURT_NEXT | TOUCH_HURT;
				damage = hit->contact_damage;
			}
			gp_event_post(hit, EVENT_HIT, (int)player);
			break;
		case KIND_TRIGGER:
		case KIND_BABE:
			if (!MainGameData->touch_events_off)
				gp_event_post(hit, EVENT_TOUCHED, (int)player);
			break;
		case KIND_MOUNT:
			if (hit->watched == 0 && player->companion == 0 && player->animation == 16 && player->last_animation_set == 0) {
				dialogue_command(68, MainGameData->player->rotation.vy);
				player_animation_set_request(1, 0);
				if (player_animation_set_change(player, 1, 0) == 1) {
					if (player->level != 0 && hit->death_flag != 0)
						player->level->flags[hit->death_flag] = 1;
					player->height = hit->height + 800;
					player->companion = hit;
					if (!MainGameData->touch_events_off)
						gp_event_post(hit, EVENT_TOUCHED, (int)player);
					sound_play(level_enemy_bank(), 38, -2, -2);
				}
			}
			break;
		case 0:
		case KIND_SHOT:
		case KIND_IGNORED:
			break;
		}
		if (damage != 0 && vulnerable) {
			player_hurt_frame = MainGameData->frames + 3;
			player->health -= damage;
		}
		break;
	case 1:
		switch (hit->contact_kind) {
		case KIND_ENEMY:
			if (hit->health != 0 && player->contact_damage == 0)
				return 1;
			return 0;
		case KIND_MOUNT:
			if (player->companion == hit || player->animation == 37 || player->animation == 32)
				return 0;
		case KIND_BABE:
		case KIND_HEAVY:
		case KIND_TARGET:
			return 1;
		case 0:
		case KIND_SHOT:
		case KIND_ENEMY_SHOT:
		case KIND_IGNORED:
		case KIND_TRIGGER:
		case KIND_HARMFUL:
		case KIND_BLAST:
		case KIND_LIVE_TARGET:
			break;
		}
		break;
	}
	return 0;
}

int cling_lost_frames = 0;
int free_position_x_unused = 0;
int free_position_z_unused = 0;
int cling_wall_frames = 0;

/* What the player does each frame (its think function).  It moves and touches things, with its own probes (probe_mask), unless it
   climbs up on an edge (animation 34), when it keeps the floor and what it hung on if they live.
   MODE_CLING, hanging on an edge, begins when a flat face (ridden_face_normal_vector.vy above 3000) of no forbidden kind of ground
   is in front of the player and nothing stands beside it, and it ends when that was gone for five frames in a row.
   Then its size for what it does (animations 8 and 12: the turning attacks are wider), the pads and the motion, the gun, and moving
   floors. */
void player_think(PlayerEntity *player)
{
	VECTOR unused = {0, 0, 0, 0};	/* nothing uses it */
	int faces[4];		/* by TOUCHED_FLOOR ... */
	PlayerEntity *entities[4];	/* one is set and nothing reads it */
	VECTOR start, ray, moved;
	int other_floor, wall_ground, ground, mode, side, hit, clings, keep, heading, away, floor_ground, no_cling;
	PlayerEntity *floor, *ridden;

	if (!(player->contact_flags & (TOUCH_WALL_LEFT | TOUCH_WALL_RIGHT))) {
		free_position_x_unused = player->position.vx;
		free_position_z_unused = player->position.vz;
	}
	other_floor = player->other_floor_face;
	faces[TOUCHED_FLOOR] = player->floor_face;
	faces[TOUCHED_WALL] = player->wall_face;
	faces[TOUCHED_RIDDEN] = player->ridden_face;
	entities[TOUCHED_RIDDEN] = player->ridden_entity;
	player_low_ceiling = 0;
	player_hazard = 0;
	if ((player_jumping != 0 && player->companion == 0 && player->velocity.vy > 0 && ABS(player->position.vy - player->bound_y) > 100)
	    || (MainGameData->mode == MODE_CLING && player->animation != 34 && player_held_animation == 0)) {
		if (MainGameData->mode == MODE_CLING) {
			player->position.vx += player->velocity.vx;
			player->position.vz += player->velocity.vz;
			player->velocity.vx = player->velocity.vz = 0;
			if (player->floor_face == 0 && player->ridden_face != 0)
				probe_ray_set(0, player->rotation.vy, 0, 20, &player->velocity);
		}
		if (player->companion == 0 && player_held_animation == 0 && player->surface_height > player->position.vy
		    && player->position.vy - player_fall_start_y < (MainGameData->level_over != 0 ? 9999000 : 5000)) {
			if (MainGameData->mode == MODE_CLING)
				player->probe_mask = PROBE_NEAR | PROBE_UNUSED | PROBE_RIDE | PROBE_ENTITIES | PROBE_FLOOR | PROBE_WALL;
			else
				player->probe_mask = PROBE_SIDES | PROBE_NEAR | PROBE_UNUSED | PROBE_RIDE | PROBE_ENTITIES | PROBE_FLOOR | PROBE_WALL;
		} else
			player->probe_mask = PROBE_SIDES | PROBE_NEAR | PROBE_UNUSED | PROBE_ENTITIES | PROBE_FLOOR | PROBE_WALL;
		entity_move_frame(player, player->probe_mask, player_contact_react);
		face_normal_get(&ridden_face_normal_vector, player, player->ridden_entity, touched_face_get(player, TOUCHED_RIDDEN));
		if (cling_lost_frames >= 5 && player->ridden_face == 0) {
			if (MainGameData->mode == MODE_CLING) {
				MainGameData->mode = MODE_FOOT;
				player_clip_set(20);
				probe_ray_set(0, player->rotation.vy, 0, -200, &player->velocity);
			}
			cling_lost_frames = 0;
		} else {
			clings = 0;
			hit = 0;
			wall_ground = player->wall_face;
			mode = MainGameData->mode;
			if (wall_ground != 0)
				wall_ground = touched_face_get(player, TOUCHED_WALL)->ground & GROUND_KIND;
			ground = player->ridden_face;
			if (ground != 0)
				ground = touched_face_get(player, TOUCHED_RIDDEN)->ground & GROUND_KIND;
			else
				ground = GROUND_EDGE;
			no_cling = (int)player->ridden_entity;
			if (no_cling != 0)
				no_cling = player->ridden_entity->flags & ENTITY_SPINS;
			memset((u_char *)&moved, 0, sizeof(VECTOR));
			moved.vx = player->velocity.vx;
			moved.vy = 0;
			moved.vz = player->velocity.vz;
			ray = moved;
			start.vx = player->position.vx;
			start.vy = player->position.vy - player->height + 150;
			start.vz = player->position.vz;
			side = player->animation == 35 ? -1024 : 0;
			if (player->animation == 36)
				side = 1024;
			if (side != 0) {
				probe_ray_set(0, player->rotation.vy + side & 4095, 0, 120, &ray);
				hit = level_ray_test(&start, &ray, RAY_WALL, 0);
			}
			if (no_cling == 0 && ground != GROUND_EDGE && ground != GROUND_DEADLY && wall_ground != GROUND_EDGE && ground != 6
			    && ridden_face_normal_vector.vy > 3000 && hit == 0) {
				MainGameData->mode = MODE_CLING;
				clings = 1;
				player->velocity.vy = 0;
				player->probe_reach = 0;
				if (player->wall_face != 0) {
					if (player->animation == 33) {
						if (cling_wall_frames > 0)
							cling_wall_frames--;
					} else
						cling_wall_frames = 5;
					if (cling_wall_frames > 0) {
						heading = 0;
						if (player->ridden_entity != 0)
							heading = player->ridden_entity->rotation.vy;
						away = heading_of_face(touched_face_get(player, TOUCHED_WALL)) + 2048;
						aim_base_heading = aim_base_heading
							- angle_difference(aim_base_heading & 4095,
							            heading + away & 4095, 4096) * 1500 / 4096 & 4095;
					}
				}
			}
			if (mode == MODE_CLING && clings == 0) {
				if (player->ridden_entity == 0) {
					player->position.vx = player->safe_position.vx;
					player->position.vy = player->safe_position.vy;
					player->position.vz = player->safe_position.vz;
					cling_lost_frames++;
					if (cling_lost_frames >= 5) {
						animation_to_return_to = player->animation;
						player_clip_set(33);
					}
					debug_hook();
				}
				player->wall_face = faces[TOUCHED_WALL];
				player->ridden_face = faces[TOUCHED_RIDDEN];
			} else
				cling_lost_frames = 0;
		}
	} else {
		if (player->animation == 34) {
			keep = 1;
			floor = player->floor_entity;
			ridden = player->ridden_entity;
			entity_move_frame(player, PROBE_NEAR | PROBE_UNUSED | PROBE_ENTITIES | PROBE_WALL, player_contact_react);
			if (floor != 0 && (floor->passable != 0 || floor->dead != 0))
				keep = 0;
			if (ridden != 0 && (ridden->passable != 0 || ridden->dead != 0))
				keep = 0;
			if (keep) {
				player->floor_entity = floor;
				player->ridden_entity = ridden;
			}
		} else {
			entity_move_frame(player, PROBE_SIDES | PROBE_NEAR | PROBE_UNUSED | PROBE_ENTITIES | PROBE_FLOOR | PROBE_WALL, player_contact_react);
		}
		face_normal_get(&ridden_face_normal_vector, player, player->ridden_entity, touched_face_get(player, TOUCHED_RIDDEN));
	}

	face_normal_get(&sliding_floor_normal, player, player->floor_entity, touched_face_get(player, TOUCHED_FLOOR));
	face_normal_get(&ground_surface_normal, player, player->floor_entity, touched_face_get(player, TOUCHED_OTHER_FLOOR));
	if (MainGameData->player_invulnerable == 2 && player->other_floor_face != 0) {
		floor_ground = touched_face_get(player, TOUCHED_OTHER_FLOOR)->ground & GROUND_KIND;
		if (floor_ground == 6 || floor_ground == 4) {
			player->other_floor_face = other_floor;
			player->position.vx = player->safe_position.vx;
			player->position.vz = player->safe_position.vz;
		}
	}
	if ((player->animation == 8 && MainGameData->mode == MODE_FOOT) || (player->animation == 12 && MainGameData->mode == MODE_SWIM)) {
		player->width = entity_classes[player->class_index].width + 900;
		player->height = entity_classes[player->class_index].height + 300;
	} else {
		player->contact_damage = 0;
		player->width = entity_classes[player->class_index].width;
		player->height = entity_classes[player->class_index].height;
	}
	if (MainGameData->mode == MODE_SWIM) {
		if (player->animation == 0 || player->animation == 13 || player->animation == 14) {
			player->height = entity_classes[player->class_index].height - 200;
			player->ray_radius = 600;
		} else
			player->ray_radius = 1400;
	} else if (MainGameData->mode == MODE_RIDE)
		player->ray_radius = number_approach(player->ray_radius, entity_classes[player->class_index].ray_radius + 200, 1000);
	else if (!(player->contact_flags & TOUCH_GROUND) || player_jumping != 0 || (MainGameData->mode == MODE_FOOT && player->animation == 31)
	         || MainGameData->mode == MODE_CLING)
		player->ray_radius = 280;
	else
		player->ray_radius = number_approach(player->ray_radius, entity_classes[player->class_index].ray_radius, 1000);
	player_environment_tick(player);
	player_motion_tick(player);
	if (player_restart_pending != 0) {
		player->position.vx = player->safe_position.vx;
		player->position.vy = player->safe_position.vy;
		player->position.vz = player->safe_position.vz;
	}
	player_gun_effects_tick(player);
	player_conveyor_push(player);
}

/* What a shot does each frame when it hurts nobody: it flies for 51 frames.  Nothing uses this one or the next two. */
void shot_think_harmless(PlayerEntity *shot)
{
	entity_move_frame(shot, PROBE_ENTITIES, 0);
	if (shot->as.shot.frames++ > 50)
		entity_free(shot, 0);
}

/* The same for a shot that ends at a wall, and hits there. */
void shot_think_hitting(PlayerEntity *shot)
{
	entity_move_frame(shot, PROBE_ENTITIES | PROBE_WALL, 0);
	if (shot->wall_face != 0) {
		weapon_hit(shot);
		entity_free(shot, 0);
	}
	if (shot->as.shot.frames++ > 50)
		entity_free(shot, 0);
	shot_effects_tick(shot);
}

/* Never written. */
void shot_think_unfinished(void)
{
}

/* What an entity other than the player does when it touches another (`mode` 0; the scripts of both hear of it, damage is done), and
   whether it passes through it (`mode` 1: the result). */
int entity_contact_react(PlayerEntity *mover, PlayerEntity *hit, int mode)
{
	int push;

	switch (mode) {
	case 0:
		if (hit->dead)
			return 0;
		switch (hit->contact_kind) {
		case KIND_HARMFUL:
		case KIND_BABE:
		case KIND_HEAVY:
		case KIND_TARGET:
		case KIND_LIVE_TARGET:
			gp_event_post(hit, EVENT_HIT, (int)mover);
			if (mover->contact_flags & TOUCH_CRUSHED && hit != MainGameData->player) {
				mover->health = -100;
				gp_event_post(mover, EVENT_KILLED, (int)hit);
			} else {
				gp_event_post(mover, EVENT_HIT, (int)hit);
			}
			break;
		case KIND_PLAYER:
			gp_event_post(hit, EVENT_HIT, (int)mover);
			if (hit->contact_damage > 0) {
				if (ABS(angle_difference(hit->rotation.vy, heading_of(hit->position.vx - mover->position.vx, hit->position.vz - mover->position.vz), 4096)) < 1024) {
					mover->health -= hit->contact_damage;
					if (mover->health > 0)
						gp_event_post(mover, EVENT_HIT, (int)hit);
					else
						gp_event_post(mover, EVENT_KILLED, (int)hit);
					hit->contact_damage = 0;
				}
			} else if (mover->contact_kind != KIND_MOUNT) {
				gp_event_post(mover, EVENT_TOUCHED, (int)hit);
			}
			break;
		case KIND_SHOT:
		case KIND_BLAST:
			if (mover->contact_kind != KIND_MOUNT)
				enemy_hit_react(mover, hit);
			if (!(mover->flags & ENTITY_ARMOURED) || mover->health <= 0
			    || !(((hit->weapon & 0xFF) == WEAPON_LASER && (hit->weapon >> 8 & 0xFF) == 0) || (hit->weapon & 0xFF) == WEAPON_RAPID)) {
				gp_event_post(hit, EVENT_HIT, (int)mover);
				if (mover->contact_kind != KIND_MOUNT)
					mover->health -= hit->contact_damage;
			}
			if (mover->health > 0 || mover->contact_kind == KIND_MOUNT) {
				gp_event_post(mover, EVENT_HIT, (int)hit);
			} else {
				if (mover->level != 0 && mover->death_flag != 0)
					mover->level->flags[mover->death_flag] = 1;
				gp_event_post(mover, EVENT_KILLED, (int)hit);
			}
			hit->velocity.vx = hit->velocity.vy = hit->velocity.vz = hit->probe_reach = 0;
			if ((hit->weapon & 0xFF) == WEAPON_LASER)
				hit->as.shot.trail_length--;
			if (mover->contact_kind == KIND_ENEMY) {
				push = hit->position.vx - hit->safe_position.vx;
				mover->velocity.vx += number_clamp(&push, -50, 50);
				push = hit->position.vz - hit->safe_position.vz;
				mover->velocity.vz += number_clamp(&push, -50, 50);
			}
			break;
		case KIND_ENEMY:
			if (mover->contact_kind != KIND_MOUNT)
				gp_event_post(mover, EVENT_TOUCHED, (int)hit);
			break;
		case KIND_ALLY:
			gp_event_post(hit, EVENT_TOUCHED, (int)mover);
			break;
		}
		break;
	case 1:
		switch (hit->contact_kind) {
		case KIND_BABE:
		case KIND_HEAVY:
		case KIND_TARGET:
			return !(mover->contact_kind & (KIND_SPENT_SHOT | KIND_SHOT));
		case KIND_ENEMY:
			return !(mover->contact_kind & (KIND_SPENT_SHOT | KIND_SOLID | KIND_SHOT));
		case 0:
		case KIND_PLAYER:
		case KIND_SHOT:
		case KIND_ENEMY_SHOT:
		case KIND_IGNORED:
		case KIND_TRIGGER:
		case KIND_HARMFUL:
		case KIND_BLAST:
		case KIND_LIVE_TARGET:
			break;
		}
		break;
	}
	return 0;
}

/* Takes an entity that steps back to where it was two frames ago, with the faces it had there; returns whether it did. */
int entity_step_undo(PlayerEntity *entity, int *faces)
{
	if (entity->behaviour & ACT_STEP_BACK && entity->before_last_position.vx != 0 && entity->before_last_position.vy != 0 && entity->before_last_position.vz != 0) {
		entity->contacts |= SENSE_STEPPED_BACK;
		entity->position.vx = entity->last_position.vx = entity->before_last_position.vx;
		entity->position.vy = entity->bound_y = entity->last_position.vy = entity->before_last_position.vy;
		entity->position.vz = entity->last_position.vz = entity->before_last_position.vz;
		entity->contact_flags = faces[TOUCHED_FLAGS];
		entity->floor_face = faces[TOUCHED_FLOOR];
		entity->wall_face = faces[TOUCHED_WALL];
		entity->ridden_face = faces[TOUCHED_RIDDEN];
		entity->faces_kept = entity->faces_keep_time = 0;
		entity->velocity.vy = 0;
		return 1;
	}
	return 0;
}

/* The angles for an entity to face something: a point (target 0), the angles that are given (target 1) or another entity.
   Facing an entity it misses by up to 512, and by another amount every 32 frames, when it does contact damage and that is on. */
void aim_angles_solve(PlayerEntity *entity, PlayerEntity *target, VECTOR *point, int *pitch, int *heading, int *miss)
{
	switch ((int)target) {
	case 0:
		*pitch = csqrt(((entity->position.vx - point->vx) * (entity->position.vx - point->vx) + (entity->position.vz - point->vz) * (entity->position.vz - point->vz)) >> 12);
		*pitch = heading_of(entity->position.vy - point->vy, -ABS(*pitch));
		*heading = heading_of(entity->position.vx - point->vx, entity->position.vz - point->vz);
		break;
	case 1:
		*pitch = -point->vx & 4095;
		*heading = point->vy;
		break;
	default:
		*pitch = csqrt(((entity->position.vx - target->position.vx) * (entity->position.vx - target->position.vx) + (entity->position.vz - target->position.vz) * (entity->position.vz - target->position.vz)) >> 12);
		*pitch = heading_of(entity->position.vy - (target->position.vy - target->height / 2 + target->middle.vy), -ABS(*pitch));
		*heading = heading_of(entity->position.vx - target->position.vx, entity->position.vz - target->position.vz);
		if (entity->contact_damage != 0 && MainGameData->contact_damage_on != 0) {
			if ((MainGameData->frames & 31) == 0)
				*miss = rand() % 1024 - 512;
			*heading = (*heading + *miss) & 4095;
		}
		break;
	}
}

/* An entity whose target has died goes on turning to where it looks now. */
void track_latch_angles(PlayerEntity *entity)
{
	if (entity->track.entity != 0 && (int)entity->track.entity != 1 && entity->track.entity->dead) {
		entity->track.entity = (PlayerEntity *)1;
		entity->track.x = entity->rotation.vx;
		entity->track.y = entity->rotation.vy;
		entity->track.z = entity->rotation.vz;
	}
}

int track_miss = 512;
int turn_miss = 512;
int aim_miss = 512;
int look_miss = 512;
int ground_kind_last = 0;
int marker_last_time = 0;
int marker_last = -1;

/* An entity's first frame. */
void entity_think_first(PlayerEntity *entity)
{
	entity->think = entity_think_default;
	entity_think_default(entity);
}

/* The i-th marker of an entity's class; behind the last one stands the empty one. */
#define class_marker(entity, i) \
	((i) < entity_classes[(entity)->class_index].marker_count \
	 ? &entity_class_motion_list[entity_classes[(entity)->class_index].markers_start + (i)].marker : &animation_marker_for_none)

/* What an entity does by itself every frame (its think function until a script gives it another), as far as the bits of `behaviour`
   ask for it.  One that is too far from the player or from home goes away; then its animation with what its class's markers start,
   its senses, the ledge and the water's edge it stops at, and its turns towards its targets.  Whatever changes tells the entity's
   scripts: sense_event_post, with the contacts of the frame before. */
void entity_think_default(PlayerEntity *entity)
{
	int before[4];
	int range;
	int old_contacts, player_distance, home_distance, stays, index;
	int value;	/* a marker's frame, a pitch, a heading, a turn */
	int turn, difference, speed, angle, pull, old_frame;
	ClassSocket *socket;

	old_contacts = entity->contacts;
	before[TOUCHED_FLAGS] = entity->contact_flags;
	before[TOUCHED_FLOOR] = entity->floor_face;
	before[TOUCHED_WALL] = entity->wall_face;
	before[TOUCHED_RIDDEN] = entity->ridden_face;
	entity->contacts = 0;
	player_distance = entity->player_distance_squared;
	home_distance = distance_squared_clamped(&entity->home_position, &MainGameData->player->position);
	/* how far the player may be: a piece of the scenery (`stays`) as far as its level is drawn, others what their class says */
	if (entity->model && entity->model->solid && entity->spawn_entry && entity->spawn_entry->unlimited) {
		stays = 1;
		range = entity->level->draw_distance + 2816 + entity->radius;
	} else {
		stays = 0;
		if (entity->class_index >= 0)
			range = entity_classes[entity->class_index].active_range;
		else
			range = 7000;
	}
	if (entity->spawn_entry && spawn_attribute_get(entity->spawn_entry, AT_DISTANCE))
		range = spawn_attribute_get(entity->spawn_entry, AT_DISTANCE);
	number_clamp(&range, -32700, 32700);
	if (!entity->in_view_space && !entity->parent && entity->home_position.vy != NO_HOME_YET && (!player_airborne || !stays)) {
		/* it fell or rose too far: it does not come back */
		if (ABS(entity->position.vy - entity->home_position.vy) > 16384) {
			if (!(entity->behaviour & ACT_STAY)) {
				if (entity->spawn_entry && entity->spawn_entry->spawn_time == 0)
					entity->spawn_entry->spawn_time = NEVER_AGAIN;
				if (entity != MainGameData->camera->watched)
					entity_free(entity, 0);
				gp_event_post(entity, EVENT_TOO_FAR, 1);
				return;
			}
			gp_event_post(entity, EVENT_TOO_FAR, 1);
		}
		/* the player and its home are both too far */
		if (range * range < player_distance && range * range < home_distance) {
			if (!(entity->behaviour & ACT_STAY) && entity != MainGameData->camera->watched) {
				gp_event_post(entity, EVENT_TOO_FAR, 0);
				entity_free(entity, 0);
				return;
			}
			gp_event_post(entity, EVENT_TOO_FAR, 0);
		}
	}
	if (entity->probe_reach)
		probe_ray_set(entity->rotation.vx, entity->rotation.vy, entity->rotation.vz, entity->probe_reach, &entity->velocity);

	/* the animation */
	if (entity->behaviour & ACT_ANIMATE) {
		old_frame = entity->frame;
		if (entity->class_index < 0)
			debug_hook();
		else if (entity->animation_rate == 1) {
			if (entity->animation == 14)
				animation_step_round(entity, entity->animation, class_animation_rate(entity, 14), 256);
			else
				animation_step_round(entity, entity->animation, class_animation_rate(entity, entity->animation),
					      class_animation_flags(entity, entity->animation));
		} else {
			if (entity->animation == 14)
				animation_step(entity, entity->animation, class_animation_rate(entity, 14), 256);
			else
				animation_step(entity, entity->animation, class_animation_rate(entity, entity->animation),
					  class_animation_flags(entity, entity->animation));
		}
		/* begun again, as in animation_marker_play; the markers below ask only for the frame it is at */
		if (entity->frame < old_frame)
			old_frame = 0;
		for (index = 0; index < 8; index++) {
			int second_socket = -1000 * 256;	/* a frame over 1000 is the second socket's */

			value = entity_classes[entity->class_index].markers[index] * 256;
			if (value <= 0)
				break;
			if (entity->frame == value || entity->frame == value + second_socket) {
				SVECTOR offset;

				socket = &entity_classes[entity->class_index].sockets[entity->frame == value ? 0 : 1];
				offset.vx = socket->x;
				offset.vy = socket->y;
				offset.vz = socket->z;
				particles_spawn(entity, socket->weapon, entity->shot_joint, &offset);
			}
		}
		for (index = 0; index < 32; index++) {
			value = class_marker(entity, index)->frame * 256;
			if (value == 0)
				break;
			if (entity->frame == value) {
				if (class_marker(entity, index)->parameter > 255)
					footstep_sound_play(entity, level_common_bank(), class_marker(entity, index)->parameter | ground_kind_get(entity));
				else
					entity_3d_sound_apply(entity, level_enemy_bank(), class_marker(entity, index)->parameter);
			}
		}
	}

	/* does it see the player? near enough, and within the angle to both sides, up and down */
	if (entity->behaviour & ACT_SEE) {
		int sight = 0;

		angle = 1024;
		if (entity->class_index >= 0) {
			sight = entity_classes[entity->class_index].sight_range;
			angle = entity_classes[entity->class_index].sight_angle;
			sight *= sight;
		}
		turn = heading_of(entity->position.vx - MainGameData->player->position.vx, entity->position.vz - MainGameData->player->position.vz);
		if (player_distance < sight + entity->sight_extra && ABS(angle_difference(entity->rotation.vy, turn, 4096)) < angle) {
			value = heading_of((entity->position.vx - MainGameData->player->position.vx) * (entity->position.vx - MainGameData->player->position.vx)
					   + (entity->position.vz - MainGameData->player->position.vz) * (entity->position.vz - MainGameData->player->position.vz),
					   (entity->position.vy - MainGameData->player->position.vy) * (entity->position.vy - MainGameData->player->position.vy));
			if (ABS(angle_difference((entity->rotation.vx + entity->sight_pitch - 1024) & 4095, value, 4096)) < angle
			    || ABS(angle_difference((entity->rotation.vx + entity->sight_pitch + 1024) & 4095, value, 4096)) < angle)
				sense_event_post(entity, old_contacts, SENSE_SEES, EVENT_SEES);
		}
		if (!(entity->contacts & SENSE_SEES))
			sense_event_post(entity, old_contacts, SENSE_SEES_NOT, EVENT_SEES_NOT);
	}
	/* is the player or another entity near? */
	if (entity->behaviour & (ACT_ANYBODY_NEAR | ACT_NEAR)) {
		int near_distance = entity->near_extra;
		PlayerEntity *near_one;

		if (entity->class_index >= 0)
			near_distance += entity_classes[entity->class_index].near_range * entity_classes[entity->class_index].near_range;
		if (entity->behaviour & ACT_NEAR)
			near_one = near_entity_find(entity, MainGameData->active_entities, KIND_PLAYER | KIND_SHOT, near_distance * 2);
		else if (entity->behaviour & ACT_ANYBODY_NEAR)
			near_one = near_entity_find(entity, MainGameData->active_entities, KIND_PLAYER | KIND_ENEMY | KIND_SHOT, near_distance * 2);
		else
			near_one = 0;
		if (player_distance < near_distance || near_one)
			sense_event_post(entity, old_contacts, SENSE_NEAR, EVENT_NEAR);
		else
			sense_event_post(entity, old_contacts, SENSE_NOT_NEAR, EVENT_NOT_NEAR);
	}
	/* is the player near? */
	if (entity->behaviour & ACT_PLAYER_NEAR) {
		int near_distance = entity->near_extra;

		if (entity->class_index >= 0)
			near_distance += entity_classes[entity->class_index].near_range * entity_classes[entity->class_index].near_range;
		if (player_distance < near_distance)
			sense_event_post(entity, old_contacts, SENSE_PLAYER_NEAR, EVENT_PLAYER_NEAR);
		else
			sense_event_post(entity, old_contacts, SENSE_PLAYER_NOT_NEAR, EVENT_PLAYER_NOT_NEAR);
	}
	/* back from ledges, slopes and the kinds of ground it must not enter */
	if (entity->behaviour & ACT_LEDGES) {
		int bad = entity->other_floor_face;

		if (bad) {
			bad = (touched_face_get(entity, TOUCHED_OTHER_FLOOR)->ground & GROUND_KIND) == GROUND_EDGE;
			if (!bad)
				bad = (touched_face_get(entity, TOUCHED_OTHER_FLOOR)->ground & GROUND_KIND) == GROUND_DEADLY;
			if (!bad)
				bad = touched_face_get(entity, TOUCHED_OTHER_FLOOR)->normal_y < 3150;
		}

		if (ABS(entity->position.vy - entity->safe_position.vy) > 200 || bad || (ABS(entity->position.vy - entity->bound_y) > 200 && entity->middle.vy == 0)) {
			entity_step_undo(entity, before);
			sense_event_post(entity, old_contacts, SENSE_LEDGE, EVENT_LEDGE);
		} else
			sense_event_post(entity, old_contacts, SENSE_NO_LEDGE, EVENT_NO_LEDGE);
	}
	/* a swimmer: back when it left the water */
	if (entity->behaviour & ACT_SWIM) {
		int height = blf_floor_height(entity->position.vx, entity->position.vz);

		if (height < 1048575)
			entity->surface_height = height;
		if (entity->position.vy <= entity->surface_height) {
			entity_step_undo(entity, before);
			sense_event_post(entity, old_contacts, SENSE_OUT_OF_WATER, EVENT_OUT_OF_WATER);
		} else
			sense_event_post(entity, old_contacts, SENSE_IN_WATER, EVENT_IN_WATER);
	}

	/* the body turns to its target: by a part of the way each frame, then by a third of the rest */
	if (entity->behaviour & ACT_TURN) {
		switch ((int)entity->track.entity) {
		case 0:
			value = heading_of(entity->position.vx - entity->track.x, entity->position.vz - entity->track.z);
			break;
		case 1:
			value = entity->track.y;
			break;
		default:
			value = heading_of(entity->position.vx - entity->track.entity->position.vx, entity->position.vz - entity->track.entity->position.vz);
			if (MainGameData->contact_damage_on != 0 && entity->contact_damage != 0) {
				if ((MainGameData->frames & 31) == 0)
					track_miss = rand() % 1024 - 512;
				value = (value + track_miss) & 4095;
			}
			break;
		}
		speed = entity->track.speed;
		if (speed == 0)
			speed = 8;
		difference = angle_difference(value, entity->rotation.vy, 4096);
		turn = difference / speed;
		if (turn != 0) {
			entity->rotation.vy = (entity->rotation.vy + turn) & 4095;
			sense_event_post(entity, old_contacts, SENSE_TURNS, EVENT_TURNS);
		} else {
			turn = difference / 3;
			if (turn != 0)
				entity->rotation.vy = (entity->rotation.vy + turn) & 4095;
			else
				entity->rotation.vy = value;
			sense_event_post(entity, old_contacts, SENSE_TURNED, EVENT_TURNED);
		}
		track_latch_angles(entity);
	}
	/* the same, up and down as well */
	if (entity->behaviour & ACT_TURN_ALL) {
		int pitch, heading;

		aim_angles_solve(entity, entity->track.entity, (VECTOR *)&entity->track.x, &pitch, &heading, &turn_miss);
		speed = entity->track.speed;
		if (speed == 0)
			speed = 8;
		difference = angle_difference(heading, entity->rotation.vy, 4096);
		turn = difference / speed;
		if (turn != 0) {
			value = angle_difference(-pitch & 4095, entity->rotation.vx, 4096) / speed;
			entity->rotation.vy = (entity->rotation.vy + turn) & 4095;
			entity->rotation.vx = (entity->rotation.vx + value) & 4095;
			sense_event_post(entity, old_contacts, SENSE_TURNS, EVENT_TURNS);
		} else {
			turn = difference / 3;
			if (turn != 0)
				entity->rotation.vy = (entity->rotation.vy + turn) & 4095;
			else
				entity->rotation.vy = heading & 4095;
			if (entity->rotation.vx != -pitch) {
				difference = angle_difference(-pitch & 4095, entity->rotation.vx, 4096);
				value = difference / speed;
				if (value != 0)
					entity->rotation.vx = (entity->rotation.vx + value) & 4095;
				else {
					value = difference / 3;
					if (value != 0)
						entity->rotation.vx = (entity->rotation.vx + value) & 4095;
					else
						entity->rotation.vx = -pitch & 4095;
				}
			}
			sense_event_post(entity, old_contacts, SENSE_TURNED, EVENT_TURNED);
		}
		track_latch_angles(entity);
	}
	/* the joint it aims with */
	if (entity->behaviour & ACT_AIM) {
		int pitch, heading;

		entity->position.vy += entity->eye_height;
		aim_angles_solve(entity, entity->aim.entity, (VECTOR *)&entity->aim.x, &pitch, &heading, &aim_miss);
		entity->position.vy -= entity->eye_height;
		speed = entity->aim.speed;
		if (speed == 0)
			speed = 8;
		if (MainGameData->contact_damage_on != 0 && entity->contact_damage != 0) {
			if ((MainGameData->frames & 31) == 0)
				aim_miss = rand() % 1024 - 512;
			heading = (heading + aim_miss) & 4095;
		}
		turn = angle_difference(-heading & 4095, (entity->aim_turn_y - entity->rotation.vy) & 4095, 4096) / speed;
		if (turn != 0) {
			value = angle_difference(-pitch & 4095, (entity->aim_turn_x - entity->rotation.vx) & 4095, 4096) / speed;
			entity->aim_turn_y = (entity->aim_turn_y + turn) & 4095;
			entity->aim_turn_x = (entity->aim_turn_x + value) & 4095;
			sense_event_post(entity, old_contacts, SENSE_AIMS, EVENT_AIMS);
		} else {
			entity->aim_turn_y = (entity->rotation.vy - heading) & 4095;
			entity->aim_turn_x = (entity->rotation.vx - pitch) & 4095;
			sense_event_post(entity, old_contacts, SENSE_AIMED, EVENT_AIMED);
		}
		track_latch_angles(entity);
	}
	/* the head; it starts from the body's turn, not from its own */
	if (entity->behaviour & ACT_LOOK) {
		int pitch, heading;

		entity->position.vy += entity->eye_height;
		aim_angles_solve(entity, entity->look.entity, (VECTOR *)&entity->look.x, &pitch, &heading, &look_miss);
		entity->position.vy -= entity->eye_height;
		speed = entity->look.speed;
		if (speed == 0)
			speed = 8;
		turn = angle_difference(-heading & 4095, (entity->look_turn.vy - entity->rotation.vy) & 4095, 4096) / speed;
		if (turn != 0) {
			value = angle_difference(-pitch & 4095, (entity->look_turn.vx - entity->rotation.vx) & 4095, 4096) / speed;
			entity->look_turn.vy = (entity->body_turn.vy + turn) & 4095;
			entity->look_turn.vx = (entity->body_turn.vx + value) & 4095;
			sense_event_post(entity, old_contacts, SENSE_LOOKS, EVENT_LOOKS);
		} else {
			entity->look_turn.vy = (entity->rotation.vy - heading) & 4095;
			entity->look_turn.vx = (entity->rotation.vx - pitch) & 4095;
			sense_event_post(entity, old_contacts, SENSE_LOOKED, EVENT_LOOKED);
		}
		track_latch_angles(entity);
	}
	/* it hovers at a height */
	if (entity->behaviour & ACT_HOVER) {
		pull = (entity->position.vy - entity->as.hovering.height) * 2500 / 4096;
		if (ABS(pull) > 50) {
			entity->velocity.vy -= pull;
			number_clamp((int *)&entity->velocity.vy, -60, 60);
		} else {
			entity->velocity.vy -= pull >= 0 ? 1 : -1;
			number_clamp((int *)&entity->velocity.vy, -10, 10);
		}
	}
}

/* The kind of ground below the entity, or below the last one that had a floor when it has none. */
int ground_kind_get(PlayerEntity *entity)
{
	if (entity->other_floor_face == 0)
		return ground_kind_last;
	ground_kind_last = touched_face_get(entity, TOUCHED_OTHER_FLOOR)->ground & GROUND_KIND;
	return ground_kind_last;
}

/* When an animation passes a marker: plays its sound, or from STEP_LEFT on a step on the ground the entity stands on; the player's
   steps splash in water.  With once set the marker that was last does nothing in the same frame.  1: it was passed. */
int animation_marker_play(int once, int last_time, int time, int frame, PlayerEntity *entity, int marker)
{
	int passed = 0;
	int bank;

	if (once != 0 && marker_last_time == time && marker_last == marker)
		return 0;
	frame <<= 8;
	if (time < last_time)
		last_time = 0;
	if (time >= frame && last_time < frame) {
		if (marker >= STEP_LEFT) {
			bank = level_common_bank();
			footstep_sound_play(0, bank, marker | ground_kind_get(entity));
		} else
			sound_play((int)entity, marker, -2, -2);
		switch (marker) {
		case STEP_LEFT:
		case STEP_RIGHT:
		case STEP_LANDING:
			if (MainGameData->player->floor_face != 0 && (touched_face_get(MainGameData->player, TOUCHED_FLOOR)->ground & GROUND_KIND) == GROUND_DEADLY) {
				sprite_spawn(5, &MainGameData->player->position, 10, 0);
				sprite_spawn(10, &MainGameData->player->position, 10, 0);
			}
			break;
		}
		passed = 1;
	}
	marker_last_time = time;
	marker_last = marker;
	return passed;
}

/* Script native: shows the player's death; what kind of death it was is given. */
int gp_player_death_show(void)
{
	player_death_show(gp_arg0);
	return GP_NEXT;
}
