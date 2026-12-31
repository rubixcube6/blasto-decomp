/* dialog.c: what is said: the lines the player and the monsters say, those the scripts ask for, and the clips the menu plays. */
#include <sys/types.h>	/* u_long & co. for libetc.h */
#include <libetc.h>	/* getScratchAddr, which the arguments of the scripts need */
#include <string.h>	/* strcmp, strncmp */
#include <stdlib.h>	/* rand, ABS (through abs.h) */
#include "blasto.h"	/* the shared types and declarations */
#include "../engine/gpvm.h"	/* gp_thread, the running script thread in $s7 */

int player_line_play(int kind);

/* The XA clips of the lines: each table holds the variants of one line. */
short hurt_sounds[6] = { 4, 0, 1, 2, 3, 5 };
short hurt_lines[5] = { 24, 25, 26, 27, 28 };
short death_lines[5] = { 29, 30, 31, 32, 33 };
short dialogue_voice_ids[6] = { 267, 268, 269, 270, 271, 272 };
short bark_2_lines[8] = { 36, 37, 38, 39, 40, 41, 42, 43 };
short bark_3_lines[6] = { 44, 45, 46, 47, 48, 49 };
short bark_1_lines[7] = { 50, 51, 52, 53, 54, 55, 56 };
short bark_19_lines[5] = { 57, 58, 59, 60, 61 };
short bark_23_lines[5] = { 69, 70, 71, 72, 73 };
short monster_lines[10] = { 76, 77, 78, 79, 80, 81, 82, 83, 84, 263 };
int monster_lines_left_out[5] = { 31, 151, 0, 31, 31 };
short monster_alone_lines[10] = { 85, 86, 87, 88, 89, 90, 91, 92, 93, 94 };
int monster_alone_lines_left_out[5] = { 67, 81, 99, 99, 99 };
short monster_minus_2_lines[11] = { 95, 96, 97, 98, 99, 100, 101, 102, 103, 262, 264 };
short pear_lines[17] = { 320, 321, 322, 323, 324, 325, 309, 310, 311, 312, 313, 314, 315, 316, 317, 318, 319 };
short ebg_lines[7] = { 296, 297, 291, 292, 293, 294, 295 };
short elite_lines[11] = { 298, 299, 300, 301, 302, 303, 304, 305, 306, 307, 308 };
short arab_lines[11] = { 287, 288, 289, 290, 280, 281, 282, 283, 284, 285, 286 };
short ambient_lines[5] = { 108, 109, 110, 111, 112 };
short player_first_lines[8] = { 113, 114, 115, 116, 117, 118, 119, 120 };
short player_second_lines[14] = { 121, 122, 123, 124, 125, 126, 127, 128, 129, 130, 131, 132, 133, 134 };
short kind_2_lines[19] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18 };
short cry_sounds[6] = { 7, 8, 9, 10, 11, 12 };
short dialogue_50_lines[7] = { 137, 138, 139, 140, 141, 142, 143 };
short dialogue_53_lines[5] = { 157, 158, 159, 160, 161 };
short dialogue_59_lines[5] = { 169, 170, 171, 172, 173 };
short dialogue_61_lines[5] = { 177, 178, 179, 180, 181 };
short dialogue_66_lines[7] = { 273, 274, 275, 276, 277, 278, 279 };
short dialogue_64_lines[6] = { 187, 188, 189, 190, 191, 192 };
short dialogue_68_lines[5] = { 202, 203, 204, 205, 206 };
short dialogue_76_lines[5] = { 244, 245, 246, 248, 239 };

int line_must_finish = 0;
int voice_quiet_until = 0;	/* 25 frames after hurt_voice_play: no other line starts before */
/* which variants of the lines were said, and the clips of the lines that have four or less */
u_long hurt_sounds_made = 0;
u_long hurt_lines_said = 0;
u_long death_lines_said = 0;
int last_source_line_frame = 0;	/* the frame the player last said what hurt them */
u_long dialogue_voices_played = 0;
int dialogue_voice_started = 0;
u_long bark_2_lines_said = 0;
u_long bark_3_lines_said = 0;
u_long bark_1_lines_said = 0;
u_long bark_19_lines_said = 0;
u_long weak_lines_said = 0;
short weak_lines[3] = { 62, 63, 64 };	/* with less than 1500 health */
u_long bark_20_lines_said = 0;
short bark_20_lines[4] = { 65, 66, 67, 68 };
u_long bark_23_lines_said = 0;
int bark_23_started = 0;
short bark_5_said = 0;
short dialogue_once_played = 0;
u_long monster_lines_said = 0;
u_long monster_alone_lines_said = 0;
u_long monster_minus_2_lines_said = 0;
u_long monster_3_lines_said = 0;
short monster_3_lines[4] = { 104, 105, 106, 107 };
u_long pear_lines_said = 0;
u_long ebg_lines_said = 0;
u_long elite_lines_said = 0;
u_long arab_lines_said = 0;
u_long monster_minus_5_lines_said = 0;
short monster_minus_5_lines[3] = { 207, 208, 209 };

