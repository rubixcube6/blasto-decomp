/* sound.c: a level's sound banks and music loaded from the CD, sound by distance and position,
   and the sound natives the scripts call. */
#include <sys/types.h>	/* u_long, for libetc.h and libsnd.h */
#include <libetc.h>	/* VSync, getScratchAddr */
#include <libsnd.h>	/* Ss* sound system: sequences, VABs, voices, reverb */
#include <stdio.h>	/* sprintf */
#include <string.h>	/* strcmp */
#include <libgte.h>	/* csqrt */
#include <stdlib.h>	/* abs */
#include <rand.h>	/* rand */
#include "gpvm.h"	/* gp_thread, the running script thread in $s7 */
#include "engine.h"	/* the types and declarations all the programs share */

static int sound_block_offset;
static int music_block_offset;
static OpenFile *music_file;
static int music_chunk_size;
static int music_bytes_left;
static int music_read_offset;
static int music_chunks_read;
static u_char *music_unused_body;

/* how far loading the banks of the effects is (sound_load_callback) */
#define BANKS_BEGIN 0
#define BANKS_READ 1	/* one bank is in memory: to the SPU with it */
#define BANKS_SENT 3	/* its buffer goes */
#define BANKS_XA_TABLE 4	/* one was read */
/* and the music (music_load_callback) */
#define MUSIC_BEGIN 0
#define MUSIC_READ 1	/* the first piece */
#define MUSIC_MORE_READ 2	/* the next one */
#define MUSIC_SONG_READ 4	/* the .MMD file: it is played */
#define MUSIC_SENT 5	/* a piece has gone to the SPU: read the next one */
#define MUSIC_BANK_THERE 99	/* the bank is loaded: read only the song */
void sound_load_queue(u_char *data, int state);
void music_dispatch(char *name);
void music_level_load(int level);
int bank_slot_find(int id);
int level_name_to_index();	/* without its parameter: sound_level_init_by_name leaves the name out */
int bank_slot_allocate(void);
void music_volume_restore(int level);
int sound_distance_volume(int distance_squared, int base);
void voice_line_ended(void);
void sound_file_name(int name, char *suffix, char *path);
void music_load_queue(u_char *data, int phase);

int effect_bank_ids_list[8];	/* the numbers of the banks of effects the level needs */
int banksLeft;		/* how many of them are to be loaded */
HandlePool *EffectHeadPool;
int mixer_level_last = 0;	/* the level handed to the mixer last tick */
u_char *music_buffer = 0;
int music_loading = 0;
int music_turned_down = 0;
int audible_source_count = 0;	/* how many audible sources were in range */
int tiny_source_in_range = 0;	/* set while a source with the model name "TINY" is in range */
int other_source_count = 0;	/* how many other sources were in range */
int effect_last_frame = 0;
int voice_last_frame = 0;
int voice_minimum_gap = 180;
int voice_grace_frames = 600;
int current_voice_level = 10;
char sound_level_unused_flag = 0;
int voice_playing = 0;
char *xa_header_paths[2] = { "XA\\MAINDIAG.XH", "XA\\CANNED.XH" };	/* the paths of the two XA headers */
int music_bank_pending = 0;
int sound_level_waiting = 0;
int sound_level_current = -1;
int music_level = -1;
int read_start_bank_count = 0;	/* the bank count when the read in progress was started */
int xa_header_count = 0;	/* how many XA headers are in */
/* the sound banks of each slot (bank_slot_allocate, bank_slot_find) */
SoundBank *bank_slot_banks[8] = { 0 };
SoundState sound_state = { 0, -1, 0, 0, 0, 0, 0, 0, -1, 0, 0, 0, 0, 0 };
/* every level's sound record; the music code reads the same rows by their sequence and VAB names */
LevelBanks level_sound_banks[22] = {
	{ "DEFAULT", { AMFX, BL01, EN01, BD01, AM01, 0, 0, 0 }, 5, "SPORT1", "SPORT1", 0, 1, 12, 2 },
	{ "SHELL", { SHLL, 0, 0, 0, 0, 0, 0, 0 }, 1, "THEME", "THEME", 0, 4, 50, 2 },
	{ "BABES", { AMFX, BL01, EN04, BD01, AM01, 0, 0, 0 }, 5, "BABE", "BABE", 0, 1, 25, 2 },
	{ "SPORT1", { AMFX, BL01, EN01, BD01, AM01, 0, 0, 0 }, 5, "SPORT1", "SPORT1", 0, 1, 25, 2 },
	{ "SPORT2", { AMFX, BL01, EN01, BD01, AM01, 0, 0, 0 }, 5, "SPORT2", "SPORT2", 0, 1, 25, 2 },
	{ "SPORT3", { AMFX, BL01, EN01, BD01, AM01, 0, 0, 0 }, 5, "SPORT3", "SPORT3", 0, 1, 25, 2 },
	{ "SWAMP_A", { AMFX, BL01, EN02, BD01, AM02, 0, 0, 0 }, 5, "SWAMP", "SWAMP", 0, 1, 25, 4 },
	{ "SWAMPSWM", { AMFX, BL01, EN02, BD01, AM02, 0, 0, 0 }, 5, "DSWIM", "DSWIM", 0, 1, 12, 12 },
	{ "DESERT1", { AMFX, BL01, EN03, BD01, AM03, 0, 0, 0 }, 5, "DESERT", "DESERT", 0, 1, 12, 12 },
	{ "DESRTANT", { AMFX, BL01, EN03, BD01, AM03, 0, 0, 0 }, 5, "DESRTANT", "DESERT", 1, 1, 12, 12 },
	{ "DESRTSWM", { AMFX, BL01, EN02, BD01, AM02, 0, 0, 0 }, 5, "DSWIM", "DSWIM", 0, 3, 31, 12 },
	{ "VORTEX", { AMFX, BL01, EN03, BD01, AMVT, 0, 0, 0 }, 5, "DESERT", "DESERT", 0, 1, 12, 12 },
	{ "VORTCITY", { AMFX, BL01, EN04, BD01, AMVT, 0, 0, 0 }, 5, "CITY", "CITY", 0, 1, 25, 12 },
	{ "CITY1", { AMFX, BL01, EN04, BD01, AM01, 0, 0, 0 }, 5, "CITY", "CITY", 0, 1, 25, 2 },
	{ "CITY2", { AMFX, BL01, EN04, BD01, AM01, 0, 0, 0 }, 5, "CITY", "CITY", 0, 1, 25, 2 },
	{ "CITY3", { AMFX, BL01, EN02, BD01, AM02, 0, 0, 0 }, 5, "DSWIM", "DSWIM", 0, 3, 31, 9 },
	{ "SPIRE1", { AMFX, BL01, EN04, BD01, AM03, 0, 0, 0 }, 5, "SPIRES", "SPIRES", 0, 3, 25, 13 },
	{ "FORT1", { AMFX, BL01, EN04, BD01, AM01, 0, 0, 0 }, 5, "FORTRESS", "FORTRESS", 0, 3, 27, 2 },
	{ "FORT5", { AMFX, BL01, ENRB, BD01, AM01, 0, 0, 0 }, 5, "ROBOT", "ROBOT", 0, 3, 27, 2 },
	{ "FORT7", { AMFX, BL01, EN03, BD01, AM03, 0, 0, 0 }, 5, "CAVERNS", "CAVERNS", 0, 3, 31, 12 },
	{ "FORT8", { AMFX, BL01, EN03, BD01, AM03, 0, 0, 0 }, 5, "CAVERNS", "CAVERNS", 0, 3, 31, 12 },
	{ "NULL", { 0, 0, 0, 0, 0, 0, 0, 0 }, 0, "NULL", "", 0, 0, 0, 0 },
};

