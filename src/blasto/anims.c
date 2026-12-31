/* anims.c: the animations: the classes' clips, markers and parts, the sets a script loads, playing an entity's animation, and the lists
   of cues and recorded tracks that drive a scene. */
#include "blasto.h"	/* the project's records and what the other files own */
#include <libetc.h>	/* getScratchAddr */
#include <sys/types.h>	/* u_char & co. */
#include <stdio.h>	/* sprintf */
#include <string.h>	/* strlen, strncmp */
#include <ctype.h>	/* toupper */
#include "../engine/gpvm.h"	/* gp_thread, the running script thread in $s7 */

extern Cue empty_cue_list_6[], empty_cue_list_7[], empty_cue_list_8[];	/* declared as arrays here, though spoken_lines.c defines a pointer of each name */
void root_joint_motion_apply(PlayerEntity *entity, int moving);
int second_animation_first_frame(PlayerEntity *entity, int animation);
int second_animation_last_frame(PlayerEntity *entity, int animation);

int animation_record_count = 0;		/* how many of entity_class_motion_list are taken */

/* The clip of a class's animation; 0 when the class does not have it. */
AnimationClip *animation_clip_find(int class_index, int animation)
{
	int index;

	for (index = entity_classes[class_index].clips_start;
	     index < entity_classes[class_index].clips_start + entity_classes[class_index].clip_count; index++) {
		if (entity_class_motion_list[index].clip.number == animation)
			return &entity_class_motion_list[index].clip;
	}
	return 0;
}

/* The first frame of an animation of a class, from 1; -1: the class does not have it. */
int animation_first_frame(int class_index, int animation)
{
	AnimationClip *clip = animation_clip_find(class_index, animation);
	int frame;

	if (clip == 0)
		frame = -1;
	else
		frame = clip->first;
	return frame;
}

/* Its last frame. */
int animation_last_frame(int class_index, int animation)
{
	AnimationClip *clip = animation_clip_find(class_index, animation);
	int frame;

	if (clip == 0)
		frame = -1;
	else
		frame = clip->last;
	return frame;
}

/* A class gets the frames of one more animation. */
void class_clip_add(int class_index, int number, int first, int last)
{
	if (entity_classes[class_index].clip_count == 0)
		entity_classes[class_index].clips_start = animation_record_count;
	entity_class_motion_list[animation_record_count].clip.number = number;
	entity_class_motion_list[animation_record_count].clip.first = first;
	entity_class_motion_list[animation_record_count].clip.last = last;
	animation_record_count++;
	entity_classes[class_index].clip_count++;
}

/* A class gets the record of one more part, for the caller to fill. */
ClassPart *class_part_add(int class_index)
{
	if (entity_classes[class_index].part_count == 0)
		entity_classes[class_index].parts_start = animation_record_count;
	entity_classes[class_index].part_count++;
	animation_record_count += 2;
	return (ClassPart *)&entity_class_motion_list[animation_record_count - 2];
}

/* A class gets one more marker at a frame.  Frame -1 has one marker, the first; it is written again when there is one. */
void class_marker_add(int class_index, int frame, int parameter)
{
	int index = animation_record_count;

	if (entity_classes[class_index].marker_count == 0)
		entity_classes[class_index].markers_start = index;
	if (frame == -1)
		index = entity_classes[class_index].markers_start;
	if (frame != -1 || entity_classes[class_index].marker_count == 0) {
		entity_classes[class_index].marker_count++;
		animation_record_count++;
	}
	entity_class_motion_list[index].marker.frame = frame;
	entity_class_motion_list[index].marker.parameter = parameter;
}

/* Fill a set of the player's animations: where its frames lie, from the table of them all or, without one, from the model's file. */
void animation_set_register(int set, char *name, char *kind, int *offsets)
{
	char path[64];

	animation_bank_slots[set].class_index = class_number_find(name);
	animation_bank_slots[set].number = -1;
	if (offsets != 0) {
		animation_bank_slots[set].frames_offset = offsets[set];
	} else {
		sprintf(path, "%s%s\\%s.BOF", "LEVEL1\\", kind, name);
		debug_hook();
		animation_bank_slots[set].frames_offset = ((BofHeader *)file_load_span(path, sizeof(BofHeader)))->frames_offset;
	}
}

int animation_sets_ready = 0;		/* 1: animation_sets_load has run */

/* The sets of the player's animations, with the table of where their frames lie when it is on the disc.  Done once. */
void animation_sets_load(void)
{
	char path[64];
	int *offsets;

	if (animation_sets_ready == 0) {
		offsets = 0;
		sprintf(path, "LEVEL1\\ANIMDAT.STE");
		if (lfs_file_size(path))
			offsets = file_load2(path);
		animation_set_register(0, "BLASTO", "BOF", offsets);
		animation_set_register(10, "BLASTE", "BOF", offsets);
		animation_set_register(13, "BLASTED", "BOF", offsets);
		animation_set_register(11, "BLASTID", "BOF", offsets);
		animation_set_register(2, "BLASTJP", "BOF", offsets);
		animation_set_register(1, "BLASTKF", "BOF", offsets);
		animation_set_register(3, "BLASTSW", "BOF", offsets);
		animation_set_register(4, "BLASTS0", "BOF", offsets);
		animation_sets_ready = 1;
	}
	file_load_span(0, 0);
	file_load2(0);
}

/* Starts the player's animations: loads the table of them, takes the first set's class and asks for set 3. */
void player_animations_init(GameState *game)
{
	animation_sets_load();
	MainGameData->player->animation_set = -1;
	MainGameData->player->second_class_index = animation_bank_slots[0].class_index;
	MainGameData->player->unused_animation_word_2 = 0;
	MainGameData->player->unused_animation_word = 0;
	animation_bank_slots[3].number = 0;
	player_animation_set_request(3, 0);
}

