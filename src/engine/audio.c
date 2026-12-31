/* audio.c: the sound system: VAB banks, sound effects and their volume,
   pan and pitch, music sequences, XA lines, reverb, and the fades. */
#include <sys/types.h>	/* u_char, u_short, u_long */
#include <libapi.h>	/* EnterCriticalSection, ExitCriticalSection */
#include <libsnd.h>	/* Ss* sound system: sequences, VABs, voices, reverb */
#include <libspu.h>	/* SpuClearReverbWorkArea */
#include <stdio.h>	/* sprintf */
#include <stdlib.h>	/* abs */
#include "engine.h"	/* the types and declarations all the programs share */

struct MusicSeq *song_records[6];	/* the open music sequences */
char libsnd_memory[176 * 1 * 18];	/* the memory SsSetTableSize wants */
FadeEntry vab_fade_table[8];	/* the volumes, pans and notes that change step by step */
static short group_volumes[4];	/* of the sound effects, the music and the spoken lines; nothing uses the fourth */
SoundBank *sound_bank_handles[16];	/* the loaded banks */
/* the SPU address of each bank number's sounds (0: the number is not used) */
unsigned long bank_spu_addresses[16] = {
	0x1040, 0x6FA40, 0x31D00, 0x42640, 0x55840, 0, 0, 0,
	0x47740, 0, 0, 0, 0, 0, 0, 0,
};

XaTable *xa_file_head_list[6];	/* the heads of the loaded .XA files */
int audio_cmd_callback_value;	/* the position of the XA stream sound_command_callback waits for; -1: the end */
int audio_callback_argument;	/* the last argument it gets */

/* SoundDescriptor.type, the low 5 bits; the linked ones keep the number of the sound and its voices above them */
#define SOUND_ONCE 0	/* it is started and forgotten */
#define SOUND_HELD 1	/* its voices are kept: it can be changed and stopped */
#define SOUND_SEQUENCE 2
#define SOUND_HELD_2 3	/* stopped and faded as SOUND_HELD; nothing starts one */
#define SOUND_BORROWED 7	/* the sound of another bank, with how it is played (banks_link) */
#define SOUND_BORROWED_PART 8	/* and without */
#define SOUND_LINKED 9	/* as SOUND_BORROWED, and the type keeps from where */
#define SOUND_LINKED_PART 10	/* as SOUND_BORROWED_PART */
#define SOUND_GROUP 11	/* the sounds behind it: the first idle one is played */
#define SOUND_KIND 0x1F	/* these bits */
#define SOUND_PART_LINKED 0x8000	/* it was SOUND_LINKED_PART */

/* FadeEntry.command: what changes step by step */
#define FADE_NOTE 0
#define FADE_UNUSED 1	/* nothing starts one, and nothing is done with it */
#define FADE_SEQUENCE_PAN 2
#define FADE_PAN 3
#define FADE_VOLUME 4
#define FADE_STOP 9
#define FADE_MUSIC 10	/* its volume */
#define FADE_CD 11	/* its volume */

/* One sound of a loaded bank (24 bytes); only the fields the code reads are named. */
typedef struct SoundDescriptor {
    u_short type;    /* SOUND_ONCE ... */
    u_char bank;     /* the loaded bank it plays from */
    u_char access;   /* SsSeqOpen / SsSepOpen access number */
    signed char track;        /* SEP track number; -1: a single SEQ */
    u_char program;
    u_char note;     /* first note */
    u_char key_note;    /* the note it is keyed with */
    u_char fine;     /* fine tune of the pitch it is keyed with */
    u_char volume;
    short pan;
    u_char default_volume;
    u_char pad_13;
    short default_pan;
    signed char voice;        /* -1: none playing; for an effect, how many voices it holds */
    u_char playing_note;
    u_char group;    /* the sound group whose volume applies (audio_volume_set) */
    u_char pad_19;
    long voices;     /* the voices an effect holds, one bit each */
} SoundDescriptor;

/* SoundBank.info */
#define BANK_FIXED 0x80000000	/* banks_link has linked it */
#define SOUND_COUNT(bank) ((int)((bank)->info & 0xFF))

/* Functions of this file called before their definitions. */
FadeEntry *fade_node_find(short command, SoundBank *bank, short id);
FadeEntry *fade_node_free(FadeEntry *node);
FadeEntry *fade_node_get(short command, SoundBank *bank, short id);
FadeEntry *fade_node_allocate(void);
void fade_commit(SoundBank *bank, short id);
SoundBank *sound_bank_find(int id);
SoundBank *bank_by_vab(int vab);
struct MusicSeq *seq_find_named(int name);
int sequence_slot_allocate(void);
int seq_slot_find(int id);
XaTable *xa_header_slot_get(int id);
int xa_header_slot_allocate(void);
void music_volume_update(void);
void StopSound(SoundBank *bank, short id);
void SetSoundVol(SoundBank *bank, short id, short volume, short duration, short mode);
void sound_voice_volumes_apply(SoundDescriptor *sound, short left, short right);
void voice_volume_calculate(VabHdr *bank, short program, short note, short left, short right, short *out_left, short *out_right);
int voice_nth(int mask, short index);
short pan_delta(short rate, short from, short to);

short current_audio_mode = 1;	/* 1: stereo, 0: mono */
short cd_fade_volume = 0;
int music_sound_table = 0;	/* the address of the sounds of music_bank, 0 while no music plays */
SoundBank *music_bank = 0;
short music_sound_id = 0;
int music_paused = 0;
int stopped_part_count = 0;
short effects_paused = 0;
void (*vab_done_callback)() = 0;	/* called once the VAB upload finishes (vab_done_callback_set) */
int vab_done_first = 0;
int vab_done_second = 0;
int vab_upload_result = -1;
SoundBank *vab_upload_bank = 0;
FadeEntry *fade_list = 0;
short current_reverb_type = -1;
short current_reverb_depth = 0;
short reverb_enabled = 0;
short sound_unused_short1 = 0;	/* nothing reads sound_unused_short1 .. sound_unused_short3 */
short sound_unused_short2 = 0;
short sound_unused_short3 = 0;
short reverb_on_pending = 0;
int audio_enabled = 0;
short xa_volume = 0;
short xa_pan = 0;
int sound_command_callback = 0;	/* a function's address (sound_command_state_set), 0 for none */
int xa_repeat = 0;
unsigned char stopped_part_list[32];	/* which parts of the music were stopped by a pause */

/* Starts the sound system: the libsnd tables, empty fade and bank tables, reverb off, the volumes at their defaults. */
int audio_init(u_long enable)
{
    short index;

    SsInit();
    audio_enabled = enable;
    SsSetTableSize(libsnd_memory, 1, 18);
    for (index = 0; index < 8; index++)
        vab_fade_table[index].id = -1;
    for (index = 0; index < 16; index++)
        sound_bank_handles[index] = 0;
    for (index = 0; index < 6; index++)
        song_records[index] = 0;
    for (index = 0; index < 3; index++)
        group_volumes[index] = 127;
    SsSetMVol(127, 127);
    SsSetSerialAttr(SS_SERIAL_A, SS_MIX, SS_SON);
    SsSetSerialVol(SS_SERIAL_A, 127, 127);
    reverb_enabled = 0;
    SsUtReverbOff();
    SsUtSetReverbType(SS_REV_TYPE_OFF);
    SsUtSetReverbDepth(0, 0);
    muted_voices_clear();
    SsSetTickMode(SS_TICK120);
    SsStart();
    audio_mode_set(1);
    return 1;
}

/* Ends a running CD volume fade and sets the CD input volume back. */
int cd_volume_fade_end(void)
{
    FadeEntry *fade = fade_node_find(FADE_CD, 0, 100);

    if (fade)
        fade_node_free(fade);
    SsSetSerialAttr(SS_SERIAL_A, SS_MIX, SS_SON);
    SsSetSerialVol(SS_SERIAL_A, 127, 127);
    cd_fade_volume = 127;
}

/* Fade the CD audio out over `duration` ticks; 0 silences it at once. */
void cd_audio_fade_out(int duration)
{
    FadeEntry *node = fade_node_find(FADE_CD, 0, 100);
    int change;

    if (duration == 0) {
        if (node != 0)
            fade_node_free(node);
        SsSetSerialVol(SS_SERIAL_A, 0, 0);
        return;
    }
    change = -127;
    if (node == 0)
        node = fade_node_get(FADE_CD, 0, 100);
    if (abs(change) < duration) {
        /* slower than one volume step a tick: step once every few ticks */
        node->mode = FADE_SLOW;
        node->reload = abs(duration / change);
        node->step = -1;
        node->countdown = node->reload;
    } else {
        node->mode = FADE_EACH_TICK;
        node->step = change / duration;
    }
    node->target = 0;
}

/* Sets stereo (mode 1) or mono sound. */
void audio_mode_set(int mode)
{
    current_audio_mode = mode;
    if ((short)mode == 1)
        SsSetStereo();
    else
        SsSetMono();
}