void music_read_done_callback(u_char *data, int phase);

/* Switches the sound banks to those the new level needs (level_sound_banks).  While a bank load is
 * running the level is only queued (request_pending); while music runs it waits in sound_level_waiting.  Level -1 prints
 * a message.  A switch from a loaded level closes the old banks the new level does not need and queues the new
 * ones the old level lacked; a first load queues them all.  A non-empty queue starts the load. */
void init_sound_level(int level)
{
    int bank, loaded_bank, found;

    if (sound_state.loading != 0) {
        sound_state.request_pending = 1;
        sound_state.request_level = level;
        return;
    }
    if (sound_state.music_active != 0) {
        sound_level_waiting = level;
        return;
    }
    sound_level_waiting = 0;
    sound_state.level = level;
    sound_level_unused_flag = 0;
    if (level == -1) {
        debug_message("InitSoundLevel: sorry... level not found!\n");
        return;
    }
    reverb_off();
    if (sound_level_current != -1) {
        for (bank = 0; bank < level_sound_banks[sound_level_current].bank_count; bank++) {
            found = 0;
            for (loaded_bank = 0; loaded_bank < level_sound_banks[sound_state.level].bank_count; loaded_bank++) {
                if (level_sound_banks[sound_level_current].bank[bank] == level_sound_banks[sound_state.level].bank[loaded_bank]) {
                    found = 1;
                    break;
                }
            }
            if (!found) {
                int slot = bank_slot_find(level_sound_banks[sound_level_current].bank[bank]);
                if (slot >= 0 && bank_slot_banks[slot] != 0) {
                    bank_close(bank_slot_banks[slot]);
                    handle_pool_free(EffectHeadPool, bank_slot_banks[slot]);
                    bank_slot_banks[slot] = 0;
                }
            }
        }
        banksLeft = 0;
        for (bank = 0; bank < level_sound_banks[sound_state.level].bank_count; bank++) {
            found = 0;
            for (loaded_bank = 0; loaded_bank < level_sound_banks[sound_level_current].bank_count; loaded_bank++) {
                if (level_sound_banks[sound_level_current].bank[loaded_bank] == level_sound_banks[sound_state.level].bank[bank]) {
                    found = 1;
                    break;
                }
            }
            if (!found) {
                effect_bank_ids_list[banksLeft++] = level_sound_banks[sound_state.level].bank[bank];
            }
        }
    } else {
        banksLeft = level_sound_banks[sound_state.level].bank_count;
        for (bank = 0; bank < banksLeft; bank++) {
            effect_bank_ids_list[bank] = level_sound_banks[sound_state.level].bank[bank];
        }
    }
    if (banksLeft != 0) {
        sound_state.loading = 1;
        sound_load_queue(0, BANKS_BEGIN);
    }
}

/* Loads the sound banks of the level with this name. */
void sound_level_init_by_name()
{
    init_sound_level(level_name_to_index());
}

/* The level's sound loader, one step per queued callback: reads each bank the level needs (BANKS_BEGIN reads its two files,
   BANKS_READ hands them to the SPU upload, BANKS_SENT frees the read), then the two XA headers (BANKS_XA_TABLE), then
   applies the level's reverb. */
void sound_load_callback(u_char *data, SoundLoadTask *task)
{
    char name[64];
    char path[64];
    u_char *loaded;
    u_char *body;
    int state;
    int size;
    int slot;

    state = task->state;
    if (data != 0)
        loaded = data + task->data_offset;
    else
        loaded = 0;
    handle_pool_free(read_copy_pool, task);
    switch (state) {
    case BANKS_BEGIN:
        sound_file_name(effect_bank_ids_list[banksLeft - 1], ".VHB", name);
        sprintf(path, "%s%s", "LEVEL1\\AUDIO\\", name);
        size = file_get_size(path);
        sound_file_name(effect_bank_ids_list[banksLeft - 1], ".VH", name);
        sprintf(path, "%s%s", "LEVEL1\\AUDIO\\", name);
        read_start_bank_count = banksLeft;
        size += file_get_size(path);
        xa_header_count = 0;
        sound_block_offset = lfs_dat_offset(path);
        file_load_in_background(path, sound_load_queue, BANKS_READ, size + 1024);
        break;
    case BANKS_READ:
        if (loaded == 0) {
            debug_message("Error: couldn't load combined SFX files!\n");
            banksLeft--;
            break;
        }
        sound_file_name(effect_bank_ids_list[banksLeft - 1], ".VH", name);
        sprintf(path, "%s%s", "LEVEL1\\AUDIO\\", name);
        body = loaded + (lfs_dat_offset(path) - sound_block_offset) / 4 * 4;
        if (strncmp(name, "am", 2) == 0 || strncmp(name, "en", 2) == 0)
            sound_state.bank_header = handle_pool_allocate(EffectHeadPool);
        else
            sound_state.bank_header = (SoundBank *)heap_allocate_clear(file_get_size(path), 0, 1);
        memory_copy(sound_state.bank_header, body, file_get_size(path));
        sound_file_name(effect_bank_ids_list[banksLeft - 1], ".VHB", name);
        sprintf(path, "%s%s", "LEVEL1\\AUDIO\\", name);
        body = loaded + (lfs_dat_offset(path) - sound_block_offset) / 4 * 4;
        sound_state.read_buffer = data;
        slot = bank_slot_allocate();
        vab_done_callback_set(sound_load_queue, 0, BANKS_SENT);
        bank_slot_banks[slot] = vh_load(sound_state.bank_header, body);
        break;
    case BANKS_SENT:
        heap_free_if_set(sound_state.read_buffer);
        banksLeft--;
        break;
    case BANKS_XA_TABLE:
        if (loaded == 0)
            debug_message("Error: couldn't load the XA header!\n");
        else
            TablesForXa[xa_header_count] = xa_header_register((XaTable *)loaded);
        xa_header_count++;
        break;
    }
    if (read_start_bank_count != banksLeft && banksLeft > 0)
        sound_load_queue(0, BANKS_BEGIN);
    if (banksLeft == 0) {
        if (xa_header_count < 2 && TablesForXa[xa_header_count] == 0) {
            file_read_whole_in_background(xa_header_paths[xa_header_count], sound_load_queue, BANKS_XA_TABLE, 0, "sound.c", 433, 0, 0, 0);
        } else {
            sound_level_current = sound_state.level;
            banks_link(level_sound_banks[sound_state.level].reverb_type, level_sound_banks[sound_state.level].reverb_depth);
            if (sound_state.level == 1)
                SsSetSerialAttr(SS_SERIAL_A, SS_REV, SS_SOFF);
            else
                SsSetSerialAttr(SS_SERIAL_A, SS_REV, SS_SON);
            sound_state.loading = 0;
            if (sound_state.request_pending != 0) {
                sound_state.request_pending = 0;
                init_sound_level(sound_state.request_level);
                debug_hook();
            } else if (music_bank_pending != 0) {
                music_level_load(music_bank_pending);
            }
        }
    }
}

