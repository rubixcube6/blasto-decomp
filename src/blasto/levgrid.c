/* levgrid.c: what stands in a level: the names of its objects and their models, the grid of nodes and their loading, the lists of
   spawns, the links between levels, and what an entity's body meets when it moves. */
#include <string.h>	/* strcpy, strncpy, strlen, strcmp */
#include <stdio.h>	/* sprintf */
#include <stdlib.h>	/* atoi (through convert.h), ABS (through abs.h) */
#include "blasto.h"	/* the shared types and declarations */
#include <libetc.h>	/* getScratchAddr */
#include "../engine/gte.h"	/* gte_*: the GTE's commands as inline instructions */
#include "../engine/gpvm.h"	/* gp_thread, the running script thread in $s7 */

int spawn_entry_start(SpawnEntry *entry, int solid, LevelNode *level);
void nmc_level_read(char *name, LevelNode *level);
int nmc_spawn_blf_objects(LevelNode *level, NmcLevel *saved);
PlayerEntity *entity_overlap_resolve(PlayerEntity *mover, PlayerEntity *other, int (*callback)(), int row);
int entity_ray_test(PlayerEntity *entity, VECTOR *start, VECTOR *ray, int kind, int flags);
int ray_face_test(VECTOR *ray, VECTOR *hit, SVECTOR *plane, LevelFace *face);

int contacts_num, hero_contact_count;	/* how many of contact_objects and of objects_met_by_blasto are in use */
int neighbour_entity_count;	/* and of neighbouring_entity_table */

int start_number = 0;	/* at which of its three starts the player enters the next level */
int enemies_to_spawn = 0;	/* how many enemies are still to come */

/* The index of a name among those in use, with one user more; a new name takes a free place.  -1: there is none. */
short object_name_intern(char *name)
{
	int index;
	char message[64];

	index = object_name_find(name);
	if (index >= 0) {
		object_name_entries[index].users++;
		return index;
	}
	for (index = 0; index < 160; index++) {
		if (object_name_entries[index].users == 0) {
			strncpy(object_name_entries[index].name, name, 8);
			object_name_entries[index].users++;
			return index;
		}
	}
	sprintf(message, "Too many object typenames and strats %d\n", 160);
	error_report(message);
	return -1;
}

/* The index of a model's or a script's name among those in use; -1 when it is not there. */
int object_name_find(char *name)
{
	int index;

	for (index = 0; index < 160; index++) {
		if (object_name_entries[index].users != 0 && object_name_entries[index].users < 255
		    && strncmp(object_name_entries[index].name, name, 8) == 0)
			return index;
	}
	return -1;
}

/* One user less of a name; one that has none is cleared first. */
void object_name_release(unsigned char index)
{
	if (index >= 160)
		error_report("Reference to object type out of array bounds");
	if (object_name_entries[index].users == 0)
		strcpy(object_name_entries[index].name, "");
	object_name_entries[index].users--;
}

/* An unfinished stub: empty; stream_reset calls it. */
void stream_reset_unfinished(void) { }

/* Take a spawn out of its level's list and free it with its attributes and names. */
void spawn_entry_free(SpawnEntry *entry, NmcLevel *level)
{
	if (entry == 0)
		return;
	object_name_release(entry->model);
	object_name_release(entry->script);
	if (entry->next != 0)
		entry->next->previous = entry->previous;
	if (entry->previous != 0)
		entry->previous->next = entry->next;
	if (entry == level->spawn_entries) {
		level->spawn_entries = entry->next;
		if (level->spawn_entries != 0)
			level->spawn_entries->previous = 0;
	}
	level->spawn_count--;
	entry->attribute_mask[0] = 0;
	entry->attribute_mask[1] = 0;
	entry->attribute_mask[2] = 0;
	entry->attribute_mask[3] = 0;
	entry->attribute_mask[4] = 0;
	if (entry->attributes != 0)
		heap_free_if_set(entry->attributes);
	entry->attributes = 0;
	heap_free_if_set(entry);
}

/* Frees an entity that a level spawned, and the spawn with it. */
void spawned_entity_free(PlayerEntity *entity, LevelNode *level)
{
	SpawnEntry *entry;

	if (entity == 0)
		return;
	entry = entity->spawn_entry;
	if (entry == 0)
		return;
	entry->entity->spawn_entry = 0;
	if (entity->dead == 0)
		entity_free(entity, 0);
	spawn_entry_free(entry, level->saved);
}

/* No stream runs: blocks of the heap may be moved again. */
void stream_reset(void)
{
	GameLoading = -1;
	stream_reset_unfinished();
}

/* An entity that a spawn made is gone: the spawn is free for the next one.  A spawn that never comes again loses its attributes,
   but for a babe's and a cage's. */
void spawn_entry_release(PlayerEntity *entity)
{
	SpawnEntry *entry;

	if (entity == 0)
		return;
	entry = entity->spawn_entry;
	if (entry == 0)
		return;
	if (entry->spawn_time == NEVER_AGAIN && strncmp(object_name_entries[entry->model].name, "BABE", 4) != 0
	    && strncmp(object_name_entries[entry->model].name, "CAGE", 4) != 0)
		spawn_attributes_clear(entry);
	if (entry->unlimited == 0)
		enemies_to_spawn--;
	entry->entity = 0;
	entry->spawn_count--;
}

/* Unfinished stubs behind spawn_entry_release: empty, nothing calls them. */
void spawn_release_unfinished_1(void) { }
void spawn_release_unfinished_2(void) { }

/* A model that nobody waits for is in memory: makes it a loaded one, unless another read did so already.  In the next frame the
   buffer goes too. */
void asset_read_use(u_char *buffer, void *argument, int *callback)
{
	AssetRead *read = argument;
	AssetRecord *asset;
	Model *model;
	int data_offset;

	data_offset = read->data_offset;
	if (read->asset == 0) {
		if (callback[3] == 0) {
			heap_free_if_set(buffer);
			handle_pool_free(read_copy_pool, read);
			spawn_load_gate--;
		}
		return;
	}
	asset = read->asset;
	if (buffer == 0) {
		asset->state = ASSET_FAILED;
		return;
	}
	model = named_node_lookup(asset->name);
	if (model != 0) {
		model->last_use = MainGameData->ticks;
		heap_free_if_set(buffer);
		asset->state = ASSET_LOADED;
		handle_pool_free(read_copy_pool, read);
		return;
	}
	if (asset->solid == 0)
		bof_load((BofHeader *)(buffer + data_offset), asset->name);
	else
		blo_instantiate((BloHeader *)(buffer + data_offset), asset->name);
	asset->state = ASSET_LOADED;
	callback[3] = 2;
	read->asset = 0;
	spawn_load_gate++;
}

/* A model that nobody waits for has been read: it is used in the next frame. */
void asset_read_done(u_char *buffer, AssetRead *read)
{
	read->data_offset = 0;
	if (cd_queue_head != 0)
		read->data_offset = cd_queue_head->start_offset;
	frame_callback_add(asset_read_use, (int)buffer, read);
}

/* The model of an entity to spawn is in memory: makes it a loaded one, unless another read did so already, and spawns the
   entity.  In the next frame the buffer goes too. */
void model_read_use(u_char *buffer, ModelRead *read, int *callback)
{
	SpawnEntry *entry;
	LevelNode *level;
	AssetRecord *asset;
	Model *model;
	int data_offset;

	if (read == 0) {
		if (callback[3] == 0) {
			heap_free_if_set(buffer);
			spawn_load_gate--;
		}
		return;
	}
	level = read->level;
	data_offset = read->data_offset;
	entry = read->entry;
	if (level_node_valid(level) == 0) {
		if (buffer != 0)
			heap_free_if_set(buffer);
		return;
	}
	asset = asset_find(object_name_entries[entry->model].name);
	if (asset != 0) {
		asset->state = ASSET_LOADED;
		model = named_node_lookup(object_name_entries[entry->model].name);
		if (model != 0) {
			model->last_use = MainGameData->ticks;
			heap_free_if_set(buffer);
			handle_pool_free(read_copy_pool, read);
			if (strncmp(object_name_entries[entry->model].name, "BOXFAL", 6) != 0)
				spawn_entry_start(entry, 1, level);
			return;
		}
	}
	if (buffer == 0) {
		if (asset != 0)
			asset->state = ASSET_FAILED;
		return;
	}
	blo_instantiate((BloHeader *)(buffer + data_offset), object_name_entries[entry->model].name);
	if (strncmp(object_name_entries[entry->model].name, "BOXFAL", 6) != 0)
		spawn_entry_start(entry, 1, level);
	callback[3] = 2;
	handle_pool_free(read_copy_pool, read);
	callback[2] = 0;
	spawn_load_gate++;
}

static char *class_name_found;	/* what entity_class_find looked for last */
OpenFile *nmc_buffer;	/* the level's .NMC file while it is read */
int AssetsLoaded;	/* how many of known_asset_slots are in use */

/* The model of an entity to spawn has been read: it is used in the next frame. */
void model_read_done(u_char *buffer, ModelRead *read)
{
	read->data_offset = 0;
	if (cd_queue_head != 0)
		read->data_offset = cd_queue_head->start_offset;
	frame_callback_add(model_read_use, (int)buffer, read);
}

/* How near the player must be for an entry to spawn: AT_DISTANCE, else what its class has, else 7000. */
void spawn_distance_set(SpawnEntry *entry)
{
	int class_index = class_number_find(object_name_entries[entry->model].name);

	if (class_index >= 0)
		entry->distance = entity_classes[class_index].active_range;
	else
		entry->distance = 7000;
	if (spawn_attribute_get(entry, AT_DISTANCE) != 0)
		entry->distance = spawn_attribute_get(entry, AT_DISTANCE);
}

/* Puts an entry's object into the level (a solid one with the script that lets it grow) and starts its script. */
int spawn_entry_start(SpawnEntry *entry, int solid, LevelNode *level)
{
	PlayerEntity *entity;
	FoundExport *found;
	GpThread *thread;

	entry->spawn_count++;
	entry->spawn_time = 0;
	if (named_node_lookup(object_name_entries[entry->model].name) == 0)
		return 0;
	if (!entry->unlimited) {
		spawn_distance_set(entry);
		enemies_to_spawn++;
	}
	if (strncmp(object_name_entries[entry->script].name, "DONTADD", 8) != 0
	    && strncmp(object_name_entries[entry->script].name, "dontadd", 8) != 0) {
		entity = entity_spawn(0, object_name_entries[entry->model].name);
		entry->entity = entity;
		entity->level = level;
		entity->spawn_entry = entry;
		if (solid == 1)
			gp_spawn_named(entity, "zoomup", "OBJ", 0);
		entity->position.vx = spawn_attribute_get(entry, AT_X);
		entity->position.vy = spawn_attribute_get(entry, AT_Y);
		entity->position.vz = spawn_attribute_get(entry, AT_Z);
		entity->home_position.vx = spawn_attribute_get(entry, AT_X);
		entity->home_position.vy = spawn_attribute_get(entry, AT_Y);
		entity->home_position.vz = spawn_attribute_get(entry, AT_Z);
		entity->as.spawned.attribute_16 = spawn_attribute_get(entry, 16);
		entity->as.spawned.attribute_17 = spawn_attribute_get(entry, 17);
		entity->as.spawned.attribute_18 = spawn_attribute_get(entry, 18);
		entity->as.spawned.attribute_19 = spawn_attribute_get(entry, 19);
		entity->arrival_flag = spawn_attribute_get(entry, AT_ARRIVAL_FLAG);
		entity->death_flag = spawn_attribute_get(entry, AT_DEATH_FLAG);
		entity->rotation.vy = spawn_attribute_get(entry, AT_HEADING);
		entity->rotation.vx = 0;
		entity->think = entity_think_first;
		entity->as.spawned.attribute_4 = spawn_attribute_get(entry, 4);
		entity->as.spawned.attribute_5 = spawn_attribute_get(entry, 5);
		entity->as.spawned.attribute_6 = spawn_attribute_get(entry, 6);
		((int *)entity->script_bytes)[0] = spawn_attribute_get(entry, 7);
		((int *)entity->script_bytes)[1] = spawn_attribute_get(entry, 8);
		((int *)entity->script_bytes)[2] = spawn_attribute_get(entry, 9);
		((int *)entity->script_bytes)[3] = spawn_attribute_get(entry, 10);
		entity->group = spawn_attribute_get(entry, AT_GROUP);
		entity->unused_attribute_12 = spawn_attribute_get(entry, 12);
		entity->surface_height = FAR_BELOW;
		found = gp_export_find_typed(object_name_entries[entry->script].name, "OBJ");
		if (found != 0) {
			if (MainGameData->test_entities != 0)
				found = gp_export_find_typed("SPNTEST", "OBJ");
			thread = gp_thread_allocate(&entity->scripts, found->section, found->index, 0, 0);
			strncpy(thread->name, entity->model->name, 8);
			return 0;
		}
		if (!entry->unlimited) {
			entity->think = entity_think_first;
			entity->frame_step = 256;
		} else {
			entity->think = 0;
			found = gp_export_find_typed("blonull", "OBJ");
			if (found != 0) {
				thread = gp_thread_allocate(&entity->scripts, found->section, found->index, 0, 0);
				strncpy(thread->name, entity->model->name, 8);
			}
			entity->frame_step = 256;
		}
	} else {
		entry->entity = 0;
	}
	return 0;
}

/* How urgent the reading of a model is: the nearer the player is to where it is wanted, the more; 0: not any more. */
int model_read_priority(u_char *buffer, ModelRead *read)
{
	int x = read->x - MainGameData->player->position.vx;
	int z;

	x = abs(x);
	z = read->z - MainGameData->player->position.vz;
	z = abs(z);
	if (x <= 23000 && z <= 23000) {
		z = z * z + x * x;
		z >>= 24;
		if (z < 7)
			return 8003 - z;
	}
	return 0;
}

/* Brings an entry's object into the level: starts to read its model if that is not loaded yet, else spawns the object, unless the
 * player is within 1000 of its place (a power-up spawns there too).  The entry's entity if there is one already, else 0. */
PlayerEntity *spawn_entry_prepare(SpawnEntry *entry, LevelNode *level)
{
	char path[128];
	AssetRecord *asset;
	AssetRead *asset_read;
	ModelRead *read;
	PlayerEntity *player;
	int object, size;
	int x, y, z;
	int distance_x, distance_y, distance_z;

	if (entry == 0)
		return 0;
	if (entry->entity != 0)
		return entry->entity;
	asset = asset_find(object_name_entries[entry->model].name);
	if (asset == 0)
		return 0;
	if (asset->state == ASSET_FAILED) {
		if (asset->solid != 1)
			return 0;
		for (object = 0; object < level->header->object_count; object++) {
			if (strcmp(asset->name, level->objects[object].name) == 0)
				break;
		}
		if (object >= level->header->object_count)
			return 0;
		asset->state = ASSET_ABSENT;
	}
	if (asset->state == ASSET_READING)
		return 0;
	if (asset->state == ASSET_ABSENT) {
		if (spawn_load_gate != 0)
			return 0;
		switch (asset->solid) {
		case 0:
			strcpy(path, file_lookup(asset->name, "BOF"));
			asset->state = ASSET_READING;
			asset_read = handle_pool_allocate(read_copy_pool);
			asset_read->asset = asset;
			file_read_whole_in_background(path, asset_read_done, (int)asset_read, 1, "levgrid.c", 810, 1, 0, spawn_attribute_get(entry, AT_PRIORITY));
			return 0;
		case 1:
			sprintf(path, "LEVEL1\\BLO\\%s.BLO", asset->name);
			for (object = 0; object < level->header->object_count; object++) {
				if (strcmp(asset->name, level->objects[object].name) == 0)
					break;
			}
			if (object < level->header->object_count) {
				read = handle_pool_allocate(read_copy_pool);
				read->entry = entry;
				read->level = level;
				read->x = spawn_attribute_get(entry, AT_X);
				read->y = spawn_attribute_get(entry, AT_Y);
				read->z = spawn_attribute_get(entry, AT_Z);
				asset->state = ASSET_READING;
				size = level->objects[object].file_size;
				if (spawn_attribute_get(entry, AT_PRIORITY) != 0)
					file_read_span_in_background(level->file, level->objects[object].file_offset, size, model_read_done, 0,
					    (int)read, 0, 0, spawn_attribute_get(entry, AT_PRIORITY), "levgrid.c", 838, 0, 1);
				else
					file_read_span_in_background(level->file, level->objects[object].file_offset, size, model_read_done, 0,
					    (int)read, 0, 0, (int)model_read_priority, "levgrid.c", 842, 0, 1);
				return 0;
			}
			sprintf(path, "LEVEL1\\BLO\\%s.BLO", asset->name);
			asset->state = ASSET_READING;
			asset_read = handle_pool_allocate(read_copy_pool);
			asset_read->asset = asset;
			file_read_whole_in_background(path, asset_read_done, (int)asset_read, 1, "levgrid.c", 859, 1, 0, spawn_attribute_get(entry, AT_PRIORITY));
			return 0;
		}
	}
	if (named_node_lookup(object_name_entries[entry->model].name) == 0) {
		asset->state = ASSET_FAILED;
		return 0;
	}
	x = spawn_attribute_get(entry, AT_X);
	y = spawn_attribute_get(entry, AT_Y);
	z = spawn_attribute_get(entry, AT_Z);
	player = MainGameData->player;
	distance_x = ABS(x - player->position.vx);
	distance_y = ABS(y - player->position.vy);
	distance_z = ABS(z - player->position.vz);
	if (!(object_name_entries[entry->model].name[0] == 'P' && object_name_entries[entry->model].name[1] == 'U')
	    && MainGameData->test_entities == 0
	    && distance_x * distance_x + distance_z * distance_z + distance_y * distance_y < 1000000)
		return 0;
	spawn_entry_start(entry, asset->solid, level);
	return 0;
}