/* The player is hurt by `source` with `health` left: now and then the player says what it was (a flame, 101) or cries out; at 0
   the last words are said, and nothing stops them.  Not while the player swims, is locked or invulnerable, plays a held animation
   or a line is playing. */
void hurt_voice_play(int source, int health)
{
	int odds, forced = 0;
	short sound;

	if (line_must_finish != 0 && voice_playing != 0)
		return;
	line_must_finish = 0;
	if (player_held_animation != 0 || MainGameData->player_invulnerable != 0 || MainGameData->player_locked != 0
	    || MainGameData->mode == MODE_SWIM || line_playing != 0)
		return;
	if (health > 0) {
		if (source == WEAPON_ENEMY_FLAME || source == 101) {
			if (source == 101) {
				sound = 35;
				odds = 5;
			} else {
				sound = rand() & 1 ? 34 : 35;
				odds = 10;
			}
			if (sound_voice_play(odds, 'mdlg', &sound, 1, 0, 0, 0, 1, 0, 0, 0, 127, 0) != -1) {
				last_source_line_frame = MainGameData->frames;
				odds = 0;
			} else if ((u_int)(MainGameData->frames - last_source_line_frame) > 90) {
				forced = 1;
				odds = 1;
			}
		} else {
			odds = 1;
		}
		if (odds != 0) {
			if (MainGameData->player->health > 4000
			    && sound_voice_play(20, 'mdlg', hurt_lines, 5, &hurt_lines_said, 0, 0, 1, 0, 0, 0, 127, 0) != -1)
				odds = 0;
			if (odds != 0) {
				sound_effect_random(2, BD01, hurt_sounds, 6, &hurt_sounds_made, forced, 0);
				voice_quiet_until = MainGameData->frames + 25;
			}
		}
	} else {
		if (cd_busy_get())
			xa_stop();
		sound_voice_play(1, 'mdlg', death_lines, 5, &death_lines_said, 0, 1, 1, 0, 0, 0, 127, -100);
		line_must_finish = 1;
	}
}

/* Script native: the player is heard hurt by argument 0, with the health there is. */
int gp_hurt_voice_play(void)
{
	hurt_voice_play(gp_argument(0), MainGameData->player->health);
	return GP_NEXT;
}

/* Says one of six lines at random and notes that one was started. */
void dialogue_voice_play(void)
{
	if (sound_voice_play(1, 'mdlg', dialogue_voice_ids, 6, &dialogue_voices_played, 0, 1, 1, 0, 0, 0, 127, -100) != -1)
		dialogue_voice_started = 1;
}

/* The player says one of the lines of an occasion, a gun or an item that was picked up; not while swimming and not just after
   crying out. */