#define NO_ANIMATION_FILE 0xFFFF0001	/* AnimationBank.number: its file is not there */

/* A read of animation_frames_read has ended: *done is inverted, or tells that there is no data. */
void background_read_done(u_char *buffer, int *done)
{
	if (buffer != 0)
		*done = ~*done;
	else
		*done = NO_ANIMATION_FILE;
}

/* Read a part of a file in the background; *done tells the end, NO_ANIMATION_FILE that the file is not there. */
void animation_frames_read(char *name, u_char *destination, int offset, int size, int *done, int priority)
{
	char path[64];
	OpenFile *file;

	sprintf(path, "%s", name);
	file = cd_file_open(path, 0, 0, 1);
	if (file == 0) {
		*done = NO_ANIMATION_FILE;
		return;
	}
	file_read_span_in_background(file, offset, size, background_read_done, 0, (int)done, destination, 0, priority, "anims.c", 356, 1, 0);
	cd_queue_pump(0);
}

/* Script native: result = 1 if one of the player's first five animation sets is in memory or on its way, else 0. */
int gp_animation_sets_used(void)
{
	int set;

	gp_thread->result = 0;
	for (set = 0; set < 5; set++)
		if (animation_bank_slots[set].number != -1)
			gp_thread->result = 1;
	return GP_NEXT;
}

/* Asks for frames of one of the player's animation sets, unless the set is in use or the same was asked for last: number tells
   which part of the set's file, of that many frames each (set 4 has a file for each), and they go into the model from the frame
   first on.  The first five sets share that room, so the others of them are gone.  1: the part is in memory; 0: it is being
   read; -1: nothing was asked for. */
int animation_set_request(PlayerEntity *entity, int set, char *name, int number, int first, int frames)
{
	BofHeader *header = entity->model->jointed;
	int offset = 0, size = 0, other;
	u_char *data = (u_char *)header;
	u_char *destination;
	char path[40];	/* nothing uses it */

	if (animation_bank_slots[set].in_use == 0) {
		if (entity->animation_set != (set | number << 16)) {
			if (set < 5)
				for (other = 0; other < 5; other++)
					if (other != set)
						animation_bank_slots[other].number = -1;
			entity->animation_set = set | number << 16;
			if (animation_bank_slots[set].number != number) {
				offset = animation_bank_slots[set].frames_offset;
				if (set != 4)
					offset += header->frame_size * (frames * number);
				size = header->frame_size * frames;
				destination = data + header->frames_offset + header->frame_size * first;
				animation_bank_slots[set].number = ~number;
				animation_frames_read(file_lookup(name, "BOF"), destination, offset, size, &animation_bank_slots[set].number,
				    player_animation_urgency_list[set] * 15000);
			}
			return animation_bank_slots[set].number >= 0;
		}
	} else
		debug_hook();
	return -1;
}

/* The harm an entity's touch does: a tenth of its class's or, when that is more, of its weapons'.  Nothing calls it. */
int contact_damage_get(PlayerEntity *entity)
{
	int damage = entity_classes[entity->class_index].contact_damage;
	int weapon;

	if (entity->class_index == -1 || entity->health <= 0)
		return 0;
	weapon = entity_classes[entity->class_index].sockets[0].weapon;
	if (weapon != 0) {
		weapon = weapon_damage(weapon);
		if (damage < weapon)
			damage = weapon;
	}
	weapon = entity_classes[entity->class_index].sockets[1].weapon;
	if (weapon != 0) {
		weapon = weapon_damage(weapon);
		if (damage < weapon)
			damage = weapon;
	}
	return damage / 10;
}

int current_line_cue_number;	/* where the next cue goes in the list being written */
Cue *line_cues;		/* that list, or in spoken_lines.c the next cue of the one being played */

/* Says whether an animation set of the player is in use: while it is, animation_set_request reads nothing into its place. */
int animation_set_in_use_set(int set, int in_use)
{
	return animation_bank_slots[set].in_use = in_use;
}

/* Is the set in use? */
int animation_set_in_use_get(int set)
{
	return animation_bank_slots[set].in_use;
}

/* The set is in use from now on; returns whether it was before. */
int animation_set_claim(int set)
{
	int before = animation_bank_slots[set].in_use;

	animation_bank_slots[set].in_use = 1;
	return before;
}

/* The set is no longer in use; returns whether it was before. */
int animation_set_release(int set)
{
	int before = animation_bank_slots[set].in_use;

	animation_bank_slots[set].in_use = 0;
	return before;
}

/* Asks for one of the player's animation sets by its number; for set 4 there is a file per weapon, for some others number tells
   the part of the file.  Sets 1 and 2 are not asked for while the player swims. */
int player_animation_set_request(unsigned int set, int number)
{
	char name[40];
	PlayerEntity *player = MainGameData->player;

	switch (set) {
	case 0:
		break;
	case 4:
		sprintf(name, "BLASTS%d", number);
		debug_hook();
		animation_bank_slots[set].class_index = class_number_find(name);
		player_animation_urgency_list[set] = 1;
		animation_set_request(player, 4, name, number, 463, 300);
		break;
	case 3:
		player_animation_urgency_list[set] = 0;
		animation_set_request(player, 3, "BLASTSW", 0, 463, 300);
		break;
	case 1:
		player_animation_urgency_list[set] = 1;
		if (MainGameData->mode != MODE_SWIM)
			animation_set_request(player, 1, "BLASTKF", 0, 463, 300);
		break;
	case 2:
		player_animation_urgency_list[set] = 1;
		if (MainGameData->mode != MODE_SWIM)
			animation_set_request(player, 2, "BLASTJP", 0, 463, 300);
		break;
	case 10:
		player_animation_urgency_list[set] = 1;
		animation_set_request(player, 10, "BLASTE", number, 763, 40);
		break;
	case 11:
		player_animation_urgency_list[set] = 0;
		animation_set_request(player, 11, "BLASTID", number, 805, 50);
		break;
	case 13:
		player_animation_urgency_list[set] = 1;
		animation_set_request(player, 13, "BLASTED", number, 855, 50);
		break;
	}
	return 1;
}

