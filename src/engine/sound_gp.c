/* sound_gp.c: the music's sequence marks (what a mark replays), the music's variables, and the
   rules that mute voices. */
#include <libsnd.h>	/* SsSepPlay, SsSepStop, SsSepSetVol, SsChannelMute */
#include "engine.h"	/* the types and declarations all the programs share */

static u_char waiting_plays[8];	/* the sequences that start with the next one */
/* Eight variables of the music: marks set, count and test them, and the game sets some (5: the player is invulnerable). */
static u_char mark_variables[8];

/* Four groups of marks that one mark (12..15) replays: a count, then the marks. */
struct MarkerGroup {
	int count;
	u_char marks[16];
};

struct MarkerGroup sound_mark_records[4];

long channel_muted_voices[32] = { 0 };	/* per channel: the voices the mark rules mute (SsChannelMute) */
u_char channel_skipping[32] = { 0 };
u_char channel_marks_left[32] = { 0 };
u_char channel_mark_command[32] = { 0 };
u_char channel_rule_index[32] = { 0 };	/* per channel: which of sequence_rules, mark_variables or sound_mark_records its next marks mean */
int music_state_value = 0;
short mark_sound_volume = 0;
short mark_sound_pan = 0;
short mark_group_replaying = 0;	/* set while a mark group replays; a stop or play mark ends it */
u_char waiting_play_count = 0;	/* how many plays wait in waiting_plays */
u_char banked_play_high = 0;	/* the next banked play reaches 16 further */

/* A sequence rule says which voices of a channel are heard at a music state: each slot names a voice (from 1) and the lowest and
   the highest value it plays at. */
typedef struct {
	u_char count;		/* how many of the slots are used */
	u_char tested_channel;	/* 0: the music state is tested, else one of mark_variables, from 1 */
	u_char value[3][16];	/* the voices, the lowest values, the highest values */
	u_char unused[2];	/* set to 0; nothing reads them */
} SeqRule;

static SeqRule sequence_rules[16];

/* The sequencer's mark callback: SEQ marks in the music data drive a small command
 * language (reset, waits and comparisons over several marks, rule-based channel
 * muting, plays now or deferred).  sep == -1 resets every channel's state. */