/* The sound mode: 1 stereo, otherwise mono. */
int sound_mode_get(void) { return current_audio_mode; }

/* Opens a sound bank from its header and uploads its body. */
SoundBank *vh_load(SoundBank *vh, u_char *vb)
{
    return vh_load_bank(vh, vb, 0);
}

/* Uploads the next `length` bytes of a bank's VAB body: the bank once its whole body is in, 0 while it is not or on an
   error (the VAB id or the error is kept for vab_upload_poll). */
SoundBank *vab_body_upload(SoundBank *bank, u_char *body, u_long length)
{
    short result = SsVabTransBodyPartly(body, length, bank->vab);
    if (result == -1) {
        vab_upload_result = result;
        vab_upload_bank = 0;
        return 0;
    }
    {
        int id = bank->vab;
        vab_upload_bank = bank;
        vab_upload_result = id;
    }
    if (result == -2)
        return 0;
    if (result == bank->vab)
        return bank;
    return 0;
}

#define VAB_FORM 0x56414270	/* "VABp", the first word of a VAB header */

/* Opens a loaded bank file as a VAB under a free bank number and sends its body to the sound chip (`length` 0: the
   whole body at once), keeping the bank's sound table across the open; returns the bank, or 0 on failure. */
SoundBank *vh_load_bank(SoundBank *bank, u_char *body, int length)
{
    SoundDescriptor saved[69];	/* the bank's sound table kept across the open; it holds 69 sounds */
    SoundDescriptor *sounds;
    /* value: the free bank number found, then the VAB number, then the body transfer's result */
    int offset, magic, count, index, value;
    int number, kind;

    if (bank->vab == -1) {
        for (value = 8; value < 16; value++) {
            if (sound_bank_handles[value] == 0)
                break;
        }
        if (value == 16)
            return 0;
        bank->vab = value;
    }
    number = bank->vab;
    if (bank_spu_addresses[bank->vab] == 0)
        return 0;
    offset = (int)bank->sounds;
    count = SOUND_COUNT(bank);
    magic = ((VabHdr *)bank)->form;
    sounds = (SoundDescriptor *)((u_char *)bank + offset);
    for (index = 0; index < count; index++)
        saved[index] = sounds[index];
    ((VabHdr *)bank)->form = VAB_FORM;
    ((VabHdr *)bank)->ver = 7;
    value = SsVabOpenHeadSticky((u_char *)bank, bank->vab, bank_spu_addresses[bank->vab]);
    if (value == -1)
        return 0;
    bank->vab = value;
    if (length == 0)
        value = SsVabTransBody(body, value);
    else
        value = SsVabTransBodyPartly(body, length, value);
    vab_upload_bank = bank;
    ((VabHdr *)bank)->form = magic;
    bank->sounds = sounds;
    vab_upload_result = bank->vab;
    for (index = 0; index < count; index++) {
        sounds[index] = saved[index];
        kind = sounds[index].type & SOUND_KIND;
        if (kind != SOUND_BORROWED && kind != SOUND_BORROWED_PART && kind != SOUND_LINKED && kind != SOUND_LINKED_PART) {
            sounds[index].bank = number;
            if (kind != SOUND_SEQUENCE)
                sounds[index].access = sounds[index].key_note;
        }
    }
    if (value == -1) {
        bank->sounds = (SoundDescriptor *)offset;
        vab_upload_result = value;
        vab_upload_bank = 0;
        return 0;
    }
    if (length == 0)
        return bank;
    if (value >= 0)
        return bank;
    return 0;
}

/* Checks whether the VAB upload in progress has finished; when it has, the bank it was for gets its handle. */
short vab_upload_poll(void)
{
    short done;
    int id;

    done = SsVabTransCompleted(SS_IMEDIATE);
    if (done != 0) {
        id = vab_upload_result;
        if (id != -1) {
            vab_upload_result = -1;
            sound_bank_handles[id] = vab_upload_bank;
        }
    }
    return done;
}

/* Sets the function audio_command_tick calls, with these two arguments, once the VAB upload in progress is done. */
void vab_done_callback_set(void (*callback)(), int first, int second)
{
    vab_done_callback = callback;
    vab_done_first = first;
    vab_done_second = second;
}

/* Registers a loaded XA header in a free slot and looks up the sector its file starts at; 0 when XA is off or no
   slot is free. */
XaTable *xa_header_register(XaTable *header)
{
	short slot;

	if (audio_enabled == 0)
		return 0;
	slot = xa_header_slot_allocate();
	if (slot == -1)
		return 0;
	xa_file_head_list[slot] = header;
	header->start = cd_path_to_sector(header->path);
	return header;
}

/* Sets the function audio_command_tick calls once the XA stream has come to `position` (-1: once the CD is idle), and the
   last argument it gets; 0 for no function. */
void sound_command_state_set(int callback, int position, int argument)
{
    sound_command_callback = callback;
    audio_cmd_callback_value = position;
    audio_callback_argument = argument;
}

/* Opens a music sequence (SEQ or SEP) with its bank's VAB in a free sequence slot; 0 when it cannot. */
int music_sequence_open(struct MusicSeq *sequence)
{
    SoundBank *bank;
    int vab;
    int slot;
    int track;

    bank = sound_bank_find(sequence->bank_id);
    if (bank == 0)
        return 0;
    vab = bank->vab;
    slot = (short)sequence_slot_allocate();
    if (slot == -1)
        return 0;
    song_records[slot] = sequence;
    if (sequence->kind == MUSIC_SEQ) {
        song_records[slot]->access = SsSeqOpen(sequence->data, (short)vab);
        SsSetMarkCallback(song_records[slot]->access, 0, &sequence_mark_callback);
        return 1;
    }
    song_records[slot]->access = SsSepOpen(sequence->data, (short)vab, sequence->tracks);
    for (track = 0; track < sequence->tracks; track++)
        SsSetMarkCallback(song_records[slot]->access, (short)track, &sequence_mark_callback);
    return 1;
}

/* Clears a bank's fixed-up flag. */
void bank_fix_reset(SoundBank *bank) { bank->info &= ~BANK_FIXED; }

/* Fills a borrowing sound from sound `number` of `source`: SOUND_BORROWED and SOUND_LINKED take its whole setup, the
   other two only what it plays; the linked ones keep the borrowing in their type word. */
static __inline__ void borrow_sound(int slot, short index, SoundBank *source, int number, u_char kind)
{
    sound_bank_handles[slot]->sounds[index].bank = source->vab;
    sound_bank_handles[slot]->sounds[index].access = source->sounds[number].access;
    sound_bank_handles[slot]->sounds[index].track = source->sounds[number].track;
    sound_bank_handles[slot]->sounds[index].program = source->sounds[number].program;
    sound_bank_handles[slot]->sounds[index].note = source->sounds[number].note;
    if (kind == SOUND_BORROWED || kind == SOUND_LINKED) {
        sound_bank_handles[slot]->sounds[index].key_note = source->sounds[number].key_note;
        sound_bank_handles[slot]->sounds[index].fine = source->sounds[number].fine;
        sound_bank_handles[slot]->sounds[index].volume = source->sounds[number].volume;
        sound_bank_handles[slot]->sounds[index].pan = source->sounds[number].pan;
        sound_bank_handles[slot]->sounds[index].default_volume = source->sounds[number].default_volume;
        sound_bank_handles[slot]->sounds[index].default_pan = source->sounds[number].default_pan;
        sound_bank_handles[slot]->sounds[index].group = source->sounds[number].group;
        if (kind == SOUND_LINKED)
            sound_bank_handles[slot]->sounds[index].type = (source->sounds[number].type & SOUND_KIND) | (number << 5) | (sound_bank_handles[slot]->sounds[index].voices << 11);
        else
            sound_bank_handles[slot]->sounds[index].type = source->sounds[number].type;
    } else if (kind == SOUND_LINKED_PART) {
        sound_bank_handles[slot]->sounds[index].type = (source->sounds[number].type & SOUND_KIND) | (number << 5) | (sound_bank_handles[slot]->sounds[index].voices << 11) | SOUND_PART_LINKED;
    } else {
        sound_bank_handles[slot]->sounds[index].type = source->sounds[number].type;
    }
}

/* Links the loaded banks together: gives each sequence sound its access number, fills the sounds that borrow another
   bank's sound (SOUND_BORROWED to SOUND_LINKED_PART) from it, marks the banks as done and sets the reverb. */