void bark_set_play(int occasion)
{
	short sound;

	if (MainGameData->mode == MODE_SWIM || voice_quiet_until > MainGameData->frames)
		return;
	line_must_finish = 0;
	switch (occasion) {
	case WEAPON_LASER:
		sound_voice_play(2, 'mdlg', bark_1_lines, 7, &bark_1_lines_said, 0, 0, 1, 0, 0, 0, 127, 1);
		break;
	case WEAPON_INSTA:
		if (bark_5_said == 0) {
			bark_5_said = 1;
			xa_play('mdlg', 74, 127, 0, 0, 1);
		}
		break;
	case WEAPON_FLAME:
		sound_voice_play(2, 'mdlg', bark_3_lines, 6, &bark_3_lines_said, 0, 0, 1, 0, 0, 0, 127, 1);
		break;
	case WEAPON_RAPID:
	case WEAPON_HEAT:
	case WEAPON_NUKE:
		sound_voice_play(2, 'mdlg', bark_2_lines, 8, &bark_2_lines_said, 0, 0, 1, 0, 0, 0, 127, 1);
		break;
	case ITEM_HEALTH:
		if (MainGameData->player->health < 1500)
			sound_voice_play(1, 'mdlg', weak_lines, 3, &weak_lines_said, 0, 1, 1, 0, 0, 0, 127, 1);
		else
			sound_voice_play(3, 'mdlg', bark_19_lines, 5, &bark_19_lines_said, 0, 0, 1, 0, 0, 0, 127, 1);
		break;
	case ITEM_LIFE:
		if (MainGameData->player->health < 1500 && MainGameData->lives < 2)
			sound_voice_play(2, 'mdlg', weak_lines, 3, &weak_lines_said, 0, 1, 1, 0, 0, 0, 127, 1);
		else
			sound_voice_play(3, 'mdlg', bark_20_lines, 4, &bark_20_lines_said, 0, 0, 1, 0, 0, 0, 127, 1);
		break;
	case ITEM_GODMODE:
		sound_voice_play(1, 'mdlg', bark_20_lines, 4, &bark_20_lines_said, 0, 1, 1, 0, 0, 0, 127, 1);
		break;
	case ITEM_CASPER:
		if (bark_23_started == 0) {
			sound = 265;
			bark_23_started = sound_voice_play(1, 'mdlg', &sound, 1, 0, 0, 1, 1, 0, 0, 0, 127, 1) + 1;
		} else
			sound_voice_play(2, 'mdlg', bark_23_lines, 5, &bark_23_lines_said, 0, 1, 1, 0, 0, 0, 127, 1);
		break;
	}
}

/* Script native: the player says clip 75 the first time it is run, unless swimming or just heard hurt. */
int gp_dialogue_once(void)
{
	if (dialogue_once_played == 0 && MainGameData->mode != MODE_SWIM && voice_quiet_until < MainGameData->frames) {
		dialogue_once_played = 1;
		xa_play('mdlg', 75, 127, 0, 0, 1);
	}
	return GP_NEXT;
}

/* Script native: the entity says something; argument 0: on what occasion. */
int gp_bark_play(void)
{
	monster_bark_play(gp_arg0, driven_entity);
	return GP_NEXT;
}

/* Lines about a monster on an occasion: a gun that hits it, or -5 to -2; on -4 and -3 it speaks itself.  Some kinds of monsters
   leave lines out.  Not while the player swims, and not just after the player was hurt unless it is -4 or -3; only about an
   enemy or one that always speaks (ENTITY_SPEAKS). */