int sequence_mark_callback(short sep, short channel, short mark)
{
	int index, slot;
	u_char row;
	short left, right;

	restore_global_pointer();
	if (sep == -1) {
		for (index = 0; index < 8; index++)
			waiting_plays[index] = 0;
		for (index = 0; index < 32; index++) {
			channel_skipping[index] = 0;
			channel_marks_left[index] = 0;
			channel_mark_command[index] = 0;
			channel_rule_index[index] = 0;
			channel_muted_voices[index] = 0;
		}
		for (index = 0; index < 16; index++) {
			sequence_rules[index].count = 0;
			sequence_rules[index].tested_channel = 0;
			for (slot = 0; slot < 16; slot++) {
				sequence_rules[index].value[0][slot] = 0;
				sequence_rules[index].value[1][slot] = 0;
				sequence_rules[index].value[2][slot] = 0;
			}
			sequence_rules[index].unused[0] = 0;
			sequence_rules[index].unused[1] = 0;
		}
		waiting_play_count = 0;
		return 0;
	}
	if (channel_marks_left[channel] != 0) {
		switch (channel_mark_command[channel]) {
		case 3:
			channel_marks_left[channel] = 1;
			channel_mark_command[channel] = 11;
			sequence_rules[channel_rule_index[channel]].count = mark;
			break;
		case 11:
			sequence_rules[channel_rule_index[channel]].tested_channel = mark;
			channel_mark_command[channel] = 4;
			channel_marks_left[channel] = sequence_rules[channel_rule_index[channel]].count * 3;
			break;
		case 4:
			index = (channel_marks_left[channel] - 1) / 3;
			row = channel_marks_left[channel] % 3;
			if (row == 0)
				sequence_rules[channel_rule_index[channel]].value[0][index] = mark;
			else if (row == 2)
				sequence_rules[channel_rule_index[channel]].value[1][index] = mark;
			else if (row == 1)
				sequence_rules[channel_rule_index[channel]].value[2][index] = mark;
			channel_marks_left[channel]--;
			break;
		case 1:
			if (channel_skipping[channel] == 0)
				mark_variables[channel_rule_index[channel]] = mark;
			else if (channel_skipping[channel] == 1)
				channel_skipping[channel] = 0;
			channel_marks_left[channel]--;
			break;
		case 2:
			if (channel_skipping[channel] == 0) {
				if (mark_variables[channel_rule_index[channel]] != mark)
					channel_skipping[channel] = 1;
			} else if (channel_skipping[channel] == 1)
				channel_skipping[channel] = 0;
			channel_marks_left[channel]--;
			break;
		case 8:
			if (channel_skipping[channel] == 0) {
				if (music_state_value < mark + 1)
					channel_skipping[channel] = 1;
			} else if (channel_skipping[channel] == 1)
				channel_skipping[channel] = 0;
			channel_marks_left[channel]--;
			break;
		case 9:
			if (channel_skipping[channel] == 0) {
				if (music_state_value != mark)
					channel_skipping[channel] = 1;
			} else if (channel_skipping[channel] == 1)
				channel_skipping[channel] = 0;
			channel_marks_left[channel]--;
			break;
		case 10:
			if (channel_skipping[channel] == 0) {
				if (music_state_value > mark - 1)
					channel_skipping[channel] = 1;
			} else if (channel_skipping[channel] == 1)
				channel_skipping[channel] = 0;
			channel_marks_left[channel]--;
			break;
		case 12:
			if (channel_skipping[channel] == 0) {
				if (channel_marks_left[channel] == 2)
					channel_rule_index[channel] = mark - 1;
				else if (mark_variables[channel_rule_index[channel]] > mark - 1)
					channel_skipping[channel] = 1;
			} else if (channel_marks_left[channel] == 1 && channel_skipping[channel] == 1)
				channel_skipping[channel] = 0;
			channel_marks_left[channel]--;
			break;
		case 13:
			if (channel_skipping[channel] == 0) {
				if (channel_marks_left[channel] == 2)
					channel_rule_index[channel] = mark - 1;
				else if (mark_variables[channel_rule_index[channel]] < mark + 1)
					channel_skipping[channel] = 1;
			} else if (channel_marks_left[channel] == 1 && channel_skipping[channel] == 1)
				channel_skipping[channel] = 0;
			channel_marks_left[channel]--;
			break;
		case 14:
			channel_rule_index[channel] = mark - 1;
			channel_marks_left[channel] = 1;
			channel_mark_command[channel] = 15;
			break;
		case 15:
			channel_marks_left[channel] = 1;
			channel_mark_command[channel] = 16;
			sound_mark_records[channel_rule_index[channel]].count = mark;
			break;
		case 16:
			sound_mark_records[channel_rule_index[channel]].marks[channel_marks_left[channel] - 1] = mark;
			if (sound_mark_records[channel_rule_index[channel]].count < ++channel_marks_left[channel])
				channel_marks_left[channel] = 0;
			break;
		}
	} else {
		switch (mark) {
		case 0 ... 2:
			channel_marks_left[channel] = 1;
			channel_rule_index[channel] = 0;
			channel_mark_command[channel] = mark + 8;
			break;
		case 3:
			if (channel_skipping[channel] == 0)
				SsSepStop(sep, channel);
			else if (channel_skipping[channel] == 1)
				channel_skipping[channel] = 0;
			break;
		case 4:
			if (channel_skipping[channel] == 1)
				channel_skipping[channel] = 2;
			break;
		case 5:
			if (channel_skipping[channel] == 2)
				channel_skipping[channel] = 0;
			break;
		case 6:
			channel_marks_left[channel] = 2;
			channel_mark_command[channel] = 12;
			break;
		case 7:
			channel_marks_left[channel] = 2;
			channel_mark_command[channel] = 13;
			break;
		case 8:
			if (channel_skipping[channel] == 0)
				banked_play_high = 1;
			else if (channel_skipping[channel] == 1)
				channel_skipping[channel] = 0;
			break;
		case 11:
			channel_marks_left[channel] = 1;
			channel_mark_command[channel] = 14;
			break;
		case 12 ... 15:
			if (channel_skipping[channel] == 0) {
				mark_group_replaying = 1;
				for (index = 0; index < sound_mark_records[mark - 12].count; index++) {
					if (mark_group_replaying == 0)
						break;
					sequence_mark_callback(sep, channel, sound_mark_records[mark - 12].marks[index]);
				}
				mark_group_replaying = 0;
			} else if (channel_skipping[channel] == 1)
				channel_skipping[channel] = 0;
			break;
		case 16 ... 23:
			if (channel_skipping[channel] == 0) {
				mark_group_replaying = 0;
				SsSepStop(sep, channel);
				volume_pan_calculate(mark_sound_volume, mark_sound_pan, &left, &right, 1);
				SsSepSetVol(sep, mark_variables[mark - 16] - 1, left, right);
				SsSepPlay(sep, mark_variables[mark - 16] - 1, 1, 0);
				if (waiting_play_count != 0) {
					for (index = 0; index < waiting_play_count; index++) {
						SsSepSetVol(sep, waiting_plays[index], left, right);
						SsSepPlay(sep, waiting_plays[index], 1, 0);
					}
					waiting_play_count = 0;
				}
			} else if (channel_skipping[channel] == 1)
				channel_skipping[channel] = 0;
			break;
		case 24 ... 31:
			if (channel_skipping[channel] == 0) {
				waiting_plays[waiting_play_count] = mark_variables[mark - 24] - 1;
				waiting_play_count++;
			} else if (channel_skipping[channel] == 1)
				channel_skipping[channel] = 0;
			break;
		case 32 ... 47:
			channel_marks_left[channel] = 1;
			channel_rule_index[channel] = mark - 32;
			channel_skipping[channel] = 0;
			channel_mark_command[channel] = 3;
			break;
		case 48 ... 63:
			if (channel_skipping[channel] == 0) {
				int value;

				channel_rule_index[channel] = mark - 48;
				if (sequence_rules[(u_char)(mark - 48)].tested_channel == 0)
					value = music_state_value;
				else
					value = mark_variables[sequence_rules[(u_char)(mark - 48)].tested_channel - 1];
				for (index = 0; index < sequence_rules[channel_rule_index[channel]].count; index++) {
					if (sequence_rules[channel_rule_index[channel]].value[1][index] - 1 < value
					    && value < sequence_rules[channel_rule_index[channel]].value[2][index] + 1)
						channel_muted_voices[channel] &= ~(1 << (sequence_rules[channel_rule_index[channel]].value[0][index] - 1));
					else
						channel_muted_voices[channel] |= 1 << (sequence_rules[channel_rule_index[channel]].value[0][index] - 1);
				}
				SsChannelMute(sep, channel, channel_muted_voices[channel]);
			} else if (channel_skipping[channel] == 1)
				channel_skipping[channel] = 0;
			break;
		case 64 ... 79:
			if (channel_skipping[channel] == 0) {
				mark_group_replaying = 0;
				SsSepStop(sep, channel);
				volume_pan_calculate(mark_sound_volume, mark_sound_pan, &left, &right, 1);
				SsSepSetVol(sep, mark - 64 + banked_play_high * 16, left, right);
				SsSepPlay(sep, mark - 64 + banked_play_high * 16, 1, 0);
				banked_play_high = 0;
				if (waiting_play_count != 0) {
					for (index = 0; index < waiting_play_count; index++) {
						SsSepSetVol(sep, waiting_plays[index], left, right);
						SsSepPlay(sep, waiting_plays[index], 1, 0);
					}
					waiting_play_count = 0;
				}
			} else if (channel_skipping[channel] == 1)
				channel_skipping[channel] = 0;
			break;
		case 80 ... 95:
			if (channel_skipping[channel] == 0) {
				waiting_plays[waiting_play_count] = mark - 80 + banked_play_high * 16;
				banked_play_high = 0;
				waiting_play_count++;
			} else if (channel_skipping[channel] == 1)
				channel_skipping[channel] = 0;
			break;
		case 96 ... 103:
			channel_marks_left[channel] = 1;
			channel_rule_index[channel] = mark - 96;
			channel_mark_command[channel] = 1;
			break;
		case 104 ... 111:
			if (channel_skipping[channel] == 0) {
				if (mark_variables[mark - 104] < 126)
					mark_variables[mark - 104]++;
			} else if (channel_skipping[channel] == 1)
				channel_skipping[channel] = 0;
			break;
		case 112 ... 119:
			if (channel_skipping[channel] == 0) {
				if (mark_variables[mark - 112] != 0)
					mark_variables[mark - 112]--;
			} else if (channel_skipping[channel] == 1)
				channel_skipping[channel] = 0;
			break;
		case 120 ... 127:
			channel_marks_left[channel] = 1;
			channel_rule_index[channel] = mark - 120;
			channel_mark_command[channel] = 2;
			break;
		}
	}
	return 0;
}