void banks_link(short type, short depth)
{
    int slot;
    short index;
    int count;
    int kind;
    int number;
    SoundBank *source;
    struct MusicSeq *sequence;

    for (slot = 0; slot < 16; slot++) {
        if (sound_bank_handles[slot] != 0 && !(sound_bank_handles[slot]->info & BANK_FIXED)) {
            count = SOUND_COUNT(sound_bank_handles[slot]);
            for (index = 0; index < count; index++) {
                if ((sound_bank_handles[slot]->sounds[index].type & SOUND_KIND) == SOUND_SEQUENCE) {
                    sequence = seq_find_named(sound_bank_handles[slot]->sounds[index].voices);
                    if (sequence != 0)
                        sound_bank_handles[slot]->sounds[index].access = sequence->access;
                    else
                        sound_bank_handles[slot]->sounds[index].access = 255;
                }
            }
        }
    }
    for (slot = 0; slot < 16; slot++) {
        if (sound_bank_handles[slot] != 0) {
            count = SOUND_COUNT(sound_bank_handles[slot]);
            for (index = 0; index < count; index++) {
                kind = sound_bank_handles[slot]->sounds[index].type & SOUND_KIND;
                if ((sound_bank_handles[slot]->info & BANK_FIXED) && (short)sound_bank_handles[slot]->sounds[index].type >> 5) {
                    kind = SOUND_LINKED;
                    if ((short)sound_bank_handles[slot]->sounds[index].type & SOUND_PART_LINKED)
                        kind = SOUND_LINKED_PART;
                    sound_bank_handles[slot]->sounds[index].voices = ((short)sound_bank_handles[slot]->sounds[index].type >> 11) & 0xF;
                    sound_bank_handles[slot]->sounds[index].bank = (sound_bank_handles[slot]->sounds[index].type >> 5) & 0x3F;
                }
                if (kind == SOUND_BORROWED || kind == SOUND_BORROWED_PART || kind == SOUND_LINKED || kind == SOUND_LINKED_PART) {
                    number = sound_bank_handles[slot]->sounds[index].bank;
                    if (kind == SOUND_BORROWED || kind == SOUND_BORROWED_PART)
                        source = sound_bank_find(sound_bank_handles[slot]->sounds[index].voices);
                    else
                        source = bank_by_vab(sound_bank_handles[slot]->sounds[index].voices);
                    if (source != 0) {
                        borrow_sound(slot, index, source, number, kind);
                    }
                } else {
                    sound_bank_handles[slot]->sounds[index].bank = sound_bank_handles[slot]->vab;
                }
                if ((sound_bank_handles[slot]->sounds[index].type & SOUND_KIND) != SOUND_SEQUENCE && !(sound_bank_handles[slot]->info & BANK_FIXED))
                    sound_bank_handles[slot]->sounds[index].access = sound_bank_handles[slot]->sounds[index].key_note;
            }
            sound_bank_handles[slot]->info |= BANK_FIXED;
        }
    }
    reverb_set(type, depth);
}

/* Silence everything and restart the sound system: music, effects, the open sequence and every bank. */
void sound_system_restart(void)
{
    int slot;
    short index;

    if (music_sound_table != 0)
        music_stop();
    for (slot = 0; slot < 16; slot++) {
        SoundBank *bank = sound_bank_handles[slot];

        if (bank != 0) {
            int count = SOUND_COUNT(bank);
            SoundDescriptor *sounds = bank->sounds;

            for (index = 0; index < count; index++) {
                switch (sounds[index].type & SOUND_KIND) {
                case SOUND_HELD:
                case SOUND_HELD_2:
                    if (sounds[index].voice != -1)
                        StopSound(sound_bank_handles[slot], index);
                    break;
                }
            }
        }
    }
    slot = 0;
    while (song_records[slot] != 0) {
        if (song_records[slot]->kind == MUSIC_SEQ) {
            SsSeqStop(song_records[slot]->access);
            SsSetMarkCallback(song_records[slot]->access, 0, 0);
            SsSeqClose(song_records[slot]->access);
        } else {
            for (index = 0; index < song_records[slot]->tracks; index++) {
                SsSepStop(song_records[slot]->access, index);
                SsSetMarkCallback(song_records[slot]->access, index, 0);
            }
            SsSepClose(song_records[slot]->access);
        }
        song_records[slot] = 0;
    }
    SsUtAllKeyOff(0);
    for (slot = 0; slot < 16; slot++) {
        if (sound_bank_handles[slot] != 0) {
            SsVabClose(sound_bank_handles[slot]->vab);
            sound_bank_handles[slot] = 0;
        }
    }
    SsEnd();
    SsStart();
}

/* Stops every effect of a loaded bank that still holds voices, then closes its VAB and frees its slot. */
void bank_close(SoundBank *bank)
{
    short sound;
    u_char count = bank->info;
    SoundDescriptor *sounds = bank->sounds;
    int kind;
    for (sound = 0; sound < count; sound++) {
        kind = sounds[sound].type & SOUND_KIND;
        if ((kind == SOUND_HELD || kind == SOUND_HELD_2) && sounds[sound].voice != -1)
            StopSound(bank, sound);
    }
    SsVabClose(bank->vab);
    sound_bank_handles[bank->vab] = 0;
}

/* Stops and closes an open music sequence and frees its slot. */
void seq_close(struct MusicSeq *sequence)
{
    short slot;
    short track;

    for (slot = 0; song_records[slot] != sequence && slot < 6; slot++)
        ;
    if (slot == 6)
        return;
    if (song_records[slot]->kind == MUSIC_SEQ) {
        SsSeqStop(song_records[slot]->access);
        SsSeqClose(song_records[slot]->access);
    } else {
        for (track = 0; track < song_records[slot]->tracks; track++) {
            SsSepStop(song_records[slot]->access, track);
            SsSetMarkCallback(song_records[slot]->access, track, 0);
        }
        SsSepClose(song_records[slot]->access);
    }
    for (; slot < 5; slot++)
        song_records[slot] = song_records[slot + 1];
    song_records[slot] = 0;
}

/* Called every tick: takes each fade of the list one step toward its target (note, pan, volume, a stop after a time) and
   frees the ones that arrive; then calls the function that waits for the VAB upload and, once the XA stream has come to its
   position (or stopped), the one that waits for that. */
void audio_command_tick(void)
{
    FadeEntry *node;
    SoundDescriptor *sounds;
    short left;
    short right;
    void (*callback)(int, int, int);
    short volume;

    node = fade_list;
    while (node != 0) {
        if (node->mode == FADE_SLOW) {
            node->countdown--;
            if (node->countdown != -1)
                break;
            if (node->mode == FADE_SLOW)
                node->countdown = node->reload;
        }
        sounds = node->bank->sounds;
        switch (node->command) {
        case FADE_NOTE: {
            int note;
            int fine;
            short voice;
            if (sounds[node->id].voice != -1) {
                note = sounds[node->id].key_note;
                fine = sounds[node->id].fine + node->step;
                if (note == node->target >> 8) {
                    if ((node->step < 0 && fine < (node->target & 0xFF)) || (node->step > 0 && (node->target & 0xFF) < fine))
                        fine = (u_char)node->target;
                } else {
                    if (fine > 127) {
                        note++;
                        fine = 0;
                    }
                    if (fine < 0) {
                        note--;
                        fine = (note != node->target >> 8) ? 127 : 0;
                    }
                }
                for (voice = 0; voice < sounds[node->id].voice; voice++)
                    SsUtChangePitch(voice_nth(sounds[node->id].voices, voice), sounds[node->id].bank, sounds[node->id].program,
                                    sounds[node->id].playing_note, 0, note, fine);
                sounds[node->id].key_note = note;
                sounds[node->id].fine = fine;
            } else {
                sounds[node->id].key_note = node->target >> 8;
                sounds[node->id].fine = node->target;
            }
            if (sounds[node->id].key_note == node->target >> 8 && sounds[node->id].fine == (node->target & 0xFF))
                node = fade_node_free(node);
            else
                node = node->next;
            break;
        }
        case FADE_STOP:
            StopSound(node->bank, node->id);
            node = fade_node_free(node);
            break;
        case FADE_SEQUENCE_PAN:
            sounds[node->id].pan += node->step;
            node->travelled += node->step;
            if (sounds[node->id].pan < 0)
                sounds[node->id].pan += 360;
            else if (sounds[node->id].pan > 360)
                sounds[node->id].pan -= 360;
            if ((node->step > 0 && node->travelled > 0) || (node->step < 0 && node->travelled < 0))
                sounds[node->id].pan = node->target;
            volume_pan_calculate(sounds[node->id].volume, sounds[node->id].pan, &left, &right, sounds[node->id].group);
            if (sounds[node->id].track == -1)
                SsSeqSetVol(sounds[node->id].access, left, right);
            else
                SsSepSetVol(sounds[node->id].access, sounds[node->id].track, left, right);
            if (sounds[node->id].pan == node->target)
                node = fade_node_free(node);
            else
                node = node->next;
            break;
        case FADE_PAN:
            if (sounds[node->id].voice != -1) {
                sounds[node->id].pan += node->step;
                node->travelled += node->step;
                if (sounds[node->id].pan < 0)
                    sounds[node->id].pan += 360;
                else if (sounds[node->id].pan > 360)
                    sounds[node->id].pan -= 360;
                if ((node->step > 0 && node->travelled > 0) || (node->step < 0 && node->travelled < 0))
                    sounds[node->id].pan = node->target;
                volume_pan_calculate(sounds[node->id].volume, sounds[node->id].pan, &left, &right, sounds[node->id].group);
                sound_voice_volumes_apply(&sounds[node->id], left, right);
            } else {
                sounds[node->id].pan = node->target;
            }
            if (sounds[node->id].pan == node->target)
                node = fade_node_free(node);
            else
                node = node->next;
            break;
        case FADE_VOLUME:
            if (sounds[node->id].voice != -1) {
                volume = sounds[node->id].volume + node->step;
                if ((node->step > 0 && volume > node->target) || (node->step < 0 && volume < node->target))
                    volume = node->target;
                volume_pan_calculate(volume, sounds[node->id].pan, &left, &right, sounds[node->id].group);
                sounds[node->id].volume = volume;
                sound_voice_volumes_apply(&sounds[node->id], left, right);
            } else {
                sounds[node->id].volume = node->target;
            }
            if (sounds[node->id].volume == node->target) {
                if (node->stop_when_done == 1)
                    StopSound(node->bank, node->id);
                node = fade_node_free(node);
            } else {
                node = node->next;
            }
            break;
        case FADE_MUSIC:
            if (music_sound_table != 0) {
                volume = sounds[node->id].volume + node->step;
                if ((node->step > 0 && volume > node->target) || (node->step < 0 && volume < node->target))
                    volume = node->target;
                sounds[node->id].volume = volume;
                music_volume_update();
            } else {
                sounds[node->id].volume = node->target;
            }
            if (sounds[node->id].volume == node->target) {
                if (node->stop_when_done == 1)
                    music_stop();
                node = fade_node_free(node);
            } else {
                node = node->next;
            }
            break;
        case FADE_CD:
            volume = cd_fade_volume + node->step;
            if ((node->step > 0 && volume > node->target) || (node->step < 0 && volume < node->target))
                volume = node->target;
            cd_fade_volume = volume;
            SsSetSerialVol(SS_SERIAL_A, volume, volume);
            if (volume == node->target)
                node = fade_node_free(node);
            else
                node = node->next;
            break;
        case FADE_UNUSED:
            node = node->next;
            break;
        }
    }
    if (vab_upload_result != -1 && vab_upload_poll() != 0 && vab_done_callback != 0) {
        vab_done_callback(vab_done_first, vab_done_second);
        vab_done_callback = 0;
    }
    if (sound_command_callback != 0) {
        int position;
        callback = (void (*)(int, int, int))sound_command_callback;
        /* with no stream position to wait for (-1), call back once the CD is idle */
        if (audio_cmd_callback_value == -1) {
            if (cd_busy_get() != 0) {
                if (audio_cmd_callback_value == -1)
                    return;
            } else {
                position = -1;
                sound_command_callback = 0;
                callback(audio_cmd_callback_value, position, audio_callback_argument);
                return;
            }
        }
        if (cd_busy_get() != 0) {
            position = xa_status_get();
            if (position < audio_cmd_callback_value)
                return;
            sound_command_callback = 0;
            callback(audio_cmd_callback_value, position, audio_callback_argument);
        } else {
            position = -1;
            sound_command_callback = 0;
            callback(audio_cmd_callback_value, position, audio_callback_argument);
        }
    }
}