/* An unfinished stub behind spawn_entry_prepare: empty, nothing calls it. */
void spawn_prepare_unfinished(void) { }

/* The tables of a level's .NMC file, empty; without another level the player starts again where the game says. */
NmcLevel *nmc_state_init(void)
{
	NmcLevel *level = heap_allocate_array(sizeof(NmcLevel), 1);
	int number;

	if (first_of_levels == 0)
		MainGameData->restart_position = MainGameData->start_position;
	level->spawn_count = 0;
	level->spawn_entries = 0;
	for (number = 0; number < 256; number++) {
		level->waypoints[number].flags = 0;
		level->waypoints[number].x = 0;
		level->waypoints[number].y = 0;
		level->waypoints[number].z = 0;
	}
	return level;
}

/* Script natives that were never written; no script calls them. */
int gp_unfinished_native_543(void) { }
int gp_unfinished_native_693(void) { }

/* Frees what a level's .NMC file gave it. */
void level_saved_free(LevelNode *level)
{
	if (level->saved != 0)
		heap_free_if_set(level->saved);
}

/* Script natives that were never written (the unlisted ones are in no table); no script calls them. */
void gp_unfinished_native_unlisted_23(void) { }
int gp_unfinished_native_700(void) { }
int gp_unfinished_native_696(void) { }
int gp_unfinished_native_697(void) { return GP_NEXT; }
void gp_unfinished_native_unlisted_24(void) { }

/* An unfinished stub: empty; the main loop calls it when a level is left. */
void level_leave_unfinished(void) { }

/* The state of the model's file of this name, or -1.  Nothing calls it. */
int asset_state_get(char *name)
{
	int index;

	for (index = 0; index < AssetsLoaded; index++)
		if (strcmp(known_asset_slots[index].name, name) == 0)
			return known_asset_slots[index].state;
	return -1;
}

/* What is known of the model's file of this name, or 0. */
AssetRecord *asset_find(char *name)
{
	int index;

	for (index = 0; index < AssetsLoaded; index++)
		if (strcmp(known_asset_slots[index].name, name) == 0)
			return &known_asset_slots[index];
	return 0;
}

/* Is the model of this name a solid one (a .BLO file)?  -1: it is not known. */
int asset_solid_get(char *name)
{
	int index;

	for (index = 0; index < AssetsLoaded; index++)
		if (strcmp(known_asset_slots[index].name, name) == 0)
			return known_asset_slots[index].solid;
	return -1;
}

/* Notes the name of a model file if it is new; some enemies get another unused_priority than the rest. */
void object_register(char *name, int solid)
{
	int index;
	char message[64];

	if (strlen(name) > sizeof(known_asset_slots[0].name))
		return;
	for (index = 0; index < AssetsLoaded; index++) {
		if (solid == known_asset_slots[index].solid && strcmp(known_asset_slots[index].name, name) == 0)
			return;
	}
	strcpy(known_asset_slots[AssetsLoaded].name, name);
	known_asset_slots[AssetsLoaded].solid = solid;
	known_asset_slots[AssetsLoaded].unused_priority = 128;
	if (solid == 0) {
		if (strncmp(name, "HOVER", 8) == 0)
			known_asset_slots[AssetsLoaded].unused_priority = 135;
		if (strncmp(name, "TANK", 8) == 0)
			known_asset_slots[AssetsLoaded].unused_priority = 130;
		if (strncmp(name, "ANT", 8) == 0)
			known_asset_slots[AssetsLoaded].unused_priority = 130;
		if (strncmp(name, "KFC", 8) == 0)
			known_asset_slots[AssetsLoaded].unused_priority = 200;
		if (strncmp(name, "PEAR2", 8) == 0)
			known_asset_slots[AssetsLoaded].unused_priority = 131;
		if (strncmp(name, "EYEBOT2", 8) == 0)
			known_asset_slots[AssetsLoaded].unused_priority = 80;
		if (strncmp(name, "EYEBOT", 8) == 0)
			known_asset_slots[AssetsLoaded].unused_priority = 70;
	}
	AssetsLoaded++;
	if (AssetsLoaded >= 300) {
		sprintf(message, "numobjfiles more than %d adding %s type %d!\n", 300, name, solid);
		error_report(message);
	}
}

/* Forget a model's file; the last record takes its place. */
void asset_remove(char *name, int solid)
{
	int index;

	for (index = 0; index < AssetsLoaded; index++) {
		if (solid == known_asset_slots[index].solid && strcmp(known_asset_slots[index].name, name) == 0) {
			memory_copy(&known_asset_slots[index], &known_asset_slots[AssetsLoaded - 1], sizeof(AssetRecord));
			AssetsLoaded--;
			break;
		}
	}
}

/* The .BLO file of a model is no longer loaded. */
void solid_asset_unload(Model *model)
{
	int index;

	for (index = 0; index < AssetsLoaded; index++) {
		if (strcmp(known_asset_slots[index].name, model->name) == 0 && known_asset_slots[index].solid == 1) {
			known_asset_slots[index].state = ASSET_ABSENT;
			break;
		}
	}
}

/* The .BOF file of a model is no longer loaded. */
void jointed_asset_unload(Model *model)
{
	int index;

	for (index = 0; index < AssetsLoaded; index++) {
		if (strcmp(known_asset_slots[index].name, model->name) == 0 && known_asset_slots[index].solid == 0) {
			known_asset_slots[index].state = ASSET_ABSENT;
			break;
		}
	}
}

/* The number, from 1, of the object of this name in the loaded level that has it; 0: none has. */
int level_object_find(char *name)
{
	LevelNode *level;
	int index;

	for (level = first_of_levels; level != 0; level = level->next)
		for (index = 0; index < level->header->object_count; index++)
			if (strcmp(level->objects[index].name, name) == 0)
				return index + 1;
	return 0;
}

/* The first entry of a level's list that spawns the model of this name, or 0. */
SpawnEntry *spawn_entry_find(NmcLevel *level, char *name)
{
	SpawnEntry *entry;

	if (level->spawn_count != 0)
		for (entry = level->spawn_entries; entry != 0; entry = entry->next)
			if (strcmp(object_name_entries[entry->model].name, name) == 0)
				return entry;
	return 0;
}

/* Makes the named objects of a level's .BLF file things to spawn; how many are new. */
int nmc_spawn_blf_objects(LevelNode *level, NmcLevel *saved)
{
	SpawnEntry *entry;
	int index, number, distance;
	int count = 0;

	for (index = 0; index < level->header->object_count; index++) {
		if (level->objects[index].name[0] >= 'A' && level->objects[index].name[0] <= 'Z') {
			entry = spawn_entry_find(saved, level->objects[index].name);
			if (entry == 0) {
				entry = heap_allocate_array(sizeof(SpawnEntry), 1);
				entry->model = object_name_intern(level->objects[index].name);
				entry->script = object_name_intern(level->objects[index].script);
				entry->next = saved->spawn_entries;
				entry->previous = 0;
				count++;
				if (entry->next != 0)
					entry->next->previous = entry;
				saved->spawn_entries = entry;
				saved->spawn_count++;
			} else {
				object_name_release(entry->script);
				entry->script = object_name_intern(level->objects[index].script);
			}
			entry->entity = 0;
			entry->spawn_count = 0;
			entry->kind = SPAWN_OTHER;
			if (strncmp(object_name_entries[entry->model].name, "BABE", 4) == 0
			    || strncmp(object_name_entries[entry->model].name, "CAGE", 4) == 0) {
				if (strncmp(object_name_entries[entry->model].name, "BABE", 4) == 0)
					number = AT_BABE;
				else
					number = AT_CAGE_BABE;
				if (spawn_attribute_get(entry, number) != 0)
					entry->kind = SPAWN_BABE;
				else
					entry->kind = SPAWN_OTHER;
			}
			if (level->objects[index].radius > 20000) {
				entry->distance = MainGameData->draw_distance + 21792;
			} else {
				distance = level->draw_distance + 1536;
				entry->distance = distance + level->objects[index].radius;
			}
			if (spawn_attribute_get(entry, AT_DISTANCE) != 0)
				entry->distance = spawn_attribute_get(entry, AT_DISTANCE);
			spawn_attribute_set(entry, AT_X, level->objects[index].x - level->offset.vx);
			spawn_attribute_set(entry, AT_Y, level->objects[index].y - level->offset.vy);
			spawn_attribute_set(entry, AT_Z, level->objects[index].z - level->offset.vz);
			entry->unlimited = 1;
			spawn_attribute_set(entry, AT_HEADING, 0);
			entry->spawn_time = 0;
		}
	}
	return count;
}

/* Enters the models of a level's own objects among the files. */
void level_objects_register(LevelNode *level)
{
	int index;

	for (index = 0; index < level->header->object_count; index++)
		if (level->objects[index].name[0] >= 'A' && level->objects[index].name[0] <= 'Z')
			object_register(level->objects[index].name, 1);
}

/* Load the .NMC file of a level; the first level waits until it is here. */
void nmc_level_load(char *name, LevelNode *level)
{
	nmc_level_read(name, level);
	if (level == first_of_levels && MainGameData->next_level_joins == 0) {
		while (level->loaded != LEVEL_LOADED) {
			cd_queue_service();
			frame_callbacks_run();
			cd_queue_pump(0);
		}
		MainGameData->level_file_ready = 1;
	}
	cd_queue_pump(0);
	if (level->saved == (NmcLevel *)-1)
		level->saved = 0;
}

/* The crate of a level that this one stands on: less than 50 to the side and up to 2000 below it (y grows downwards); 0: none. */
SpawnEntry *crate_slot_find(NmcLevel *level, SpawnEntry *entry)
{
	int x = spawn_attribute_get(entry, AT_X);
	int y = spawn_attribute_get(entry, AT_Y);
	int z = spawn_attribute_get(entry, AT_Z);
	int distance_x, distance_y, distance_z;
	SpawnEntry *other;

	for (other = level->spawn_entries; other != 0; other = other->next)
		if (other->unlimited != 0 && object_name_entries[other->model].name[0] == 'B'
		    && object_name_entries[other->model].name[1] == 'O' && object_name_entries[other->model].name[2] == 'X') {
			distance_x = ABS(spawn_attribute_get(other, AT_X) - x);
			distance_y = spawn_attribute_get(other, AT_Y) - y;	/* nothing uses it */
			distance_z = ABS(spawn_attribute_get(other, AT_Z) - z);
			if (other->spawn_time != NEVER_AGAIN && distance_x < 50 && distance_z < 50 && spawn_attribute_get(other, AT_Y) > y
			    && spawn_attribute_get(other, AT_Y) < y + 2000)
				return other;
		}
	return 0;
}

/* Script natives that were never written (the unlisted ones are in no table); no script calls them. */
void gp_unfinished_native_unlisted_25(void) { }
void gp_unfinished_native_unlisted_26(void) { }
int gp_unfinished_native_unlisted_27(void) { return GP_NEXT; }
void gp_unfinished_native_unlisted_28(void) { }
int gp_unfinished_native_565(void) { }
void gp_unfinished_native_unlisted_29(void) { }

/* The number of the level of this name, or -1. */
int level_number_find(char *name)
{
	int number;

	for (number = 0; level_names[number] != 0; number++)
		if (strcmp(level_names[number], name) == 0)
			return number;
	return -1;
}

/* Starts a level: the reads under way are finished first, then the level to go to becomes the one played. */
void InitLevel(void *buffer)
{
	MainGameData->unused_level_word = 0;
	MainGameData->unused_level_started = 1;
	loader_run_until_idle("levgrid.c", 1795, "InitLevel");
	if (MainGameData->next_level == -1)	/* none is chosen */
		MainGameData->level_number = -1;
	else
		MainGameData->level_number = MainGameData->next_level;
	GameLoading = -1;
}

/* Script native 692: never written; no script calls it. */
int gp_unfinished_native_692(void) { }

/* Reads a waypoint of a level, of the first one when none is given. */
void level_waypoint_read(int number, Waypoint *place, LevelNode *level)
{
	if (level == 0)
		level = first_of_levels;
	place->x = level->saved->waypoints[number].x;
	place->y = level->saved->waypoints[number].y;
	place->z = level->saved->waypoints[number].z;
	place->flags = level->saved->waypoints[number].flags;
}

/* An unfinished stub: empty; DrawBLF calls it, with three zeros, once the cells near the player are read. */
void cells_update_unfinished(int unused_first, int unused_second, int unused_third) { }

/* Script natives that were never written; no script calls them. */
int gp_unfinished_native_623(void) { }
int gp_unfinished_native_622(void) { }
int gp_unfinished_native_621(void) { }
int gp_unfinished_native_620(void) { }
int gp_unfinished_native_619(void) { }
int gp_unfinished_native_618(void) { }
int gp_unfinished_native_617(void) { }
int gp_unfinished_native_616(void) { }
int gp_unfinished_native_624(void) { }

/* Forgets the models from this number on; with preloaded 1 it makes loaded models of those that came with the level's
   preloaded data.  Then the data that was read ahead goes. */
void asset_flush(int first, int preloaded)
{
	char path[64];
	u_long *data;
	int index;

	for (index = first; index < AssetsLoaded; index++) {
		known_asset_slots[index].state = ASSET_ABSENT;
		known_asset_slots[index].preloaded = 0;
		if (preloaded == 1) {
			if (known_asset_slots[index].solid == 0)
				sprintf(path, "LEVEL1\\PRELOAD\\%s.BOF", known_asset_slots[index].name);
			else
				sprintf(path, "LEVEL1\\PRELOAD\\%s.BLO", known_asset_slots[index].name);
			lfs_file_size(path);
			data = gp_loaded_data + (lfs_dat_offset(path) - span_preloaded_position) / 4;
			if (data != 0) {
				known_asset_slots[index].preloaded = 1;
				if (known_asset_slots[index].solid == 0)
					bof_load((BofHeader *)data, known_asset_slots[index].name);
				else
					blo_instantiate((BloHeader *)data, known_asset_slots[index].name);
				known_asset_slots[index].state = ASSET_LOADED;
			}
		}
	}
	file_load_span(0, 0);
	file_load2(0);
}

/* Script native: what spawned the entity spawns the next one after this many ticks (argument 0); negative: never. */
int gp_own_spawn_delay_set(void)
{
	PlayerEntity *entity = driven_entity;

	if (entity != 0 && entity->spawn_entry != 0) {
		if (gp_arg0 < 0)
			entity->spawn_entry->spawn_time = NEVER_AGAIN;
		else
			entity->spawn_entry->spawn_time = MainGameData->ticks + gp_arg0;
	}
	return GP_NEXT;
}

/* Script native 78: the same; no script calls it. */
int gp_own_spawn_delay_set_2(void)
{
	return gp_own_spawn_delay_set();
}

/* Script native: sets an attribute, 14 + argument 0, of what spawned the entity to argument 1. */
int gp_own_attribute_set(void)
{
	PlayerEntity *entity = driven_entity;

	if (entity != 0 && entity->spawn_entry != 0)
		spawn_attribute_set(entity->spawn_entry, gp_arg0 + 14, gp_arg1);
	return GP_NEXT;
}

/* Script native: result = an attribute, 14 + argument 0, of what spawned the entity. */
int gp_own_attribute_get(void)
{
	PlayerEntity *entity = driven_entity;

	if (entity != 0 && entity->spawn_entry != 0)
		gp_thread->result = spawn_attribute_get(entity->spawn_entry, gp_arg0 + 14);
	return GP_NEXT;
}

/* Frees an entity; what spawned it spawns the next one after this many ticks; negative: never. */
void entity_free_for_ticks(PlayerEntity *entity, int ticks)
{
	SpawnEntry *entry = entity->spawn_entry;

	if (entry != 0) {
		if (ticks < 0)
			entry->spawn_time = NEVER_AGAIN;
		else
			entry->spawn_time = MainGameData->ticks + ticks;
	}
	entity_free(entity, 0);
}

