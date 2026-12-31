/* entity.c: the entities as a tree: drawing them, making and freeing one, and its plain shadow. */
#include <sys/types.h>	/* u_long */
#include <libgte.h>	/* MATRIX, SVECTOR, VECTOR, RotMatrix, RotTrans & co. */
#include <abs.h>	/* ABS */
#include "blasto.h"	/* the shared types and declarations */
#include "../engine/gpvm.h"	/* gp_thread, the running script thread in $s7 */

/* Draws an entity, those beside it and, first moved into its place, those that hang on it.  `view` is the matrix of what they
   hang on: the camera's for the first ones.  An entity counts as on the screen when its middle is near enough to the picture. */
void entity_tree_draw(MATRIX *view, PlayerEntity *entity)
{
	MATRIX joint_place;
	MATRIX rotation;
	SVECTOR position;
	VECTOR scale;
	SVECTOR origin;
	VECTOR middle;
	long flag;
	MATRIX *place;
	Model *model;
	int hidden, size;
	int other_matrix = 0;	/* the GTE holds another matrix than `view` */

	setVector(&origin, 0, 0, 0);
	for (; entity != 0; entity = entity->sibling) {
		entity->on_screen = 0;
		if (entity->dead)
			continue;
		if (entity->sounds != 0 && MainGameData->menu_active == 0)
			entity_sounds_tick(entity);
		if (entity->shadow_effect != 0)
			shadow_effect_update(entity);
		if (entity->rotate_xyz)
			RotMatrix(&entity->rotation, &rotation);
		else
			RotMatrixYXZ(&entity->rotation, &rotation);
		if (entity->scale.vx != 4096 || entity->scale.vy != 4096 || entity->scale.vz != 4096) {
			setVector(&scale, entity->scale.vx, entity->scale.vy, entity->scale.vz);
			ScaleMatrix(&rotation, &scale);
		}
		if (entity->parent != 0)
			hidden = entity->hidden || entity->parent->hidden || !entity->parent->on_screen;
		else
			hidden = entity->hidden;
		if (entity->level != 0 && entity->level->visible == 0)
			hidden = 1;
		if (entity->culled)
			hidden = 1;
		if (entity->culled & 1)
			entity->culled &= ~1;
		if (entity->parent != 0) {
			setVector(&position, entity->position.vx, entity->position.vy, entity->position.vz);
		} else if (entity->in_view_space == 0) {
			setVector(&position, entity->position.vx - MainGameData->view_position.vx, entity->position.vy - MainGameData->view_position.vy,
				  entity->position.vz - MainGameData->view_position.vz);
			if (ABS(entity->position.vx - MainGameData->view_position.vx) > 30000)
				hidden = 1;
			if (ABS(entity->position.vy - MainGameData->view_position.vy) > 30000)
				hidden = 1;
			if (ABS(entity->position.vz - MainGameData->view_position.vz) > 30000)
				hidden = 1;
		}
		if (entity->on_joint) {
			SetRotMatrix(&entity->matrix);
			SetTransMatrix(&entity->matrix);
			other_matrix = 1;
			place = &joint_place;
		} else {
			if (other_matrix) {
				SetRotMatrix(view);
				SetTransMatrix(view);
				other_matrix = 0;
			}
			place = &entity->matrix;
		}
		if (entity->in_view_space == 0)
			RotTrans(&position, (VECTOR *)place->t, &flag);
		PushMatrix();
		if (!hidden && entity->model != 0 && entity->model->solid == 0) {
			if (entity->in_view_space == 0)
				light_matrix_load(entity, &rotation, 0);
			else
				light_matrix_load(entity, view, 0);
		}
		if (entity->in_view_space == 0) {
			MulMatrix0(entity->on_joint ? &entity->matrix : view, &rotation, place);
		} else {
			*place = rotation;
			place->t[0] = entity->position.vx;
			place->t[1] = entity->position.vy;
			place->t[2] = entity->position.vz;
		}
		SetRotMatrix(place);
		SetTransMatrix(place);
		RotTrans(&origin, &middle, &flag);
		size = entity->height;
		if (size == 0)
			size = 500;
		model = entity->model;
		if (model != 0) {
			if (MainGameData->next_level == -1 || MainGameData->next_level_joins != 0) {
				if (model->name[0] == 'Z')
					size = 6500;
				if (model->solid != 0)
					size = entity->radius * 2;
				if (abs(middle.vx) < middle.vz + size && middle.vz > -(size / 2) && middle.vz < 20000 && !hidden
				    && abs(middle.vy * 2) < middle.vz + size) {
					entity->on_screen = -1;
					if (model->solid != 0 || entity->baked_pose != 0)
						entity_faces_draw(entity, place);
					else if (model->jointed != 0 || entity->other_faces != 0)
						entity_pose_draw(entity, place);
				}
			}
		} else {
			entity->on_screen = !hidden;
		}
		if (entity->child != 0)
			entity_tree_draw(place, entity->child);
		PopMatrix();
	}
}