void monster_bark_play(int occasion, PlayerEntity *entity)
{
	int left_out;

	if (MainGameData->mode == MODE_SWIM || (voice_quiet_until > MainGameData->frames && occasion != -4 && occasion != -3))
		return;
	left_out = 0;
	line_must_finish = 0;
	if (entity->contact_kind != KIND_ENEMY && (entity->flags & ENTITY_SPEAKS) == 0)
		return;
	debug_hook();
	if (occasion != -4 && occasion != -3 && strcmp(entity->model->name, "ARABKFC") == 0)
		return;
	switch (occasion) {
	case -3:
		if (strncmp(entity->model->name, "PEAR", 4) == 0
		    || strcmp(entity->model->name, "SCUBALD") == 0
		    || strncmp(entity->model->name, "HOVE", 4) == 0)
			left_out = 63;
		else if (strncmp(entity->model->name, "ARAB", 4) == 0)
			left_out = 15;
		/* and goes on as occasion -4 */
	case -4:
		if (strncmp(entity->model->name, "PEAR", 4) == 0
		    || strcmp(entity->model->name, "SCUBALD") == 0
		    || strncmp(entity->model->name, "HOVE", 4) == 0)
			sound_voice_play(1, 'mdlg', pear_lines, 17, &pear_lines_said, left_out, 1, 0, entity->position.vx, entity->position.vy, entity->position.vz, 127, 0);
		else if (strncmp(entity->model->name, "EBG", 3) == 0)
			sound_voice_play(1, 'mdlg', ebg_lines, 7, &ebg_lines_said, left_out, 1, 0, entity->position.vx, entity->position.vy, entity->position.vz, 100, 0);
		else if (strncmp(entity->model->name, "ELIT", 4) == 0)
			sound_voice_play(1, 'mdlg', elite_lines, 11, &elite_lines_said, left_out, 1, 0, entity->position.vx, entity->position.vy, entity->position.vz, 110, 0);
		else if (strncmp(entity->model->name, "ARAB", 4) == 0)
			sound_voice_play(1, 'mdlg', arab_lines, 11, &arab_lines_said, left_out, 1, 0, entity->position.vx, entity->position.vy, entity->position.vz, 120, 0);
		break;
	case -2:
		sound_voice_play(audible_source_count < 2 ? 4 : 9, 'mdlg', monster_minus_2_lines, 11, &monster_minus_2_lines_said, 0, 0, 1, 0, 0, 0, 127, 0);
		break;
	case -5:
		if (monster_minus_5_lines_said != 7)
			sound_voice_play(20, 'mdlg', monster_minus_5_lines, 3, &monster_minus_5_lines_said, 0, 0, 1, 0, 0, 0, 127, 0);
		break;
	case WEAPON_FLAME:
		if (strncmp(entity->model->name, "EYEB", 4) == 0
		    || strncmp(entity->model->name, "FLY", 3) == 0
		    || strcmp(entity->model->name, "SAUCER") == 0
		    || strncmp(entity->model->name, "FISH", 4) == 0
		    || strncmp(entity->model->name, "TANK", 4) == 0)
			left_out = 3;
		sound_voice_play(audible_source_count < 2 ? 4 : 8, 'mdlg', monster_3_lines, 4, &monster_3_lines_said, left_out, 0, 1, 0, 0, 0, 127, 0);
		break;
	case WEAPON_FREEZE:
		left_out = 3;
		if (strncmp(entity->model->name, "EYEB", 4) == 0
		    || strcmp(entity->model->name, "SAUCER") == 0
		    || strncmp(entity->model->name, "TANK", 4) == 0)
			left_out = 4;
		else if (strcmp(entity->model->name, "FLY") == 0
			 || strncmp(entity->model->name, "FISH", 4) == 0)
			left_out = 5;
		if (audible_source_count < 2) {
			if (left_out != 0)
				left_out = monster_alone_lines_left_out[left_out - 1];
			sound_voice_play(4, 'mdlg', monster_alone_lines, 10, &monster_alone_lines_said, left_out, 0, 1, 0, 0, 0, 127, 0);
		} else {
			if (left_out != 0)
				left_out = monster_lines_left_out[left_out - 1];
			sound_voice_play(8, 'mdlg', monster_lines, 10, &monster_lines_said, left_out, 0, 1, 0, 0, 0, 127, 0);
		}
		break;
	default:
		if (strncmp(entity->model->name, "EYEB", 4) == 0
		    || strncmp(entity->model->name, "SAUC", 4) == 0
		    || strncmp(entity->model->name, "TANK", 4) == 0)
			left_out = 1;
		else if (strcmp(entity->model->name, "FLY") == 0
			 || strncmp(entity->model->name, "JELL", 4) == 0
			 || strcmp(entity->model->name, "ANT") == 0
			 || strcmp(entity->model->name, "ARAB") == 0
			 || strncmp(entity->model->name, "FISH", 4) == 0)
			left_out = 2;
		if (audible_source_count < 2) {
			if (left_out != 0)
				left_out = monster_alone_lines_left_out[left_out - 1];
			sound_voice_play(4, 'mdlg', monster_alone_lines, 10, &monster_alone_lines_said, left_out, 0, 1, 0, 0, 0, 127, 0);
		} else {
			if (left_out != 0)
				left_out = monster_lines_left_out[left_out - 1];
			sound_voice_play(8, 'mdlg', monster_lines, 10, &monster_lines_said, left_out, 0, 1, 0, 0, 0, 127, 0);
		}
		break;
	}
}

/* which variants of the lines below were said */
u_long ambient_lines_said = 0;
u_long player_first_lines_said = 0;
u_long player_second_lines_said = 0;
u_long kind_2_lines_said = 0;
u_long kind_3_lines_said = 0;
short kind_3_lines[3] = { 21, 22, 23 };
u_long cry_sounds_made = 0;
int last_cry_frame = 0;	/* gp_cry_play_at */
u_long idle_lines_said = 0;
short idle_lines[2] = { 135, 136 };
int last_idle_frame = 0;	/* the last frame the player stood around */
int quiet_idle_frames = 0;	/* for how many of them nothing was heard */
int last_idle_line_frame = 0;	/* the frame in which one of idle_lines was last said */