/* Script native 645: never written; no script calls it. */
int gp_unfinished_native_645(void) { }

static int class_index_found = 0;

/* The number of the kind of entity of this name; -1: there is none.  The last answer is kept. */
int entity_class_find(char *name)
{
	EntityClass *class;

	if (name == 0) {
		class_index_found = -1;
		class_name_found = (char *)-1;
		return -1;
	}
	if (name == class_name_found)
		return class_index_found;
	class_name_found = name;
	class_index_found = 0;
	for (class = entity_classes; class->name[0] != 0; class++) {
		if (strncmp(name, class->name, 8) == 0)
			return class_index_found;
		class_index_found++;
	}
	return class_index_found = -1;
}

/* Adds what a record of a level's .NMC file describes to what the level can spawn; returns the record's size.  Left out
   are the names no model has, the BABE16 of FORT7 and five things of DESRTANT, known by their places. */
int nmc_spawn_record(NmcLevel *level, int unused_argument, LevelNode *node, NmcRecord *record, int with_attributes)
{
	char name[9];
	unsigned char *mask;
	SpawnEntry *entry;
	int attribute, count, size;

	count = 0;
	mask = record->attribute_mask;
	for (attribute = 0; attribute < 36; attribute++)
		if ((attribute < 23 || attribute > 30) && (mask[attribute >> 3] >> (attribute & 7) & 1))
			count++;
	size = sizeof(NmcRecord) + count * 4;
	if (strcmp(level_names[node->number], "FORT7") == 0 && strncmp(record->model, "BABE16", 6) == 0)
		return size;
	if (record->model[0] < 'A' || record->model[0] > 'Z')
		return size;
	memory_copy(name, record->model, 8);
	name[8] = 0;
	if (asset_solid_get(name) < 0)
		return size;
	entry = heap_allocate_array(sizeof(SpawnEntry), 1);
	entry->model = object_name_intern(name);
	memory_copy(name, record->script, 8);
	name[8] = 0;
	entry->script = object_name_intern(name);
	if (with_attributes != 0) {
		memory_copy(entry->attribute_mask, record->attribute_mask, 5);
		entry->attributes = 0;
		record++;
		if (count != 0) {
			entry->attributes = heap_allocate_clear(count * 4, 0, 1);
			memory_copy(entry->attributes, record, count * 4);
		}
	}
	if (strcmp(level_names[node->number], "DESRTANT") == 0
	    && ((spawn_attribute_get(entry, AT_X) == 44689 && spawn_attribute_get(entry, AT_Y) == -648 && spawn_attribute_get(entry, AT_Z) == 2171)
	    || (spawn_attribute_get(entry, AT_X) == 40065 && spawn_attribute_get(entry, AT_Y) == -706 && spawn_attribute_get(entry, AT_Z) == 7717)
	    || (spawn_attribute_get(entry, AT_X) == 39233 && spawn_attribute_get(entry, AT_Y) == -591 && spawn_attribute_get(entry, AT_Z) == 7333)
	    || (spawn_attribute_get(entry, AT_X) == 36189 && spawn_attribute_get(entry, AT_Y) == -747 && spawn_attribute_get(entry, AT_Z) == 5763)
	    || (spawn_attribute_get(entry, AT_X) == 35778 && spawn_attribute_get(entry, AT_Y) == -747 && spawn_attribute_get(entry, AT_Z) == 7400))) {
		if (entry->attributes != 0)
			heap_free_if_set(entry->attributes);
		object_name_release(entry->model);
		object_name_release(entry->script);
		heap_free_if_set(entry);
		return size;
	}
	spawn_attribute_set(entry, AT_X, spawn_attribute_get(entry, AT_X) - node->offset.vx);
	spawn_attribute_set(entry, AT_Y, spawn_attribute_get(entry, AT_Y) - node->offset.vy);
	spawn_attribute_set(entry, AT_Z, spawn_attribute_get(entry, AT_Z) - node->offset.vz);
	spawn_distance_set(entry);
	entry->spawn_count = 0;
	entry->unlimited = 0;
	entry->kind = SPAWN_ENEMY;
	if (strncmp(object_name_entries[entry->model].name, "BABE", 4) == 0
	    || strncmp(object_name_entries[entry->model].name, "CAGE", 4) == 0) {
		if (spawn_attribute_get(entry, strncmp(object_name_entries[entry->model].name, "BABE", 4) == 0 ? AT_BABE : AT_CAGE_BABE) != 0)
			entry->kind = SPAWN_BABE;
		else
			entry->kind = SPAWN_OTHER;
	} else {
		if (strncmp(object_name_entries[entry->model].name, "PU", 2) == 0)
			entry->kind = SPAWN_POWERUP;
		if (strncmp(object_name_entries[entry->model].name, "TRIG", 4) == 0)
			entry->kind = SPAWN_OTHER;
		if (strcmp(object_name_entries[entry->model].name, "KFC") == 0)
			entry->kind = SPAWN_OTHER;
		if (strncmp(object_name_entries[entry->model].name, "OXYGEN", 6) == 0)
			entry->kind = SPAWN_OTHER;
		if (strncmp(object_name_entries[entry->model].name, "MINE", 4) == 0)
			entry->kind = SPAWN_OTHER;
		if (strncmp(object_name_entries[entry->model].name, "SAVEPNT", 7) == 0)
			entry->kind = SPAWN_OTHER;
		if (strncmp(object_name_entries[entry->script].name, "FLTMINE", 7) == 0)
			entry->kind = SPAWN_OTHER;
		if (strcmp(object_name_entries[entry->model].name, "BABCHKN") == 0)
			entry->kind = SPAWN_OTHER;
	}
	entry->spawn_time = 0;
	entry->entity = 0;
	entry->next = level->spawn_entries;
	entry->previous = 0;
	if (entry->next != 0)
		entry->next->previous = entry;
	level->spawn_entries = entry;
	level->spawn_count++;
	return size;
}

/* Counts the babes and enemies of the levels that are drawn. */
void babes_and_enemies_count(void)
{
	LevelNode *level;
	SpawnEntry *entry;
	int number;

	MainGameData->babes_freed = 0;
	MainGameData->babes_left = 0;
	MainGameData->enemies_left = 0;
	MainGameData->enemies_killed = 0;
	if (MainGameData->test_entities != 0)
		debug_hook();
	for (level = first_of_levels; level != 0; level = level->next) {
		if (level->loaded == LEVEL_LOADED && level->visible == 1 && level->number != 48) {
			for (entry = level->saved->spawn_entries; entry != 0; entry = entry->next) {
				if (entry->kind == SPAWN_BABE) {
					number = strncmp(object_name_entries[entry->model].name, "BABE", 4) == 0 ? AT_BABE : AT_CAGE_BABE;
					if (spawn_attribute_get(entry, number) != 0) {
						if (MainGameData->babes[spawn_attribute_get(entry, number)] == 0)
							MainGameData->babes_left++;
						if (MainGameData->babes[spawn_attribute_get(entry, number)] == 1)
							MainGameData->babes_freed++;
					}
				} else if (!entry->unlimited && entry->kind == SPAWN_ENEMY) {
					if (entry->spawn_time == NEVER_AGAIN) {
						MainGameData->enemies_killed++;
					} else if (asset_solid_get(object_name_entries[entry->model].name) >= 0) {
						if (MainGameData->test_entities != 0)
							debug_hook();
						MainGameData->enemies_left++;
					}
				}
			}
		}
	}
	if (strcmp(level_names[first_of_levels->number], "FORT5") == 0) {
		MainGameData->enemies_left = 1;
		MainGameData->enemies_killed = 0;
	}
}

/* Takes the models of a level's own objects off the files. */
void level_objects_release(LevelNode *level)
{
	int index;

	for (index = 0; index < level->header->object_count; index++)
		asset_remove(level->objects[index].name, 1);
}

int collision_version;	/* the version of the .NMC file */

/* A part of a colour in an .NMC file: a byte each. */
#define nmc_colour(cursor, i) (((u_char *)(cursor))[i])

/* the parts of an .NMC file, by their kind */
#define NMC_VERSION 1
#define NMC_BACKGROUND 2
#define NMC_EMPTY 3
#define NMC_BOUNDS 4	/* not used */
#define NMC_SPAWNS 5	/* the waypoints and what is spawned */
#define NMC_START 7	/* where the player begins, in files before version 18 */
#define NMC_UNUSED_8 8
#define NMC_BACKGROUND_COLOUR 9
#define NMC_FLAGS 10	/* the flags that are set from the start */
#define NMC_SKY 12
#define NMC_SKY_COLOUR 13
#define NMC_SKY_TRANSPARENT 14
#define NMC_SKY_BLEND 15
#define NMC_SKY_SCROLL 16
#define NMC_SKY_DOME 17
#define NMC_COVER_COLOUR 18	/* what lies over the picture under water */
#define NMC_COVER_BLEND 19
#define NMC_UNUSED_20 20
#define NMC_UNUSED_21 21
#define NMC_DISTANCE 22	/* how far one sees */
#define NMC_END 255

/* Reads a level's .NMC file, a list of parts with a kind and an unused word before each: how its sky and background look,
   how far one sees, the flags set from the start, where the player enters, and the entities that will be spawned.  The
   file's version (18 on the disc) tells how much of the last part there is.  With the first level the player is put in
   place too, or where a saved game says. */
void nmc_parse(int unused_buffer, NmcRead *read)
{
	LevelNode *level;
	NmcLevel *saved;
	SpawnEntry *entry, *dead;
	char name[80];
	int *cursor;
	char *records;
	int first_asset, offset, count, index, number, size;

	level = read->level;
	offset = read->data_offset;
	handle_pool_free(read_copy_pool, read);
	saved = level->saved = heap_allocate_array(sizeof(NmcLevel), 1);
	first_asset = AssetsLoaded;
	MainGameData->next_level_joins = 0;
	MainGameData->level_file_ready = 1;
	level->ready = 1;
	level->draw_distance = 3500;
	cursor = (int *)level->read_buffer + offset / 4;
	for (;;) {
		int kind = *cursor;

		cursor += 2;
		switch (kind) {
		case NMC_VERSION:
			collision_version = *cursor++;
			continue;
		case NMC_SKY:
			MainGameData->sky = *cursor++;
			continue;
		case NMC_SKY_COLOUR:
			MainGameData->sky_top_red = nmc_colour(cursor, 0);
			MainGameData->sky_top_green = nmc_colour(cursor, 1);
			MainGameData->sky_top_blue = nmc_colour(cursor, 2);
			cursor++;
			continue;
		case NMC_SKY_TRANSPARENT:
			MainGameData->sky_half_transparent = *cursor++;
			continue;
		case NMC_SKY_BLEND:
			MainGameData->sky_blend = *cursor++;
			continue;
		case NMC_SKY_SCROLL:
			MainGameData->sky_scroll_shift = *cursor++;
			continue;
		case NMC_SKY_DOME:
			MainGameData->sky_dome_shown = *cursor++;
			continue;
		case NMC_COVER_COLOUR:
			MainGameData->cover_red = nmc_colour(cursor, 0);
			MainGameData->cover_green = nmc_colour(cursor, 1);
			MainGameData->cover_blue = nmc_colour(cursor, 2);
			cursor++;
			continue;
		case NMC_COVER_BLEND:
			MainGameData->cover_blend = *cursor++;
			continue;
		case NMC_UNUSED_20:
			MainGameData->unused_level_value = *cursor++;
			continue;
		case NMC_UNUSED_21:
			MainGameData->unused_level_value_2 = *cursor++;
			continue;
		case NMC_DISTANCE:
			level->draw_distance = *cursor++;
			if (level->draw_distance == 0)
				level->draw_distance = 3500;
			if (level == first_of_levels && level->next == 0) {
				MainGameData->cell_distance = (MainGameData->draw_distance = MainGameData->wanted_distance = level->draw_distance) + 7000;
			}
			continue;
		case NMC_FLAGS:
			memory_copy(level->flag_numbers, cursor, 128);
			cursor += 32;
			for (number = 0; number < 64; number++)
				if (level->flag_numbers[number] != 0)
					level->flags[level->flag_numbers[number]] = 1;
			continue;
		case NMC_BACKGROUND:
			strncpy(name, (char *)cursor, 8);
			cursor += 2;
			name[8] = 0;
			level->background = background_number_find(name);
			continue;
		case NMC_BACKGROUND_COLOUR:
			level->background_red = cursor[0];
			level->background_green = cursor[1];
			level->background_blue = cursor[2];
			cursor += 3;
			continue;
		case NMC_EMPTY:
			continue;
		case NMC_BOUNDS:
			cursor += 11;
			MainGameData->unused_level_bounds = 1;
			continue;
		case NMC_START:
			if (start_number != 0)
				start_number = 0;
			if (level == first_of_levels || first_of_levels == 0) {
				memory_copy(&MainGameData->restart_position.vx, cursor, 16);
				MainGameData->player->position = MainGameData->restart_position;
				safe_places_restart();
			}
			memory_copy(saved->starts, cursor, sizeof(saved->starts));
			cursor += 12;
			if (level == first_of_levels || first_of_levels == 0) {
				PlayerStartPositionX = MainGameData->player->position.vx;
				PlayerStartPositionZ = MainGameData->player->position.vz;
			}
			if (level == first_of_levels || first_of_levels == 0) {
				aim_base_heading = MainGameData->start_headings[0] = *cursor;
				saved->start_headings[0] = *cursor;
			}
			cursor++;
			if (restored_game_flags & PLACE_RESTORED && collision_version < 18) {
				aim_base_heading = MainGameData->start_headings[0] = saved_place_rotation.vy;
				MainGameData->player->position = MainGameData->restart_position = player_saved_point;
				PlayerStartPositionX = MainGameData->player->position.vx;
				PlayerStartPositionZ = MainGameData->player->position.vz;
				restored_game_flags &= ~PLACE_RESTORED;
			}
			start_number = 0;
			level->start_position = MainGameData->restart_position;
			if (level == first_of_levels || first_of_levels == 0)
				safe_places_restart();
			continue;
		case NMC_UNUSED_8:
			cursor += 4;
			continue;
		case NMC_SPAWNS:
			saved->spawn_entries = 0;
			saved->spawn_count = 0;
			if (collision_version < 11) {
				memory_copy(saved, cursor, 4108);
				cursor += 1027;
			}
			if (collision_version == 11) {
				memory_copy(saved, cursor, 4428);
				cursor += 1107;
			}
			if (collision_version == 12) {
				memory_copy(saved, cursor, 4);
				cursor += 2;
				memory_copy(&saved->unused_word, cursor, 4);
				cursor++;
				memory_copy(saved->waypoints, cursor, 4096);
				cursor += 1344;
				memory_copy(saved->unused_block, cursor, 256);
				cursor += 64;
			}
			if (collision_version == 13) {
				memory_copy(saved, cursor, 4);
				cursor += 2;
				memory_copy(&saved->unused_word, cursor, 4);
				cursor++;
				memory_copy(saved->waypoints, cursor, 4096);
				cursor += 1344;
				memory_copy(saved->unused_block, cursor, 256);
				cursor += 64;
			}
			if (collision_version == 14 || collision_version == 15 || collision_version == 16) {
				memory_copy(saved, cursor, 4108);
				cursor += 1347;
				memory_copy(saved->unused_block, cursor, 360);
				cursor += 90;
			}
			if (collision_version == 17) {
				memory_copy(saved, cursor, 4468);
				cursor += 1117;
			}
			if (collision_version >= 18) {
				memory_copy(saved, cursor, sizeof(NmcLevel));
				saved->starts[0].vx -= level->offset.vx;
				saved->starts[0].vy -= level->offset.vy;
				saved->starts[0].vz -= level->offset.vz;
				saved->starts[1].vx -= level->offset.vx;
				saved->starts[1].vy -= level->offset.vy;
				saved->starts[1].vz -= level->offset.vz;
				saved->starts[2].vx -= level->offset.vx;
				saved->starts[2].vy -= level->offset.vy;
				saved->starts[2].vz -= level->offset.vz;
				memory_copy(&MainGameData->restart_position.vx, saved->starts, sizeof(saved->starts));
				memory_copy(MainGameData->start_headings, saved->start_headings, sizeof(saved->start_headings));
				cursor += sizeof(NmcLevel) / 4;
				if (level == first_of_levels || first_of_levels == 0 || first_of_levels->loaded == LEVEL_LEAVING) {
					MainGameData->player->position = MainGameData->restart_position = saved->starts[start_number];
					aim_base_heading = MainGameData->start_headings[0] = saved->start_headings[start_number];
				}
				if (restored_game_flags & PLACE_RESTORED) {
					aim_base_heading = MainGameData->start_headings[0] = saved_place_rotation.vy;
					MainGameData->player->position = MainGameData->restart_position = player_saved_point;
					restored_game_flags &= ~PLACE_RESTORED;
				}
				if (level == first_of_levels || first_of_levels == 0) {
					PlayerStartPositionX = MainGameData->player->position.vx;
					PlayerStartPositionZ = MainGameData->player->position.vz;
				}
				level->start_position = MainGameData->restart_position;
				if (restored_game_flags & PLACE_RESTORED) {
					aim_base_heading = saved_place_rotation.vy;
					MainGameData->player->position = player_saved_point;
					PlayerStartPositionX = MainGameData->player->position.vx;
					PlayerStartPositionZ = MainGameData->player->position.vz;
					restored_game_flags &= ~PLACE_RESTORED;
				}
				if (level == first_of_levels || first_of_levels == 0)
					safe_places_restart();
			}
			start_number = 0;
			for (number = 0; number < 256; number++)
				if (saved->waypoints[number].x != 0 || saved->waypoints[number].z != 0) {
					saved->waypoints[number].x -= level->offset.vx;
					saved->waypoints[number].y -= level->offset.vy;
					saved->waypoints[number].z -= level->offset.vz;
				}
			count = saved->spawn_count;
			saved->spawn_entries = 0;
			saved->spawn_count = 0;
			level_objects_register(level);
			if (count != 0) {
				debug_hook();
				size = 0;
				records = (char *)cursor;
				entity_class_find(0);
				for (index = 0; index < count; index++)
					size += nmc_spawn_record(saved, collision_version, level, (NmcRecord *)(records + size), 1);
				debug_hook();
				count = saved->spawn_count;
			}
			count += nmc_spawn_blf_objects(level, saved);
			level->enemy_count = 0;
			for (entry = level->saved->spawn_entries; entry != 0; entry = entry->next)
				if (entry->kind == SPAWN_ENEMY)
					level->enemy_count++;
			saved->spawn_count = count;
			if (stored_level_records[level->number].spawn_count == 0)
				continue;
			restored_game_flags &= ~GAME_RESTORED;
			if (count == stored_level_records[level->number].spawn_count) {
				for (index = 0, dead = saved->spawn_entries; index < count; index++, dead = dead->next) {
					int gone = dead_bitmask[stored_level_records[level->number].dead_first + index / 32] & 1 << (index & 31);

					if (gone)
						dead->spawn_time = NEVER_AGAIN;
				}
			}
			asset_flush(first_asset, 0);
			file_close(&nmc_buffer);
			level->loaded = LEVEL_LOADED;
			if (level->read_buffer != 0)
				heap_free_if_set(level->read_buffer);
			level->read_buffer = 0;
			return;
		case NMC_END:
		default:
			level_objects_register(level);
			nmc_spawn_blf_objects(level, saved);
			asset_flush(first_asset, 0);
			file_close(&nmc_buffer);
			level->loaded = LEVEL_LOADED;
			if (level->read_buffer != 0)
				heap_free_if_set(level->read_buffer);
			level->read_buffer = 0;
			return;
		}
	}
}