/* Sets a word of the entity that nothing reads. */
int unused_word_reset(PlayerEntity *entity)
{
	return entity->unused_animation_word = -1;
}

/* The player goes over to the set of animations just read.  1: done; 0: the set is empty; -1: another one is wanted now;
   -2: and this one is still in use. */
int player_animation_set_change(PlayerEntity *entity, int set, int number)
{
	if (set == 0) {
		entity->class_index = animation_bank_slots[0].class_index;
		entity->last_animation_set = 0;
		entity->extra_set_played = 0;
		entity->probe_reach = 0;
		return 1;
	}
	if (set < 5) {
		if (entity->animation_set == (set | (number << 16))) {
			if (animation_bank_slots[set].number >= 0) {
				animation_bank_slots[set].number = number;
				entity->class_index = animation_bank_slots[set].class_index;
				entity->last_animation_set = entity->animation_set;
				entity->extra_set_played = 0;
				entity->probe_reach = 0;
			}
			return animation_bank_slots[set].number >= 0;
		}
		if (animation_bank_slots[set].in_use != 0)
			return -2;
		else
			return -1;
	}
	if (entity->animation_set == (set | (number << 16))) {
		if (animation_bank_slots[set].number >= 0) {
			animation_bank_slots[set].number = number;
			entity->class_index = animation_bank_slots[set].class_index;
			entity->last_animation_set = entity->animation_set;
			entity->extra_set_played = 1;
			entity->probe_reach = 0;
		}
		return animation_bank_slots[set].number >= 0;
	}
	if (animation_bank_slots[set].in_use != 0)
		return -2;
	return -1;
}

/* Never written; nothing calls it. */
void animation_unfinished_1(void) {}

/* The number of the class of this name, in any letters; -1: there is none. */
int class_number_find(char *name)
{
	EntityClass *class = entity_classes;
	char upper[32];
	int index;

	if (name == 0)
		return 0;
	for (index = 0; index <= strlen(name); index++)
		upper[index] = toupper(name[index]);
	for (index = 0; class->name[0] != 0; index++, class++)
		if (strncmp(upper, class->name, 8) == 0)
			return index;
	return -1;
}

/* Goes over to an animation (animation_blend), also when it is the one that plays. */
int animation_blend_again(PlayerEntity *entity, int animation)
{
	entity->animation = -1;
	return animation_blend(entity, animation);
}

/* Starts an animation at once (animation_start), also when it is the one that plays. */
int animation_start_again(PlayerEntity *entity, int animation)
{
	entity->animation = -1;
	return animation_start(entity, animation);
}

/* The same as animation_blend_again for the second animation.  Nothing calls it. */
void second_animation_blend_again(PlayerEntity *entity, int animation)
{
	entity->second_animation = -1;
	second_animation_blend(entity, animation);
}

/* Begins the second animation again, at once, also when it is the one that plays. */
void second_animation_start_again(PlayerEntity *entity, int animation)
{
	entity->second_animation = -1;
	second_animation_start(entity, animation);
}

/* The classes of entities that the scripts CHARDEF set up (class_register). */
EntityClass entity_classes[80] = {{{0}}};

/* Which animation the player shows while it has a companion, by the one it would show alone. */
unsigned char companion_animations[64] = {
	17, 18, 17, 0, 2, 17, 27, 26, 17, 1, 28, 1, 23, 24, 10, 22,
	3, 11, 12, 13, 14, 15, 16, 8, 9, 17, 6, 7, 4, 5, 17, 21,
	25, 17, 17, 17, 17, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
};

/* The player's set of animations for each way to move (GameState.mode); the last two are for none. */
int animation_set_of_mode[8] = {0, 0, 0, 2, 3, 0, 0, 0};

/* An entity, and its companion with it, goes over to another animation; the frame it shows moves to its first one.  The player on a
   vehicle has other animations.  Gives the animation it has now. */
int animation_blend(PlayerEntity *entity, int animation)
{
	int number = animation;
	int result = number;
	int frame;

	if (entity == MainGameData->player && entity->companion != 0)
		animation = companion_animations[number];
	if (entity->animation != number) {
		frame = entity_animation_first_frame(entity, animation) << 8;
		if (frame >= 0) {
			entity->animation_state = ANIMATION_NEW;
			entity->frame_stepped = 0;
			entity->next_frame = frame;
			entity->frame = (entity->frame >> 8) << 8;
			root_joint_motion_apply(entity, 0);
			entity->animation = number;
			result = number;
		} else {
			result = entity->animation;
			entity->animation_state = ANIMATION_ENDED;
		}
	}
	if (entity->companion != 0)
		result = animation_blend(entity->companion, number);
	return result;
}

/* The same at once: the entity shows the new animation's first frame. */
int animation_start(PlayerEntity *entity, int animation)
{
	int number = animation;
	int result = number;
	int frame;

	if (entity == MainGameData->player && entity->companion != 0)
		animation = companion_animations[number];
	if (entity->animation != number) {
		frame = entity_animation_first_frame(entity, animation) << 8;
		if (frame >= 0) {
			entity->animation_state = ANIMATION_NEW;
			entity->frame_stepped = 0;
			entity->frame = frame;
			root_joint_motion_apply(entity, 0);
			entity->animation = number;
			result = number;
		} else {
			result = entity->animation;
			entity->animation_state = ANIMATION_ENDED;
		}
	}
	if (entity->companion != 0)
		result = animation_start(entity->companion, number);
	return result;
}