/* Now and then the player says something about what goes on around, less often while enemies can be heard; not while
   swimming and not just after crying out. */
void ambient_line_play(void)
{
	if (MainGameData->mode != MODE_SWIM && voice_quiet_until <= MainGameData->frames) {
		line_must_finish = 0;
		sound_voice_play(audible_source_count == 0 ? 10 : 30, 'mdlg', ambient_lines, 5, &ambient_lines_said, 0, 0, 1, 0, 0, 0, 127, 0);
	}
}

/* The player says a line of the first or the second kind; returns its number from 1, 0 when it is too early for one. */
int player_line_play(int kind)
{
	int variant = 0;

	if (MainGameData->mode == MODE_SWIM || voice_quiet_until > MainGameData->frames)
		return 0;
	line_must_finish = 0;
	switch (kind) {
	case 1:
		variant = sound_voice_play(1, 'mdlg', player_first_lines, 8, &player_first_lines_said, 0, 1, 1, 0, 0, 0, 127, 1);
		break;
	case 2:
		variant = sound_voice_play(1, 'mdlg', player_second_lines, 14, &player_second_lines_said, 0, 1, 1, 0, 0, 0, 127, 1);
		break;
	}
	return variant + 1;
}

/* Script native: the player says a line of kind argument 0. */
int gp_player_line_play(void)
{
	player_line_play(gp_argument(0));
	return GP_NEXT;
}

/* Script native: a line of kind argument 0 (2 or 3) is said at the point in arguments 1 to 3; result: which, or -1.  After
   kind 2 a line of kind 3 is tried too: there is no break. */
int gp_line_play_at(void)
{
	int kind = gp_argument(0);
	int x = gp_argument(1);
	int y = gp_argument(2);
	int z = gp_argument(3);
	int variant = -1;

	switch (kind) {
	case 1:
		break;
	case 2:
		sound_voice_play(1, 'mdlg', kind_2_lines, 19, &kind_2_lines_said, 0, 1, 0, x, y, z, 70, 0);
	case 3:
		variant = sound_voice_play(1, 'mdlg', kind_3_lines, 3, &kind_3_lines_said, 0, 1, 0, x, y, z, 70, 0);
		break;
	}
	gp_thread->result = variant;
	return GP_NEXT;
}

/* Script native: one of six sounds at the point in arguments 0 to 2, once in 45 frames at the most. */
int gp_cry_play_at(void)
{
	int x = gp_argument(0);
	int y = gp_argument(1);
	int z = gp_argument(2);

	if (last_cry_frame + 45 < MainGameData->frames || MainGameData->frames < last_cry_frame) {
		sound_effect_random_3d(3, BD01, cry_sounds, 6, &cry_sounds_made, 0, x, y, z);
		last_cry_frame = MainGameData->frames;
	}
	return GP_NEXT;
}

/* Called while the player stands around: after ten such frames with nothing to be heard one of idle_lines may be said, not
   more than once in 18000 frames. */
void idle_line_play(void)
{
	if (MainGameData->mode != MODE_SWIM && voice_quiet_until <= MainGameData->frames) {
		line_must_finish = 0;
		if ((last_idle_line_frame == 0 || MainGameData->frames >= last_idle_line_frame + 18000) && audible_source_count == 0
		    && other_source_count == 0 && MainGameData->frames <= last_idle_frame + 60
		    && MainGameData->frames >= last_idle_frame) {
			if (++quiet_idle_frames > 10) {
				if (sound_voice_play(30, 'mdlg', idle_lines, 2, &idle_lines_said, 0, 0, 1, 0, 0, 0, 127, 0) != -1)
					last_idle_line_frame = MainGameData->frames;
				quiet_idle_frames = 0;
			}
		} else
			quiet_idle_frames = 0;
		last_idle_frame = MainGameData->frames;
	}
}