/* A level's .NMC file has been read: it is used in the next frame. */
void nmc_read_done(u_char *buffer, NmcRead *read)
{
	read->data_offset = 0;
	if (cd_queue_head != 0)
		read->data_offset = cd_queue_head->start_offset;
	frame_callback_add(nmc_parse, (int)buffer, read);
}

/* Read the .NMC file of a level in the background; a level without one starts with an empty state and its .BLF objects. */
void nmc_level_read(char *name, LevelNode *level)
{
	NmcRead *read;
	int size;

	nmc_buffer = cd_file_open(file_lookup(name, "NMC"), 0, 0, 1);
	if (nmc_buffer == 0) {
		debug_hook();
		level->loaded = LEVEL_LOADED;
		MainGameData->next_level_joins = 0;
		level->saved = nmc_state_init();
		level_objects_register(level);
		level->saved->spawn_count = nmc_spawn_blf_objects(level, level->saved);
	} else {
		size = file_get_size(file_lookup(name, "NMC"));
		level->read_buffer = heap_allocate_clear(size + 4096, 1, 1);
		read = handle_pool_allocate(read_copy_pool);
		read->level = level;
		level->saved = 0;
		file_read_span_in_background(nmc_buffer, 0, size, nmc_read_done, 0, (int)read, level->read_buffer, 0, 0, "levgrid.c",
		                             3279, 0, 1);
		debug_hook();
		cd_queue_pump(0);
	}
}

/* What the next model load hands on to its read; the scripts set it. */
int model_load_argument = 0;

/* Script native: the next model is read with argument 0 as its priority (gp_model_load). */
int gp_model_load_argument_set(void)
{
	model_load_argument = gp_arg0;
	return GP_NEXT;
}

/* Script native: get the model of this name (argument 0; with three arguments, argument 2 is a number after it) for the thread's object:
   a jointed one, or a solid one when argument 1 is not 0.  The object gets EVENT_LOADED when it is there. */
int gp_model_load(void)
{
	char name[32];
	char path[32];
	Model *model;

	if (scriptArgumentTotal != 3)
		strcpy(name, (char *)getScratchAddr(3));
	else
		sprintf(name, "%s%d", (char *)getScratchAddr(3), gp_argument(2));
	model = named_node_lookup(name);
	if (model != 0) {
		model->last_use = MainGameData->ticks;
		gp_event_dispatch(&driven_entity->scripts, EVENT_LOADED, 0);
	} else if (gp_argument(1) == 0) {
		object_load_in_background(file_lookup(name, "BOF"), &driven_entity->scripts, name, bof_load, model_load_argument);
	} else {
		sprintf(path, "LEVEL1\\BLO\\%s.BLO", name);
		object_load_in_background(path, &driven_entity->scripts, name, blo_instantiate, model_load_argument);
	}
	model_load_argument = 0;
	return GP_NEXT;
}

/* The loaded level that has an object of this name, or 0. */
LevelNode *level_with_object_find(char *name)
{
	LevelNode *level;
	int index;

	for (level = first_of_levels; level != 0; level = level->next) {
		if (level->loaded == LEVEL_READING)
			continue;
		for (index = 0; index < level->header->object_count; index++)
			if (strcmp(level->objects[index].name, name) == 0)
				return level;
	}
	return 0;
}

/* A level goes: save what is to be kept of it, then free its spawns and what they made. */
void level_spawns_free(LevelNode *level)
{
	NmcLevel *saved;
	SpawnEntry *entry;

	saved = level->saved;
	if (saved == 0)
		return;
	level_state_save(level);
	while ((entry = saved->spawn_entries) != 0) {
		if (entry->entity != 0) {
			if (entry->entity == MainGameData->player->companion) {
				MainGameData->player->companion = 0;
				MainGameData->mode = MODE_FOOT;
			}
			if (entry->entity == MainGameData->player->vehicle) {
				MainGameData->player->vehicle_joint = 0;
				MainGameData->mode = MODE_FOOT;
			}
			spawned_entity_free(entry->entity, level);
		} else {
			spawn_entry_free(entry, saved);
		}
	}
	saved->spawn_entries = 0;
}

/* Script natives that were never written (the unlisted one is in no table); no script calls them. */
int gp_unfinished_native_701(void) { }
void gp_unfinished_native_unlisted_30(void) { }
int gp_unfinished_native_542(void) { return GP_NEXT; }

/* Does a name end here: is this no letter, digit or underscore? */
int is_name_end(u_char *text)
{
	u_char letter = *text;

	if (!((letter >= 'A' && letter <= 'Z') || (letter >= 'a' && letter <= 'z') || (letter >= '0' && letter <= '9') || letter == '_'))
		return 1;
	return 0;
}

/* Where the next name or number begins. */
u_char *name_start_find(u_char *text)
{
	while (is_name_end(text))
		text++;
	return text;
}

/* Reads LEVELS.LK, the text file that says which levels are next to each other. */
void levels_lk_parse(void)
{
	char path[] = "level1\\LevelLnk\\levels.lk";
	OpenFile *file;
	u_char *buffer, *text;
	int size, number, length, distance;

	file = cd_file_open(path, 0, 0, 1);
	if (file == 0)
		return;
	size = file_get_size(path);
	buffer = heap_allocate_array(size, 1);
	text = buffer;
	Read(file, buffer, size);
	while (strncmp("End", text, 3) != 0) {
		number = atoi(text);
		text++;
		if (number >= 0)
			text++;
		if (number >= 10)
			text++;
		text = name_start_find(text);
		length = 0;
		while (!is_name_end(text))
			level_link_map[number].from[length++] = *text++;
		level_link_map[number].from[length] = 0;
		text = name_start_find(text);
		length = 0;
		while (!is_name_end(text))
			level_link_map[number].to[length++] = *text++;
		level_link_map[number].to[length] = 0;
		text = name_start_find(text);
		level_link_map[number].direction = atoi(text);
		text = name_start_find(text + 1);
		distance = atoi(text);
		if (distance >= 0)
			text++;
		if (distance >= 10)
			text++;
		if (distance >= 100)
			text++;
		if (distance >= 1000)
			text++;
		if (distance >= 10000)
			text++;
		if (distance >= 32000)
			distance = 32000;
		level_link_map[number].distance = distance;
		text = name_start_find(text);
	}
	heap_free_if_set(buffer);
	file_close(&file);
}

/* Changes the first three attributes the entity was spawned with. */
void spawn_attributes_set(PlayerEntity *entity, int first, int second, int third)
{
	if (entity != 0 && entity->spawn_entry != 0) {
		debug_hook();
		spawn_attribute_set(entity->spawn_entry, AT_X, first);
		spawn_attribute_set(entity->spawn_entry, AT_Y, second);
		spawn_attribute_set(entity->spawn_entry, AT_Z, third);
	}
}

/* An attribute (0 to 35) of what the level spawns there; 0 when the entry does not have it. */
int spawn_attribute_get(SpawnEntry *entry, int number)
{
	int other, index;

	if (entry == 0 || entry->attributes == 0 || (unsigned int)number >= 36)
		return 0;
	if (!((entry->attribute_mask[number >> 3] >> (number & 7)) & 1))
		return 0;
	index = 0;
	for (other = 0; other < number; other++) {
		if ((entry->attribute_mask[other >> 3] >> (other & 7)) & 1)
			index++;
	}
	return entry->attributes[index];
}

/* Set one of the 36 attributes of a spawn; only those that are not 0 are kept. */
void spawn_attribute_set(SpawnEntry *entry, unsigned int number, int value)
{
	int values[36];
	int count, other, index;

	if (entry == 0 || number >= 36)
		return;
	if (entry->attributes != 0 && (entry->attributes[-1] & HEAP_TAG_BITS) != HEAP_USED_TAG)
		return;
	count = 0;
	values[number] = value;
	for (other = 0; other < 36; other++) {
		if (other != number)
			values[other] = spawn_attribute_get(entry, other);
		if (values[other] != 0)
			count++;
	}
	entry->attribute_mask[0] = 0;
	entry->attribute_mask[1] = 0;
	entry->attribute_mask[2] = 0;
	entry->attribute_mask[3] = 0;
	entry->attribute_mask[4] = 0;
	if (entry->attributes != 0)
		heap_free_if_set(entry->attributes);
	entry->attributes = 0;
	if (count != 0) {
		entry->attributes = heap_allocate_clear(count * 4, 0, 1);
		index = 0;
		for (other = 0; other < 36; other++) {
			if (values[other] != 0) {
				entry->attributes[index] = values[other];
				entry->attribute_mask[other / 8] |= 1 << (other & 7);
				index++;
			}
		}
	}
}

/* Gives a spawn entry back its attributes: all are 0. */
void spawn_attributes_clear(SpawnEntry *entry)
{
	if (entry != 0) {
		entry->attribute_mask[0] = 0;
		entry->attribute_mask[1] = 0;
		entry->attribute_mask[2] = 0;
		entry->attribute_mask[3] = 0;
		entry->attribute_mask[4] = 0;
		if (entry->attributes != 0)
			heap_free_if_set(entry->attributes);
		entry->attributes = 0;
	}
}

/* Script natives that were never written (the unlisted ones are in no table); no script calls them. */
void gp_unfinished_native_unlisted_31(void) { }
int gp_unfinished_native_496(void) { }
void gp_unfinished_native_unlisted_32(void) { }
void gp_unfinished_native_unlisted_33(void) { }

/* Spawns what a level holds once the player is near enough: looks at a part of the level's spawns in each frame, a 15th, so
   that all have had their turn after 15 frames, and at all of them in the first 20 frames. Only the level the player is in
   and the next one spawn, and only while no other level is to be loaded.
   An entry waits when its flag is not set (AT_GROUP), its time has not come, it has spawned already, the player is too
   far away, or the cell it stands in is neither drawn nor empty; a crate also waits for the crate under it. When memory
   gets short the entries looked at are moved together on the way.
   enemies_left counts the enemies that are not dead yet; when none is left the script "newcont" runs once. */
void level_spawn_tick(LevelNode *level)
{
	SpawnEntry *entry, *other;
	NmcLevel *saved;
	GpThread *thread;
	CellState *state;
	char *name;
	int limit, low_memory, reading, moved, largest, wanted, total, looked_at, flag, distance, unlimited;
	int x, y, z, x_distance, y_distance, z_distance, cell_x, cell_z;

	moved = 0;
	if (level == 0 || first_of_levels == 0 || (level != first_of_levels && level != first_of_levels->next))
		return;
	if (level->loaded != LEVEL_LOADED || MainGameData->next_level != -1 || level->saved == 0)
		return;
	if (MainGameData->frames - level->start_time < 2)
		return;
	saved = level->saved;
	if (level->next_spawn == 0 && level->number < 25) {
		if (level->ready != 0 && level->enemy_count > 0 && level->enemies_left == 0) {
			thread = gp_spawn_named(MainGameData, "newcont", "GLOBAL", 0);
			if (thread != 0)
				gp_thread_arguments_push(thread, 1, level->number);
			level->enemies_left = -1;
		} else if (level->enemies_left != -1)
			level->enemies_left = 0;
	}
	if (MainGameData->frames - level->start_time < 20) {
		limit = 2000;
		level->next_spawn = saved->spawn_entries;
		level->enemies_left = 0;
	} else
		limit = saved->spawn_count / 15 + 1;
	if (saved == 0 || saved->spawn_entries == 0)
		return;
	if (level->next_spawn == 0)
		level->next_spawn = saved->spawn_entries;
	largest = heap_free_largest();
	low_memory = largest < 120000;
	wanted = 250000;
	if (first_of_levels != 0 && first_of_levels->next == 0 && first_of_levels->ready == 0)
		wanted = 350000;
	total = heap_free_total();
	if (largest > wanted || (largest > 120000 && largest > total - (total >> 3)))
		moved = 1;
	if (largest > wanted || heap_free_total() < largest + 4096)
		moved = 1;
	frame_callbacks_run();
	reading = 0;
	if (cd_queue_busy() || (cd_queue_head != 0 && (cd_queue_head->busy != CD_WAITING || cd_queue_head->state != CD_SEEK)) || frame_callback_count() != 0
	    || MainGameData->frames < 20)
		reading = 1;
	for (looked_at = 0; level->next_spawn != 0 && looked_at < limit; looked_at++, level->next_spawn = entry->next) {
		entry = level->next_spawn;
		name = object_name_entries[entry->model].name;
		if (level->enemies_left >= 0 && entry->spawn_time != NEVER_AGAIN && entry->kind == SPAWN_ENEMY)
			level->enemies_left++;
		if (strncmp(name, "LSTEM", 5) == 0 || strncmp(name, "LAMP", 4) == 0)
			continue;
		if (!reading && (((looked_at & 7) == (MainGameData->frames & 7) && moved != 1) || low_memory)) {
			moved = memory_block_relocate(&entry, entry->next != 0 ? &entry->next->previous : 0,
			    entry->previous != 0 ? &entry->previous->next : &saved->spawn_entries,
			    entry->entity != 0 ? &entry->entity->spawn_entry : 0);
			level->next_spawn = entry;
			if (entry->attributes != 0)
				memory_block_relocate(&entry->attributes, 0, 0, 0);
		}
		if (name[0] < 'A' || name[0] > 'Z')
			continue;
		if (entry->spawn_count != 0)
			continue;
		flag = spawn_attribute_get(entry, AT_GROUP);
		if (flag != 0 && level->flags[flag] == 0 && MainGameData->spawn_flags_ignored == 0)
			continue;
		if (entry->spawn_time > MainGameData->ticks)
			continue;
		distance = entry->distance;
		x = spawn_attribute_get(entry, AT_X);
		y = spawn_attribute_get(entry, AT_Y);
		z = spawn_attribute_get(entry, AT_Z);
		x_distance = x - MainGameData->player->position.vx;
		if (x_distance < 0)
			x_distance = MainGameData->player->position.vx - x;
		y_distance = y - MainGameData->player->position.vy;
		if (y_distance < 0)
			y_distance = MainGameData->player->position.vy - y;
		z_distance = z - MainGameData->player->position.vz;
		if (z_distance < 0)
			z_distance = MainGameData->player->position.vz - z;
		if (MainGameData->test_entities == 0 && x_distance * x_distance + z_distance * z_distance < 1000000
		    && MainGameData->player->position.vy - 2500 < y && y + 500 < MainGameData->player->position.vy)
			continue;
		if (x_distance > distance || y_distance > distance || z_distance > distance)
			continue;
		if (entry->unlimited != 0) {
			unlimited = 1;
			distance -= 400;
		} else {
			unlimited = 0;
			distance -= 1000;
		}
		if (x_distance * x_distance + y_distance * y_distance + z_distance * z_distance >= distance * distance)
			continue;
		cell_x = (spawn_attribute_get(entry, AT_X) + level->offset.vx - level->header->origin_x) / level->header->cell_size_x;
		cell_z = (spawn_attribute_get(entry, AT_Z) + level->offset.vz - level->header->origin_z) / level->header->cell_size_z;
		if (cell_z < 0 || cell_x < 0 || cell_x > level->header->cells_x || cell_z > level->header->cells_z)
			continue;
		state = level->cell_states + cell_z * level->header->cells_x + cell_x;
		if (cell_step(state) != CELL_READY && !level_cell_empty(level, cell_x, cell_z) && !unlimited)
			continue;
		if (unlimited && name[0] == 'B' && name[1] == 'O' && name[2] == 'X') {
			other = crate_slot_find(saved, entry);
			if (other != 0 && other->entity == 0)
				continue;
		}
		if (name[0] == 'K' && name[1] == 'F' && name[2] == 'C' && heap_free_largest() < 145000)
			continue;
		spawn_entry_prepare(entry, level);
	}
	cd_queue_pump(0);
}