/* Queue the sound-load callback, taking the data offset of the CD read in progress. */
void sound_load_queue(u_char *data, int state)
{
    SoundLoadTask *task = handle_pool_allocate(read_copy_pool);

    task->state = state;
    task->data_offset = 0;
    if (cd_queue_head != 0)
        task->data_offset = cd_queue_head->start_offset;
    frame_callback_add(sound_load_callback, (int)data, task);
}

/* Loads the music of level `name` and plays it as soon as it is there. */
void music_load_and_play(char *name)
{
    sound_state.play_when_loaded = 1;
    music_dispatch(name);
}

/* Loads the music of level `name`; music_resume plays it. */
void music_load(char *name)
{
    sound_state.play_when_loaded = 0;
    music_dispatch(name);
}

/* Script native: loads the music of level number arg0 and plays it as soon as it is there. */
int gp_music_level_load_and_play(void)
{
    sound_state.play_when_loaded = 1;
    music_level_load(gp_arg0);
    return GP_NEXT;
}

/* Goes over to the music of level `name`.  When it is the one that is loaded and it is to be played, only its volume comes back. */
void music_dispatch(char *name)
{
    int level;

    debug_hook();
    level = level_name_to_index(name);
    if (level == -1)
        return;
    if (level == music_level) {
        if (sound_state.play_when_loaded == 1)
            music_volume_restore(-1);
        return;
    }
    debug_hook();
    music_level_load(level);
}

SoundBank *level_music;
struct MusicSeq *music_song_handle;	/* the loaded music sequence */
HandlePool *musicHeap;

/* Loads the music of level number `level`.  While other music is being loaded it is only noted
 * (music_request_index).  Otherwise the music stops, its bank goes unless the new music has the same, and the
 * loading begins, or waits (music_bank_pending) until the level's sounds are loaded. */
void music_level_load(int level)
{
	if (sound_state.music_active != 0) {
		if (level != sound_state.music_index) {
			sound_state.music_request_pending = 1;
			sound_state.music_request_index = level;
			debug_hook();
		}
		return;
	}
	reverb_off();
	if (level_music != 0) {
		music_stop();
		if (music_song_handle != 0)
			seq_close(music_song_handle);
		if (strcmp(level_sound_banks[music_level].vab_name,
				  level_sound_banks[level].vab_name) != 0) {
			bank_close(level_music);
			handle_pool_free(musicHeap, level_music);
			level_music = 0;
		}
	}
	music_song_handle = 0;
	music_loading = 1;
	music_turned_down = 0;
	music_level = -1;
	if (sound_state.loading != 0) {
		music_bank_pending = level;
		return;
	}
	sound_state.music_active = 1;
	music_bank_pending = 0;
	sound_state.music_index = level;
	music_load_queue(0, MUSIC_BEGIN);
}

/* Allocates the buffer for the music's notes, once: as large as the largest .MMD file. */
void music_buffer_allocate(void)
{
    char name[64];
    int level;
    int longest;
    int size;

    if (music_buffer == 0) {
        longest = 0;
        for (level = 0; strcmp(level_sound_banks[level].seq_name, "NULL") != 0; level++) {
            sprintf(name, "LEVEL1\\AUDIO\\%s.MMD", level_sound_banks[level].seq_name);
            size = file_get_size(name);
            if (longest < size)
                longest = size;
        }
        music_buffer = heap_allocate_clear(longest, 0, 1);
    }
}

int music_data_start_offset;	/* where the music begins in the block that was read */

/* Loads the next music bank in CD-sized pieces: header, sample body, then the sequence file, and starts it.  A bank
   asked for meanwhile (music_request_pending) replaces this one as soon as the current read has been handed back. */