/* Turns reverb off and clears its settings. */
void reverb_clear(void)
{
    reverb_enabled = 0;
    current_reverb_type = 0;
    current_reverb_depth = 0;
    SsUtReverbOff();
    SsUtSetReverbType(SS_REV_TYPE_OFF);
    SsUtSetReverbDepth(0, 0);
    SpuClearReverbWorkArea(current_reverb_type);
    sound_system_restart();
    xa_stream_stop();
    SsEnd();
    SsQuit();
}

/* The volume of sound group `group`. */
int group_volume_get(int group)
{
    return group_volumes[group];
}

/* Set the volume of one sound group and apply it to the music, the CD input and the effects now playing. */
void audio_volume_set(int group, short volume)
{
    SoundDescriptor *table;
    int slot;

    group_volumes[group] = volume;
    if (volume >= 128)
        group_volumes[group] = 127;
    table = (SoundDescriptor *)music_sound_table;
    if (table != 0 && group == table[music_sound_id].group)
        music_volume_update();
    if (group == 2) {
        short levels[2];
        short scaled = xa_volume * 60 / 100;

        if (scaled >= 128)
            scaled = 127;
        volume_pan_calculate(scaled, xa_pan, &levels[0], &levels[1], group);
        SsSetSerialVol(SS_SERIAL_A, levels[0], levels[1]);
    }
    for (slot = 0; slot < 16; slot++) {
        SoundBank *bank = sound_bank_handles[slot];

        if (bank != 0) {
            short count = SOUND_COUNT(bank);
            SoundDescriptor *sounds = bank->sounds;
            short index;

            for (index = 0; index < count; index++) {
                switch (sounds[index].type & SOUND_KIND) {
                case SOUND_HELD:
                case SOUND_HELD_2:
                    if (sounds[index].voice != -1)
                        SetSoundVol(sound_bank_handles[slot], index, sounds[index].volume, 0, 2);
                    break;
                }
            }
        }
    }
}

/* Starts a sound of a bank at the given volume and pan (-1: the sound's own, -2: as already set).  A group starts its
   first idle member.  Returns the sound's id, or -1 when it was not started. */
short PlaySoundVolPan(SoundBank *bank, short id, short volume, short pan)
{
    SoundDescriptor *sounds = bank->sounds;
    short result = id;
    short index;
    short left, right;

    if (id == -1)
        return -1;
    if (id > SOUND_COUNT(bank) - 1) {
        error_report("PlaySoundVolPan called with an invalid sound id!", "audio.c", "PlaySoundVolPan", 1352);
        return -1;
    }
    if (sound_bank_handles[bank->vab] == 0)
        return -1;
    if (sound_bank_handles[sounds[id].bank] == 0)
        return -1;
    if ((sounds[id].type & SOUND_KIND) == SOUND_GROUP) {
        for (index = 0; index < sounds[id].program; index++) {
            if (sounds[id + 1 + index].voice == -1)
                return PlaySoundVolPan(bank, id + 1 + index, volume, pan);
        }
        return -1;
    }
    if (volume != -2) {
        if (volume == -1)
            sounds[id].volume = sounds[id].default_volume;
        else
            sounds[id].volume = volume;
    }
    if (pan != -2) {
        if (pan == -1)
            sounds[id].pan = sounds[id].default_pan;
        else
            sounds[id].pan = pan;
    }
    if (reverb_on_pending != 0)
        reverb_on();
    switch (sounds[id].type & SOUND_KIND) {
    case SOUND_ONCE:
        volume_pan_calculate(sounds[id].volume, sounds[id].pan, &left, &right, sounds[id].group);
        if (left != 0 || right != 0) {
            EnterCriticalSection();
            SsVoKeyOn(sounds[id].bank << 8 | sounds[id].program, sounds[id].key_note << 8 | sounds[id].fine, left, right);
            ExitCriticalSection();
        }
        break;
    case SOUND_HELD:
        effects_paused = 0;
        if (sounds[id].voice != -1)
            return -1;
        volume_pan_calculate(sounds[id].volume, sounds[id].pan, &left, &right, sounds[id].group);
        EnterCriticalSection();
        sounds[id].voices = SsVoKeyOn(sounds[id].bank << 8 | sounds[id].program, sounds[id].key_note << 8 | sounds[id].fine, 1, 1);
        ExitCriticalSection();
        sounds[id].voice = 0;
        sounds[id].playing_note = sounds[id].key_note;
        for (index = 0; index < 24; index++) {
            if (sounds[id].voices >> index & 1)
                sounds[id].voice++;
        }
        if (sounds[id].voice == 0)
            sounds[id].voice = -1;
        sound_voice_volumes_apply(&sounds[id], left, right);
        break;
    case SOUND_SEQUENCE:
        volume_pan_calculate(sounds[id].volume, sounds[id].pan, &left, &right, sounds[id].group);
        if (left != 0 || right != 0) {
            if (sounds[id].track == -1) {
                SsSeqSetVol(sounds[id].access, left, right);
                SsSeqPlay(sounds[id].access, SSPLAY_PLAY, sounds[id].program);
            } else {
                SsSepSetVol(sounds[id].access, sounds[id].track, left, right);
                SsSepPlay(sounds[id].access, sounds[id].track, SSPLAY_PLAY, sounds[id].program);
            }
        } else {
            result = -1;
        }
        break;
    case SOUND_BORROWED:
    case SOUND_BORROWED_PART:
    case SOUND_LINKED:
    case SOUND_LINKED_PART:
        result = -1;
        break;
    }
    return result;
}