/* A new entity with the named model (0 or "": none), below `parent` or, without one, on the game's own list.  The groups of
   the faces that scripts change are made here too. */
PlayerEntity *entity_spawn(PlayerEntity *parent, unsigned char *name)
{
	PlayerEntity *entity;
	Model *model;
	BloHeader *solid;
	LevelFace *face;
	LevelNode *level;
	TaggedFaces *faces;
	int number, kind, count;

	entity = handle_pool_allocate(store_for_entities);
	model = named_node_lookup(name);
	if (name == 0 || name[0] == 0)
		entity->class_index = -1;
	else
		entity->class_index = class_number_find(name);
	entity->spawn_entry = 0;
	entity->model = model;
	if (MainGameData->player != 0 && parent == 0)
		entity->sort_offset = 280;
	if (entity->model != 0 && entity->model->solid != 0)
		entity->sort_offset = 0;
	entity->culled = 3;
	entity->home_position.vy = NO_HOME_YET;
	entity->game = MainGameData;
	entity->scale.vx = 4096;
	entity->scale.vy = 4096;
	entity->scale.vz = 4096;
	entity->flags = 0;
	entity->clip_low = 0;
	entity->clip_high = 0;
	entity->light_red = 128;
	entity->light_green = 128;
	entity->light_blue = 128;
	entity->light_direction.vx = 0;
	entity->light_direction.vy = 0;
	entity->light_direction.vz = 32000;
	entity->sounds = 0;
	entity->step_sound = -1;
	if (model != 0) {
		if (model->solid != 0) {
			solid = model->solid;
			entity->width = solid->size_x;
			entity->height = solid->size_y;
			entity->ray_radius = solid->size_z;
			number = level_object_find(solid->name);
			if (number != 0) {
				level = level_with_object_find(solid->name);
				if (level != 0)
					entity->radius = level->objects[number - 1].radius;
			}
			if (entity->radius == 0) {
				entity->flags = ENTITY_KEEPS_BODY;
				if (solid->size_x >= solid->size_y && solid->size_x >= solid->size_z)
					entity->radius = solid->size_x;
				else if (solid->size_y >= solid->size_x && solid->size_y >= solid->size_z)
					entity->radius = solid->size_y;
				else if (solid->size_z >= solid->size_y && solid->size_z >= solid->size_x)
					entity->radius = solid->size_z;
			}
			entity->middle.vy = solid->size_y / 2;
			entity->model->users++;
			face = entity->model_faces = (char *)model->solid + model->solid->faces_offset;
			for (kind = 0; kind < 20; kind++) {
				for (count = 0; count < solid->face_counts[kind]; count++) {
					if ((u_short)face->ground >> 10 != 0) {
						faces = tagged_faces_find(face->ground >> 10, face->tag & 0xFF, entity, level_with_object_find(name));
						if (faces == 0)
							faces = tagged_faces_make(face->ground >> 10, face->tag & 0xFF, 0, 0, entity, level_with_object_find(name));
						if (faces != 0)
							tagged_face_add(faces, kind, face, 0);
					}
					face = (LevelFace *)((char *)face + face_sizes[kind]);
				}
			}
		}
		if (model->jointed != 0) {
			entity->model->users++;
			entity->model_faces = (char *)model->jointed + model->jointed->faces_offset;
		}
	}
	if (parent != 0) {
		entity->sibling = parent->child;
		if (parent->child != 0)
			parent->child->previous_sibling = entity;
		parent->child = entity;
		entity->parent = parent;
	} else {
		entity->sibling = MainGameData->entities;
		if (MainGameData->entities != 0)
			MainGameData->entities->previous_sibling = entity;
		MainGameData->entities = entity;
	}
	if ((entity->next_active = MainGameData->active_entities) != 0)
		MainGameData->active_entities->previous_active = entity;
	MainGameData->active_entities = entity;
	entity->model_faces = 0;
	return entity;
}