void music_load_callback(u_char *data, int phase)
{
    char header_path[64];
    char body_path[64];
    char sequence_path[64];
    int remaining = 0;
    u_char *body = 0;
    u_char *loaded;
    int size;
    int state = phase;

    music_buffer_allocate();
    loaded = 0;
    if (data)
        loaded = data + music_data_start_offset;
    if (level_music && state == MUSIC_BEGIN)
        state = MUSIC_BANK_THERE;
    if (state == MUSIC_BEGIN && sound_state.music_request_pending) {
        sound_state.music_request_pending = 0;
        sound_state.music_index = sound_state.music_request_index;
    }
    sprintf(header_path, "%s%s.VH", "LEVEL1\\AUDIO\\", level_sound_banks[sound_state.music_index].vab_name);
    sprintf(body_path, "%s%s.VHB", "LEVEL1\\AUDIO\\", level_sound_banks[sound_state.music_index].vab_name);
    sprintf(sequence_path, "%s%s.MMD", "LEVEL1\\AUDIO\\", level_sound_banks[sound_state.music_index].seq_name);
    switch (state) {
    case MUSIC_BEGIN:
        music_block_offset = lfs_dat_offset(header_path);
        size = file_get_size(header_path);
        music_bytes_left = size + file_get_size(body_path);
        if (file_get_size(header_path) > 65536) {
            error_report("Audio header too large to load in 1 chunk!\n");
            *CRASH_ADDRESS = 0;
        }
        music_file = cd_file_open(header_path, 0, 0, 1);
        if (music_file == 0)
            break;
        music_chunk_size = music_bytes_left;
        if (music_chunk_size > 65536)
            music_chunk_size = 65536;
        music_chunks_read = 0;
        music_read_offset = 0;
        file_read_span_in_background(music_file, 0, music_chunk_size, music_read_done_callback, 0, MUSIC_READ, 0, 0, 0, "sound.c", 669, 0, 1);
        break;
    case MUSIC_READ:
        if (sound_state.music_request_pending) {
            if (data)
                heap_free_if_set(data);
            sound_state.music_request_pending = 0;
            sound_state.music_index = sound_state.music_request_index;
            music_load_queue(0, MUSIC_BEGIN);
            break;
        }
        sound_state.music_header = handle_pool_allocate(musicHeap);
        body = loaded + (lfs_dat_offset(header_path) - music_block_offset) / 4 * 4;
        memory_copy(sound_state.music_header, body, file_get_size(header_path));
        body = loaded + (lfs_dat_offset(body_path) - music_block_offset) / 4 * 4;
        remaining = music_chunk_size - (body - loaded);
        /* fall through to hand the first piece to the SPU upload */
    case MUSIC_MORE_READ:
        sound_state.music_read_buffer = data;
        music_read_offset += music_chunk_size;
        music_bytes_left -= music_chunk_size;
        vab_done_callback_set(music_load_queue, 0, MUSIC_SENT);
        if (music_chunks_read == 0) {
            level_music = vh_load_bank(sound_state.music_header, body, remaining);
            music_unused_body = body;
        } else {
            level_music = vab_body_upload(sound_state.music_header, loaded, music_chunk_size);
            music_unused_body = loaded;
        }
        music_chunks_read++;
        break;
    case MUSIC_SENT:
        heap_free_if_set(sound_state.music_read_buffer);
        if (music_bytes_left > 0) {
            music_chunk_size = music_bytes_left;
            if (music_chunk_size > 65536)
                music_chunk_size = 65536;
            music_block_offset = 0;
            file_read_span_in_background(music_file, music_read_offset, music_chunk_size, music_read_done_callback, 0, MUSIC_MORE_READ, 0, 0, 0, "sound.c", 733, 0, 1);
            break;
        }
        file_close(&music_file);
        if (sound_state.music_request_pending) {
            bank_close(level_music);
            handle_pool_free(musicHeap, level_music);
            level_music = 0;
            sound_state.music_request_pending = 0;
            sound_state.music_index = sound_state.music_request_index;
            music_load_queue(0, MUSIC_BEGIN);
            break;
        }
        file_read_whole_in_background(sequence_path, music_read_done_callback, MUSIC_SONG_READ, 0, "sound.c", 754, 0, music_buffer, 0);
        break;
    case MUSIC_BANK_THERE:
        file_read_whole_in_background(sequence_path, music_read_done_callback, MUSIC_SONG_READ, 0, "sound.c", 792, 0, music_buffer, 0);
        break;
    case MUSIC_SONG_READ:
        if (sound_state.music_request_pending) {
            bank_close(level_music);
            handle_pool_free(musicHeap, level_music);
            level_music = 0;
            if (data && data != music_buffer)
                heap_free_if_set(data);
            sound_state.music_request_pending = 0;
            sound_state.music_index = sound_state.music_request_index;
            music_load_queue(0, MUSIC_BEGIN);
            break;
        }
        music_song_handle = (struct MusicSeq *)loaded;
        if (!loaded || !(short)music_sequence_open((struct MusicSeq *)loaded)) {
            debug_message("ERROR:MMD not loaded\n");
            bank_close(level_music);
            handle_pool_free(musicHeap, level_music);
            if (data && data != music_buffer)
                heap_free_if_set(data);
            level_music = 0;
            music_level = -1;
        } else {
            if (sound_level_current != -1) {
                bank_fix_reset(level_music);
                banks_link(level_sound_banks[sound_level_current].reverb_type, level_sound_banks[sound_level_current].reverb_depth);
            }
            if (sound_state.play_when_loaded) {
                music_play(level_music, level_sound_banks[sound_state.music_index].track, -2, -2);
                music_loading = 0;
            }
            music_level = sound_state.music_index;
        }
        sound_state.music_active = 0;
        if (sound_level_waiting)
            init_sound_level(sound_level_waiting);
        break;
    }
}

/* Done callback of the music read: notes where the data begins. */
void music_read_done_callback(u_char *data, int phase)
{
    CdRequest *request = cd_queue_head;
    music_data_start_offset = request ? request->start_offset : 0;
    frame_callback_add(&music_load_callback, (int)data, (void *)phase);
}

/* Queues the music read callback for the next frames. */
void music_load_queue(u_char *data, int phase)
{
    music_data_start_offset = 0;
    frame_callback_add(music_load_callback, (int)data, (void *)phase);
}

/* Waits until no sound data is loading. */
void audio_stream_wait(void)
{
    while (sound_state.loading || sound_state.music_active || music_bank_pending || sound_level_waiting) {
        VSync(0);
        audio_command_tick();
        frame_callbacks_run();
        cd_queue_pump(0);
    }
}

/* Lowers the music volume to `volume` (90 when -1). */
void music_dim(int volume)
{
    if (volume == -1)
        volume = 90;
    if (level_music == 0)
        return;
    if (music_song_handle == 0)
        return;
    if (music_turned_down != 0)
        return;
    music_volume_set(level_music, level_sound_banks[music_level].track, 0, (short)volume, 3);
    music_turned_down = 1;
}

/* Script native: lowers the music volume to argument 0, or to the usual 90 without one. */
int gp_music_dim(void)
{
    int volume;
    if (scriptArgumentTotal == 0)
        volume = -1;
    else
        volume = gp_arg0;
    music_dim(volume);
    return GP_NEXT;
}

/* Brings the music volume back up to `level` (-1: the usual 90). */
void music_volume_restore(int level)
{
    if (level == -1)
        level = 90;
    if (level_music && music_song_handle) {
        music_volume_set(level_music, level_sound_banks[music_level].track,
                      -1, (short)level, 3);
    }
    music_turned_down = 0;
}

/* Script native: brings the music volume back up to argument 0, or to the usual 90 without one. */
int gp_music_volume_restore(void)
{
    int level;
    if (scriptArgumentTotal == 0)
        level = -1;
    else
        level = gp_arg0;
    music_volume_restore(level);
    return GP_NEXT;
}

/* The bank of the current level's enemies (EN01 ...); 0 when no level is set. */
int level_enemy_bank(void)
{
    int level = sound_level_current;
    int value;
    if (level != -1)
        value = level_sound_banks[level].bank[2];
    else
        value = 0;
    return value;
}

