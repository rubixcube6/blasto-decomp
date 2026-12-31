/* cd2.c: loading models and script objects by name while the game runs, and the script natives about models. */
#include <stdio.h>	/* sprintf */
#include <string.h>	/* strlen, strcpy */
#include "blasto.h"	/* the shared types and declarations */
#include "../engine/gpvm.h"	/* gp_thread, the running script thread in $s7 */

/* Whether this record is still there: the game's state, an active entity, a level, a group of faces, a model or a script
   object. */
int record_is_alive(void *record)
{
	PlayerEntity *entity;
	LevelNode *level;
	TaggedFaces *faces;
	Model *model;
	ScriptObject *object;

	if (MainGameData == record)
		return 1;
	for (entity = MainGameData->active_entities; entity != 0; entity = entity->next_active)
		if (entity == record)
			return 1;
	for (level = first_of_levels; level != 0; level = level->next)
		if (level == record)
			return 1;
	for (faces = tagged_faces_list; faces != 0; faces = faces->next)
		if (faces == record)
			return 1;
	for (model = named_node_list; model != 0; model = model->next)
		if (model == record)
			return 1;
	for (object = MainGameData->objects; object != 0; object = object->next)
		if (object == record)
			return 1;
	return 0;
}

/* The model of an entity that asked for it is in memory: it is made a loaded one by the function that was given with it, and the
   entity's scripts get EVENT_LOADED.  One frame later the buffer goes too. */
void object_read_use(u_char *buffer, ObjectRead *read, int *callback)
{
	Model *(*done)();
	ScriptOwner *owner;
	AssetRecord *asset;
	char *name;
	int data_offset, request_serial;

	if (read == 0) {
		if (callback[3] == 0) {
			heap_free_if_set(buffer);
			spawn_load_gate--;
		}
		return;
	}
	name = read->name;
	owner = read->owner;
	done = read->done;
	request_serial = read->request_serial;
	data_offset = read->data_offset;
	if (named_node_lookup(name) != 0) {
		gp_event_dispatch(owner, EVENT_LOADED, 0);
		heap_free_if_set(buffer);
		heap_free_if_set(name);
		owner->request_serial = 0;
		return;
	}
	asset = asset_find(name);
	if (spawn_load_gate != 0) {
		callback[3] = 1;
		return;
	}
	handle_pool_free(read_copy_pool, read);
	if (asset != 0)
		asset->state = ASSET_LOADED;
	if (record_is_alive(owner) != 0 && owner->request_serial == request_serial) {
		done(buffer + data_offset, name);
		gp_event_dispatch(owner, EVENT_LOADED, 0);
		callback[3] = 2;
		callback[2] = 0;
	} else {
		if (asset != 0)
			asset->state = ASSET_ABSENT;
		heap_free_if_set(buffer);
		heap_free_if_set(name);
		owner->request_serial = 0;
		return;
	}
	spawn_load_gate++;
	owner->request_serial = 0;
	heap_free_if_set(name);
	callback[2] = 0;
}

/* A piece of an object's file has been read: it is used in the next frame. */
void object_read_done(u_char *buffer, ObjectRead *read)
{
	read->data_offset = 0;
	if (cd_queue_head != 0) {
		read->data_offset = cd_queue_head->start_offset;
		read->request_serial = cd_queue_head->serial;
	}
	frame_callback_add(object_read_use, (int)buffer, read);
}

/* Reads the file of a model for an entity in the background; when it is there, this function makes it a loaded one. */
void object_load_in_background(char *path, ScriptOwner *owner, char *name, Model *(*done)(), int argument)
{
	char file_path[80];
	char message[128];
	ObjectRead *read;
	OpenFile *file;
	char *copy;

	if (path == 0)
		return;
	sprintf(file_path, "%s", path);
	file = cd_file_open(file_path, 0, 0, 1);
	if (file == 0) {
		sprintf(message, "Error:Asynch call couldn't open file %s\n", path);
		error_report(message);
		return;
	}
	read = handle_pool_allocate(read_copy_pool);
	read->owner = owner;
	read->done = done;
	copy = heap_allocate_clear(strlen(name) + 1, 1, 1);
	strcpy(copy, name);
	read->name = copy;
	file_handle_size(file);
	owner->request_serial = request_serial_number;
	object_load_frame = MainGameData->frames;
	file_read_span_in_background(file, 0, file_handle_size(file), object_read_done, 0, (int)read, 0, 0, argument, "cd2.c", 200, 1, 1);
	if (++request_serial_number == 256)
		request_serial_number = 1;
	cd_queue_pump(0);
}

/* An unfinished stub: empty; gp_thread_unfinished gives it the running thread. */
void script_thread_unfinished(GpThread *thread) { }

/* Script natives that were never written; no script calls them. */
int gp_unfinished_native_564(void) { return GP_NEXT; }
int gp_unfinished_native_563(void) { return GP_NEXT; }

/* Suspends (or resumes, when suspend is 0) a list of threads and all they started once more. */
void thread_tree_suspend_count(GpThread *first, int suspend)
{
	GpThread *thread;

	for (thread = first; thread != 0; thread = thread->older) {
		if (suspend != 0) {
			thread->suspended++;
		} else {
			thread->suspended--;
			if (thread->suspended < 0)
				thread->suspended = 0;
		}
		if (thread->children != 0)
			thread_tree_suspend_count(thread->children, suspend);
	}
}