/* Start XA line `line` at the given volume and pan; 0 when the line is not accepted. */
int xa_play_line(XaTable *table, short line, short volume, short pan, short repeat, int options)
{
    int sector;
    short group;
    int scaled;
    short levels[2];

    group = line / 15;
    if (group != 0)
        sector = table->start + table->group[group].offset;
    else
        sector = table->start;
    if (audio_enabled != 0 && cd_queue_empty(sector, line, options)) {
        xa_volume = volume;
        xa_pan = pan;
        scaled = volume * 60 / 100;
        if (scaled >= 128)
            scaled = 127;
        volume_pan_calculate(scaled, pan, &levels[0], &levels[1], 2);
        if (levels[0] != 0 || levels[1] != 0) {
            short line_in_group;

            SsSetSerialVol(SS_SERIAL_A, levels[0], levels[1]);
            xa_stream_init();
            group = line / 15;
            line_in_group = line - group * 15;
            if (group != 0)
                xa_enqueue(table->start + table->group[group].offset, line_in_group, xa_repeat, options);
            else
                xa_enqueue(table->start, line_in_group, xa_repeat, options);
            xa_repeat = repeat;
            if (reverb_on_pending != 0)
                reverb_on();
        }
        return 1;
    }
    return 0;
}

/* Plays line `line` of an XA table; `callback` is called when it is over. */
int xa_table_line_play(int *table, short line, short volume, short pan, short repeat, int options, int callback)
{
    if (xa_play_line((XaTable *)table, line, volume, pan, repeat, options) != 0) {
        sound_command_callback = callback;
        audio_cmd_callback_value = -1;
        return 1;
    }
    return 0;
}

/* Starts line `id` of the loaded XA table `name`; 0 when no such table is loaded or the line does not start. */
int xa_play(int name, short id, short volume, short pan, short repeat, int options)
{
    XaTable *table = xa_header_slot_get(name);
    int result;

    if (table != 0)
        result = xa_play_line(table, id, volume, pan, repeat, options);
    else
        result = 0;
    return result;
}

/* Plays line `id` of the XA table named `name`; `callback` is called when it is over. */
int xa_table_line_play_by_name(int name, short id, short volume, short pan, short repeat, int options, int callback)
{
    if (xa_play(name, id, volume, pan, repeat, options)) {
        sound_command_callback = callback;
        audio_cmd_callback_value = -1;
        return 1;
    }
    return 0;
}

/* Plays a sound of the bank named `bank`; -1 when the bank is not loaded or the sound cannot play. */
int sound_play(int bank, short sound, short volume, short pan)
{
    SoundBank *handle;
    int result;

    handle = sound_bank_find(bank);
    if (handle != 0) {
        result = (short)PlaySoundVolPan(handle, sound, volume, pan);
    } else {
        result = -1;
    }
    return result;
}

/* Starts sound `id` of `bank` as the music, at volume `volume` and pan `pan` (-1: the sound's own, -2: as it is). */
void music_play(SoundBank *bank, short id, short volume, short pan)
{
    SoundDescriptor *sounds;
    SoundDescriptor *entry;
    int index;
    if (music_sound_table)
        music_stop();
    sounds = bank->sounds;
    if (volume != -2) {
        if (volume == -1)
            sounds[id].volume = sounds[id].default_volume;
        else
            sounds[id].volume = volume;
    }
    if (pan != -2) {
        if (pan == -1)
            sounds[id].pan = sounds[id].default_pan;
        else
            sounds[id].pan = pan;
    }
    seq_mark_reset();
    index = id;
    entry = (SoundDescriptor *)(index * sizeof(SoundDescriptor) + (int)sounds);
    mark_sound_volume_pan_set(entry->volume, entry->pan);
    music_sound_table = (int)sounds;
    music_bank = bank;
    music_sound_id = id;
    music_paused = 0;
    stopped_part_count = 0;
    if ((short)PlaySoundVolPan(bank, index, entry->volume, entry->pan) == -1)
        music_paused = 1;
}

/* Starts sound `id` of the bank named `bank` as the music, when the bank is loaded. */
void bank_music_play(int bank, short id, short volume, short pan)
{
    SoundBank *handle = sound_bank_find(bank);
    if (handle)
        music_play(handle, id, volume, pan);
}

/* Pauses or resumes the playing music while the game is stopped: stopping pauses every part of the music that is still
   playing and remembers which; resuming replays those parts, or restarts the music if none were paused. */
void music_pause_resume(int stopped)
{
    SoundDescriptor *sound;
    int slot;
    int index;

    if (music_sound_table == 0)
        return;
    sound = (SoundDescriptor *)(music_sound_id * sizeof(SoundDescriptor) + music_sound_table);
    if (sound->track == -1)
        return;
    if (music_paused == stopped)
        return;
    if (stopped != 0) {
        stopped_part_count = 0;
        slot = seq_slot_find(sound->access);
        for (index = 0; index < song_records[slot]->tracks; index++) {
            if (SsIsEos(((SoundDescriptor *)(music_sound_id * sizeof(SoundDescriptor) + music_sound_table))->access, index) != 0) {
                music_paused = 1;
                stopped_part_list[stopped_part_count] = index;
                stopped_part_count++;
                SsSepPause(((SoundDescriptor *)(music_sound_id * sizeof(SoundDescriptor) + music_sound_table))->access, index);
            }
        }
    } else {
        music_paused = 0;
        if (stopped_part_count != 0) {
            EnterCriticalSection();
            for (index = 0; index < stopped_part_count; index++)
                SsSepReplay(((SoundDescriptor *)(music_sound_id * sizeof(SoundDescriptor) + music_sound_table))->access, stopped_part_list[index]);
            stopped_part_count = 0;
            ExitCriticalSection();
        } else if (PlaySoundVolPan(music_bank, music_sound_id, sound->volume, sound->pan) == -1) {
            music_paused = 1;
        }
    }
}

/* Stops every part of the playing music. */
void music_stop(void)
{
    int slot, track;
    SoundDescriptor *sound;

    if (music_sound_table == 0)
        return;
    sound = (SoundDescriptor *)(music_sound_id * sizeof(SoundDescriptor) + music_sound_table);
    if (sound->track == -1)
        return;
    slot = seq_slot_find(sound->access);
    for (track = 0; track < song_records[slot]->tracks; track++) {
        SsSepStop(((SoundDescriptor *)(music_sound_id * sizeof(SoundDescriptor) + music_sound_table))->access, (short)track);
    }
    music_sound_table = 0;
}

/* Applies the music's volume and pan again (after a volume change), pausing it while it is silent. */
void music_volume_update(void)
{
    short left, right;
    int slot, track;
    SoundDescriptor *sound;
    if (music_sound_table == 0)
        return;
    sound = (SoundDescriptor *)(music_sound_id * sizeof(SoundDescriptor) + music_sound_table);
    mark_sound_volume_pan_set(sound->volume, sound->pan);
    sound = (SoundDescriptor *)(music_sound_id * sizeof(SoundDescriptor) + music_sound_table);
    volume_pan_calculate(sound->volume, sound->pan, &left, &right, sound->group);
    sound = (SoundDescriptor *)(music_sound_id * sizeof(SoundDescriptor) + music_sound_table);
    slot = seq_slot_find(sound->access);
    if (slot != -1) {
        for (track = 0; track < song_records[slot]->tracks; track++) {
            sound = (SoundDescriptor *)(music_sound_id * sizeof(SoundDescriptor) + music_sound_table);
            SsSepSetVol(sound->access, (short)track, left, right);
        }
    }
    if (left != 0 || right != 0)
        music_pause_resume(0);
    else
        music_pause_resume(1);
}

/* Takes the music, sound `id` of `bank`, to `volume` over `duration` ticks, at once when that is 0.  Volume -1 stands
   for the sound's own volume, -3 for fading out and then stopping the music; mode 3 retimes a fade already running. */
void music_volume_set(SoundBank *bank, short id, short volume, short duration, short mode)
{
    SoundDescriptor *sounds;
    FadeEntry *node;
    short change;
    short stop;
    short remaining;

    if (id == -1 || bank == 0)
        return;
    sounds = bank->sounds;
    if (volume == -1)
        volume = sounds[id].default_volume;
    stop = volume == -3;
    if (stop)
        volume = 0;
    if (music_sound_table == 0) {
        sounds[id].volume = volume;
        return;
    }
    if (duration == 0) {
        node = fade_node_find(FADE_MUSIC, bank, id);
        if (node != 0)
            fade_node_free(node);
        sounds[id].volume = volume;
        music_volume_update();
        if (stop)
            music_stop();
        return;
    }
    change = volume - sounds[id].volume;
    if (change == 0)
        return;
    node = fade_node_find(FADE_MUSIC, bank, id);
    if (mode == 3 && node != 0) {
        remaining = volume - node->target;
        if (remaining == 0) {
            sounds[id].volume = volume;
            music_volume_update();
            if (stop)
                music_stop();
            fade_node_free(node);
            return;
        }
        duration = abs(change * duration / remaining);
        if (duration <= 0)
            duration = 1;
    }
    if (node == 0)
        node = fade_node_get(FADE_MUSIC, bank, id);
    if (duration > abs(change)) {
        node->reload = abs(duration / change);
        node->mode = FADE_SLOW;
        node->countdown = node->reload;
        if (volume < sounds[id].volume)
            node->step = -1;
        else
            node->step = 1;
    } else {
        node->step = change / duration;
        node->mode = FADE_EACH_TICK;
    }
    node->target = volume;
    if (stop)
        node->stop_when_done = 1;
    else
        node->stop_when_done = 0;
}