int spawn_unused_word1 = 0, spawn_unused_word2 = 0;	/* nothing reads these 8 bytes */

/* Script native: result = attribute argument 1 of what spawned entity argument 0; 0 without one. */
int gp_entity_attribute_get(void)
{
	PlayerEntity *entity = (PlayerEntity *)gp_arg0;

	gp_thread->result = 0;
	if (entity != 0 && entity != (PlayerEntity *)-1 && entity->spawn_entry != 0)
		gp_thread->result = spawn_attribute_get(entity->spawn_entry, gp_arg1);
	return GP_NEXT;
}

/* Script native: sets attribute argument 1 of what spawned entity argument 0 to argument 2. */
int gp_entity_attribute_set(void)
{
	PlayerEntity *entity = (PlayerEntity *)gp_arg0;

	if (entity != 0 && entity != (PlayerEntity *)-1 && entity->spawn_entry != 0)
		spawn_attribute_set(entity->spawn_entry, gp_arg1, gp_arg2);
	return GP_NEXT;
}

/* Script natives that were never written; no script calls them. */
int gp_unfinished_native_523(void) { }
int gp_unfinished_native_528(void) { }
int gp_unfinished_native_527(void) { }
int gp_unfinished_native_526(void) { }
int gp_unfinished_native_525(void) { }
int gp_unfinished_native_524(void) { }

/* A face an entity touches (TOUCHED_FLOOR ...), or 0; TOUCHED_FLAGS gives its contact flags instead. */
LevelFace *touched_face_get(PlayerEntity *entity, unsigned int which)
{
	int face = 0;
	LevelNode *level = 0;
	int cell_x = 0, cell_z = 0;

	switch (which) {
	case TOUCHED_FLAGS:
		return (LevelFace *)entity->contact_flags;
	case TOUCHED_FLOOR:
		face = entity->floor_face;
		cell_x = entity->floor_cell_x;
		cell_z = entity->floor_cell_z;
		level = entity->floor_level;
		break;
	case TOUCHED_WALL:
		face = entity->wall_face;
		cell_x = entity->wall_cell_x;
		cell_z = entity->wall_cell_z;
		level = entity->wall_level;
		break;
	case TOUCHED_RIDDEN:
		face = entity->ridden_face;
		cell_x = entity->ridden_cell_x;
		cell_z = entity->ridden_cell_z;
		level = entity->ridden_level;
		break;
	case TOUCHED_OTHER_FLOOR:
		face = entity->other_floor_face;
		cell_x = entity->floor_cell_x;
		cell_z = entity->floor_cell_z;
		level = entity->floor_level;
		break;
	}
	if (face > 0)
		face = (int)cell_face_find(level, cell_x, cell_z, face);
	return (LevelFace *)face;
}

/* A level's face by its number (its low 16 bits) in the cell it stands in, or 0. */
LevelFace *cell_face_find(LevelNode *level, int cell_x, int cell_z, int face)
{
	LevelCell *cell;
	LevelFace *found = 0;

	if (level == 0) {
		if (MainGameData->debug_flags & 8)
			debug_hook();
		return 0;
	}
	if (cell_x < 0 || cell_z < 0)
		return 0;
	if (cell_x >= level->header->cells_x)
		return 0;
	cell = level_cell_find(cell_x, cell_z, level);
	if (cell != 0 && cell->x == cell_x && cell->z == cell_z && cell->x >= 0 && cell->z >= 0)
		found = (LevelFace *)((int)cell->data + (face & 0xFFFF));
	return found;
}

/* Not finished: the box of a row of touched_now would go into low and high. */
int touched_box_get(int row, VECTOR *low, VECTOR *high)
{
	return 1;
}

/* The box around an entity. */
void entity_box_get(PlayerEntity *entity, VECTOR *low, VECTOR *high)
{
	low->vx = entity->position.vx - (entity->width >> 1);
	high->vx = entity->position.vx + (entity->width >> 1);
	low->vy = entity->position.vy - entity->height + entity->middle.vy;
	high->vy = entity->position.vy + entity->middle.vy;
	low->vz = entity->position.vz - (entity->width >> 1);
	high->vz = entity->position.vz + (entity->width >> 1);
}

/* The box an entity's body fills on its way through this frame's movement. */
void entity_swept_box_get(PlayerEntity *entity, VECTOR *low, VECTOR *high)
{
	low->vx = entity->position.vx - (entity->width >> 1);
	high->vx = entity->position.vx + (entity->width >> 1);
	if (entity->velocity.vx > 0)
		high->vx += entity->velocity.vx;
	else
		low->vx += entity->velocity.vx;
	low->vy = entity->position.vy - entity->height + entity->middle.vy;
	high->vy = entity->position.vy + entity->middle.vy;
	if (entity->velocity.vy > 0)
		high->vy += entity->velocity.vy;
	else
		low->vy += entity->velocity.vy;
	low->vz = entity->position.vz - (entity->width >> 1);
	high->vz = entity->position.vz + (entity->width >> 1);
	if (entity->velocity.vz > 0)
		high->vz += entity->velocity.vz;
	else
		low->vz += entity->velocity.vz;
}

/* Start a frame's contacts: clear what every entity touched, and list those that others can touch, by their kinds. */
PlayerEntity *contact_lists_make(PlayerEntity *unused)
{
	PlayerEntity *entity = MainGameData->active_entities;

	contacts_num = 0;
	hero_contact_count = 0;
	while (entity != 0) {
		if (entity->dead) {
			entity->contact_flags = 0;
		} else {
			if (entity->contact_flags & TOUCH_HURT_NEXT)
				entity->contact_flags = (entity->contact_flags & 0xFE000000) | TOUCH_HURT;
			else
				entity->contact_flags &= TOUCH_WALLS;
			if (!entity->culled || (entity->contact_kind & KIND_ANY_SHOT)) {
				if (entity->contact_kind & ~(KIND_ALLY | KIND_SPENT_SHOT | KIND_IGNORED | KIND_SHOT | KIND_PLAYER))
					objects_met_by_blasto[hero_contact_count++] = entity;
				if (entity->contact_kind & ~(KIND_TRIGGER | KIND_IGNORED | KIND_ENEMY_SHOT))
					contact_objects[contacts_num++] = entity;
				if (hero_contact_count >= 64)
					hero_contact_count = 63;
				if (contacts_num >= 64)
					contacts_num = 63;
			}
		}
		entity = entity->next_active;
	}
	return entity;
}

/* How far each active entity has moved since the last frame, and where it is now.  Returns the end of the list (0). */
PlayerEntity *entity_moves_measure(void)
{
	PlayerEntity *entity;

	for (entity = MainGameData->active_entities; entity != 0; entity = entity->next_active) {
		entity->push.vx = entity->position.vx - entity->safe_position.vx;
		entity->push.vy = entity->position.vy - entity->safe_position.vy;
		entity->push.vz = entity->position.vz - entity->safe_position.vz;
		entity->safe_position.vx = entity->position.vx;
		entity->safe_position.vy = entity->position.vy;
		entity->safe_position.vz = entity->position.vz;
	}
	return entity;
}

/* Whether the box around the moving entity's way meets another entity (or, with row >= 0, what is in a row of touched_now): then
 * the mover is pushed back out along the axis on which they overlap least, and its contact flags say which side it was. */
PlayerEntity *entity_overlap_resolve(PlayerEntity *mover, PlayerEntity *other, int (*callback)(), int row)
{
	VECTOR unused_low, unused_high;	/* nothing uses them */
	long *first, *point;
	VECTOR low, high, position;
	int pushes = 1;
	PlayerEntity *result = 0;
	int axes, axis, depth, size, may_push;
	int near, far;

	if (row >= 0) {
		if (!touched_box_get(row, &low, &high))
			return 0;
		first = &touched_now[0].position.vx;	/* the rows are counted in words */
		point = first + row * (sizeof(TouchedEntity) / sizeof(long));
		position.vx = point[0];
		position.vy = point[1];
		position.vz = point[2];
	} else {
		entity_box_get(other, &low, &high);
		if (callback != 0)
			pushes = callback(mover, other, 1);
		else
			pushes = 0;
		position.vx = mover->position.vx;
		position.vy = mover->position.vy;
		position.vz = mover->position.vz;
	}
	axes = 0;
	axis = 0;
	depth = VERY_FAR;
	near = high.vy - mover_swept_area_extent_min.vy;
	if (near > 0) {
		far = low.vy - mover_swept_area_extent_max.vy;
		if (far < 0) {
			if (other->contact_kind & KIND_SOLID) {
				if (near < abs(depth)) {
					depth = near;
					axis = 2;
				}
				if (abs(depth) > -far) {
					depth = far;
					axis = 2;
				}
			}
			axes++;
		}
	}
	near = high.vx - mover_swept_area_extent_min.vx;
	if (near > 0) {
		far = low.vx - mover_swept_area_extent_max.vx;
		if (far < 0) {
			if (near < abs(depth)) {
				depth = near;
				axis = 1;
			}
			if (abs(depth) > -far) {
				depth = far;
				axis = 1;
			}
			axes++;
		}
	}
	near = high.vz - mover_swept_area_extent_min.vz;
	if (near > 0) {
		far = low.vz - mover_swept_area_extent_max.vz;
		if (far < 0) {
			if (near < abs(depth)) {
				depth = near;
				axis = 3;
			}
			if (abs(depth) > -far) {
				depth = far;
				axis = 3;
			}
			axes++;
		}
	}
	if (axes == 3) {
		may_push = 1;
		size = abs(depth);
		depth /= 2;
		if (mover == MainGameData->player)
			may_push = MainGameData->player_invulnerable != 2;
		if (mover->wall_face != 0 || mover->contact_flags & (TOUCH_WALL_LEFT | TOUCH_WALL_RIGHT | TOUCH_WALL_BEHIND))
			may_push = 0;
		switch (axis) {
		case 1:
			if (pushes && abs(entity_push_out.vx) < size && may_push) {
				entity_push_out.vx = depth < 0 ? depth - 1 : depth + 1;
				mover->contact_flags |= TOUCH_ASIDE;
			}
			if (depth > 0)
				mover->contact_flags |= TOUCH_PAST_X;
			break;
		case 2:
			if (mover->floor_face == 0 && pushes && abs(entity_push_out.vy) < size)
				entity_push_out.vy = depth;
			if (depth > 0)
				mover->contact_flags |= TOUCH_BELOW;
			if (other->contact_kind & KIND_SOLID && other->push.vy > 60 && other->safe_position.vy < mover->position.vy
			    && mover->contact_flags & TOUCH_BELOW && other->model != 0 && other->model->solid != 0)
				mover->contact_flags |= TOUCH_HURT_NEXT | TOUCH_CRUSHED;
			break;
		case 3:
			if (pushes && abs(entity_push_out.vz) < size && may_push) {
				entity_push_out.vz = depth < 0 ? depth - 1 : depth + 1;
				mover->contact_flags |= TOUCH_ASIDE;
			}
			if (depth > 0)
				mover->contact_flags |= TOUCH_PAST_Z;
			break;
		}
		if (entity_push_out.vy < 0)
			mover->contact_flags |= TOUCH_GROUND;
		if (callback != 0)
			callback(mover, other, 0);
		result = other;
	}
	return result;
}

/* Meet the entities that a mover touched when they were last collected; one that has died is dropped.  Nothing calls it. */
PlayerEntity *touched_entities_resolve(PlayerEntity *mover, int (*callback)())
{
	PlayerEntity *hit = 0;
	PlayerEntity *other, *result;
	int index;
	VECTOR low, high;	/* nothing uses them */

	for (index = 0; index < 16; index++) {
		other = touched_now[index].entity;
		if (other != 0) {
			if ((touched_now[index].flags & 2) == 0) {
				result = entity_overlap_resolve(mover, other, callback, index);
				if (result != 0)
					hit = result;
			}
			if (other->dead)
				touched_now[index].entity = 0;
		}
	}
	return hit;
}

/* Meet every entity that can touch a mover of its kind; the last one it overlaps, or 0. */
PlayerEntity *entity_contacts_resolve(PlayerEntity *mover, PlayerEntity *unused, void *function)
{
	PlayerEntity *hit = 0;
	PlayerEntity **list, *other;
	int count, index;
	int (*callback)() = function;
	TouchedEntity unused_row;		/* nothing uses these three */
	VECTOR low, high;

	if (mover->contact_kind & KIND_PLAYER) {
		list = objects_met_by_blasto;
		count = hero_contact_count;
	} else {
		list = contact_objects;
		count = contacts_num;
	}
	for (index = 0, other = list[0]; index < count; index++, other = list[index])
		if (other != mover && !mover->dead)
			hit = entity_overlap_resolve(mover, other, callback, -1);
	return hit;
}

/* Prepares a face of a level or a model that was loaded: its normal gets shorter, plane_distance also tells how it lies, and rays pass
   through it when two of its corners are the same or all three lie on a line along an axis. */
void face_init(LevelFace *face)
{
	int same = 0;
	int lies;

	face->normal_x >>= 3;
	face->normal_y >>= 3;
	face->normal_z >>= 3;
	lies = ABS(face->normal_y) > 1;	/* PLANE_LEVEL */
	face->plane_distance &= ~(PLANE_UPRIGHT | PLANE_LEVEL);
	if (ABS(face->normal_x) > 1 || ABS(face->normal_z) > 1)
		lies |= PLANE_UPRIGHT;
	face->plane_distance |= lies;
	if (face->ground & FACE_OPEN && (u_short)face->ground >> 10 == 0)
		face->plane_distance &= ~(PLANE_UPRIGHT | PLANE_LEVEL);
	if (face->x0 == face->x1 && face->x0 == face->x2)
		same++;
	if (face->y0 == face->y1 && face->y0 == face->y2)
		same++;
	if (face->z0 == face->z1 && face->z0 == face->z2)
		same++;
	if (same >= 2)
		face->ground |= FACE_OPEN;
	same = face->x0 == face->x1 && face->y0 == face->y1 && face->z0 == face->z1;
	if (face->x1 == face->x2 && face->y1 == face->y2 && face->z1 == face->z2)
		same = 1;
	if (face->x0 == face->x2 && face->y0 == face->y2 && face->z0 == face->z2)
		same = 1;
	if (same)
		face->ground |= FACE_OPEN;
}

/* List the entities with a solid body that are so near an entity that it can reach them this frame. */
void near_entities_collect(PlayerEntity *entity, PlayerEntity *other)
{
	neighbour_entity_count = 0;
	if (entity->parent != 0)
		return;
	for (; other != 0; other = other->next_active) {
		if (other != entity && other->passable == 0 && other->model != 0 && other->model->solid != 0 && other->parent == 0
		    && !other->dead
		    && distance_squared_clamped(&other->position, &entity->position) < (other->radius + entity->radius) * (other->radius + entity->radius)
		       + entity->push.vx * entity->push.vx + entity->push.vy * entity->push.vy + entity->push.vz * entity->push.vz
		       + other->push.vx * other->push.vx + entity->push.vy * entity->push.vy + other->push.vz * other->push.vz) {
			if (neighbour_entity_count < 32)
				neighbouring_entity_table[neighbour_entity_count++] = other;
			else
				debug_hook();
		}
	}
}