/* The same at a frame of the new animation, counted from its first. */
int animation_frame_set(PlayerEntity *entity, int number, int offset)
{
	int animation = number;
	int result = number;
	int frame;

	if (entity == MainGameData->player && entity->companion != 0)
		animation = companion_animations[number];
	if (entity->animation != number) {
		frame = (entity_animation_first_frame(entity, animation) + offset) << 8;
		if (frame >= 0) {
			entity->animation_state = ANIMATION_NEW;
			entity->frame_stepped = 0;
			entity->frame = frame;
			root_joint_motion_apply(entity, 0);
			entity->animation = number;
			result = number;
		} else {
			debug_hook();
			result = entity->animation;
			entity->animation_state = ANIMATION_ENDED;
		}
	}
	if (entity->companion != 0)
		result = animation_frame_set(entity->companion, number, offset);
	return result;
}

/* Play an animation of an entity, and of its companion with it: once, up to the last frame.  Gives its state. */
int animation_step(PlayerEntity *entity, int animation, int step, int rate)
{
	int number = animation;
	int state, first, last;

	if (entity->companion != 0) {
		if (entity == MainGameData->player)
			number = companion_animations[animation];
		first = entity_animation_first_frame(entity, number);
		last = entity_animation_last_frame(entity, number);
		animation_frames_step(entity, first, last, step, rate, 0);
		state = animation_step(entity->companion, animation, step, rate);
	} else {
		first = entity_animation_first_frame(entity, animation);
		last = entity_animation_last_frame(entity, animation);
		state = animation_frames_step(entity, first, last, step, rate, 0);
	}
	return state;
}

/* The same, over and over. */
int animation_step_round(PlayerEntity *entity, int animation, int step, int rate)
{
	int number = animation;
	int state;

	if (entity->companion != 0) {
		if (entity == MainGameData->player)
			number = companion_animations[animation];
		animation_frames_step(entity, entity_animation_first_frame(entity, number), entity_animation_last_frame(entity, number), step, rate, 1);
		state = animation_step_round(entity->companion, animation, step, rate);
	} else {
		state = animation_frames_step(entity, entity_animation_first_frame(entity, animation), entity_animation_last_frame(entity, animation), step, rate, 1);
	}
	return state;
}

/* Starts the second animation, blended from the pose the entity is in; returns the one that plays then. */
int second_animation_blend(PlayerEntity *entity, int animation)
{
	int frame;

	if (entity->second_animation != animation) {
		frame = second_animation_first_frame(entity, animation) << 8;
		if (frame >= 0) {
			entity->second_state = ANIMATION_NEW;
			entity->second_next_frame = frame;
			entity->second_frame = entity->second_frame >> 8 << 8;
			return entity->second_animation = animation;
		} else {
			entity->second_state = ANIMATION_ENDED;
			return entity->second_animation;
		}
	}
	return entity->second_animation;
}

/* The same from its first frame, without a blend. */
int second_animation_start(PlayerEntity *entity, int animation)
{
	int frame;

	if (entity->second_animation != animation) {
		frame = second_animation_first_frame(entity, animation) << 8;
		if (frame >= 0) {
			entity->second_state = ANIMATION_NEW;
			entity->second_frame = frame;
			return entity->second_animation = animation;
		} else {
			entity->second_state = ANIMATION_ENDED;
			return entity->second_animation;
		}
	}
	return entity->second_animation;
}

/* Moves the second animation on, to its end.  Nothing calls it. */
int second_animation_step(PlayerEntity *entity, int animation, int step, int rate)
{
	int first = second_animation_first_frame(entity, animation);
	int last = second_animation_last_frame(entity, animation);

	return second_animation_frames_step(entity, first, last, step, rate, 0);
}

/* Moves the second animation on, round and round. */
int second_animation_step_round(PlayerEntity *entity, int animation, int step, int rate)
{
	int first = second_animation_first_frame(entity, animation);
	int last = second_animation_last_frame(entity, animation);

	return second_animation_frames_step(entity, first, last, step, rate, 1);
}

/* Keeps the frame of the animation between its first and last; returns whether it went round. */
int animation_frame_wrap(PlayerEntity *entity, int first, int last, int wrap)
{
	int end = (last + 1) << 8;
	int round = 0;

	if (entity->frame >= end) {
		entity->frame -= (last - first + 1) << 8;
		round = 1;
	}
	if (entity->frame < first << 8) {
		entity->frame += (last - first + 1) << 8;
		round = 1;
	}
	entity->next_frame = entity->frame + 256;
	if (wrap == 0 && entity->next_frame >= end) {
		entity->next_frame -= (last - first + 1) << 8;
		round = 1;
	}
	return round;
}

/* The same for the second animation; returns whether it went round. */
int second_animation_frame_wrap(PlayerEntity *entity, int first, int last, int wrap)
{
	int end = (last + 1) << 8;
	int round = 0;

	if (entity->second_frame >= end) {
		entity->second_frame -= (last - first + 1) << 8;
		round = 1;
	}
	if (entity->second_frame < first << 8) {
		entity->second_frame += (last - first + 1) << 8;
		round = 1;
	}
	entity->second_next_frame = entity->second_frame + 256;
	if (wrap == 0 && entity->second_next_frame >= end) {
		entity->second_next_frame -= (last - first + 1) << 8;
		round = 1;
	}
	return round;
}