/* The bank of the current level's surroundings (AM01 ...); 0 when no level is set. */
int level_ambient_bank(void)
{
    int level;
    int bank;
    level = sound_level_current;
    if (level == -1) {
        debug_hook();
        return 0;
    }
    bank = level_sound_banks[level].bank[4];
    return bank;
}

/* The current level's first bank, AMFX in every level and SHLL in the front end: the menus' sounds and the steps; 0 when no level
   is set. */
int level_common_bank(void)
{
    int level;
    int bank;
    level = sound_level_current;
    if (level == -1) {
        debug_hook();
        return 0;
    }
    bank = level_sound_banks[level].bank[0];
    return bank;
}

/* One tick of the ambient mix: add up how loud the sound sources in range are, let the level sink slowly when it
   drops, and hand it to the mixer. */
void sound_mix_tick(void)
{
	PlayerEntity *entity;
	int was_present;
	int total;
	int distance;
	int near_range;
	int past_near;
	int level;
	int fade;

	was_present = tiny_source_in_range;
	entity = MainGameData->active_entities;
	audible_source_count = 0;
	other_source_count = 0;
	tiny_source_in_range = 0;
	total = 0;
	for (; entity != 0; entity = entity->next_active) {
		distance = csqrt(entity->player_distance_squared) >> 6;
		if (distance <= 0 || MainGameData->far_range < distance || entity->health <= 0)
			continue;
		if (strncmp(entity->model->name, "TINY", 4) == 0) {
			tiny_source_in_range = 1;
			if (sound_level_current == 13 && mark_variable_get(7) == 0)
				mark_variable_set(7, 1);
		}
		switch (entity->contact_kind) {
		case KIND_ENEMY:
		case KIND_TARGET:
		case KIND_LIVE_TARGET:
			near_range = MainGameData->near_range;
			past_near = distance - near_range;
			if (past_near < 0)
				past_near = 0;
			level = 100 / MainGameData->falloff;
			level = level * (MainGameData->far_range - near_range - past_near)
			        / (MainGameData->far_range - near_range);
			audible_source_count++;
			total += level;
			break;
		case KIND_ENEMY_SHOT:
		case KIND_HARMFUL:
		case KIND_HEAVY:
			other_source_count++;
			break;
		}
	}
	if (was_present != 0 && tiny_source_in_range == 0)
		dialogue_command(71, MainGameData->player->rotation.vy);
	if (total > 100)
		total = 100;
	if (total < 0)
		total = 0;
	if (audible_source_count != 0 && total < 10)
		total = 10;
	if (total < mixer_level_last) {
		/* falling: from the old level, one step down every second frame toward silence, every eighth otherwise */
		if (total == 0) {
			total = mixer_level_last;
			fade = MainGameData->frames & 1;
		} else {
			total = mixer_level_last;
			fade = MainGameData->frames & 7;
		}
		if (fade == 0)
			total--;
	}
	music_state_value_set(total & 0xFF);
	mixer_level_last = total;
	if (MainGameData->debug_sound_mix != 0)
		debug_hook();
	if (MainGameData->player_invulnerable == 1)
		mark_variable_set(5, 1);
	else
		mark_variable_set(5, 0);
}

/* Plays a sound at the volume its distance `distance_squared` gives. */
void sound_play_at_distance(int bank, short id, int distance_squared)
{
	int volume = sound_distance_volume(distance_squared, sound_volume_get(bank, id, -1));
	if (volume)
		sound_play(bank, id, volume, -2);
}

/* Distance attenuation: volume `base` scaled by the distance at which a sound fades out
 * (sound_fade_distance, 3800 when it is 0) over (sqrt(distance_squared) / 64 - 700),
 * clamped to 0..base. */
int sound_distance_volume(int distance_squared, int base)
{
	int range, volume;

	range = csqrt(distance_squared) >> 6;
	if (MainGameData->sound_fade_distance == 0)
		MainGameData->sound_fade_distance = 3800;
	range -= 700;
	if (range < 1)
		range = 1;
	volume = base * MainGameData->sound_fade_distance / range;
	if (base < volume)
		volume = base;
	if (volume < 0)
		volume = 0;
	return volume;
}

/* Script native: the volume of a sound at distance arg0 (arg1 at the source). */
int gp_sound_volume_at_distance(void)
{
    gp_thread->result = sound_distance_volume(gp_arg0, gp_arg1);
    return GP_NEXT;
}

/* Sets a sound's volume for a source at squared distance `distance_squared`, adjusted by `adjust` percent. */
void sound_volume_at_distance(int distance_squared, int bank, int id, int adjust)
{
	int volume = sound_volume_get(bank, (short)id, -1);

	volume = sound_distance_volume(distance_squared, (short)volume);
	volume += adjust * volume / 100;
	if (volume > 127)
		volume = 127;
	if (volume < 0)
		volume = 0;
	sound_volume_set(bank, (short)id, (short)volume, 0, 2);
}

/* Sets a sound's volume for a source at (x, y, z), by its distance from the player. */
void sound_volume_at_position(int x, int y, int z, int bank, int id)
{
	PlayerEntity *player = MainGameData->player;
	int delta_x = x - player->position.vx;
	int delta_y = y - player->position.vy;
	int delta_z = z - player->position.vz;
	sound_volume_at_distance(delta_x * delta_x + delta_y * delta_y + delta_z * delta_z, bank, id, 0);
}

/* Sets a sound's pan for a source at (x, y, z). */
void sound_pan_at_position(int x, int y, int z, int bank, int id)
{
	sound_pan_set(bank, (short)id, (short)position_to_pan(x, y, z), 1, 0);
}

/* Sets a sound's pan from where the entity is and its volume from how far away it is. */
void sound_3d_apply(PlayerEntity *source, int bank, int id, int adjust)
{
	sound_pan_at_position(source->position.vx, source->position.vy, source->position.vz, bank, id);
	sound_volume_at_distance(source->distance_squared, bank, id, adjust);
}

/* Doppler effect: bends the sound's note up as its source comes closer and down, twice as far, as it leaves, plus
 * `adjust`.  `source` is the entity making the sound. */
void sound_doppler(PlayerEntity *source, int bank, int id, int adjust)
{
    int closer;
    int factor;
    int note;
    int bent_note;
    int current_note;
    int distance = csqrt(source->distance_squared);

    closer = (csqrt(source->last_distance_squared) >> 6) - (distance >> 6);
    if (abs(closer) < 5) {
        bent_note = sound_note_get(bank, id, -1);
    } else {
        current_note = sound_note_get(bank, id, -1);
        if (closer > 100)
            closer = 100;
        if (closer < -100)
            closer = -100;
        factor = 1;
        if (closer < 0)
            factor = 2;
        bent_note = current_note + 2 * factor * closer / 100;
    }
    note = bent_note + adjust;
    if (note < 0)
        note = 0;
    if (note > 127)
        note = 127;
    sound_note_set(bank, id, note, 5, 2);
}