/* A direction measured along two others (4096 is 1): its component along each. */
int direction_across_get(VECTOR *first, VECTOR *second, SVECTOR *direction, short *across)
{
	across[0] = (first->vx * direction->vx + first->vy * direction->vy + first->vz * direction->vz) >> 12;
	across[1] = (second->vx * direction->vx + second->vy * direction->vy + second->vz * direction->vz) >> 12;
	return 1;
}

static VECTOR player_ride_movement;	/* how far what the player rides or stands on carries them this frame */

LevelNode *level_under_player = 0;
int level_unused_word = 0;	/* nothing reads it */
PlayerEntity *moving_entity = 0;
int player_level_number = -1;

/* The bytes a face of each of the 20 kinds takes in a solid, each followed by the 32 of one that is only collided with. */
short face_record_sizes[40] = {
	36, 32, 44, 32, 48, 32, 56, 32, 44, 32, 56, 32, 64, 32, 56, 32,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 56, 32, 0, 0, 0, 0
};

/* What a ray's tests keep in the scratchpad. */
#define ray_plane ((SVECTOR *)getScratchAddr(0))		/* vx, vy: how far the ray's start and end are from the face's plane */
#define ray_start ((VECTOR *)getScratchAddr(4))
#define ray_hit ((VECTOR *)getScratchAddr(8))
#define ray_line ((MATRIX *)getScratchAddr(12))		/* its start and end */
LevelFace *first_face_to_try;	/* the face a ray's test looks at first, in the cell hit_cell_x, hit_cell_z of the level LastLevel; 0: none */
int hit_cell_x, hit_cell_z;	/* the cell of the last face hit */
LevelNode *LastLevel;	/* and its level */
int cell_unloaded;		/* ENTITY_NO_LEVEL: a cell on the way of the last ray is not here yet */
int face_group_origin_x, face_group_origin_z;	/* where the corners of the faces looked at are counted from */
int ceiling_space;		/* how far above the ray's start a face of GROUND_CEILING is */
int MoverIsPlayer;		/* the entity that moves is the player */

/* Does a ray meet a face of the loaded levels?  Returns where the face is (the cell's x and z in the two upper bytes, below them its
   place in the cell's data), or 0, and shortens the ray to end there.  The start and the ray are the player's coordinates; each level
   has its own offset.  The ray is looked for in the cell it starts in and in the one it ends in.
   As in entity_ray_test the start and the end are the two rows of the light matrix, and kind and flags mean the same.  The faces of a
   kind are in the order of their first corner's height: those too far below the ray are skipped eight at a time, and the first one too
   far above it ends the list.  A face of GROUND_CEILING does not stop the ray but gives ceiling_space.
   cell_unloaded is 0 when a level had no cell to look in or its cell is there.
   first_face_to_try: the face to look at first, in the cell hit_cell_x, hit_cell_z of the level LastLevel; set by the callers. */
int level_ray_test(VECTOR *start, VECTOR *ray, int kind, int flags)
{
	VECTOR unused[3];	/* nothing uses them */
	VECTOR corner;
	LevelNode *level;
	int x, z, far_x, far_z;		/* the cells the ray starts and ends in */
	LevelCell *cell, *tagged_cell = 0;
	LevelNode *tagged_level = 0;
	int hit = 0;
	LevelFace *face, *next, *faces, *tagged_face = 0;
	int cells, levels, outside = 0;	/* outside: the levels the ray does not start in */
	int pass, first, list, count, size, index, mask, low, high, number, distance;
	TaggedFaces *tagged;
	CellFile *file;
	CellState *state;

	face_script_data[6] = flags;
	face_script_data[7] = VERY_FAR;
	if (first_face_to_try != 0 && level_cell_find(hit_cell_x, hit_cell_z, LastLevel) == 0)
		first_face_to_try = 0;
	levels = 0;
	cell_unloaded = ENTITY_NO_LEVEL;
	for (level = first_of_levels; level != 0; level = level->next) {
		start->vx += level->offset.vx;
		start->vy += level->offset.vy;
		start->vz += level->offset.vz;
		if (level->loaded == LEVEL_LOADED && level->visible != 0) {
			x = (start->vx - level->header->origin_x) / level->header->cell_size_x;
			z = (start->vz - level->header->origin_z) / level->header->cell_size_z;
			far_x = (start->vx + ray->vx - level->header->origin_x) / level->header->cell_size_x;
			far_z = (start->vz + ray->vz - level->header->origin_z) / level->header->cell_size_z;
			levels++;
			if (start->vx <= level->header->origin_x
			    || start->vx >= level->header->origin_x + level->header->cells_x * level->header->cell_size_x
			    || start->vz <= level->header->origin_z
			    || start->vz >= level->header->origin_z + level->header->cells_z * level->header->cell_size_z) {
				outside++;
			} else {
				cells = level_cell_find(x, z, level) != level_cell_find(far_x, far_z, level) ? 2 : 1;
				for (pass = 0; pass < cells; pass++) {
					if (pass == 0) {
						ray_start->vx = (start->vx - level->header->origin_x) % level->header->cell_size_x;
						ray_start->vy = start->vy;
						ray_start->vz = (start->vz - level->header->origin_z) % level->header->cell_size_z;
						cell = level_cell_find(x, z, level);
					} else {
						ray_start->vx = (start->vx - level->header->origin_x) % level->header->cell_size_x
							+ (x - far_x) * level->header->cell_size_x;
						ray_start->vy = start->vy;
						ray_start->vz = (start->vz - level->header->origin_z) % level->header->cell_size_z
							+ (z - far_z) * level->header->cell_size_z;
						x = far_x;
						z = far_z;
						cell = level_cell_find(x, z, level);
					}
					file = level->cell_files + z * level->header->cells_x + x;
					if (file->size <= (int)sizeof(BlfCell)) {
						cell_unloaded = 0;
						continue;
					}
					if (cell == 0 || cell->x != x || cell->z != z)
						continue;
					state = level->cell_states + z * level->header->cells_x + x;
					if (cell_step(state) == CELL_READY && cell->data != 0) {
						faces = (LevelFace *)(cell->data + 1);
						cell_unloaded = 0;
						switch (kind) {
						case RAY_FLOOR:
						case RAY_RIDE:
							mask = PLANE_LEVEL;
							break;
						case RAY_WALL:
						case RAY_WALL_2:
							mask = PLANE_UPRIGHT;
							break;
						case RAY_SHOT:
						case RAY_WAY:
							mask = PLANE_LEVEL | PLANE_UPRIGHT;
							break;
						default:
							mask = PLANE_LEVEL | PLANE_UPRIGHT;
							break;
						}
						ray_line->m[0][0] = ray_start->vx;
						ray_line->m[0][1] = ray_start->vy;
						ray_line->m[0][2] = ray_start->vz;
						ray_line->m[1][0] = ray_start->vx + ray->vx;
						ray_line->m[1][1] = ray_start->vy + ray->vy;
						ray_line->m[1][2] = ray_start->vz + ray->vz;
						gte_SetLightMatrix(ray_line);
						if (first_face_to_try == 0) {
							face = faces;
							face_group_origin_x = IN_BLOCK(level->header->origin_x + x * level->header->cell_size_x);
							face_group_origin_z = IN_BLOCK(level->header->origin_z + z * level->header->cell_size_z);
							first = 0;
						} else {
							face = first_face_to_try;
							face_group_origin_x = IN_BLOCK(level->header->origin_x + hit_cell_x * LastLevel->header->cell_size_x);
							face_group_origin_z = IN_BLOCK(level->header->origin_z + hit_cell_z * LastLevel->header->cell_size_z);
							first = -1;
						}
						first_face_to_try = 0;
						if (ray->vy < 0) {
							low = ray_start->vy + ray->vy - 2700;
							high = ray_start->vy + 2700;
						} else {
							low = ray_start->vy - 2700;
							high = ray_start->vy + ray->vy + 2700;
						}
						for (list = first; list < 8; list++) {
							if (list >= 0) {
								size = face_record_sizes[list];
								if (list & 1)
									count = list >> 1 == SHAPE_G3 ? cell->faces.coloured_hidden
										: list >> 1 == SHAPE_GT3 ? cell->faces.textured_hidden
										: list >> 1 == SHAPE_TWO_SIDED ? cell->faces.two_sided_hidden : 0;
								else
									count = list >> 1 == SHAPE_G3 ? cell->faces.coloured_count
										: list >> 1 == SHAPE_GT3 ? cell->faces.textured_count
										: list >> 1 == SHAPE_TWO_SIDED ? cell->faces.two_sided_count : 0;
							} else {
								count = 1;
								size = 0;
							}
							next = (LevelFace *)((char *)face + size * 8);
							for (index = 0; index < count - 8; index += 8) {
								if (next->y0 >= low)
									break;
								face = next;
								next = (LevelFace *)((char *)face + size * 8);
							}
							for (; index < count; index++, face = (LevelFace *)((char *)face + size)) {
								if (face->y0 > high) {
									face = (LevelFace *)((char *)face + (count - index) * size);
									break;
								}
								gte_ldv0(face);
								gte_llv0();
								if ((face->plane_distance & mask) == 0)
									continue;
								gte_stsv(ray_plane);
								if ((ray_plane->vy -= face->plane_distance) >= 0 && (ray_plane->vx -= face->plane_distance) <= 0) {
									if (ray_face_test(ray, ray_hit, ray_plane, face)) {
										if (!(face->ground & FACE_OPEN) && (face->ground & GROUND_KIND) != GROUND_OPEN
										    && !(kind == RAY_SHOT && (face->ground & FACE_LETS_SHOTS_THROUGH))) {
											if ((face->ground & GROUND_KIND) == GROUND_CEILING) {
												ceiling_space = (ray_line->m[1][1] = ray_hit->vy) - ray_start->vy;
											} else {
												ray->vx = (ray_line->m[1][0] = ray_hit->vx) - ray_start->vx;
												ray->vy = (ray_line->m[1][1] = ray_hit->vy) - ray_start->vy;
												ray->vz = (ray_line->m[1][2] = ray_hit->vz) - ray_start->vz;
												gte_SetLightMatrix(ray_line);
												hit = (x << 16) + (z << 24) + (int)face - (int)cell->data;
												hit_cell_x = x;
												hit_cell_z = z;
												LastLevel = level;
												level_under_player = level;
											}
										}
										if (MoverIsPlayer != 0 && (!(face->ground & FACE_OPEN) || kind != RAY_SHOT)) {
											number = face->ground >> 10;
											if (number != 0) {
												tagged = tagged_faces_find(number, face->tag & 0xFF, 0, 0);
												if (tagged != 0) {
													distance = abs(ray_plane->vx);
													if (distance < face_script_data[7]) {
														tagged_face = face;
														tagged_cell = cell;
														face_script_data[0] = face->tag >> 8;
														tagged_level = level;
														face_script_data[5] = (int)tagged;
														face_script_data[7] = distance;
													}
												}
											}
										}
									}
								} else {
									int skipped = (face->farther_back & 0xF0) >> 4;

									index += skipped;
									face = (LevelFace *)((char *)face + skipped * size * 44);	/* too far, by the 44 bytes of a coloured face; no face has a number here */
								}
							}
							if (list == -1) {
								if (hit != 0) {
									pass = cells;
									list = 40;
								} else {
									face = faces;
									face_group_origin_x = IN_BLOCK(level->header->origin_x + x * level->header->cell_size_x);
									face_group_origin_z = IN_BLOCK(level->header->origin_z + z * level->header->cell_size_z);
								}
							}
						}
					}
				}
			}
		}
		start->vx -= level->offset.vx;
		start->vy -= level->offset.vy;
		start->vz -= level->offset.vz;
	}
	if (levels == outside)
		cell_unloaded = 0;
	if (face_script_data[7] < VERY_FAR) {
		if (hit != 0) {
			face_script_data[1] = start->vx + ray->vx;
			face_script_data[2] = start->vy + ray->vy;
			face_script_data[3] = start->vz + ray->vz;
		} else {
			corner.vx = BLOCK_CORNER(tagged_level->header->origin_x + tagged_cell->x * tagged_level->header->cell_size_x);
			corner.vy = tagged_level->offset.vy;
			corner.vz = BLOCK_CORNER(tagged_level->header->origin_z + tagged_cell->z * tagged_level->header->cell_size_z);
			face_script_data[1] = corner.vx + (tagged_face->x0 + tagged_face->x1 + tagged_face->x2) / 3;
			face_script_data[2] = corner.vy + (tagged_face->y0 + tagged_face->y1 + tagged_face->y2) / 3;
			face_script_data[3] = corner.vz + (tagged_face->z0 + tagged_face->z1 + tagged_face->z2) / 3;
		}
		face_script_data[4] = (int)moving_entity;
		if (flags != 0)
			call_frame_push((ScriptOwner *)face_script_data[5], (ScriptOwner *)moving_entity, kind, face_script_data, 5);
	}
	return hit;
}

/* A corner of the face along the two axes the test looks at, and how far the point hit is outside the edge between two corners. */
#define corner_u(corner) ((&face->x0)[(corner) * 4 + axis_u] - origin_u)
#define corner_v(corner) ((&face->x0)[(corner) * 4 + axis_v] - origin_v)
#define outside_edge(from, to) \
	((corner_u(to) - corner_u(from)) * (((long *)hit)[axis_v] - corner_v(from)) + \
	    (corner_v(from) - corner_v(to)) * (((long *)hit)[axis_u] - corner_u(from)))

/* Where a ray meets the plane of a face, and whether that lies inside the face's triangle, seen along the axis the face looks at
 * most; an edge gives way by 4096.  Then hit is moved a little back (3950 of 4096 of the way to the plane) and the result is 1. */
int ray_face_test(VECTOR *ray, VECTOR *hit, SVECTOR *plane, LevelFace *face)
{
	int inside = 0;
	int part;
	int axis_u, axis_v, origin_u, origin_v;
	int size_x, size_y;
	int value;		/* the normal along the axis left out, then what the swap keeps, then what an edge gives way */

	part = abs(plane->vy) + abs(plane->vx);
	if (part != 0)
		part = -plane->vx * 4096 / part;
	hit->vx = ray_start->vx + (ray->vx * part >> 12);
	hit->vy = ray_start->vy + (ray->vy * part >> 12);
	hit->vz = ray_start->vz + (ray->vz * part >> 12);
	size_x = abs(face->normal_x);
	size_y = abs(face->normal_y);
	if (size_x > size_y) {
		if (size_x > abs(face->normal_z)) {
			axis_u = 1;
			axis_v = 2;
			origin_u = 0;
			origin_v = face_group_origin_z;
			value = face->normal_x;
		} else {
			axis_u = 0;
			axis_v = 1;
			origin_u = face_group_origin_x;
			origin_v = 0;
			value = face->normal_z;
		}
	} else {
		if (size_y > abs(face->normal_z)) {
			axis_u = 2;
			axis_v = 0;
			origin_u = face_group_origin_z;
			origin_v = face_group_origin_x;
			value = face->normal_y;
		} else {
			axis_u = 0;
			axis_v = 1;
			origin_u = face_group_origin_x;
			origin_v = 0;
			value = face->normal_z;
		}
	}
	if (value > 0) {
		value = axis_u;
		axis_u = axis_v;
		axis_v = value;
		value = origin_u;
		origin_u = origin_v;
		origin_v = value;
	}
	value = 4096;
	if (outside_edge(0, 1) <= value)
		inside++;
	if (outside_edge(1, 2) <= value)
		inside++;
	if (outside_edge(2, 0) <= value)
		inside++;
	if (inside == 3) {
		part = abs(plane->vy) + abs(plane->vx);
		if (part != 0)
			part = -plane->vx * 3950 / part;
		hit->vx = ray_start->vx + (ray->vx * part >> 12);
		hit->vy = ray_start->vy + (ray->vy * part >> 12);
		hit->vz = ray_start->vz + (ray->vz * part >> 12);
		return 1;
	}
	return 0;
}

PlayerEntity *LastHitFace;	/* whose face was hit last */

/* Does a ray meet a face of an entity's solid?  Returns the face, or 0, and shortens the ray to end there. The ray is turned into the
   entity's own directions; its start and its end are then the two rows of the light matrix, so that one multiplication by a face's
   normal tells on which side of the face's plane each of them is.
   kind: what the ray looks for (RAY_SHOT ...); for some of them only the faces of an entity that stands straight count that are marked for it (mask).
   A face that a script knows by name is told of the nearest hit, also when rays pass through it (FACE_OPEN), if flags is not 0.
   first_face_to_try: the face to look at first. */
