/* save_game.c: the saved game: what is kept of each level, putting the game into the block that goes to the memory card,
   and taking it over again. */
#include <sys/types.h>	/* u_char & co. for libgte.h */
#include <libgte.h>	/* VECTOR, SVECTOR */
#include "blasto.h"	/* the shared types and declarations */

int HighestReachedLevel;	/* the highest level the player has been in */
int restored_game_flags;		/* what was loaded: GAME_RESTORED, with PLACE_RESTORED when it goes on where it was saved; 0: nothing */

/* The flags of a level come from the saved game: 512 bits, a byte each in the level. */
void level_flags_restore(LevelNode *level)
{
	int part, flag, word, bit;

	if (level != 0 && level->flags != 0 && level->number < 32 && stored_level_records[level->number].spawn_count != 0) {
		for (part = 0; part < 16; part++)
			for (flag = 0; flag < 32; flag++) {
				word = save_game_script_flags[stored_level_records[level->number].flags_first + part];
				bit = 1 << flag;
				if (word & bit)
					level->flags[part * 32 + flag] = 1;
				else
					level->flags[part * 32 + flag] = 0;
			}
	}
}

/* The map of a level, a bit for each cell that was seen, comes from the saved game if it was saved with the same size. */
void level_map_restore(LevelNode *level)
{
	int place;

	if (level != 0 && level->map != 0 && level->number < 32 && stored_automap_extents[level->number].size != 0
	    && (level->header->cells_x * level->header->cells_z + 7) / 8 == stored_automap_extents[level->number].size)
		for (place = 0; place < (level->header->cells_x * level->header->cells_z + 7) / 8; place++)
			level->map[place] = save_map_data[stored_automap_extents[level->number].first + place];
}

/* How much of the lists of level_state_save is in use: words, words and bytes. */
int saved_dead_used = 0;
int saved_flags_used = 0;
int saved_map_used = 0;

/* Puts what the saved game keeps of a level, the entities that are gone, the scripts' flags and the map, into the lists it is
   written from; a level that has no place in them yet gets the next one. */
void level_state_save(LevelNode *level)
{
	SpawnEntry *entry;
	int index, flag, bit, value;
	int *word;

	if (level != 0 && level->saved != 0 && level->saved->spawn_count != 0 && level->number < 32) {
		if (stored_level_records[level->number].spawn_count == 0) {
			stored_level_records[level->number].dead_first = saved_dead_used;
			stored_level_records[level->number].spawn_count = level->saved->spawn_count;
			stored_level_records[level->number].flags_first = saved_flags_used;
			for (index = 0; index < (level->saved->spawn_count + 31) / 32; index++)
				dead_bitmask[saved_dead_used + index] = 0;
			saved_dead_used += (level->saved->spawn_count + 31) / 32;
			saved_flags_used += 16;
		}
		for (index = 0; index < 16; index++) {
			save_game_script_flags[stored_level_records[level->number].flags_first + index] = 0;
			for (flag = 0; flag < 32; flag++)
				if (level->flags[index * 32 + flag])
					save_game_script_flags[stored_level_records[level->number].flags_first + index] |= 1 << flag;
		}
		if (stored_automap_extents[level->number].size == 0) {
			stored_automap_extents[level->number].first = saved_map_used;
			stored_automap_extents[level->number].size = (level->header->cells_x * level->header->cells_z + 7) / 8;
			debug_hook();
			saved_map_used += stored_automap_extents[level->number].size;
		}
		if ((level->header->cells_x * level->header->cells_z + 7) / 8 == stored_automap_extents[level->number].size)
			for (index = 0; index < (level->header->cells_x * level->header->cells_z + 7) / 8; index++)
				save_map_data[stored_automap_extents[level->number].first + index] = level->map[index];
		babes_and_enemies_count();
		entry = level->saved->spawn_entries;
		for (index = 0; index < level->saved->spawn_count; index++) {
			word = &dead_bitmask[stored_level_records[level->number].dead_first + index / 32];
			bit = 1 << (index & 31);
			value = *word & ~bit;
			if (entry->spawn_time == NEVER_AGAIN)
				value |= bit;
			*word = value;
			entry = entry->next;
		}
	}
}