/* which variants of a line were said, and the clips of the lines that have four or less */
u_long dialogue_50_lines_said = 0;
u_long dialogue_51_lines_said = 0;
short dialogue_51_lines[3] = { 145, 146, 147 };
int dialogue_52_started = 0;
int dialogue_52_gun_started = 0;
u_long dialogue_52_gun_lines_said = 0;
short dialogue_52_gun_lines[4] = { 152, 153, 154, 155 };
u_long dialogue_53_lines_said = 0;
u_long dialogue_57_lines_said = 0;
short dialogue_57_lines[3] = { 162, 163, 164 };
int dialogue_57_count = 0;
u_long dialogue_58_lines_said = 0;
short dialogue_58_lines[2] = { 165, 166 };
u_long dialogue_59_lines_said = 0;
u_long dialogue_60_lines_said = 0;
short dialogue_60_lines[4] = { 174, 175, 176, 266 };
u_long dialogue_61_lines_said = 0;
u_long dialogue_62_lines_said = 0;
short dialogue_62_lines[2] = { 182, 183 };
u_long dialogue_63_lines_said = 0;
short dialogue_63_lines[3] = { 184, 185, 186 };
u_long dialogue_66_lines_said = 0;
u_long dialogue_64_lines_said = 0;
u_long dialogue_68_lines_said = 0;
u_long control_lines_said = 0;
short control_lines[4] = { 335, 336, 337, 338 };
u_long dialogue_70_lines_said = 0;
int dialogue_70_count = 0;
int dialogue_70_calls = 0;
short dialogue_70_lines[2] = { 149, 150 };
int dialogue_71_said = 0;
u_long dialogue_73_lines_said = 0;
short dialogue_73_lines[4] = { 218, 219, 220, 221 };
u_long dialogue_76_lines_said = 0;
u_long dialogue_74_lines_said = 0;
short dialogue_74_lines[2] = { 234, 235 };
int dialogue_72_said = 0;
u_long swamp_boss_lines_said = 0;
short swamp_boss_lines[4] = { 331, 332, 333, 334 };
u_long ant_wizard_lines_said = 0;
short ant_wizard_lines[2] = { 340, 341 };

/* Script native: argument 3: 0: a line is said at the point in arguments 0 to 2; 1: the line that is being said stops; else
   the entity makes a sound. */
int gp_line_control(void)
{
	int x = gp_argument(0);
	int y = gp_argument(1);
	int z = gp_argument(2);
	int command = gp_argument(3);

	if (command == 0)
		sound_voice_play(1, 'mdlg', control_lines, 4, &control_lines_said, 0, 1, 0, x, y, z, 140, 1);
	else if (command == 1) {
		if (cd_busy_get() != 0)
			xa_stop();
		gp_thread->result = -1;
	} else
		entity_3d_sound_apply(driven_entity, BL01, 58);
	return GP_NEXT;
}

/* Script native: one of four lines is said at the point in arguments 0 to 2. */
int gp_swamp_boss_line_play_at(void)
{
	sound_voice_play(1, 'mdlg', swamp_boss_lines, 4, &swamp_boss_lines_said, 0, 1, 0, gp_argument(0), gp_argument(1), gp_argument(2), 177, 1);
	return GP_NEXT;
}

/* Script native: one of two lines is said at the point in arguments 0 to 2. */
int gp_ant_wizard_line_play_at(void)
{
	sound_voice_play(1, 'mdlg', ant_wizard_lines, 2, &ant_wizard_lines_said, 0, 1, 0, gp_argument(0), gp_argument(1), gp_argument(2), 100, 1);
	return GP_NEXT;
}

/* Someone says the line `line`, asked for with the direction `angle`: not while the player swims, and only when the player faces
   within 61 degrees of it.  Returns 1 or a sound when it is said or was said before, -1 when not (yet).  1000 to 2000 are
   no lines: go to level 1, dim the music, play DESERT1's dimmed, stop the voice. */