/* One tick of an animation from its first to its last frame.  While the entity still shows a frame outside, it moves over to the first
   at `rate`.  0: on its way there; 1: just arrived; 2: playing; 3: at the end. */
int animation_frames_step(PlayerEntity *entity, int first, int last, int step, int rate, int wrap)
{
	int state, frame;

	if (entity->frame >= first << 8 && entity->frame <= last << 8) {
		if (first == last)
			entity->frame = last << 8;
		else
			entity->frame += step;
		if (animation_frame_wrap(entity, first, last - 1, wrap)) {
			if (wrap)
				entity->frame = entity->next_frame = last << 8;
			else {
				entity->frame += 256;
				entity->frame -= step;
			}
			state = ANIMATION_ENDED;
			root_joint_motion_apply(entity, 0);
		} else {
			state = ANIMATION_RUNS;
			root_joint_motion_apply(entity, entity->frame_stepped);
		}
	} else {
		entity->next_frame = first << 8;
		frame = entity->frame + rate;
		if (frame >> 8 != entity->frame >> 8) {
			state = ANIMATION_BEGINS;
			if (step >= 0)
				entity->frame = entity->next_frame = first << 8;
			else
				entity->frame = entity->next_frame = last << 8;
		} else {
			state = ANIMATION_BLENDS;
			entity->frame = frame;
		}
		root_joint_motion_apply(entity, 0);
	}
	entity->frame_stepped = 1;
	entity->animation_state = state;
	return state;
}

/* The same for an entity's second animation. */
int second_animation_frames_step(PlayerEntity *entity, int first, int last, int step, int rate, int wrap)
{
	int state, frame;

	if (entity->second_frame >= first << 8 && entity->second_frame <= last << 8) {
		if (first == last)
			entity->second_frame = last << 8;
		else
			entity->second_frame += step;
		if (second_animation_frame_wrap(entity, first, last - 1, wrap)) {
			if (wrap)
				entity->second_frame = entity->second_next_frame = last << 8;
			else {
				entity->second_frame += 256;
				entity->second_frame -= step;
			}
			state = ANIMATION_ENDED;
		} else {
			state = ANIMATION_RUNS;
		}
	} else {
		entity->second_next_frame = first << 8;
		frame = entity->second_frame + rate;
		if (frame >> 8 != entity->second_frame >> 8) {
			state = ANIMATION_BEGINS;
			if (step >= 0)
				entity->second_frame = entity->second_next_frame = first << 8;
			else
				entity->second_frame = entity->second_next_frame = last << 8;
		} else {
			state = ANIMATION_BLENDS;
			entity->second_frame = frame;
		}
	}
	entity->second_state = state;
	return state;
}

/* Script native: sets the animation rate (argument 0 = 0) or flags of the entity's class to argument 1; result = the old. */
int gp_class_animation_set(void)
{
	short *value;

	if (gp_arg0 == 0)
		value = &entity_classes[driven_entity->class_index].animation_rate;
	else
		value = &entity_classes[driven_entity->class_index].animation_flags;
	gp_thread->result = *value;
	*value = gp_arg1;
	return GP_NEXT;
}

/* How fast the animations of the entity's class play; 256: one frame a tick.  Which one is asked for makes no difference. */
int class_animation_rate(PlayerEntity *entity, int animation)
{
	return entity_classes[entity->class_index].animation_rate;
}

/* The animation flags of the entity's class. */
int class_animation_flags(PlayerEntity *entity, int animation)
{
	return entity_classes[entity->class_index].animation_flags;
}

/* The first frame of an animation of the entity's class. */
int entity_animation_first_frame(PlayerEntity *entity, int animation)
{
	return animation_first_frame(entity->class_index, animation) - 1;
}

/* Its last frame. */
int entity_animation_last_frame(PlayerEntity *entity, int animation)
{
	return animation_last_frame(entity->class_index, animation) - 1;
}

/* The first frame of an animation of the entity's other class. */
int second_animation_first_frame(PlayerEntity *entity, int animation)
{
	return animation_first_frame(entity->second_class_index, animation) - 1;
}

/* Its last frame. */
int second_animation_last_frame(PlayerEntity *entity, int animation)
{
	return animation_last_frame(entity->second_class_index, animation) - 1;
}

/* The turn and the place of the root joint between the entity's two frames.  With `moving` set the entity turns and moves as
 * the joint did since the last call; without it the joint is only remembered. */
void root_joint_motion_apply(PlayerEntity *entity, int moving)
{
	BofHeader *model;
	BofJoint *joint;
	signed char *now, *next;
	int fraction;
	SVECTOR change = { 0, 0, 0 };
	SVECTOR angles;
	VECTOR place;
	VECTOR moved = { 0, 0, 0 };
	MATRIX matrix;
	long flag;

	model = entity->model->jointed;
	joint = (BofJoint *)((char *)model + model->joints_offset);
	joint = &joint[entity->root_joint];
	now = (signed char *)model + model->frames_offset + model->frame_size * (entity->frame >> 8) + joint->frame_offset;
	next = (signed char *)model + model->frames_offset + model->frame_size * (entity->next_frame >> 8) + joint->frame_offset;
	fraction = entity->frame & 0xFF;
	change.vy = between(-joint_turn_y_decode(now), -joint_turn_y_decode(next), fraction);
	angles.vx = (entity->rotation.vx - entity->root_turn.vx) & 4095;
	angles.vz = 0;
	angles.vy = (entity->rotation.vy - entity->root_turn.vy) & 4095;
	if (moving)
		entity->rotation.vy = (entity->rotation.vy + (change.vy - entity->root_turn.vy)) & 4095;
	entity->root_turn.vy = change.vy;
	place.vx = between(joint_place_x_decode(joint, now), joint_place_x_decode(joint, next), fraction);
	place.vy = between(joint_place_y_decode(joint, now), joint_place_y_decode(joint, next), fraction);
	place.vz = between(joint_place_z_decode(joint, now), joint_place_z_decode(joint, next), fraction);
	if (moving && entity->root_joint >= 0) {
		PushMatrix();
		RotMatrixYXZ(&angles, &matrix);
		TransMatrix(&matrix, &moved);
		SetRotMatrix(&matrix);
		SetTransMatrix(&matrix);
		change.vx = place.vx - entity->root_position.vx;
		change.vy = place.vy - entity->root_position.vy;
		change.vz = place.vz - entity->root_position.vz;
		RotTrans(&change, &moved, &flag);
		PopMatrix();
		entity->root_move.vx = moved.vx;
		entity->velocity.vx += entity->root_move.vx;
		if (entity->root_height_fixed != 0) {
			entity->root_move.vy = moved.vy;
			entity->velocity.vy += entity->root_move.vy;
		} else
			entity->root_move.vy = 0;
		entity->root_move.vz = moved.vz;
		entity->velocity.vz += entity->root_move.vz;
	} else
		entity->root_move.vx = entity->root_move.vy = entity->root_move.vz = 0;
	entity->root_position.vx = place.vx;
	entity->root_position.vy = place.vy;
	entity->root_position.vz = place.vz;
}