/* Sets the volume of one sound of a bank, at once or fading over `duration` ticks; a group entry sets every member that
   is not playing.  Volume -1 stands for the sound's own volume, -3 for fading out and then stopping the sound; mode 3
   retimes a fade already running. */
void SetSoundVol(SoundBank *bank, short id, short volume, short duration, short mode)
{
    SoundDescriptor *sounds;
    FadeEntry *node = 0;	/* the fade of this sound, when there is one */
    short index;
    short change;
    short remaining;
    short stop;
    short scale;
    short left, right;
    int new_volume, old_volume;

    if (id == -1)
        return;
    if (id > SOUND_COUNT(bank) - 1) {
        error_report("SetSoundVol called with an invalid sound id!", "audio.c", "SetSoundVol", 1892);
        return;
    }
    sounds = bank->sounds;
    if (volume == -1)
        volume = sounds[id].default_volume;
    stop = volume == -3;
    if (stop)
        volume = 0;
    if ((sounds[id].type & SOUND_KIND) == SOUND_GROUP) {
        for (index = 0; index < sounds[id].program; index++) {
            if (sounds[id + 1 + index].voice == -1)
                SetSoundVol(bank, id + 1 + index, volume, 0, 2);
        }
    } else {
        switch (sounds[id].type & SOUND_KIND) {
        case SOUND_HELD:
            effects_paused = 0;
            if (sounds[id].voice == -1) {
                sounds[id].volume = volume;
                break;
            }
            if (duration == 0) {
                node = fade_node_find(FADE_VOLUME, bank, id);
                if (node != 0)
                    fade_node_free(node);
                sounds[id].volume = volume;
                volume_pan_calculate(sounds[id].volume, sounds[id].pan, &left, &right, sounds[id].group);
                sound_voice_volumes_apply(&sounds[id], left, right);
                if (stop)
                    StopSound(bank, id);
                break;
            }
            change = volume - sounds[id].volume;
            if (change == 0)
                break;
            node = fade_node_find(FADE_VOLUME, bank, id);
            if (mode == 3 && node != 0) {
                remaining = volume - node->target;
                if (remaining == 0) {
                    sounds[id].volume = volume;
                    volume_pan_calculate(sounds[id].volume, sounds[id].pan, &left, &right, sounds[id].group);
                    sound_voice_volumes_apply(&sounds[id], left, right);
                    fade_node_free(node);
                    if (stop)
                        StopSound(bank, id);
                    break;
                }
                duration = abs(change * duration / remaining);
                if (duration <= 0)
                    duration = 1;
            }
            if (node == 0)
                node = fade_node_get(FADE_VOLUME, bank, id);
            if (duration > abs(change)) {
                node->reload = abs(duration / change);
                node->mode = FADE_SLOW;
                node->countdown = node->reload;
                if (volume < sounds[id].volume)
                    node->step = -1;
                else
                    node->step = 1;
            } else {
                node->step = change / duration;
                node->mode = FADE_EACH_TICK;
            }
            node->target = volume;
            if (stop)
                node->stop_when_done = 1;
            else
                node->stop_when_done = 0;
            break;
        case SOUND_ONCE:
            sounds[id].volume = volume;
            break;
        case SOUND_SEQUENCE:
            scale = group_volumes[sounds[id].group];
            new_volume = volume * scale / 127;
            old_volume = sounds[id].volume * scale / 127;
            if (new_volume == old_volume)
                break;
            if (sounds[id].track == -1)
                SsSeqSetCrescendo(sounds[id].access, new_volume - old_volume, duration);
            else
                SsSepSetCrescendo(sounds[id].access, sounds[id].track, new_volume - old_volume, duration);
            sounds[id].volume = volume;
            if (stop) {
                node = fade_node_get(FADE_STOP, bank, id);
                node->mode = FADE_SLOW;
                node->countdown = duration;
            }
            break;
        }
    }
}

/* SetSoundVol for a sound of the bank named `bank`. */
void sound_volume_set(bank, sound, volume, duration, mode)
int bank, sound, volume, duration;
short mode;
{
	SoundBank *handle;

	handle = sound_bank_find(bank);
	if (handle == 0)
		return;
	SetSoundVol(handle, sound, volume, duration, mode);
}

/* A sound's volume: its own when `mode` is -1, the one it is set to when it is -2; a group answers with the own volume of
   its first sound.  -1 for no sound, 0 for a bad id (reported) or mode. */
int GetSoundVol(SoundBank *bank, short id, short mode)
{
    char message[64];

    if (id == -1)
        return -1;
    if (SOUND_COUNT(bank) - 1 < id) {
        sprintf(message, "GetSoundVol bad id -->%d", id);
        error_report(message, "audio.c", "GetSoundVol", 2111);
        return 0;
    }
    if ((bank->sounds[id].type & SOUND_KIND) == SOUND_GROUP) {
        id++;
        mode = -1;
    }
    if (mode != -2) {
        if (mode != -1)
            return 0;
        return bank->sounds[id].default_volume;
    }
    return bank->sounds[id].volume;
}

/* The volume of a sound of the bank named `bank` (GetSoundVol), 0 when it is not loaded. */
short sound_volume_get(int bank, short sound, short mode)
{
    int value = (int)sound_bank_find(bank);
    if (!value)
        return 0;
    value = GetSoundVol((SoundBank *)value, sound, mode);
    return (short)value;
}

/* Silences the held effects of every bank while the game is paused: with the three group volumes at 0, each playing effect's
   volume is set again; resuming sets them with the volumes back. */
void sound_effects_pause(int paused)
{
    short saved[3];
    int index;
    int sound_number;
    SoundDescriptor *sound;

    if (paused == effects_paused)
        return;
    if (paused) {
        for (index = 0; index < 3; index++) {
            saved[index] = group_volumes[index];
            group_volumes[index] = 0;
        }
    }
    for (index = 0; index < 16; index++) {
        SoundBank *bank = sound_bank_handles[index];

        if (bank != 0) {
            int count = SOUND_COUNT(bank);
            SoundDescriptor *sounds = bank->sounds;

            for (sound_number = 0; sound_number < count; sound_number++) {
                sound = &sounds[sound_number];
                if ((sound->type & SOUND_KIND) == SOUND_HELD || (sound->type & SOUND_KIND) == SOUND_HELD_2) {
                    if (sound->voice != -1)
                        SetSoundVol(sound_bank_handles[index], sound_number, sound->volume, 0, 2);
                }
            }
        }
    }
    if (paused) {
        for (index = 0; index < 3; index++)
            group_volumes[index] = saved[index];
    }
    effects_paused = paused;
}

/* Takes a sound's pan to `pan` (-1: its own): at once when `duration` is 0 or it is not playing, else as a fade
   turning in `direction`.  A group passes the request to its members that are not playing. */
void SetSoundPan(SoundBank *bank, short id, short pan, short direction, short duration)
{
    SoundDescriptor *sounds;
    FadeEntry *node;
    short index;
    short change;
    short voice;
    short left, right, left_out, right_out;

    if (id == -1)
        return;
    if (id > SOUND_COUNT(bank) - 1) {
        error_report("SetSoundPan called with an invalid sound id!", "audio.c", "SetSoundPan", 2211);
        return;
    }
    sounds = bank->sounds;
    if (pan == -1)
        pan = sounds[id].default_pan;
    if ((sounds[id].type & SOUND_KIND) == SOUND_GROUP) {
        for (index = 0; index < sounds[id].program; index++) {
            if (sounds[id + 1 + index].voice == -1)
                SetSoundPan(bank, id + 1 + index, pan, 1, 0);
        }
    } else {
        switch (sounds[id].type & SOUND_KIND) {
        case SOUND_HELD:
            if (sounds[id].voice == -1) {
                sounds[id].pan = pan;
                break;
            }
            if (duration == 0) {
                sounds[id].pan = pan;
                volume_pan_calculate(sounds[id].volume, pan, &left, &right, sounds[id].group);
                for (index = 0; index < sounds[id].voice; index++) {
                    voice = voice_nth(sounds[id].voices, index);
                    voice_volume_calculate((VabHdr *)sound_bank_handles[sounds[id].bank], sounds[id].program, index, left, right, &left_out, &right_out);
                    SsUtSetDetVVol(voice, left_out, right_out);
                }
                break;
            }
            change = pan_delta(direction, sounds[id].pan, pan);
            if (change == 0)
                break;
            node = fade_node_get(FADE_PAN, bank, id);
            if (duration > abs(change)) {
                node->step = direction;
                node->reload = abs(duration / change);
                node->mode = FADE_SLOW;
                node->countdown = node->reload;
            } else {
                node->step = change / duration;
                node->mode = FADE_EACH_TICK;
            }
            node->target = pan;
            node->travelled = -change;
            break;
        case SOUND_ONCE:
            sounds[id].pan = pan;
            break;
        case SOUND_SEQUENCE:
            if (pan == sounds[id].pan)
                break;
            change = pan_delta(direction, sounds[id].pan, pan);
            node = fade_node_get(FADE_SEQUENCE_PAN, bank, id);
            if (duration > abs(change)) {
                node->step = direction;
                node->reload = abs(duration / change);
                node->mode = FADE_SLOW;
                node->countdown = node->reload;
            } else {
                node->step = change / duration;
                node->mode = FADE_EACH_TICK;
            }
            node->target = pan;
            node->travelled = -change;
            break;
        }
    }
}