/* Collects the game into a block and has the memory-card screen save it.  Nothing happens when the player has no lives
   left or the script variables make the block too large. */
void save_game_write(void)
{
	LevelNode *level;
	SavedGame *saved;
	SavedVariable *record, *from;
	int count, size, index;

	if (MainGameData->lives >= 0) {
		count = 0;
		for (index = 0; index < SAVED_VARIABLES; index++)
			if (saved_variable_records[index].name.letters[0] != 0)
				count++;
		size = sizeof(SavedGame) + count * sizeof(SavedVariable);
		if (size <= 7400) {
			saved = heap_allocate_array(size, 1);
			record = saved->variables;
			saved->magic = SAVED_GAME_MAGIC;
			saved->version = 8;
			saved->size = sizeof(SavedGame);
			saved->variable_count = count;
			for (index = 0; index < SAVED_VARIABLES; index++)
				if (saved_variable_records[index].name.letters[0] != 0) {
					from = &saved_variable_records[index];
					record->name = from->name;
					record->index = from->index;
					record->value = from->value;
					record->level = from->level;
					record++;
				}
			level = MainGameData->level;
			if (HighestReachedLevel < level->number)
				HighestReachedLevel = level->number;
			saved->highest_level = HighestReachedLevel;
			saved->level = level->number;
			for (index = 0; index < 64; index++)
				saved->babes[index] = MainGameData->babes[index];
			level_state_save(MainGameData->level);
			saved->dead_used = saved_dead_used;
			for (index = 0; index < saved_dead_used; index++)
				saved->dead_words[index] = dead_bitmask[index];
			for (index = 0; index < 32; index++) {
				saved->levels[index].dead_first = stored_level_records[index].dead_first;
				saved->levels[index].spawn_count = stored_level_records[index].spawn_count;
				saved->levels[index].flags_first = stored_level_records[index].flags_first;
			}
			for (index = 0; index < 240; index++)
				saved->level_flags[index] = save_game_script_flags[index];
			saved->flags_used = saved_flags_used;
			for (index = 0; index < 968; index++)
				saved->map_bits[index] = save_map_data[index];
			for (index = 0; index < 32; index++)
				saved->maps[index] = stored_automap_extents[index];
			saved->map_used = saved_map_used;
			saved->place.vx = MainGameData->player->position.vx + MainGameData->level->offset.vx;
			saved->place.vy = MainGameData->player->position.vy + MainGameData->level->offset.vy;
			saved->place.vz = MainGameData->player->position.vz + MainGameData->level->offset.vz;
			saved->rotation = MainGameData->player->rotation;
			mailbox->group0_volume = (short)group_volume_get(0);
			mailbox->group1_volume = (short)group_volume_get(1);
			mailbox->group2_volume = (short)group_volume_get(2);
			mailbox->audio_mode = sound_mode_get();
			if (MainGameData->player->companion != 0)
				saved->flags |= SAVED_COMPANION;
			if (MainGameData->player->vehicle != 0)
				saved->flags |= SAVED_VEHICLE;
			if (MainGameData->player_undressed == 1)
				saved->flags |= SAVED_UNDRESSED;
			if (mailbox->ending != 0)
				saved->flags |= SAVED_ENDING;
			if (gun_stays_when_empty != 0)
				saved->flags |= SAVED_GUN_STAYS;
			if (button_groups_swapped != 0)
				saved->flags |= SAVED_BUTTONS_SWAPPED;
			saved->gun_ammunition = gun_ammunition;
			saved->gun_number = gun_number;
			saved->laser_level = laser_level;
			saved->health = MainGameData->player->health;
			saved->health_boosted = health_boosted;
			saved->lives = MainGameData->lives;
			saved->continues = MainGameData->continues;
			saved->hud_bars_pinned = hud_bars_pinned;
			memory_copy(saved->hand_off, mailbox, 192);
			save_request_init((short)save_name_area_index(level->number), (unsigned char *)saved, size);
			memory_card_shell(CARD_TO_SAVE, 1, 0);
			heap_free_if_set(saved);
		}
	}
}