/* Script native: suspends (argument 0 = 1) or resumes (0) all threads of the owner once more, those they started too. */
int gp_threads_suspend_count(void)
{
	thread_tree_suspend_count(driven_owner->threads, gp_arg0);
	return GP_NEXT;
}

/* Script native: never written, and in no table. */
int gp_unfinished_native_unlisted_1(void) { return GP_NEXT; }

/* Finds an entity among a list of entities and all that hang on them; 0: it is not there. */
PlayerEntity *entity_tree_find(PlayerEntity *first, PlayerEntity *wanted)
{
	PlayerEntity *entity, *found;

	for (entity = first; entity != 0; entity = entity->sibling) {
		if (entity == wanted)
			return entity;
		if (entity->child != 0) {
			found = entity_tree_find(entity->child, wanted);
			if (found != 0)
				return found;
		}
	}
	return 0;
}

/* Script native: does nothing yet with the thread that called it; it is in no table. */
int gp_thread_unfinished(void)
{
	script_thread_unfinished(gp_thread);
	return GP_NEXT;
}

/* Script native: result = the entity, if it is among the game's entities, else 0. */
int gp_entity_in_game_get(void)
{
	gp_thread->result = (int)entity_tree_find(MainGameData->entities, driven_entity);
	return GP_NEXT;
}

/* Script native: result = 1 when the entity is no longer among the game's entities. */
int gp_entity_not_in_game_get(void)
{
	gp_thread->result = entity_tree_find(MainGameData->entities, driven_entity) == 0;
	return GP_NEXT;
}

/* Script native: result = the width of a texture of the model (argument 0: which). */
int gp_model_texture_width_get(void)
{
	gp_thread->result = driven_model->textures[gp_arg0].width;
	return GP_NEXT;
}

/* Script native: result = the height of a texture of the model (argument 0: which). */
int gp_model_texture_height_get(void)
{
	gp_thread->result = driven_model->textures[gp_arg0].height;
	return GP_NEXT;
}

/* Script native: result = a texture of the model's u in its page (argument 0: which). */
int gp_model_texture_u_get(void)
{
	gp_thread->result = driven_model->textures[gp_arg0].u;
	return GP_NEXT;
}

/* Script native: result = a texture of the model's v in its page (argument 0: which). */
int gp_model_texture_v_get(void)
{
	gp_thread->result = driven_model->textures[gp_arg0].v;
	return GP_NEXT;
}

/* Script native: result = the bits a pixel has in a texture of the model (argument 0: which). */
int gp_model_texture_bits_get(void)
{
	gp_thread->result = driven_model->textures[gp_arg0].bits;
	return GP_NEXT;
}

/* Script native: result = the x of the palette of a texture of the model (argument 0: which). */
int gp_model_texture_clut_x_get(void)
{
	gp_thread->result = driven_model->textures[gp_arg0].clut_x;
	return GP_NEXT;
}

/* Script native: result = the y of the palette of a texture of the model (argument 0: which). */
int gp_model_texture_clut_y_get(void)
{
	gp_thread->result = driven_model->textures[gp_arg0].clut_y;
	return GP_NEXT;
}

/* Script native: result = how many cells show a texture of the model (argument 0: which). */
int gp_model_texture_users_get(void)
{
	gp_thread->result = driven_model->textures[gp_arg0].users;
	return GP_NEXT;
}

/* Script natives that were never written (the unlisted ones are in no table); no script calls them. */
int gp_unfinished_native_unlisted_2(void) { return GP_NEXT; }
int gp_unfinished_native_unlisted_3(void) { return GP_NEXT; }
int gp_unfinished_native_unlisted_4(void) { return GP_NEXT; }
int gp_unfinished_native_unlisted_5(void) { return GP_NEXT; }
int gp_unfinished_native_unlisted_6(void) { return GP_NEXT; }
int gp_unfinished_native_unlisted_7(void) { return GP_NEXT; }
int gp_unfinished_native_unlisted_8(void) { return GP_NEXT; }
int gp_unfinished_native_unlisted_9(void) { return GP_NEXT; }
int gp_unfinished_native_unlisted_10(void) { return GP_NEXT; }
int gp_unfinished_native_unlisted_11(void) { return GP_NEXT; }
int gp_unfinished_native_unlisted_12(void) { return GP_NEXT; }
int gp_unfinished_native_unlisted_13(void) { return GP_NEXT; }
int gp_unfinished_native_unlisted_14(void) { return GP_NEXT; }
int gp_unfinished_native_unlisted_15(void) { return GP_NEXT; }
int gp_unfinished_native_unlisted_16(void) { return GP_NEXT; }
int gp_unfinished_native_unlisted_17(void) { return GP_NEXT; }
int gp_unfinished_native_unlisted_18(void) { return GP_NEXT; }
int gp_unfinished_native_unlisted_19(void) { return GP_NEXT; }
int gp_unfinished_native_unlisted_20(void) { return GP_NEXT; }
int gp_unfinished_native_unlisted_21(void) { return GP_NEXT; }
int gp_unfinished_native_unlisted_22(void) { return GP_NEXT; }
int gp_unfinished_native_566(void) { return GP_NEXT; }
int gp_unfinished_native_424(void) { }