/* SetSoundPan for a sound of the bank named `bank`. */
void sound_pan_set(bank, sound, pan, direction, duration)
int bank, sound, pan, direction;
short duration;
{
	SoundBank *handle;

	handle = sound_bank_find(bank);
	if (handle == 0)
		return;
	SetSoundPan(handle, sound, pan, direction, duration);
}

/* Takes a sound's note to `note` (-1: its own): at once when `duration` is 0 or it is not playing, else as a fade
   in 127ths of a note; mode 3 retimes a fade already running.  A group passes the request to its members. */
void SetSoundNote(SoundBank *bank, short id, short note, short duration, short mode)
{
    SoundDescriptor *sounds;
    FadeEntry *node;
    short steps = duration;
    int remaining;
    int index;
    int change;
    char unused[32];    /* nothing uses it */

    if (id == -1)
        return;
    if (id > SOUND_COUNT(bank) - 1) {
        error_report("SetSoundNote called with an invalid sound id!", "audio.c", "SetSoundNote", 2384);
        return;
    }
    sounds = bank->sounds;
    if ((sounds[id].type & SOUND_KIND) == SOUND_GROUP) {
        for (index = 0; index < sounds[id].program; index++) {
            if (sounds[id + 1 + index].voice == -1)
                SetSoundNote(bank, id + 1 + index, note, 0, 2);
        }
        return;
    }
    if (note == -1)
        note = sounds[id].access;    /* a voice sound keeps its own note in this byte */
    if (note >= 128)
        note = 127;
    switch (sounds[id].type & SOUND_KIND) {
    case SOUND_ONCE:
        sounds[id].key_note = note;
        break;
    case SOUND_HELD:
        if (sounds[id].voice == -1) {
            sounds[id].key_note = note;
            break;
        }
        node = fade_node_find(FADE_NOTE, bank, id);
        if (duration == 0) {
            if (node != 0)
                fade_node_free(node);
            sounds[id].key_note = note;
            for (index = 0; index < sounds[id].voice; index++)
                SsUtChangePitch(voice_nth(sounds[id].voices, index), sounds[id].bank, sounds[id].program, sounds[id].playing_note, 0, sounds[id].key_note, sounds[id].fine);
            break;
        }
        change = note * 127 - (sounds[id].key_note * 127 + sounds[id].fine);
        if (change == 0) {
            if (node != 0)
                fade_node_free(node);
            break;
        }
        if (mode == 3 && node != 0) {
            remaining = note * 127 - ((node->target >> 8) * 127 + (node->target & 0xFF));
            if (remaining == 0) {
                steps = 1;
            } else {
                steps = abs(change * duration / remaining);
                if (steps <= 0)
                    steps = 1;
            }
        }
        if (node == 0)
            node = fade_node_get(FADE_NOTE, bank, id);
        if (steps > abs(change)) {
            node->reload = abs(steps / change);
            node->mode = FADE_SLOW;
            node->countdown = node->reload;
            if (note < sounds[id].key_note)
                node->step = -1;
            else
                node->step = 1;
        } else {
            node->step = change / steps;
            node->mode = FADE_EACH_TICK;
        }
        node->target = (note << 8) | sounds[id].fine;
        break;
    /* a sequence has no note to set */
    case SOUND_SEQUENCE:
        break;
    }
}

/* SetSoundNote for a sound of the bank named `bank`. */
void sound_note_set(int bank, short sound, short note, short duration, short mode)
{
	SoundBank *handle;

	handle = sound_bank_find(bank);
	if (handle == 0)
		return;
	SetSoundNote(handle, sound, note, duration, mode);
}

/* A sound's note: its own when `mode` is -1, the one it is set to when it is -2; a group answers with the own note of its
   first sound.  -1 for no sound, 0 for a bad id (reported) or mode. */
int GetSoundNote(SoundBank *bank, short id, short mode)
{
    if (id == -1)
        return -1;
    if (SOUND_COUNT(bank) - 1 < id) {
        error_report("GetSoundNote called with an invalid sound id!", "audio.c", "GetSoundNote", 2508);
        return 0;
    }
    if ((bank->sounds[id].type & SOUND_KIND) == SOUND_GROUP) {
        id++;
        mode = -1;
    }
    if (mode != -2) {
        if (mode != -1)
            return 0;
        return bank->sounds[id].access;    /* a voice sound keeps its own note in this byte */
    }
    return bank->sounds[id].key_note;
}

/* The note of a sound of the bank named `bank` (GetSoundNote), 0 when it is not loaded. */
short sound_note_get(int bank, short sound, short mode)
{
    SoundBank *handle;
    int result;

    handle = sound_bank_find(bank);
    if (handle != 0) {
        result = (short)GetSoundNote(handle, sound, mode);
    } else {
        result = 0;
    }
    return result;
}

/* Stops sound `id` of the bank: keys a voice effect off and settles its fades, or stops its sequence. */
void StopSound(SoundBank *bank, short id)
{
    SoundDescriptor *sounds;

    if (id == -1)
        return;
    if (SOUND_COUNT(bank) - 1 < id) {
        error_report("StopSound called with an invalid sound id!", "audio.c", "StopSound", 2614);
        return;
    }
    sounds = bank->sounds;
    switch (sounds[id].type & SOUND_KIND) {
    case SOUND_ONCE:     /* nothing playing to stop */
        break;
    case SOUND_HELD:
        if (sounds[id].voice != -1) {
            SsVoKeyOff(sounds[id].bank << 8 | sounds[id].program, sounds[id].playing_note << 8 | sounds[id].fine);
            sounds[id].voice = -1;
            fade_commit(bank, id);
        }
        break;
    case SOUND_SEQUENCE:
        if (sounds[id].track == -1)
            SsSeqStop(sounds[id].access);
        else
            SsSepStop(sounds[id].access, sounds[id].track);
        break;
    }
}

/* Stops a sound of the bank named `bank`. */
void sound_stop(int bank, int sound)
{
    SoundBank *handle;

    handle = sound_bank_find(bank);
    if (handle != 0)
        StopSound(handle, sound);
}

/* Turns reverb on at its set depth. */
void reverb_on(void)
{
    int depth = current_reverb_depth;
    int on = 1;

    reverb_enabled = on;
    reverb_on_pending = 0;
    SsUtSetReverbDepth(depth, depth);
}

/* Turns reverb off. */
void reverb_off(void)
{
    int depth;

    reverb_enabled = 0;
    reverb_on_pending = 0;
    depth = 0;
    SsUtSetReverbDepth(depth, 0);
}

/* Switches to SPU reverb type `type` at the given depth and turns reverb on; type -1 turns it off. */
void reverb_set(short type, short depth)
{
    if (type != -1) {
        if (type != current_reverb_type) {
            SsUtReverbOff();
            SsUtSetReverbDepth(0, 0);
            SsUtSetReverbType(type);
            SpuClearReverbWorkArea(type);
            reverb_on_pending = 1;
            SsUtReverbOn();
            current_reverb_type = type;
        }
        current_reverb_depth = depth;
        if (reverb_on_pending == 0)
            reverb_on();
    } else {
        reverb_off();
    }
}

/* The loaded bank with this name, or 0. */
SoundBank *sound_bank_find(int id)
{
    int slot;

    for (slot = 0; slot < 16; slot++)
        if (sound_bank_handles[slot] && sound_bank_handles[slot]->form == id)
            return sound_bank_handles[slot];
    return 0;
}

/* The loaded bank with VAB id `vab`, or 0. */
SoundBank *bank_by_vab(int vab)
{
    int count = 0;
    SoundBank **slot = sound_bank_handles;
    SoundBank *bank;
    while (count < 16) {
        bank = *slot;
        if (bank && bank->vab == vab)
            return bank;
        count++;
        slot++;
    }
    return 0;
}

/* The first free bank slot, or -1. */
int bank_slot_first_free(void)
{
    int slot;

    for (slot = 0; slot < 16; slot++) {
        if (sound_bank_handles[slot] == 0)
            return slot;
    }
    return -1;
}

/* The open music sequence named `name`, or 0. */
struct MusicSeq *seq_find_named(int name)
{
    struct MusicSeq **handle;