/* Plays `sound` of `bank` as loud and as far to one side as `entity` stands from the view; as it is without an entity. */
short entity_3d_sound_apply(PlayerEntity *entity, int bank, int sound)
{
    int pan;
    if (entity)
        sound_3d_apply(entity, bank, sound, 0);
    pan = -2;
    return sound_play(bank, (short)sound, -2, pan);
}

short last_step_sound = -1;	/* the last step sound played without an entity */

/* Plays a step's sound at `entity`, or centred without one.  `step` holds the kind of ground (GROUND_KIND) and, from bit 8 on,
   which of its sounds; the kinds 0, 4, 6 and GROUND_EDGE sound like the last step. */
int footstep_sound_play(PlayerEntity *entity, int bank, int step)
{
    int kind = step & 0xF;
    PlayerEntity *actor;
    int sound;
    int voice;

    if (kind == 0 || kind == GROUND_EDGE || kind == 6 || kind == 4) {
        int last;

        if (entity != 0)
            last = entity->step_sound;
        else
            last = last_step_sound;
        kind = last != -1 ? last : level_sound_banks[sound_level_current].step_sound;
    }
    actor = entity;
    if (actor == 0)
        actor = MainGameData->player;
    if (sound_level_current == 8 && ((u_short)wall_face_get(actor)->ground & FACE_TEXTURE_MOVES) && kind == 11)
        kind = 3;
    switch (kind) {
    case 0:
    case 1:
    case 2:
        sound = 48;
        break;
    case 12:
    case 13:
        sound = 10;
        break;
    case 8:
    case 9:
        sound = 15;
        break;
    case GROUND_CEILING:
    case GROUND_DEADLY:
        sound = 20;
        break;
    case 3:
        sound = 25;
        break;
    case GROUND_OPEN:	/* has no sound */
    default:
        return -1;
    }
    sound += (step >> 8) - 1;
    if (entity != 0) {
        sound_3d_apply(entity, bank, sound, 0);
    } else {
        sound_volume_set(bank, (short)sound, -1, 0, 0);
        sound_pan_set(bank, (short)sound, -1, 1, 0);
    }
    voice = (short)sound_play(bank, sound, -2, -2);
    if (entity != 0 && kind != GROUND_CEILING && kind != GROUND_DEADLY)
        entity->step_sound = kind;
    else if (entity == 0 && kind != GROUND_CEILING && kind != GROUND_DEADLY)
        last_step_sound = kind;
    return voice;
}

/* Maybe speaks one of the lines in sound_ids, picking a variant that has not been heard.  A scripted line is rarer
   at a low speech level and soon after the last one; another is placed in the world at (x, y, z).  Returns the
   variant, -1 when nothing was played, 1 when speech is off. */
int sound_voice_play(int odds, int bank, short *sound_ids, int variant_count, u_long *played_mask, u_long excluded_variant,
                   int forced, int scripted, int x, int y, int z, int volume, int options)
{
    PlayerEntity *player;
    int variant = -1;
    int elapsed, level, repeat, pan, heard_volume;

    if (current_voice_level == 0)
        return 1;
    if (scripted != 0) {
        if (MainGameData->frames < voice_last_frame)
            voice_last_frame = 0;
        elapsed = MainGameData->frames - voice_last_frame;
        if (forced == 0 && elapsed < voice_minimum_gap)
            return -1;
        level = current_voice_level;
        odds *= (11 - level) * 3 / 10 + 1;
        if (elapsed > voice_grace_frames) {
            elapsed -= voice_grace_frames;
            odds >>= elapsed / ((10 - level) * 30 + 150);
        }
    }
    if (odds != 0 && rand() % odds != 0)
        return variant;
    if (variant_count >= 2)
        variant = sound_variant_pick(variant_count, played_mask, excluded_variant);
    else
        variant = 0;
    if (scripted != 0) {
        repeat = 0;
        if (options < -99) {
            repeat = 1;
            options = 1;
        }
        if (xa_table_line_play_by_name(bank, sound_ids[variant], volume, 0, repeat, options, (int)voice_line_ended) != 0) {
            debug_hook();
            voice_playing = 1;
            gp_event_dispatch(&MainGameData->player->scripts, EVENT_VOICE, 1, 20);
            if (forced == 0)
                voice_last_frame = MainGameData->frames;
            if (variant_count >= 2)
                *played_mask |= 1 << variant;
        } else {
            variant = -1;
        }
    } else {
        pan = position_to_pan(x, y, z);
        player = MainGameData->player;
        x -= player->position.vx;
        y -= player->position.vy;
        z -= player->position.vz;
        heard_volume = sound_distance_volume(x * x + y * y + z * z, volume);
        if (cd_busy_get() == 0 && xa_play(bank, sound_ids[variant], heard_volume, pan, 1, options) != 0) {
            debug_hook();
            voice_playing = 0;
            if (variant_count >= 2)
                *played_mask |= 1 << variant;
        } else {
            variant = -1;
        }
    }
    return variant;
}

/* Plays one variant of a sound effect with a random chance: not twice within 15 frames unless forced, and the chance
   shrinks the longer the last effect lies in the past. */
void sound_effect_random(int odds, int bank, short *sound_ids, int variant_count,
                  u_long *played_mask, u_long excluded_variant, int forced)
{
    int variant;
    int elapsed;
    int grace;

    if (MainGameData->frames < effect_last_frame)
        effect_last_frame = 0;
    elapsed = MainGameData->frames - effect_last_frame;
    if (forced == 0 && elapsed < 15)
        return;
    grace = voice_grace_frames;
    if (elapsed > grace) {
        elapsed -= grace;
        odds >>= elapsed / 150;
    }
    if (odds != 0 && rand() % odds != 0)
        return;
    variant = 0;
    if (variant_count >= 2)
        variant = sound_variant_pick(variant_count, played_mask, excluded_variant);
    if (cd_busy_get() != 0 && voice_playing != 0) {
        xa_stop();
        debug_hook();
    }
    sound_play(bank, sound_ids[variant], -2, -2);
    debug_hook();
    if (variant_count > 1)
        *played_mask |= 1 << variant;
    effect_last_frame = MainGameData->frames;
}

/* One chance in `odds` (0: always) of playing one of the variants at a world position: panned and attenuated by its
 * place relative to the player, and not the variant `excluded_variant`. */