/* The class with this name; a new one is made with the usual sizes, speeds and ranges, and without animations or parts.
   0 when the table is full. */
int class_register(char *name)
{
	EntityClass *class;
	int number, socket;

	for (number = 0; entity_classes[number].name[0] != 0; number++)
		if (strncmp(entity_classes[number].name, name, 8) == 0)
			break;
	if (number >= 81) {
		debug_hook();
		return 0;
	}
	if (entity_classes[number].name[0] == 0) {
		class = &entity_classes[number];
		memory_fill(class, 0, sizeof(EntityClass));
		strncpy(class->name, name, 8);
		class->width = class->height = class->ray_radius = 200;
		class->gravity = 12;
		class->damping.vx = 512;
		class->damping.vy = 4096;
		class->damping.vz = 512;
		class->active_range = 7000;
		class->near_range = 3000;
		class->sight_range = 15000;
		class->sight_angle = 455;
		class->animation_rate = 256;
		class->animation_flags = 85;
		class->clip_count = 0;
		for (socket = 1; socket >= 0; socket--)
			class->sockets[socket].weapon = 0;
		class->part_count = 0;
		class->shot_frames = 0;
		class->marker_count = 0;
		class->shot_damage = 0;
	}
	return number;
}

/* Script native: takes the names from all classes, so that the table counts as empty.  No script calls it. */
int gp_classes_clear(void)
{
	int number;

	for (number = 0; number < 80; number++)
		entity_classes[number].name[0] = 0;
	return GP_NEXT;
}

/* Script native: starts the definition of the class with this name; result = its index. */
int gp_class_begin(void)
{
	gp_thread->result = driven_entity->defined_class = class_register((char *)getScratchAddr(3));	/* the first argument's text */
	return GP_NEXT;
}

/* Script native: the health of the class being defined. */
int gp_class_health_set(void)
{
	entity_classes[driven_entity->defined_class].health = gp_arg0;
	return GP_NEXT;
}

/* Script native: how much touching the class being defined hurts. */
int gp_class_contact_damage_set(void)
{
	entity_classes[driven_entity->defined_class].contact_damage = gp_arg0;
	return GP_NEXT;
}

/* Script native: how long the shots of the class being defined fly. */
int gp_class_shot_frames_set(void)
{
	entity_classes[driven_entity->defined_class].shot_frames = gp_arg0;
	return GP_NEXT;
}

/* Script native: adds an animation to the class being defined. */
int gp_class_clip_add(void)
{
	class_clip_add(driven_entity->defined_class, gp_arg0, gp_arg1, gp_arg2);
	return GP_NEXT;
}

/* Script native: how fast the animations of the class being defined play. */
int gp_class_animation_rate_set(void)
{
	entity_classes[driven_entity->defined_class].animation_rate = gp_arg0;
	return GP_NEXT;
}

/* Script native: the animation flags of the class being defined. */
int gp_class_animation_flags_set(void)
{
	entity_classes[driven_entity->defined_class].animation_flags = gp_arg0;
	return GP_NEXT;
}

/* Script native: how far to each side the class sees, argument 0 in degrees. */
int gp_class_sight_angle_set(void)
{
	entity_classes[driven_entity->defined_class].sight_angle = gp_arg0 * 4096 / 360;
	return GP_NEXT;
}

/* Script native: how far the class being defined sees. */
int gp_class_sight_range_set(void)
{
	entity_classes[driven_entity->defined_class].sight_range = gp_arg0;
	return GP_NEXT;
}

/* Script native: the range in which the class being defined notices whom it does not see. */
int gp_class_near_range_set(void)
{
	entity_classes[driven_entity->defined_class].near_range = gp_arg0;
	return GP_NEXT;
}

/* Script native: how far from the player the class being defined still lives. */
int gp_class_active_range_set(void)
{
	entity_classes[driven_entity->defined_class].active_range = gp_arg0;
	return GP_NEXT;
}

/* Script native: how much the shots of the class being defined hurt. */
int gp_class_shot_damage_set(void)
{
	entity_classes[driven_entity->defined_class].shot_damage = gp_arg0;
	return GP_NEXT;
}