    for (handle = song_records; *handle != 0; handle++) {
        if ((*handle)->name == name)
            return *handle;
    }
    return 0;
}

/* The first free music sequence slot, or -1. */
int sequence_slot_allocate(void)
{
    int slot = 0;
    struct MusicSeq **handle = song_records;
    for (; slot < 6; slot++, handle++)
        if (*handle == 0)
            return slot;
    return -1;
}

/* The music sequence slot holding access number `id`, or -1. */
int seq_slot_find(int id)
{
    int slot = 0;

    id = (short)id;
    for (; slot < 6; slot++) {
        if (song_records[slot]->access == id)
            return slot;
    }
    return -1;
}

/* The first free XA header slot, or -1. */
int xa_header_slot_allocate(void)
{
    int index = 0;
    XaTable **slot = xa_file_head_list;
    for (; index < 6; index++, slot++)
        if (*slot == 0)
            return index;
    return -1;
}

/* The registered XA header with this id, or 0. */
XaTable *xa_header_slot_get(int id)
{
    int slot;

    for (slot = 0; slot < 6; slot++) {
        if (xa_file_head_list[slot]->id == id)
            return xa_file_head_list[slot];
    }
    return 0;
}

/* Re-applies the left and right volume to every voice a playing sound holds. */
void sound_voice_volumes_apply(SoundDescriptor *sound, short left, short right)
{
    short voice_index;
    short volume[2];
    short voice;

    for (voice_index = 0; voice_index < sound->voice; voice_index++) {
        voice = voice_nth(sound->voices, voice_index);
        voice_volume_calculate((VabHdr *)sound_bank_handles[sound->bank], sound->program, (short)(sound->note + voice_index), left, right,
                       &volume[0], &volume[1]);
        SsUtSetDetVVol(voice, volume[0], volume[1]);
    }
}

/* Works out the left and right levels of one voice from the volumes and pans of its VAB, program and tone and the
   left and right volumes asked for. */
void voice_volume_calculate(VabHdr *bank, short program, short note, short left, short right, short *out_left, short *out_right)
{
    ProgAtr *programs;
    VagAtr *tones;
    u_long left_level, right_level, volume;
    short level, balance;

    /* the louder side sets the level; the balance runs from 0 to 127 with 64 in the middle */
    if (right < left) {
        level = left;
        if (left == 0)
            left = 1;
        balance = right * 64 / left;
    } else {
        level = right;
        if (right == 0)
            right = 1;
        balance = 127 - left * 63 / right;
    }
    programs = (ProgAtr *)(bank + 1);
    tones = (VagAtr *)(programs + 128) + programs[program].reserved1 * 16;
    volume = bank->mvol * 43;
    volume = volume * programs[program].mvol / 127;
    volume = volume * tones[note].vol / 127;
    volume = volume * level / 127;
    if (bank->pan <= 64) {
        left_level = volume;
        right_level = volume * bank->pan >> 6;
    } else {
        right_level = volume;
        left_level = volume * (127 - bank->pan) >> 6;
    }
    if (programs[program].mpan <= 64)
        right_level = right_level * programs[program].mpan >> 6;
    else
        left_level = left_level * (127 - programs[program].mpan) >> 6;
    if (tones[note].pan <= 64)
        right_level = right_level * tones[note].pan >> 6;
    else
        left_level = left_level * (127 - tones[note].pan) >> 6;
    if (balance <= 64)
        right_level = right_level * balance >> 6;
    else
        left_level = left_level * (127 - balance) >> 6;
    *out_left = left_level;
    *out_right = right_level;
}

/* The number of the `index`-th voice of a voice mask, or -1. */
int voice_nth(int mask, short index)
{
    int count = -1;
    int voice;

    for (voice = 0; voice < 24; voice++) {
        if ((mask >> voice) & 1) {
            count++;
            if (count == index)
                return (short)voice;
        }
    }
    return -1;
}

/* Splits a volume and a pan angle (degrees, 180 behind the listener) into left and right levels; a source behind
   the listener is quieter. */
void volume_pan_calculate(short volume, short pan, short *left, short *right, short group)
{
	short scaled;
	short angle;
	short position;
	int behind;

	scaled = volume * group_volumes[group] / 127;
	if (scaled == 0) {
		*right = 0;
		*left = 0;
		return;
	}
	angle = pan;
	behind = 0;
	if (pan > 90 && pan < 270) {
		behind = 90 - abs(pan - 180);
		pan = 180 - pan;
		if (pan < 0)
			angle = pan + 360;
		else
			angle = pan;
	}
	if (angle > 90)
		angle -= 360;
	position = (angle + 91) * 127 / 180;
	if (current_audio_mode == 0) {
		if (behind != 0)
			*left = *right = scaled * 95 / 100;
		else
			*left = *right = scaled;
	} else {
		if (position == 64) {
			*left = scaled;
			*right = scaled;
		} else if (position < 64) {
			*left = scaled;
			*right = scaled * position / 64;
		} else {
			*left = scaled * (127 - position) / 64;
			*right = scaled;
		}
		if (behind != 0) {
			*left = *left - *left / 4 * behind / 90;
			*right = *right - *right / 4 * behind / 90;
		}
	}
	if (*left == 0)
		*left = 1;
	if (*right == 0)
		*right = 1;
}

/* Degrees to turn the pan from `from` to `to`: downwards round the circle when rate is negative, upwards otherwise. */
short pan_delta(short rate, short from, short to)
{
    short delta;

    if (rate < 0) {
        /* downwards, worked in int: when the end is past the start, the start is taken one turn on */
        int end = to;
        int start = from;

        if (end > start) {
            int turned_start = start + 360;

            delta = end - turned_start;
        } else {
            delta = end - start;
        }
    } else if (to < from) {
        to += 360;
        delta = to - from;
    } else {
        delta = to - from;
    }
    return delta;
}

/* The fade of this kind for sound `id` of `bank`; a new one is appended to the list when there is none (0 when all eight are
   taken). */
FadeEntry *fade_node_get(short command, SoundBank *bank, short id)
{
    FadeEntry *node;

    if (fade_list == 0) {
        fade_list = vab_fade_table;
        vab_fade_table[0].next = 0;
        vab_fade_table[0].command = command;
        vab_fade_table[0].id = id;
        vab_fade_table[0].bank = bank;
        return vab_fade_table;
    }
    node = fade_list;
    if (node->id == id && node->command == command && node->bank == bank)
        return node;
    while (node->next != 0) {
        node = node->next;
        if (node != 0 && node->id == id && node->command == command && node->bank == bank)
            return node;
    }
    node->next = fade_node_allocate();
    if (node->next != 0) {
        node->next->next = 0;
        node->next->command = command;
        node->next->id = id;
        node->next->bank = bank;
    }
    return node->next;
}

/* The fade of this kind that is running for sound `id` of `bank`, or 0. */
FadeEntry *fade_node_find(short command, SoundBank *bank, short id)
{
    FadeEntry *head, *node;

    head = fade_list;
    if (head == 0)
        return 0;
    node = head;
    if (node->id == id && node->command == command && node->bank == bank)
        return node;
    while (node->next != 0) {
        node = node->next;
        if (node != 0 && node->id == id && node->command == command && node->bank == bank)
            return node;
    }
    return 0;
}

/* A free fade entry, or 0. */
FadeEntry *fade_node_allocate(void)
{
    short index;

    for (index = 0; index < 8; index++) {
        if (vab_fade_table[index].id == -1)
            return &vab_fade_table[index];
    }
    return 0;
}

/* Takes `node` off the fade list, marks it free and returns what followed it. */
FadeEntry *fade_node_free(FadeEntry *node)
{
    FadeEntry *head = fade_list;
    FadeEntry *previous;
    FadeEntry *next;
    FadeEntry *link;

    if (head == node) {
        next = node->next;
        node->id = -1;
        fade_list = next;
        return next;
    }
    previous = head;
    for (link = previous->next; link != node; link = previous->next)
        previous = link;
    previous->next = node->next;
    node->id = -1;
    return previous->next;
}

/* Applies at once, and ends, the volume, pan and pitch fades running on sound `id` of `bank`. */
void fade_commit(SoundBank *bank, short id)
{
    SoundDescriptor *entry = (SoundDescriptor *)(id * sizeof(SoundDescriptor) + (int)bank->sounds);
    FadeEntry *found;
    if ((entry->type & SOUND_KIND) == SOUND_HELD) {
        found = fade_node_find(FADE_VOLUME, bank, id);
        if (found != 0) {
            entry->volume = found->target;
            fade_node_free(found);
        }
        found = fade_node_find(FADE_PAN, bank, id);
        if (found != 0) {
            entry->pan = found->target;
            fade_node_free(found);
        }
        found = fade_node_find(FADE_NOTE, bank, id);
        if (found != 0) {
            entry->key_note = (u_short)found->target >> 8;
            entry->fine = found->target;
            fade_node_free(found);
        }
    }
}

/* Starts the sound system with sound on. */
void audio_init_enabled(void) { audio_init(1); }