void sound_effect_random_3d(int odds, int bank, short *sound_ids, int variant_count,
                     u_long *played_mask, u_long excluded_variant, int x, int y, int z)
{
    PlayerEntity *player;
    int variant;
    int pan;
    int volume;

    if (odds != 0 && rand() % odds != 0)
        return;
    if (variant_count >= 2)
        variant = sound_variant_pick(variant_count, played_mask, excluded_variant);
    else
        variant = 0;
    pan = position_to_pan(x, y, z);
    player = MainGameData->player;
    x -= player->position.vx;
    y -= player->position.vy;
    z -= player->position.vz;
    volume = sound_volume_get(bank, sound_ids[variant], -1);
    volume = sound_distance_volume(x * x + y * y + z * z, volume);
    sound_play(bank, sound_ids[variant], volume, pan);
    if (variant_count >= 2)
        *played_mask |= 1 << variant;
    effect_last_frame = MainGameData->frames;
}

/* A random variant of `variant_count`, preferring one not in `mask` and never `excluded`; records it in `mask`. */
int sound_variant_pick(int variant_count, u_long *mask, int excluded)
{
    int pick = rand() % variant_count;
    int variant = pick;
    int bits = *mask;

    while (((bits >> variant) & 1) || ((excluded >> variant) & 1)) {
        variant++;
        if (variant >= variant_count)
            variant = 0;
        if (variant == pick) {
            if (excluded == 0) {
                *mask = 0;
                return variant;
            }
            *mask &= excluded;
            bits = *mask;
        }
    }
    return variant;
}

short random_blip_sounds[10] = { 28, 2, 3, 4, 5, 6, 7, 8, 20, 23 };	/* random blip sound numbers */
short second_blip_sounds[8] = { 3, 4, 5, 6, 7, 8, 9, 10 };

u_long blip_history[1] = { 0 };	/* sound_variant_pick's history for random_blip_sounds */
u_long second_blip_history[1] = { 0 };	/* the same for second_blip_sounds */

/* Script native: plays sound arg1 (its low half) of bank arg0 at its default volume, keeping the pan. */
int gp_sound_play_once(void)
{
    sound_play(gp_arg0, (*(short *)&gp_arg1), -1, -2);
    return GP_NEXT;
}

/* Script native: plays a sound. */
int gp_sound_play(void)
{
    sound_play(gp_arg0, (short)gp_arg1, (short)gp_arg2, -2);
    return GP_NEXT;
}

/* Script native: plays a sound with a pan. */
int gp_sound_play_panned(void)
{
    sound_play(gp_arg0, (short)gp_arg1, (short)gp_arg2, (short)gp_arg3);
    return GP_NEXT;
}

/* Script native: sets a sound's volume. */
int gp_bank_sound_volume_set(void)
{
    sound_volume_set(gp_arg0, (short)gp_arg1, (short)gp_arg2, (short)gp_arg3, (short)gp_arg4);
    return GP_NEXT;
}

/* Script native: a sound's volume. */
int gp_bank_sound_volume_get(void)
{
    int volume;
    volume = sound_volume_get(gp_arg0, (short)gp_arg1, (short)gp_arg2);
    gp_thread->result = (short)volume;
    return GP_NEXT;
}

/* Script native: stops a sound. */
int gp_sound_stop(void)
{
    sound_stop(gp_arg0, (*(short *)&gp_arg1));
    return GP_NEXT;
}

/* Script native: plays line arg1 of XA table arg0; the same as gp_xa_play. */
int gp_xa_play_second(void)
{
    xa_play(gp_arg0, (short)gp_arg1, 127, 0, 0, 0);
    return GP_NEXT;
}

/* Script native: sets the sound group volumes. */
int gp_sound_group_volumes_set(void)
{
    audio_volume_set(0, (short)gp_arg0);
    audio_volume_set(1, (short)gp_arg1);
    audio_volume_set(2, (short)gp_arg2);
    return GP_NEXT;
}

/* Script native: loads the music of level number arg0. */
int gp_music_level_load(void)
{
    music_level_load(gp_arg0);
    return GP_NEXT;
}

/* Script native: variable arg0 of the music. */
int gp_mark_variable_get(void)
{
    int value;
    value = mark_variable_get(gp_arg0);
    gp_thread->result = value;
    return GP_NEXT;
}

/* Script native: sets variable arg0 of the music to arg1. */
int gp_mark_variable_set(void)
{
    mark_variable_set(gp_arg0, (*(unsigned char *)&gp_arg1));
    return GP_NEXT;
}

/* Script native: sets the music state value to arg0. */
int gp_music_value_set(void)
{
    music_state_value_set(*(unsigned char *)&gp_arg0);
    return GP_NEXT;
}

/* Script native: the music state value. */
int gp_music_value_get(void)
{
    gp_thread->result = music_state_value_get();
    return GP_NEXT;
}

/* Script native: how many slots of sequence rule arg0 are used. */
int gp_seq_rule_count(void)
{
    int count;
    count = seq_rule_count_get(gp_arg0);
    gp_thread->result = count;
    return GP_NEXT;
}

/* Script native: sets slot arg1 of sequence rule arg0 to voice arg2, heard from arg3 to arg4. */
int gp_seq_rule_set(void)
{
	int rule = gp_arg0;
	int slot = gp_arg1;

	if (rule < 0)
		rule = 0;
	if (rule > 15)
		rule = 15;
	if (slot < 0)
		slot = 0;
	if (slot > 15)
		slot = 15;
	sequence_rule_values_set(rule, slot, gp_arg2, gp_arg3, gp_arg4);
	return GP_NEXT;
}

/* Script native: reads a sequence rule into the argument variables. */
int gp_seq_rule_get(void)
{
	int rule = gp_arg0;
	int slot = gp_arg1;
	int value0, value1, value2;
	int pick;

	if (rule < 0)
		rule = 0;
	if (rule > 15)
		rule = 15;
	if (slot < 0)
		slot = 0;
	if (slot > 15)
		slot = 15;
	sequence_rule_values_get(rule, slot, &value0, &value1, &value2);
	pick = gp_arg2;
	switch (pick) {
	case 0:
		gp_thread->result = value0;
		break;
	case 1:
		gp_thread->result = value1;
		break;
	case 2:
		gp_thread->result = value2;
		break;
	}
	return GP_NEXT;
}

/* Plays the music: that which is being loaded as soon as it is there, that which is loaded at once, and that which plays at its
   usual volume again. */
void music_resume(void)
{
	if (sound_state.music_active) {
		sound_state.play_when_loaded = 1;
	} else if (level_music) {
		if (music_loading) {
			music_play(level_music, level_sound_banks[music_level].track, -1, -2);
			music_loading = 0;
		} else {
			music_volume_restore(-1);
		}
	}
}

/* Script native: plays the music (music_resume). */
int gp_music_resume(void) {
    music_resume();
    return GP_NEXT;
}

