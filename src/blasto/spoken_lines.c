/* spoken_lines.c: the nine spoken lines with their lists of cues, and the natives that reach the script's global variables. */
#include <sys/types.h>	/* u_char & co. */
#include <libetc.h>	/* getScratchAddr */
#include "blasto.h"	/* the game's shared types and declarations */
#include "../engine/gpvm.h"	/* gp_thread, the running script thread in $s7 */

int line_playing = 0;	/* 1 while one of the nine lines plays */
/* The lists of the last three lines: they have no cues. */
Cue *empty_cue_list_6 = 0;
Cue *empty_cue_list_7 = 0;
Cue *empty_cue_list_8 = 0;
int canned_line_clips[9] = { 0, 1, 2, 6, 3, 5, 8, 7, 9 };	/* the clip of each spoken line (gp_canned_play) */

/* Called while a spoken line plays, with the place it was asked to wait for and the one the line has reached, -1 when it has ended: the
   scripts get EVENT_LINE_CUE for each cue that has come, and it asks to be called at the next one.  After the last cue the music gets its volume back. */
void line_cues_send(int position, int reached)
{
	if (reached == -1) {
		while (line_cues->position != -101) {
			gp_event_dispatch(0, EVENT_LINE_CUE, 2, line_cues->kind, line_cues->value);
			line_cues++;
		}
	} else {
		debug_hook();
		gp_event_dispatch(0, EVENT_LINE_CUE, 2, line_cues->kind, line_cues->value);
		line_cues++;
		while (line_cues->position != -101 && line_cues->position == position) {
			gp_event_dispatch(0, EVENT_LINE_CUE, 2, line_cues->kind, line_cues->value);
			line_cues++;
		}
		if (line_cues->position != -101) {
			sound_command_state_set((int)line_cues_send, line_cues->position, line_cues->value);
			return;
		}
	}
	line_playing = 0;
	if (level_music != 0)
		music_volume_set(level_music, level_sound_banks[sound_state.music_index].track, -1, 60, 2);
}

/* Script native: plays one of the nine spoken lines with its list of cues, and the music more quietly meanwhile.  The result is
   0 when it cannot be played. */
int gp_canned_play(void)
{
	int line = gp_argument(0);
	short volume;

	switch (line) {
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
	sound_command_state_set((int)line_cues_send, line_cues->position, line_cues->value);
	if (xa_play('cand', canned_line_clips[line], 127, 0, 0, 2) == 0) {
		sound_command_state_set(0, 0, 0);
		gp_thread->result = 0;
	} else {
		gp_thread->result = 1;
		line_playing = 1;
		if (level_music != 0) {
			volume = GetSoundVol(level_music, level_sound_banks[sound_state.music_index].track, -1);
			music_volume_set(level_music, level_sound_banks[sound_state.music_index].track, volume * 65 / 100, 10, 2);
		}
	}
	return GP_NEXT;
}

/* Script native: gives global variable arg0 the value of arg1. */
int gp_global_variable_set(void)
{
	script_global_variables[gp_argument(0)] = gp_argument(1);
	return GP_NEXT;
}

/* Script native: the value of global variable arg0. */
int gp_global_variable_get(void)
{
	gp_thread->result = script_global_variables[gp_argument(0)];
	return GP_NEXT;
}