/* Takes an entity out of the game.  With `mode` 0 or 2 (2: also those behind it in its list) it only dies, with its
   children; with 1 its record is freed, once it has been asked for the third time. */
void entity_free(PlayerEntity *entity, int mode)
{
	if (mode == 0 || mode == 2) {
		entity->dead = 1;
		if (entity->spawn_entry == 0 || entity->spawn_entry->spawn_time == NEVER_AGAIN) {
			gp_event_post(entity, EVENT_GONE, 0);
			if (entity->death_flag != 0)
				entity->level->flags[entity->death_flag] = 1;
		}
		if (entity->sounds != 0)
			entity_sounds_stop(&entity->sounds);
		if (mode == 2 && entity->sibling != 0)
			entity_free(entity->sibling, 2);
		if (entity->child != 0)
			entity_free(entity->child, 2);
		return;
	}
	if (entity->free_calls++ < 2)
		return;
	if (entity->death_flag != 0 && entity->level != 0 && entity->spawn_entry != 0
	    && MainGameData->ticks < entity->spawn_entry->spawn_time)
		entity->level->flags[entity->death_flag] = 1;
	gp_owner_end((ScriptOwner *)entity);
	shared_object_leave(entity);
	if (entity->model != 0) {
		spawn_entry_release(entity);
		entity->model->last_use = MainGameData->ticks;
		entity->model->users--;
		if (entity->model->jointed != 0) {
			if (entity->model->users == 0) {
				AssetRecord *asset = asset_find(entity->model->name);

				if (asset != 0 && asset->preloaded == 0)
					jointed_asset_unload(entity->model);
			}
		} else if (entity->model->solid != 0 && entity->model->users == 0) {
			AssetRecord *asset = asset_find(entity->model->name);

			if (asset != 0 && asset->preloaded == 0 && level_object_find(entity->model->name) != 0) {
				solid_asset_unload(entity->model);
				solid_model_free(entity->model, entity->level);
				asset->state = ASSET_ABSENT;
			}
		}
	}
	if (entity->block_to_free != 0)
		heap_free_if_set(*entity->block_to_free);
	if (entity->shown_face != 0)
		heap_free_if_set(entity->shown_face);
	if (entity->sibling != 0)
		entity->sibling->previous_sibling = entity->previous_sibling;
	if (entity->previous_sibling != 0)
		entity->previous_sibling->sibling = entity->sibling;
	else if (entity->parent != 0)
		entity->parent->child = entity->sibling;
	else
		MainGameData->entities = entity->sibling;
	while (entity->tagged_groups != 0)
		tagged_faces_free(entity->tagged_groups);
	sprite_records_end(entity->effects);
	if (entity->shadow_effect != 666)
		sprite_record_end(entity->shadow_effect);
	if (entity->textures != 0)
		texture_list_free(entity->textures, entity_texture_pool);
	if (entity->sounds != 0)
		entity_sounds_stop(&entity->sounds);
	if (entity->next_active != 0)
		entity->next_active->previous_active = entity->previous_active;
	if (entity->previous_active != 0)
		entity->previous_active->next_active = entity->next_active;
	else
		MainGameData->active_entities = entity->next_active;
	if (entity->other_faces != 0)
		heap_free_if_set(entity->other_faces);
	if (entity->baked_pose != 0)
		heap_free_if_set(entity->baked_pose);
	handle_pool_free(store_for_entities, entity);
}

/* Gives the entity its plain shadow (effect 39, SHADOW), unless it has one; 666 marks one that could not be
   made.  0 when it has one already. */
int shadow_effect_spawn(PlayerEntity *entity)
{
	if (entity->shadow_effect != 0 && entity->shadow_effect != 666)
		return 0;
	entity->shadow_effect = effect_spawn(39, &entity->position, 0);
	if (entity->shadow_effect == 0)
		entity->shadow_effect = 666;
	else
		sprite_colour_set_by_handle(entity->shadow_effect, 60, 60, 60);
	entity->shadow_enabled = 1;
	entity->bound_y = entity->position.vy;
	return entity->shadow_effect;
}

/* Script native: gives the entity its plain shadow; the result is its sprite, or 0 when it has one already. */
int gp_shadow_effect_spawn(void)
{
	gp_thread->result = shadow_effect_spawn(driven_entity);
	return GP_NEXT;
}