/* Script native: stops the music, unless other music is being loaded. */
int gp_music_stop(void)
{
    if (!sound_state.music_active) music_stop();
    return GP_NEXT;
}

/* Script native: plays line arg1 of XA table arg0. */
int gp_xa_play(void)
{
    xa_play(gp_arg0, (short)gp_arg1, 127, 0, 0, 0);
    return GP_NEXT;
}

/* Script native: sets a sound's note. */
int gp_sound_note_set(void)
{
    sound_note_set(gp_arg0, (short)gp_arg1, (short)gp_arg2, (short)gp_arg3, (short)gp_arg4);
    return GP_NEXT;
}

/* Script native: a sound's note. */
int gp_sound_note_get(void)
{
    int note;
    note = sound_note_get(gp_arg0, (short)gp_arg1, (short)gp_arg2);
    gp_thread->result = (short)note;
    return GP_NEXT;
}

/* Script native: the bank of the level's enemies (level_enemy_bank). */
int gp_level_enemy_bank(void)
{
    gp_thread->result = level_enemy_bank();
    return GP_NEXT;
}

/* Script native: the bank of the level's surroundings (level_ambient_bank). */
int gp_level_ambient_bank(void)
{
    gp_thread->result = level_ambient_bank();
    return GP_NEXT;
}

/* Script native: the bank with the sounds of every level (level_common_bank). */
int gp_level_common_bank(void)
{
    gp_thread->result = level_common_bank();
    return GP_NEXT;
}

/* Script native: reverb on. */
int gp_reverb_on(void) {
    reverb_on();
    return GP_NEXT;
}

/* Script native: reverb off. */
int gp_reverb_off(void) {
    reverb_off();
    return GP_NEXT;
}

/* Script native: sets the reverb. */
int gp_reverb_set(void)
{
    reverb_set(*(short *)&gp_arg0, (*(short *)&gp_arg1));
    return GP_NEXT;
}

/* Script native: the volume of sound group arg0. */
int gp_sound_group_volume_get(void)
{
    if ((unsigned)gp_arg0 < 3)
        gp_thread->result = (short)group_volume_get(gp_arg0);
    return GP_NEXT;
}

/* The number of the level with this name, or -1. */
int level_name_to_index(char *name)
{
	int level;

	for (level = 0; strcmp("NULL", level_sound_banks[level].name) != 0; level++)
		if (strcmp(name, level_sound_banks[level].name) == 0)
			return level;
	return -1;
}

/* A free sound bank slot, or -1. */
int bank_slot_allocate(void)
{
    int slot;

    for (slot = 0; slot < 8; slot++)
        if (bank_slot_banks[slot] == 0)
            return slot;
    return -1;
}

/* The sound bank slot holding `id`, or -1. */
int bank_slot_find(int id)
{
    int slot;

    for (slot = 0; slot < 8; slot++)
        if (bank_slot_banks[slot] != 0 && bank_slot_banks[slot]->form == id)
            return slot;
    return -1;
}

/* Writes the path of the sound file `name` with `suffix` into `path`. */
void sound_file_name(int name, char *suffix, char *path)
{
    sprintf(path, "%c%c%c%c%s", name & 0xFF, (name >> 8) & 0xFF,
            (name >> 16) & 0xFF, (unsigned)name >> 24, suffix);
}

/* A spoken line has ended: tells the player's scripts. */
void voice_line_ended(void)
{
    voice_playing = 0;
    gp_event_dispatch(&MainGameData->player->scripts, EVENT_VOICE, 1, 0);
}

/* Sets how talkative the player is, 0 to 10: the more, the shorter the gap between two lines and the sooner a line is due. */
void voice_level_set(int level)
{
    voice_grace_frames = (11 - level) * 600;
    current_voice_level = level;
    voice_minimum_gap = ((12 - level) >> 2) * 180;
}

/* Script native: sets how talkative the player is (voice_level_set). */
int gp_voice_level_set(void)
{
    voice_level_set(gp_arg0);
    return GP_NEXT;
}

/* Script native: how talkative the player is. */
int gp_voice_level_get(void)
{
    gp_thread->result = current_voice_level;
    return GP_NEXT;
}

/* Plays one of ten sounds of the game, preferring one not played yet: the menu lets the player hear how loud the effects are. */
void blip_play(void)
{
    int pan;
    int variant = sound_variant_pick(10, blip_history, 0);
    pan = -2;
    sound_play(BL01, random_blip_sounds[variant], -2, pan);
}

/* The same with one of eight sounds of the front end. */
void blip_random_play(void)
{
    int pan;
    int variant = sound_variant_pick(8, second_blip_history, 0);
    pan = -2;
    sound_play(SHLL, second_blip_sounds[variant], -2, pan);
}

/* The size of the largest .VH file among the levels' "am" and "en" banks. */
int effect_bank_header_maximum_size(void)
{
	char name[64];
	char path[64];
	int largest = 0, size;
	int level, bank;

	for (level = 0; strcmp(level_sound_banks[level].name, "NULL"); level++) {
		for (bank = 0; bank < level_sound_banks[level].bank_count; bank++) {
			sound_file_name(level_sound_banks[level].bank[bank], ".VH", name);
			if (!strncmp(name, "am", 2) || !strncmp(name, "en", 2)) {
				sprintf(path, "%s%s", "LEVEL1\\AUDIO\\", name);
				size = file_get_size(path);
				if (largest < size)
					largest = size;
			}
		}
	}
	debug_hook();
	return largest;
}

/* The size of the largest .VH file among the levels' music banks. */
int music_bank_header_maximum_size(void)
{
	char path[64];
	int largest = 0, size;
	int level;

	for (level = 0; strcmp(level_sound_banks[level].name, "NULL"); level++) {
		sprintf(path, "LEVEL1\\AUDIO\\%s.VH", level_sound_banks[level].vab_name);
		size = file_get_size(path);
		if (largest < size)
			largest = size;
	}
	debug_hook();
	return largest;
}

/* Script native: loads the sound banks of the level named by the first argument. */
int gp_level_sound_banks_load(void)
{
    sound_level_init_by_name(getScratchAddr(3));	/* the first argument's text */
    return GP_NEXT;
}

/* Script native: loads the music of the level named by the first argument and plays it as soon as it is there. */
int gp_music_load_and_play(void)
{
    music_load_and_play((char *)getScratchAddr(3));	/* the first argument's text */
    return GP_NEXT;
}

/* Script native: loads the music of the level named by the first argument. */
int gp_music_load(void)
{
    music_load((char *)getScratchAddr(3));	/* the first argument's text */
    return GP_NEXT;
}

/* Script native: silences every voice. */
int gp_voices_silence(void)
{
    SsUtAllKeyOff(0);
    return GP_NEXT;
}