int dialogue_command(int line, int angle)
{
	short sound;
	int result = -1, turn;

	if (MainGameData->mode == MODE_SWIM)
		return -1;
	line_must_finish = 0;
	turn = ABS(angle_difference(MainGameData->player->rotation.vy, angle, 4096));
	if (turn > 700)
		result = -1;
	else switch (line) {
	case 50:
		result = sound_voice_play(1, 'mdlg', dialogue_50_lines, 7, &dialogue_50_lines_said, 0, 1, 1, 0, 0, 0, 127, 1);
		break;
	case 51:
		mark_variable_set(7, 1);
		result = sound_voice_play(1, 'mdlg', dialogue_51_lines, 3, &dialogue_51_lines_said, 0, 1, 1, 0, 0, 0, 127, 1);
		if (result != -1)
			line_must_finish = 1;
		break;
	case 52:
		if (dialogue_52_started == 0) {
			sound = 148;
			result = sound_voice_play(1, 'mdlg', &sound, 1, 0, 0, 1, 1, 0, 0, 0, 127, 1);
			dialogue_52_started = 1;
		} else {
			debug_hook();
			if (dialogue_52_gun_started == 0 && gun_number == WEAPON_MEGA) {
				result = sound_voice_play(1, 'mdlg', dialogue_52_gun_lines, 4, &dialogue_52_gun_lines_said, 0, 1, 1, 0, 0, 0, 127, 1);
				dialogue_52_gun_started = 1;
			}
		}
		break;
	case 69:
		sound = 156;
		result = sound_voice_play(1, 'mdlg', &sound, 1, 0, 0, 1, 1, 0, 0, 0, 127, 1);
		break;
	case 70:
		if (dialogue_70_calls >= 6) {
			dialogue_70_calls = -15;
			if (dialogue_70_count < 2) {
				result = sound_voice_play(dialogue_70_count * 4 | 1, 'mdlg', dialogue_70_lines, 2, &dialogue_70_lines_said, 0, 1, 1, 0, 0, 0, 127, 1);
				if (result != -1)
					dialogue_70_count++;
			} else
				result = 1;
		}
		dialogue_70_calls++;
		break;
	case 71:
		if (dialogue_71_said == 0 && (dialogue_70_count != 0 || dialogue_70_calls != 0)) {
			sound = 151;
			result = sound_voice_play(1, 'mdlg', &sound, 1, 0, 0, 1, 1, 0, 0, 0, 127, 1);
			if (result != -1) {
				line_must_finish = 1;
				dialogue_71_said = 1;
			}
		} else
			result = 1;
		break;
	case 72:
		if (dialogue_72_said != 0)
			result = 1;
		else {
			sound = 210;
			result = sound_voice_play(1, 'mdlg', &sound, 1, 0, 0, 0, 1, 0, 0, 0, 127, 1);
			if (result != -1)
				dialogue_72_said = 1;
		}
		break;
	case 53:
		result = sound_voice_play(1, 'mdlg', dialogue_53_lines, 5, &dialogue_53_lines_said, 0, 1, 1, 0, 0, 0, 127, 1);
		break;
	case 54:
		result = -1;
		if (audible_source_count == 0) {
			sound = 197;
			result = sound_voice_play(1, 'mdlg', &sound, 1, 0, 0, 1, 1, 0, 0, 0, 127, 1);
		}
		break;
	case 55:
		sound = 193;
		result = sound_voice_play(1, 'mdlg', &sound, 1, 0, 0, 1, 1, 0, 0, 0, 127, 1);
		break;
	case 67:
		result = player_line_play(3);
		break;
	case 56:
		sound = 194;
		result = sound_voice_play(1, 'mdlg', &sound, 1, 0, 0, 1, 1, 0, 0, 0, 127, 1);
		break;
	case 57:
		if (dialogue_57_count == 3)
			result = 1;
		else {
			result = sound_voice_play(1, 'mdlg', dialogue_57_lines, 3, &dialogue_57_lines_said, 0, 0, 1, 0, 0, 0, 127, 1);
			if (result != -1)
				dialogue_57_count++;
		}
		break;
	case 58:
		result = sound_voice_play(1, 'mdlg', dialogue_58_lines, 2, &dialogue_58_lines_said, 0, 1, 1, 0, 0, 0, 127, 1);
		break;
	case 59:
		result = sound_voice_play(1, 'mdlg', dialogue_59_lines, 5, &dialogue_59_lines_said, 0, 1, 1, 0, 0, 0, 127, 0);
		break;
	case 60:
		result = sound_voice_play(1, 'mdlg', dialogue_60_lines, 4, &dialogue_60_lines_said, 0, 1, 1, 0, 0, 0, 127, 1);
		break;
	case 61:
		result = sound_voice_play(1, 'mdlg', dialogue_61_lines, 5, &dialogue_61_lines_said, 0, 1, 1, 0, 0, 0, 127, 1);
		break;
	case 62:
		result = sound_voice_play(1, 'mdlg', dialogue_62_lines, 2, &dialogue_62_lines_said, 0, 1, 1, 0, 0, 0, 127, 1);
		break;
	case 63:
		result = sound_voice_play(1, 'mdlg', dialogue_63_lines, 3, &dialogue_63_lines_said, 0, 1, 1, 0, 0, 0, 127, 1);
		break;
	case 64:
		if (audible_source_count == 0)
			result = sound_voice_play(1, 'mdlg', dialogue_64_lines, 6, &dialogue_64_lines_said, 0, 0, 1, 0, 0, 0, 127, 1);
		break;
	case 68:
		result = sound_voice_play(7, 'mdlg', dialogue_68_lines, 5, &dialogue_68_lines_said, 0, 0, 1, 0, 0, 0, 127, 1);
		break;
	case 65:
		if (audible_source_count == 0 && player_line_play(1) != 0)
			result = 1;
		else
			result = -1;
		break;
	case 200:
		result = -1;
		dialogue_voice_play();
		if (dialogue_voice_started != 0)
			result = 1;
		break;
	case 203:
		sound = rand() & 1 ? 198 : 199;
		result = sound_voice_play(1, 'mdlg', &sound, 1, 0, 0, 1, 1, 0, 0, 0, 127, 1);
		break;
	case 75:
		sound = 330;
		result = sound_voice_play(1, 'mdlg', &sound, 1, 0, 0, 1, 0, MainGameData->player->position.vx, MainGameData->player->position.vy, MainGameData->player->position.vz, 70, 1);
		break;
	case 66:
		if (dialogue_voice_started != 0) {
			dialogue_voice_started = 0;
			result = 1;
		} else
			result = sound_voice_play(1, 'mdlg', dialogue_66_lines, 7, &dialogue_66_lines_said, 0, 1, 1, 0, 0, 0, 70, -101);
		break;
	case 73:
		result = sound_voice_play(1, 'mdlg', dialogue_73_lines, 4, &dialogue_73_lines_said, 0, 1, 1, 0, 0, 0, 127, 1);
		break;
	case 76:
		result = sound_voice_play(1, 'mdlg', dialogue_76_lines, 5, &dialogue_76_lines_said, 0, 1, 1, 0, 0, 0, 127, 1);
		break;
	case 74:
		result = sound_voice_play(140, 'mdlg', dialogue_74_lines, 2, &dialogue_74_lines_said, 0, 0, 1, 0, 0, 0, 127, 3);
		break;
	case 77:
		sound = 4;
		result = sound_voice_play(1, 'cand', &sound, 1, 0, 0, 1, 1, 0, 0, 0, 127, 3);
		break;
	case 1000:
		MainGameData->next_level = MainGameData->next_level_joins = 1;
		MainGameData->level_to_unload = 7;
		result = 1;
		break;
	case 1001:
		music_dim(-1);
		result = 1;
		break;
	case 1002:
		music_load_and_play("DESERT1");
		break;
	case 2000:
		if (cd_busy_get() && voice_playing != 0)
			xa_stop();
		break;
	}
	return result;
}