/* Sets variable `number` of the music, kept between 0 and 127, as a mark can hold it. */
void mark_variable_set(int number, short value)
{
	if (value >= 128)
		value = 127;
	if (value < 0)
		value = 0;
	mark_variables[number] = value;
}

/* Variable `number` of the music. */
int mark_variable_get(int number)
{
    return mark_variables[number];
}

/* Sets the music state value: its low byte, or 127 when that byte is 128 or more. */
void music_state_value_set(int value)
{
    if ((u_long)(value & 0xFF) >= 128)
        value = 127;
    music_state_value = value & 0xFF;
}

/* The music state value. */
int music_state_value_get(void)
{
    return (unsigned char)music_state_value;
}

/* Clears the muted-voice masks of the first 16 channels. */
void muted_voices_clear(void)
{
    int channel;

    for (channel = 0; channel < 16; channel++)
        channel_muted_voices[channel] = 0;
}

/* Sets the volume and pan that the marks' sounds play at. */
void mark_sound_volume_pan_set(short volume, short pan)
{
    mark_sound_volume = volume;
    mark_sound_pan = pan;
}

/* Resets the mark callback's state for every channel. */
void seq_mark_reset(void)
{
    sequence_mark_callback(-1, 0, 0);
}

/* Reads slot `slot` of sequence rule `rule`: the voice, its lowest and its highest value. */
void sequence_rule_values_get(int rule, int slot, int *first, int *second, int *third)
{
	*first = sequence_rules[rule].value[0][slot];
	*second = sequence_rules[rule].value[1][slot];
	*third = sequence_rules[rule].value[2][slot];
}

/* Sets slot `slot` of sequence rule `rule`: the voice, its lowest and its highest value. */
void sequence_rule_values_set(int rule, int slot, int first, int second, int third)
{
	sequence_rules[rule].value[0][slot] = first;
	sequence_rules[rule].value[1][slot] = second;
	sequence_rules[rule].value[2][slot] = third;
}

/* How many slots of sequence rule `rule` are used. */
int seq_rule_count_get(int rule)
{
    return sequence_rules[rule].count;
}