int entity_ray_test(PlayerEntity *entity, VECTOR *start, VECTOR *ray, int kind, int flags)
{
	VECTOR move = *ray;
	VECTOR *offset = &move;
	SVECTOR vector;
	LevelFace *hit = 0, *faces;
	BloHeader *solid;
	int mask, list, count, size, index, number, distance;
	LevelFace *face;
	TaggedFaces *tagged;

	solid = entity->model->solid;
	faces = (LevelFace *)(solid->faces_offset + (int)solid);
	if (faces == 0 || solid->faces_offset == 0)
		return 0;
	ray_start->vx = start->vx - entity->position.vx;
	ray_start->vy = start->vy - entity->position.vy;
	ray_start->vz = start->vz - entity->position.vz;
	PushMatrix();
	vector.vx = entity->rotation.vx;
	vector.vy = entity->rotation.vy;
	vector.vz = entity->rotation.vz;
	RotMatrixYXZ(&vector, &ray_entity_to_level);
	world_to_entity.m[0][0] = ray_entity_to_level.m[0][0];
	world_to_entity.m[0][1] = ray_entity_to_level.m[1][0];
	world_to_entity.m[0][2] = ray_entity_to_level.m[2][0];
	world_to_entity.m[1][0] = ray_entity_to_level.m[0][1];
	world_to_entity.m[1][1] = ray_entity_to_level.m[1][1];
	world_to_entity.m[1][2] = ray_entity_to_level.m[2][1];
	world_to_entity.m[2][0] = ray_entity_to_level.m[0][2];
	world_to_entity.m[2][1] = ray_entity_to_level.m[1][2];
	world_to_entity.m[2][2] = ray_entity_to_level.m[2][2];
	vector.vx = ray_start->vx;
	vector.vy = ray_start->vy;
	vector.vz = ray_start->vz;
	ApplyMatrix(&world_to_entity, &vector, ray_start);
	vector.vx = offset->vx;
	vector.vy = offset->vy;
	vector.vz = offset->vz;
	ApplyMatrix(&world_to_entity, &vector, offset);
	ray_line->m[0][0] = ray_start->vx;
	ray_line->m[0][1] = ray_start->vy;
	ray_line->m[0][2] = ray_start->vz;
	ray_line->m[1][0] = ray_start->vx + offset->vx;
	ray_line->m[1][1] = ray_start->vy + offset->vy;
	ray_line->m[1][2] = ray_start->vz + offset->vz;
	gte_SetLightMatrix(ray_line);
	mask = PLANE_LEVEL | PLANE_UPRIGHT;
	face_group_origin_x = face_group_origin_z = 0;
	if ((entity->rotation.vx | entity->rotation.vy | entity->rotation.vz) == 0) {
		switch (kind) {
		case RAY_SHOT:
		case RAY_WAY:
			mask = PLANE_LEVEL | PLANE_UPRIGHT;
			break;
		case RAY_FLOOR:
		case RAY_RIDE:
			if (entity->rotation.vx == 0 && entity->rotation.vz == 0)
				mask = PLANE_LEVEL;
			break;
		case RAY_WALL:
		case RAY_WALL_2:
			if (entity->rotation.vy == 0)
				mask = PLANE_UPRIGHT;
			break;
		}
	}
	if (first_face_to_try == 0) {
		face = faces;
		list = 0;
	} else {
		face = first_face_to_try;
		list = -2;
	}
	for (; list < 8; list += 2) {
		if (list >= 0) {
			count = solid->face_counts[list >> 1];
			size = face_record_sizes[list];
		} else {
			count = 1;
			size = 0;
		}
		for (index = 0; index < count; index++, face = (LevelFace *)((char *)face + size)) {
			if ((face->plane_distance & mask) == 0)
				continue;
			gte_ldv0(face);
			gte_llv0();
			gte_stsv(ray_plane);
			if ((ray_plane->vy -= face->plane_distance) > 0 && (ray_plane->vx -= face->plane_distance) < 0
			    && ray_face_test(offset, ray_hit, ray_plane, face)) {
				if (!(face->ground & FACE_OPEN)) {
					offset->vx = (ray_line->m[1][0] = ray_hit->vx) - ray_start->vx;
					offset->vy = (ray_line->m[1][1] = ray_hit->vy) - ray_start->vy;
					offset->vz = (ray_line->m[1][2] = ray_hit->vz) - ray_start->vz;
					gte_SetLightMatrix(ray_line);
					hit = face;
					LastHitFace = entity;
				}
				number = face->ground >> 10;
				if (number != 0 && moving_entity != MainGameData->camera) {
					tagged = tagged_faces_find(number, face->tag & 0xFF, entity, 0);
					if (tagged != 0 && (!(face->ground & FACE_OPEN) || kind != RAY_SHOT)) {
						distance = abs(ray_plane->vx);
						if (distance < face_script_data[7]) {
							face_script_data[0] = face->tag >> 8;
							face_script_data[5] = (int)tagged;
							face_script_data[7] = distance;
						}
					}
				}
			}
			if (list == -2) {
				if (hit != 0) {
					index = count;
					list = 40;
				} else
					face = faces;
			}
		}
	}
	if (face_script_data[7] < VERY_FAR && flags != 0) {
		face_script_data[1] = start->vx + offset->vx;
		face_script_data[2] = start->vy + offset->vy;
		face_script_data[3] = start->vz + offset->vz;
		face_script_data[4] = (int)moving_entity;
		call_frame_push((ScriptOwner *)face_script_data[5], (ScriptOwner *)moving_entity, kind, face_script_data, 5);
	}
	if (hit != 0) {
		vector.vx = offset->vx;
		vector.vy = offset->vy;
		vector.vz = offset->vz;
		ApplyMatrix(&ray_entity_to_level, &vector, offset);
		*ray = *offset;
	}
	PopMatrix();
	return (int)hit;
}

/* Does a ray meet one of the entities near it?  What the last hit gave, or 0. */
int near_entities_ray_test(VECTOR *start, VECTOR *ray, int kind, int flags)
{
	int hit = 0;
	int index, result;

	for (index = 0; index < neighbour_entity_count; index++) {
		result = entity_ray_test(neighbouring_entity_table[index], start, ray, kind, flags);
		if (result)
			hit = result;
	}
	return hit;
}

/* Add a ray of this length and direction to a vector. */
void probe_ray_set(int pitch, int yaw, int roll, int length, VECTOR *vector)
{
	MATRIX turn;
	SVECTOR rotation, ray;
	VECTOR turned;

	rotation.vx = pitch;
	rotation.vy = yaw;
	ray.vx = ray.vy = 0;
	ray.vz = length;
	rotation.vz = roll;
	RotMatrixYXZ(&rotation, &turn);
	PushMatrix();
	ApplyMatrix(&turn, &ray, &turned);
	PopMatrix();
	vector->vx += turned.vx;
	vector->vy += turned.vy;
	vector->vz += turned.vz;
}

/* The scripts of the moving entity and of the entity it touched get the event of a contact, each with the other one; the one touched gets
   another event before it, if that is not 0.  A face of the level itself is told as -1. */
void contact_events_post(int touched_event, int event)
{
	if (LastHitFace != 0) {
		if (touched_event != 0)
			gp_event_post(LastHitFace, touched_event, (int)moving_entity);
		gp_event_post(LastHitFace, event, (int)moving_entity);
		gp_event_post(moving_entity, event, (int)LastHitFace);
	} else {
		gp_event_post(moving_entity, event, -1);
	}
}

/* Add a body's own movement, turned the way it faces, to a vector. */
void body_thrust_apply(VECTOR *vector, SVECTOR *thrust, SVECTOR *rotation)
{
	VECTOR turned;
	MATRIX turn;

	PushMatrix();
	RotMatrixYXZ(rotation, &turn);
	turn.t[0] = turn.t[1] = turn.t[2] = 0;
	SetRotMatrix(&turn);
	SetTransMatrix(&turn);
	gte_ldv0(thrust);
	gte_rtv0tr();
	gte_stlvnl(&turned);
	PopMatrix();
	vector->vx += turned.vx;
	vector->vy += turned.vy;
	vector->vz += turned.vz;
}

/* What entity_move_frame was called with last; nothing reads them. */
PlayerEntity *lastMover;
int latest_touch_mask;
int (*LastMoveFunction)(PlayerEntity *mover, PlayerEntity *hit, int mode);

/* Moves an entity by its velocity for one frame (entity_move). */
void entity_move_frame(PlayerEntity *entity, int mask, int (*contact)(PlayerEntity *mover, PlayerEntity *hit, int mode))
{
	lastMover = entity;
	latest_touch_mask = mask;
	LastMoveFunction = contact;
	entity_move(entity, mask, contact);
}

int tallyForFaceSearches;	/* how many moves looked for faces (in 256ths), and how many did not */

/* the question of tagged_face_scripts_call that waits for the height of the floor, and its answer */
#define probe_call_waits (face_script_data[7] < VERY_FAR)
#define probe_call(event) call_frame_push((ScriptOwner *)face_script_data[5], 0, event, face_script_data, 5)
/* the square of x with x's sign */
#define SIGNED_SQUARE(x) ((x) >= 0 ? (x) * (x) : -((x) * (x)))

/* Moves an entity by its velocity for one frame and finds what it touches; mask (PROBE_WALL ...) chooses the checks.
 * The faces found are kept for faces_keep_time frames.  Returns 1 for a wall, 2 for a floor, 4 for an entity. */