/* Script native: someone says the line argument 0, asked for with the direction argument 1; result: dialogue_command's. */
int gp_dialogue(void)
{
	gp_thread->result = dialogue_command(gp_argument(0), gp_argument(1));
	return GP_NEXT;
}

u_long sample_voices_played = 0;	/* a bit for each of them */
/* five spoken lines to hear the volume of the voices by */
short sample_voice_lines[5] = { 103, 262, 84, 48, 101 };
/* the XA clips of the menu music, by track */
short menu_music_xa_clips[10] = { 38, 50, 261, 71, 57, 47, 42, 222, 103, 249 };

/* Plays one of five spoken lines, preferring one not played yet, unless the CD is busy: the menu lets the player hear how loud the
   voices are. */
void sample_voice_play(void)
{
	int line;

	if (cd_busy_get() != 0)
		return;
	line = sound_variant_pick(5, &sample_voices_played, 0);
	xa_play('mdlg', sample_voice_lines[line], 127, 0, 0, 0);
	sample_voices_played |= 1 << line;
}

/* Plays XA voice clip `track` (0-9), stopping one already playing. */
void xa_voice_play(int track)
{
	if (track < 10) {
		if (cd_busy_get())
			xa_stop();
		xa_play('mdlg', menu_music_xa_clips[track], 127, 0, 0, 0);
	}
}