/* Script native: where a shot of the class starts: the socket (argument 0: 0 or 1), its weapon (argument 1) and the place (2 to 4). */
int gp_class_socket_set(void)
{
	int number = gp_argument(0);
	ClassSocket *socket;

	if (number >= 2)
		number = 1;
	socket = &entity_classes[driven_entity->defined_class].sockets[number];
	socket->weapon = gp_argument(1);
	if (scriptArgumentTotal == 5) {
		socket->x = gp_argument(2);
		socket->y = gp_argument(3);
		socket->z = gp_argument(4);
	} else {
		socket->x = 0;
		socket->y = 0;
		socket->z = 0;
	}
	return GP_NEXT;
}

/* Script native: the weapon of a socket of the entity's class (argument 0: 0 or 1). */
int gp_class_socket_weapon_get(void)
{
	int number = gp_argument(0);

	if (number >= 2)
		number = 1;
	gp_thread->result = entity_classes[driven_entity->class_index].sockets[number].weapon;
	return GP_NEXT;
}

/* How long the shots of the entity's class fly to their target, or 0 without a class. */
int class_shot_frames(PlayerEntity *entity)
{
	if (entity == 0 || entity->class_index == -1)
		return 0;
	return entity_classes[entity->class_index].shot_frames;
}

/* Script native: gives x, y and z of socket argument 0 of the entity's class to the variables that arguments 1 to 3 name. */
int gp_class_socket_place_get(void)
{
	int socket = gp_arg0;

	if (socket >= 2)
		socket = 1;
	gp_result_store(1, entity_classes[driven_entity->class_index].sockets[socket].x)
	gp_result_store(2, entity_classes[driven_entity->class_index].sockets[socket].y)
	gp_result_store(3, entity_classes[driven_entity->class_index].sockets[socket].z)
	return GP_NEXT;
}

/* Script native: the frames in the class's animations that its scripts ask for, up to eight. */
int gp_class_markers_set(void)
{
	int number;

	for (number = 0; number < scriptArgumentTotal; number++)
		entity_classes[driven_entity->defined_class].markers[number] = gp_argument(number);
	return GP_NEXT;
}

/* Script native: adds an animation marker to the class being defined. */
int gp_class_marker_add(void)
{
	class_marker_add(driven_entity->defined_class, gp_arg0, gp_arg1);
	return GP_NEXT;
}

/* Script native: the width, height and ray radius of the class. */
int gp_class_size_set(void)
{
	entity_classes[driven_entity->defined_class].width = gp_argument(0);
	entity_classes[driven_entity->defined_class].height = gp_argument(1);
	entity_classes[driven_entity->defined_class].ray_radius = gp_argument(2);
	return GP_NEXT;
}

/* Script native: how fast the class loses its speed. */
int gp_class_damping_set(void)
{
	entity_classes[driven_entity->defined_class].damping.vx = gp_argument(0);
	entity_classes[driven_entity->defined_class].damping.vy = gp_argument(1);
	entity_classes[driven_entity->defined_class].damping.vz = gp_argument(2);
	return GP_NEXT;
}

/* Script native: how fast the class being defined falls. */
int gp_class_gravity_set(void)
{
	entity_classes[driven_entity->defined_class].gravity = gp_arg0;
	return GP_NEXT;
}

/* A part of a class; it takes two records of entity_class_motion_list. */
#define CLASS_PART(class_index, number) \
	((ClassPart *)&entity_class_motion_list[(number) * 2 + entity_classes[class_index].parts_start])

/* How high above the entity's place it spurts when the laser tears off this part of it; 0: the class has no such part. */
int class_part_height(PlayerEntity *entity, int number)
{
	if (entity->class_index == -1)
		return 0;
	if (number >= entity_classes[entity->class_index].part_count)
		return 0;
	return CLASS_PART(entity->class_index, number)->height;
}

/* How often it spurts then before the rest falls apart; 0 without the part. */
int class_part_spurts(PlayerEntity *entity, int number)
{
	if (entity->class_index == -1)
		return 0;
	if (number >= entity_classes[entity->class_index].part_count)
		return 0;
	return CLASS_PART(entity->class_index, number)->spurts;
}

/* The joint that is torn off; 0: the whole entity falls apart at once, or it has no such part. */
int class_part_joint(PlayerEntity *entity, int number)
{
	if (entity->class_index == -1)
		return 0;
	if (number >= entity_classes[entity->class_index].part_count)
		return 0;
	return CLASS_PART(entity->class_index, number)->joint;
}

/* What spurts: the kind of sprites; 0 without the part. */
int class_part_sprite(PlayerEntity *entity, int number)
{
	if (entity->class_index == -1)
		return 0;
	if (number >= entity_classes[entity->class_index].part_count)
		return 0;
	return CLASS_PART(entity->class_index, number)->sprite;
}

/* Script native: result = the height of part argument 0 of the entity's class (class_part_height).  No script calls it. */
int gp_class_part_height_get(void)
{
	gp_thread->result = class_part_height(driven_entity, gp_arg0);
	return GP_NEXT;
}

/* Script native: result = the times it spurts (class_part_spurts).  No script calls it. */
int gp_class_part_spurts_get(void)
{
	gp_thread->result = class_part_spurts(driven_entity, gp_arg0);
	return GP_NEXT;
}

/* Script native: result = its joint (class_part_joint).  No script calls it. */
int gp_class_part_joint_get(void)
{
	gp_thread->result = class_part_joint(driven_entity, gp_arg0);
	return GP_NEXT;
}

/* Script native: result = the kind of sprites that spurt (class_part_sprite). */
int gp_class_part_sprite_get(void)
{
	gp_thread->result = class_part_sprite(driven_entity, gp_arg0);
	return GP_NEXT;
}

/* Script native: adds a part to the class being defined, with arguments 1 to 4 as its numbers.  Argument 0, the part's own number, is not read:
   the scripts give the parts in their order. */