int entity_move(PlayerEntity *entity, int mask, int (*contact)(PlayerEntity *mover, PlayerEntity *hit, int mode))
{
	static const VECTOR zero = {0, 0, 0, 0};
	VECTOR start, ray, place;	/* place is only written */
	VECTOR reach = zero;
	VECTOR velocity;
	VECTOR carried, unused, ahead;	/* nothing uses unused */
	int result = 0, below = 0;
	int faces_kept = entity->faces_kept, wall_face = entity->wall_face, contact_flags = entity->contact_flags;
	PlayerEntity *wall_entity = entity->wall_entity;
	int side = 0, stops = 1, upright, height, turn, length, heading, bound, kind, hit, slope, phase;
	PlayerEntity *other;
	LevelFace *face;

	moving_entity = entity;
	MoverIsPlayer = entity == MainGameData->player;
	place.vx = entity->position.vx;
	place.vy = entity->position.vy;
	place.vz = entity->position.vz;
	/* what carries the entity moves it; the player keeps some of that movement after leaving it */
	if (MoverIsPlayer) {
		player_ride_movement.vx = player_ride_movement.vx * 3950 / 4096;
		player_ride_movement.vy = 0;
		player_ride_movement.vz = player_ride_movement.vz * 3950 / 4096;
		other = entity->ridden_entity;
		if (other == 0)
			other = entity->floor_entity;
		rider_delta_add(entity, other, &player_ride_movement);
		if (other == 0 && (entity->floor_face != 0 || entity->ridden_face != 0))
			player_ride_movement.vx = player_ride_movement.vz = 0;
		entity->position.vx += player_ride_movement.vx;
		entity->position.vy += player_ride_movement.vy;
		entity->position.vz += player_ride_movement.vz;
	} else {
		carried = zero;
		rider_delta_add(entity, entity->ridden_entity ? entity->ridden_entity : entity->floor_entity, &carried);
		entity->position.vx += carried.vx;
		entity->position.vz += carried.vz;
	}
	velocity.vx = entity->velocity.vx;
	velocity.vy = entity->velocity.vy;
	velocity.vz = entity->velocity.vz;
	if (entity->thrust.vx | entity->thrust.vy | entity->thrust.vz)
		body_thrust_apply(&velocity, &entity->thrust, &entity->rotation);
	if (entity == MainGameData->camera || (MoverIsPlayer && player_held_animation))
		stops = 0;

	/* the other entities push it back */
	neighbour_entity_count = 0;
	entity_push_out.vx = entity_push_out.vy = entity_push_out.vz = 0;
	if (mask & PROBE_ENTITIES) {
		entity_swept_box_get(entity, &mover_swept_area_extent_min, &mover_swept_area_extent_max);
		if (entity_contacts_resolve(entity, MainGameData->active_entities, contact)) {
			velocity.vx = entity->velocity.vx;
			velocity.vy = entity->velocity.vy;
			velocity.vz = entity->velocity.vz;
			result |= 4;
			entity->contact_flags |= TOUCH_ENTITY;
		}
	}
	if (MainGameData->mode != MODE_CLING || !MoverIsPlayer) {
		upright = 1;
		velocity.vx += entity_push_out.vx;
		velocity.vy += entity_push_out.vy;
		velocity.vz += entity_push_out.vz;
	} else
		upright = 0;
	if (mask & PROBE_NEAR) {
		if (!(mask & PROBE_ENTITIES))
			entity_swept_box_get(entity, &mover_swept_area_extent_min, &mover_swept_area_extent_max);
		near_entities_collect(entity, MainGameData->active_entities);
	}

	if (entity->faces_kept <= 0) {
		entity->before_last_position.vx = entity->last_position.vx;
		entity->before_last_position.vy = entity->last_position.vy;
		entity->before_last_position.vz = entity->last_position.vz;
		entity->faces_kept = entity->faces_keep_time;
		ray.vx = velocity.vx;
		ray.vy = velocity.vy;
		ray.vz = velocity.vz;
		first_face_to_try = entity->wall_entity ? 0 : touched_face_get(entity, TOUCHED_WALL);
		entity->nearest_distance = 50000000;
		LastHitFace = 0;
		cell_unloaded = 0;
		entity->wall_face = 0;
		entity->wall_entity = 0;
		hit_cell_x = entity->wall_cell_x;
		hit_cell_z = entity->wall_cell_z;
		LastLevel = entity->wall_level;
		if (mask & PROBE_WALL) {
			if (upright)
				height = -entity->height >> 1;
			else
				height = -entity->height + 150;
			if (mask & PROBE_SIDES) {
				/* one side each second frame, the direction of the movement in between, each a little to the left or right */
				first_face_to_try = 0;
				turn = (MainGameData->frames / 6 & 1) * 22 - 11;
				if (MoverIsPlayer)
					length = 280;
				else
					length = entity->ray_radius >> 1;
				phase = MainGameData->frames % 6;
				switch (phase) {
				case 1: {
					int angle;

					angle = turn + 1024;
					probe_ray_set(0, (entity->rotation.vy + angle) & 4095, 0, length, &reach);
					height = -entity->height >> 1;
					side = TOUCH_WALL_RIGHT;
					break;
				}
				case 3: {
					int angle;

					angle = turn - 1024;
					probe_ray_set(0, (entity->rotation.vy + angle) & 4095, 0, length, &reach);
					height = -entity->height >> 1;
					side = TOUCH_WALL_LEFT;
					break;
				}
				case 5: {
					int angle;

					angle = turn + 2048;
					probe_ray_set(0, (entity->rotation.vy + angle) & 4095, 0, length, &reach);
					height = -entity->height >> 1;
					side = TOUCH_WALL_BEHIND;
					break;
				}
				default: {
					int angle;

					if ((MainGameData->frames & 15) == 0) {
						heading = (entity->rotation.vy + 2048) & 4095;
						velocity.vx /= 2;
						velocity.vz /= 2;
					} else if (velocity.vx | velocity.vz)
						heading = heading_of(velocity.vx, velocity.vz) & 4095;
					else
						heading = (entity->rotation.vy + 2048) & 4095;
					bound = (heading - entity->rotation.vy - 512) & 4095;
					if (bound < 1024)
						side = TOUCH_WALL_LEFT;
					else if (bound < 2048) {
						side = TOUCH_WALL_AHEAD;
						length = entity->ray_radius >> 1;
					} else if (bound < 3072)
						side = TOUCH_WALL_RIGHT;
					else
						side = TOUCH_WALL_BEHIND;
					angle = turn + 2048;
					probe_ray_set(0, (heading + angle) & 4095, 0, length, &reach);
					break;
				}
				}
			} else {
				if (entity->velocity.vx | entity->velocity.vz)
					heading = heading_of(entity->velocity.vx, entity->velocity.vz) & 4095;
				else
					heading = entity->rotation.vy & 4095;
				probe_ray_set(0, heading, 0, entity->ray_radius >> 1, &reach);
				entity->contact_flags &= ~TOUCH_WALLS;
				if (velocity.vx > 0)
					reach.vx = ABS(reach.vx);
				else if (velocity.vx < 0)
					reach.vx = -ABS(reach.vx);
				if (velocity.vz > 0)
					reach.vz = ABS(reach.vz);
				else if (velocity.vz < 0)
					reach.vz = -ABS(reach.vz);
			}
			ray.vx = velocity.vx + reach.vx;
			start.vx = entity->position.vx + (ray.vx < 0 ? 10 : -10);
			start.vy = entity->position.vy + height;
			ray.vy = 0;
			ray.vz = velocity.vz + reach.vz;
			start.vz = entity->position.vz + (ray.vz >= 0 ? -10 : 10);
			entity->wall_face = level_ray_test(&start, &ray, RAY_WALL, stops);
			if (mask & PROBE_NEAR) {
				hit = near_entities_ray_test(&start, &ray, RAY_WALL, stops);
				if (hit)
					entity->wall_face = hit;
			}
			entity->contact_flags &= ~side;
			if (entity->wall_face)
				entity->contact_flags |= side;
			ray.vx -= reach.vx;
			ray.vy = 0;
			ray.vz -= reach.vz;
			if (MoverIsPlayer) {
				int count = 0, last = 0, met;

				/* a player held on two sides or more goes back to where fewer touched */
				met = entity->contact_flags & TOUCH_WALL_RIGHT;
				if (met) {
					count++;
					last = met;
				}
				met = entity->contact_flags & TOUCH_WALL_LEFT;
				if (met) {
					count++;
					last = met;
				}
				met = entity->contact_flags & TOUCH_WALL_BEHIND;
				if (met) {
					count++;
					last = met;
				}
				met = entity->contact_flags & TOUCH_WALL_AHEAD;
				if (met) {
					count++;
					last = met;
				}
				if (count == 1 && side != last && (entity->probe_reach <= 0 || entity->contact_flags & TOUCH_WALL_AHEAD))
					ray.vx = ray.vz = 0;
				if (count < 2) {
					player_past_steps[breadcrumb_index].x = entity->position.vx;
					player_past_steps[breadcrumb_index].y = entity->position.vy;
					player_past_steps[breadcrumb_index].z = entity->position.vz;
					player_past_steps[breadcrumb_index].heading = entity->rotation.vy;
					breadcrumb_age = 0;
					breadcrumb_index = (breadcrumb_index + 1) % 7;
				} else {
					entity->position.vx = number_approach(entity->position.vx, player_past_steps[breadcrumb_index].x, 2000);
					entity->position.vz = number_approach(entity->position.vz, player_past_steps[breadcrumb_index].z, 2000);
					if (MainGameData->mode != MODE_FOOT)
						entity->position.vy = number_approach(entity->position.vy, player_past_steps[breadcrumb_index].y, 2000);
					entity->rotation.vy = angle_approach(entity->rotation.vy, player_past_steps[breadcrumb_index].heading);	/* without the rate */
					aim_base_heading = entity->rotation.vy;
					if (side != TOUCH_WALL_AHEAD)
						ray.vx = ray.vz = 0;
					if (breadcrumb_age++ > 10 && side & (TOUCH_WALL_LEFT | TOUCH_WALL_RIGHT | TOUCH_WALL_BEHIND) && entity->wall_face) {
						if (LastHitFace != 0)
							face = (LevelFace *)entity->wall_face;
						else
							face = cell_face_find(LastLevel, hit_cell_x, hit_cell_z,
									       entity->wall_face);
						entity->position.vx -= face->normal_x / 30;
						entity->position.vz -= face->normal_z / 30;
						entity->contact_flags &= ~side;
					}
					entity->frame_step = 0;
					entity->probe_reach = 0;
				}
			}
			if (entity->wall_face && MoverIsPlayer) {
				LevelFace *touched = LastHitFace ? (LevelFace *)entity->wall_face
					: cell_face_find(LastLevel, hit_cell_x, hit_cell_z, entity->wall_face);

				switch (touched->ground & GROUND_KIND) {
				case GROUND_DEADLY:
					player_hazard = HAZARD_DEADLY_WALL;
					break;
				case GROUND_HURTS:
					player_hazard = HAZARD_HURTING_GROUND;
					break;
				}
			}
			/* only the wall ahead is remembered */
			if (side & (TOUCH_WALL_LEFT | TOUCH_WALL_RIGHT | TOUCH_WALL_BEHIND)) {
				if (entity->wall_face && entity != MainGameData->camera)
					contact_events_post(EVENT_HIT, EVENT_WALL);
				entity->wall_face = wall_face;
				entity->wall_entity = wall_entity;
				entity->contact_flags = (entity->contact_flags & ~TOUCH_WALL_AHEAD) | (contact_flags & TOUCH_WALL_AHEAD);
			}
		}
		if (mask & PROBE_RAY) {
			if (velocity.vx | velocity.vz)
				heading = heading_of(velocity.vx, velocity.vz) & 4095;
			else
				heading = entity->rotation.vy & 4095;
			probe_ray_set(entity->rotation.vx, heading, 0, entity->ray_radius >> 1, &reach);
			entity->contact_flags &= ~TOUCH_WALLS;
			if (velocity.vx > 0)
				reach.vx = ABS(reach.vx);
			else if (velocity.vx < 0)
				reach.vx = -ABS(reach.vx);
			if (velocity.vy > 0)
				reach.vy = ABS(reach.vy);
			else if (velocity.vy < 0)
				reach.vy = -ABS(reach.vy);
			if (velocity.vz > 0)
				reach.vz = ABS(reach.vz);
			else if (velocity.vz < 0)
				reach.vz = -ABS(reach.vz);
			start.vx = entity->position.vx;
			ray.vx = velocity.vx + reach.vx;
			start.vy = entity->position.vy;
			ray.vy = velocity.vy + reach.vy;
			start.vz = entity->position.vz;
			ray.vz = velocity.vz + reach.vz;
			kind = entity->contact_kind & KIND_ANY_SHOT ? RAY_SHOT : RAY_WAY;
			entity->wall_face = level_ray_test(&start, &ray, kind, stops);
			if (mask & PROBE_NEAR) {
				hit = near_entities_ray_test(&start, &ray, kind, stops);
				if (hit)
					entity->wall_face = hit;
			}
			ray.vx -= reach.vx;
			ray.vy = 0;
			ray.vz -= reach.vz;
		}
		if (!(mask & (PROBE_RAY | PROBE_KEEP_WALL | PROBE_WALL))) {
			entity->wall_level = 0;
			entity->wall_cell_z = 0;
			entity->wall_cell_x = 0;
			entity->wall_entity = 0;
			entity->wall_face = 0;
		}
		if (entity->wall_face) {
			if (entity != MainGameData->camera)
				contact_events_post(EVENT_HIT, EVENT_WALL);
			entity->wall_entity = LastHitFace;
			entity->wall_cell_x = hit_cell_x;
			entity->wall_cell_z = hit_cell_z;
			entity->wall_level = LastLevel;
			result |= 1;
		}
		if (ABS(ray.vx - velocity.vx) != 0 || ABS(ray.vz - velocity.vz) != 0) {
			entity->position.vx += ray.vx * 2500 / 4096;
			entity->position.vz += ray.vz * 2500 / 4096;
		} else {
			entity->position.vx += ray.vx;
			entity->position.vz += ray.vz;
		}

		/* the floor */
		if (velocity.vy > 0 && entity->push.vy < 0)
			first_face_to_try = 0;
		else
			first_face_to_try = entity->floor_entity ? 0 : (entity->shadow_effect ? touched_face_get(entity, TOUCHED_OTHER_FLOOR) : touched_face_get(entity, TOUCHED_FLOOR));
		ceiling_space = 16777215;
		LastHitFace = 0;
		entity->floor_face = 0;
		entity->floor_entity = 0;
		hit_cell_x = entity->floor_cell_x;
		hit_cell_z = entity->floor_cell_z;
		LastLevel = entity->floor_level;
		if (mask & PROBE_FLOOR) {
			if (velocity.vy >= 0) {
				start.vy = entity->position.vy - entity->height + entity->middle.vy;
				ray.vy = entity->height + 2048;
				start.vx = entity->position.vx;
				ray.vx = 0;
				start.vz = entity->position.vz;
				ray.vz = 0;
				below = level_ray_test(&start, &ray, RAY_FLOOR, 0);
				if (mask & PROBE_NEAR) {
					hit = near_entities_ray_test(&start, &ray, RAY_FLOOR, 0);
					if (hit)
						below = hit;
				}
				if (MoverIsPlayer && below && level_under_player && MainGameData->frames - level_under_player->start_time >= 3
				    && MainGameData->frames > 20) {
					if (player_level_number != level_under_player->number) {
						if (MainGameData->level)
							gp_event_post(MainGameData->level, EVENT_LEVEL_LEFT, 0);
						if (level_under_player)
							gp_event_post(level_under_player, EVENT_LEVEL_ENTERED, 0);
					}
					MainGameData->level = level_under_player;
					player_level_number = level_under_player->number;
				}
				entity->floor_cell_x = hit_cell_x;
				entity->floor_cell_z = hit_cell_z;
				entity->floor_level = LastLevel;
				bound = start.vy + ray.vy;
				if (ray.vy - 1 > entity->height) {
					if (entity != MainGameData->player || !player_held_animation) {
						if (probe_call_waits) {
							if (face_script_data[7] < entity->height)
								probe_call(4);
							if (MoverIsPlayer)
								probe_call(64);
						}
					}
					ray.vy = velocity.vy;
					entity->floor_entity = 0;
				} else {
					if (entity != MainGameData->player || !player_held_animation) {
						if (probe_call_waits) {
							probe_call(4);
							if (MoverIsPlayer)
								probe_call(64);
						}
						contact_events_post(EVENT_HIT, EVENT_FLOOR);
					}
					result |= 2;
					ray.vy -= entity->height;
					entity->floor_face = below;
					entity->floor_entity = LastHitFace;
				}
			} else {
				int middle;

				/* rising: how far down the ground may be, then the ceiling */
				if (entity->shadow_effect) {
					start.vy = entity->position.vy - entity->height + entity->middle.vy;
					ray.vy = entity->height + 2048;
					start.vx = entity->position.vx;
					ray.vx = 0;
					start.vz = entity->position.vz;
					ray.vz = 0;
					below = level_ray_test(&start, &ray, RAY_FLOOR, 0);
					if (mask & PROBE_NEAR) {
						hit = near_entities_ray_test(&start, &ray, RAY_FLOOR, 0);
						if (hit)
							below = hit;
					}
					if (MoverIsPlayer && below) {
						MainGameData->level = level_under_player;
						if (probe_call_waits)
							probe_call(64);
					}
					bound = start.vy + ray.vy;
				} else
					bound = entity->bound_y;
				middle = entity->middle.vy - 25;
				start.vy = entity->position.vy + middle;
				ray.vy = velocity.vy - entity->height;
				start.vx = entity->position.vx;
				ray.vx = 0;
				start.vz = entity->position.vz;
				ray.vz = 0;
				LastHitFace = 0;
				entity->floor_face = level_ray_test(&start, &ray, RAY_FLOOR, stops);
				if (mask & PROBE_NEAR) {
					hit = near_entities_ray_test(&start, &ray, RAY_FLOOR, stops);
					if (hit)
						entity->floor_face = hit;
				}
				entity->floor_entity = LastHitFace;
				entity->floor_cell_x = hit_cell_x;
				entity->floor_cell_z = hit_cell_z;
				entity->floor_level = LastLevel;
				if (entity->floor_face) {
					contact_events_post(EVENT_HIT, EVENT_FLOOR);
					result |= 2;
				}
				ray.vy += entity->height;
				if (entity->position.vy + ray.vy > bound)
					ray.vy = bound - entity->position.vy;
			}
			if (MoverIsPlayer && ceiling_space < entity->height)
				player_low_ceiling = ceiling_space;
		} else {
			ray.vy = velocity.vy;
			bound = entity->bound_y;
		}
		if (entity->floor_face) {
			/* down a steep floor */
			slope = MoverIsPlayer ? sliding_floor_normal.vy : touched_face_get(entity, TOUCHED_FLOOR)->normal_y;
			if (ABS(slope) < 2900) {
				slope = sliding_floor_normal.vx >> 3;
				slope = SIGNED_SQUARE(slope);
				entity->position.vx -= slope / 3000;
				slope = sliding_floor_normal.vz >> 3;
				slope = SIGNED_SQUARE(slope);
				entity->position.vz -= slope / 3000;
			}
		}
		entity->bound_y = bound;
		entity->other_floor_face = below;
		if (entity->bound_y >= entity->position.vy - (entity->height >> 1)) {
			entity->shadow_size = (2048 - (entity->bound_y - entity->position.vy)) * entity->width >> 13;
			if (entity->shadow_size < 0)
				entity->shadow_size = 0;
		} else
			entity->shadow_size = 0;
		if (ray.vy < velocity.vy) {
			if (MoverIsPlayer)
				entity->position.vy += ray.vy * 1500 / 4096;
			else
				entity->position.vy += ray.vy;
			entity->contact_flags |= TOUCH_GROUND;
		} else
			entity->position.vy += ray.vy;

		/* what it can ride on */
		first_face_to_try = touched_face_get(entity, TOUCHED_RIDDEN);
		LastHitFace = 0;
		entity->ridden_face = 0;
		entity->ridden_entity = 0;
		hit_cell_x = entity->ridden_cell_x;
		hit_cell_z = entity->ridden_cell_z;
		LastLevel = entity->ridden_level;
		if (mask & PROBE_RIDE) {
			ahead = zero;
			probe_ray_set(entity->rotation.vx, entity->rotation.vy, entity->rotation.vz, entity->ray_radius - 80, &ahead);
			ahead.vy = 200;
			start.vx = entity->position.vx + ahead.vx;
			ray.vx = 0;
			start.vy = entity->position.vy - entity->height;
			ray.vy = 200;
			start.vz = entity->position.vz + ahead.vz;
			ray.vz = 0;
			entity->ridden_face = level_ray_test(&start, &ray, RAY_RIDE, 0);
			if (!entity->ridden_face && mask & PROBE_NEAR)
				entity->ridden_face = near_entities_ray_test(&start, &ray, RAY_RIDE, 0);
			entity->ridden_cell_x = hit_cell_x;
			entity->ridden_cell_z = hit_cell_z;
			entity->ridden_level = LastLevel;
			if (LastHitFace || (entity->ridden_face && touched_face_get(entity, TOUCHED_RIDDEN)->normal_y > 3500)) {
				entity->ridden_entity = LastHitFace;
				contact_events_post(EVENT_HIT, EVENT_FLOOR);
				bound = ray.vy - 100;
				entity->position.vy += bound;
			} else
				entity->ridden_face = 0;
		}
		entity->flags = (entity->flags & ~ENTITY_NO_LEVEL) | cell_unloaded;
		entity->last_position.vx = entity->position.vx;
		entity->last_position.vy = entity->position.vy;
		entity->last_position.vz = entity->position.vz;
	} else {
		entity->faces_kept--;
		if (!entity->floor_face)
			entity->position.vy += velocity.vy;
		if (!entity->wall_face) {
			entity->position.vx += velocity.vx;
			entity->position.vz += velocity.vz;
		}
	}

	/* drag and gravity */
	if (entity->damping.vx != 0 || entity->damping.vz != 0) {
		entity->velocity.vx = entity->velocity.vx * entity->damping.vx / 4096;
		entity->velocity.vy = (entity->velocity.vy - entity->root_move.vy) * entity->damping.vy / 4096;
		entity->velocity.vz = entity->velocity.vz * entity->damping.vz / 4096;
		if (entity->contact_flags & TOUCH_GROUND)
			entity->velocity.vy = (entity->velocity.vy - entity->root_move.vy) * entity->ground_damping / 4096;
		if (entity->velocity.vy < 200)
			entity->velocity.vy += entity->gravity;
		if (entity->velocity.vy > 200)
			entity->velocity.vy = 200;
	}
	if (entity->floor_entity || entity->wall_entity) {
		PlayerEntity *touched;
		int flags;

		/* who stands on which side of what they touch */
		touched = entity->wall_entity;
		if (touched) {
			if (touched->safe_position.vx < entity->safe_position.vx)
				entity->contact_flags |= TOUCH_PAST_X;
			else
				touched->contact_flags |= TOUCH_PAST_X;
			if (touched->safe_position.vz < entity->safe_position.vz)
				entity->contact_flags |= TOUCH_PAST_Z;
			else
				touched->contact_flags |= TOUCH_PAST_Z;
		}
		touched = entity->floor_entity;
		if (touched) {
			if (entity->safe_position.vy > touched->safe_position.vy) {
				flags = entity->contact_flags;
				entity->contact_flags = flags | TOUCH_BELOW;
				if (touched->contact_damage != 0 && touched->contact_kind & KIND_SOLID)
					entity->contact_flags = flags | TOUCH_HURT_NEXT | TOUCH_BELOW | TOUCH_CRUSHED;
			} else {
				flags = touched->contact_flags;
				touched->contact_flags = flags | TOUCH_BELOW;
				if (entity->contact_damage != 0 && entity->contact_kind & KIND_SOLID)
					touched->contact_flags = flags | TOUCH_HURT_NEXT | TOUCH_BELOW | TOUCH_CRUSHED;
			}
		}
	}
	if (!(entity->flags & ENTITY_NOT_PUT_BACK) && entity != MainGameData->camera && !MainGameData->safe_return_off && entity->flags & ENTITY_NO_LEVEL
	    && MainGameData->frames > 20) {
		entity->position.vx = entity->safe_position.vx;
		entity->position.vy = entity->safe_position.vy;
		entity->position.vz = entity->safe_position.vz;
	}
	if (faces_kept <= 0)
		tallyForFaceSearches += 257;
	else
		tallyForFaceSearches++;
	return result;
}