/* The saved game loaded from the memory card; 0 when there is none or it is not one of this version. */
SavedGame *loaded_game_get(void)
{
	SavedGame *saved = (SavedGame *)mailbox->saved_game;

	if (mailbox->save_loaded == 0 || saved->magic != SAVED_GAME_MAGIC || saved->version != 8)
		return 0;
	return saved->size == sizeof(SavedGame) ? saved : 0;
}

/* Takes over the saved game that was loaded from the memory card: the lists the levels are set up from, the script variables,
   the settings and, when the game goes on in the level it was saved in, what the player had. */
void save_game_restore(void)
{
	int cheats = mailbox->cheats;
	SavedGame *saved;
	SavedVariable *record;
	int index;

	restored_game_flags = 0;
	saved = loaded_game_get();
	if (saved != 0) {
		if (mailbox->save_record != -1)
			MainGameData->next_level = save_slot_names[mailbox->save_record].area;
		else
			MainGameData->next_level = saved->highest_level;
		HighestReachedLevel = saved->highest_level;
		for (index = 0; index < 64; index++)
			MainGameData->babes[index] = saved->babes[index];
		saved_dead_used = saved->dead_used;
		for (index = 0; index < saved->dead_used; index++)
			dead_bitmask[index] = saved->dead_words[index];
		for (index = 0; index < 32; index++) {
			stored_level_records[index].dead_first = saved->levels[index].dead_first;
			stored_level_records[index].spawn_count = saved->levels[index].spawn_count;
			stored_level_records[index].flags_first = saved->levels[index].flags_first;
		}
		for (index = 0; index < 240; index++)
			save_game_script_flags[index] = saved->level_flags[index];
		saved_flags_used = saved->flags_used;
		for (index = 0; index < 968; index++)
			save_map_data[index] = saved->map_bits[index];
		saved_map_used = saved->map_used;
		for (index = 0; index < 32; index++)
			stored_automap_extents[index] = saved->maps[index];
		player_saved_point = saved->place;
		saved_place_rotation = saved->rotation;
		record = saved->variables;
		for (index = 0; index < saved->variable_count; index++, record++)
			saved_variable_register(&record->name, record->level, record->index, record->value);
		restored_game_flags = PLACE_RESTORED | GAME_RESTORED;
		if (MainGameData->next_level != saved->level)
			restored_game_flags = GAME_RESTORED;
		else {
			gun_ammunition = saved->gun_ammunition;
			gun_number = saved->gun_number;
			laser_level = saved->laser_level;
			MainGameData->player->health = saved->health;
			health_boosted = saved->health_boosted;
			gun_stays_when_empty = (saved->flags & SAVED_GUN_STAYS) != 0;
			if (saved->flags & SAVED_VEHICLE)
				powerup_spawn(ITEM_JET_PACK, 0, ITEM_SILENT);
			if (saved->flags & SAVED_BUTTONS_SWAPPED)
				button_groups_swapped = 1;
		}
		hud_bars_pinned = saved->hud_bars_pinned;
		MainGameData->lives = saved->lives;
		MainGameData->continues = saved->continues;
		memory_copy(mailbox, saved->hand_off, 192);
		pad_remap_build();
		audio_volume_set(0, mailbox->group0_volume);
		audio_volume_set(1, mailbox->group1_volume);
		audio_volume_set(2, mailbox->group2_volume);
		audio_mode_set(mailbox->audio_mode);
		current_voice_level = mailbox->voice_level;
		mailbox->cheats = cheats;
	}
}

/* Takes over from the loaded game that the player has seen ending 1 and wears nothing (GameState.player_undressed). */
void loaded_game_apply(void)
{
	SavedGame *saved = loaded_game_get();

	if (saved != 0) {
		if (saved->flags & SAVED_ENDING)
			mailbox->ending = 1;
		if (saved->flags & SAVED_UNDRESSED)
			MainGameData->player_undressed = 1;
	}
}

/* Script native: asks for the game to be saved; main's loop does it at the end of the frame. */
int gp_save_request(void)
{
	save_requested = 1;
	return GP_NEXT;
}