int gp_class_part_add(void)
{
	ClassPart *part = class_part_add(driven_entity->defined_class);

	part->height = gp_arg1;
	part->spurts = gp_arg2;
	part->joint = gp_arg3;
	part->sprite = gp_arg4;
	return GP_NEXT;
}

/* Sets the flags of an entity.  Nothing calls it. */
void entity_flags_set(PlayerEntity *entity, int flags)
{
	if (entity != 0)
		entity->flags = flags;
}

/* Script native: the entity's flags are argument 0. */
int gp_entity_flags_set(void)
{
	driven_entity->flags = gp_arg0;
	return GP_NEXT;
}

/* The flags of an entity, or 0 without one. */
int entity_flags_get(PlayerEntity *entity)
{
	return entity != 0 ? entity->flags : 0;
}

/* How much the shots of the entity's class hurt, or 0 without a class. */
int class_shot_damage(PlayerEntity *entity)
{
	if (entity == 0 || entity->class_index == -1)
		return 0;
	return entity_classes[entity->class_index].shot_damage;
}

/* Script native: result = the entity's flags. */
int gp_entity_flags_get(void)
{
	gp_thread->result = entity_flags_get(driven_entity);
	return GP_NEXT;
}

/* Script native: ends the definition of a class.  Never written; CHARDEF calls it after each class. */
int gp_class_end(void) { return GP_NEXT; }

/* Script native: gives the class being defined the name of its script.  Never written; the entities of a level name their script themselves. */
int gp_class_script_set(void) { return GP_NEXT; }

/* Script native: the same for the script of its blinking eyes (blnkpr1).  Never written. */
int gp_class_eyes_script_set(void) { return GP_NEXT; }

/* The next cue goes behind the one just written. */
int cue_next(void)
{
	current_line_cue_number++;
	return 0;
}

/* Script native: the list the next cues go into (argument 0). */
int gp_cue_list_choose(void)
{
	int number = gp_argument(0);

	current_line_cue_number = 0;
	debug_hook();
	switch (number) {
	case 0:
		line_cues = cue_table_for_spoken_line_1;
		break;
	case 1:
		line_cues = cue_table_for_spoken_line_2;
		break;
	case 2:
		line_cues = voice_cues_of_line_3;
		break;
	case 3:
		line_cues = cue_list_in_spoken_line_4;
		break;
	case 4:
		line_cues = cues_of_line_5;
		break;
	case 5:
		line_cues = cues_of_line_six;
		break;
	case 6:
		line_cues = empty_cue_list_6;
		break;
	case 7:
		line_cues = empty_cue_list_7;
		break;
	case 8:
		line_cues = empty_cue_list_8;
		break;
	}
	return GP_NEXT;
}

/* Script native: adds a cue for the scene's camera (CUE_CAMERA): argument 0: its place; 1 to 4: what the camera is to do and the
   numbers for that, all packed into the value. */
int gp_camera_cue_add(void)
{
	if (line_cues == 0)
		error_report("Canned charater file Invalid");
	line_cues[current_line_cue_number].position = gp_argument(0);
	line_cues[current_line_cue_number].kind = CUE_CAMERA;
	if (scriptArgumentTotal >= 2)
		line_cues[current_line_cue_number].value = gp_argument(1);
	if (scriptArgumentTotal >= 3)
		line_cues[current_line_cue_number].value |= gp_argument(2) << 5;
	if (scriptArgumentTotal >= 4)
		line_cues[current_line_cue_number].value |= (gp_argument(3) & 0x1FF) << 14;
	if (scriptArgumentTotal >= 5)
		line_cues[current_line_cue_number].value |= gp_argument(4) << 23;
	cue_next();
	return GP_NEXT;
}

/* Script native: the same with 10 for what to do: the camera passes the cue on to an object of the scene.  Argument 0: its place; 1: the script variable
   that holds the object; 2: what the object is to do. */
int gp_actor_cue_add(void)
{
	line_cues[current_line_cue_number].position = gp_argument(0);
	line_cues[current_line_cue_number].kind = CUE_CAMERA;
	line_cues[current_line_cue_number].value = 10;
	if (scriptArgumentTotal >= 2)
		line_cues[current_line_cue_number].value = (gp_argument(1) & 0x1FF) << 5 | 10;
	if (scriptArgumentTotal >= 3)
		line_cues[current_line_cue_number].value |= (gp_argument(2) & 0x1FF) << 14;
	cue_next();
	return GP_NEXT;
}

/* Script native: adds a cue: argument 0: its place, 1: its kind, 2: its value. */
int gp_cue_add(void)
{
	line_cues[current_line_cue_number].position = gp_arg0;
	line_cues[current_line_cue_number].kind = gp_arg1;
	line_cues[current_line_cue_number].value = gp_arg2;
	cue_next();
	return GP_NEXT;
}

/* Script native: the same, with the value negated. */
int gp_cue_add_negative(void)
{
	line_cues[current_line_cue_number].position = gp_arg0;
	line_cues[current_line_cue_number].kind = gp_arg1;
	line_cues[current_line_cue_number].value = -gp_arg2;
	cue_next();
	return GP_NEXT;
}

/* Script native: the same, with the value 65535. */
int gp_cue_add_mark(void)
{
	line_cues[current_line_cue_number].position = gp_arg0;
	line_cues[current_line_cue_number].kind = gp_arg1;
	line_cues[current_line_cue_number].value = 65535;
	cue_next();
	return GP_NEXT;
}

/* Script native: ends the list of cues. */
int gp_cues_end(void)
{
	line_cues[current_line_cue_number].position = -101;
	line_cues[current_line_cue_number].kind = 0;
	line_cues[current_line_cue_number].value = 0;
	cue_next();
	debug_hook();
	return GP_NEXT;
}
