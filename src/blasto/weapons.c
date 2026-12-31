/* weapons.c: the player's weapons and shots, the items, the effects they make, and their script natives. */

#include <string.h>	/* strcmp */
#include <stdlib.h>	/* rand, ABS (through abs.h) */
#include <stdio.h>	/* sprintf */
#include "blasto.h"	/* the shared types and declarations */
#include <libetc.h>	/* VSync, getScratchAddr, the buttons of the pad (PADL1, ...) */
#include "../engine/gte.h"	/* gte_*: the GTE's commands as inline instructions */
#include "../engine/gpvm.h"	/* gp_thread, the running script thread in $s7 */

void lockon_mark_draw(PlayerEntity *entity);
int entity_point_to_screen(PlayerEntity *entity, SVECTOR *offset, long *screen);

static PlayerEntity *lockon_shown;
static PlayerEntity *drawn_shot;	/* shot_effects_tick's: a function called in the scratchpad's stack finds its argument here */
short health_boosted = 0;
short gun_number = 0;
short laser_level = 0;
short gun_ammunition = 0;
int item_pick_frame = 0;

/* Colours of the effects: red, green, blue, unused. */
u_char effect_colours[4][4] = {
	{255, 0, 0, 0},
	{230, 230, 0, 0},
	{100, 100, 255, 0},
	{255, 255, 255, 0},
};

/* What each weapon does. */
Weapon weapons[32] = {
	{0, 0, 0, 1, 0, 0, NO_SOUND, NO_SOUND, NO_SOUND, NO_SOUND, NO_SOUND, 0, 0, 0, 0, 0, -1, -1},	/* 0 */
	{15, 500, 30, 15, 2, 165, BL01, NO_SOUND, 3, 6, NO_SOUND, 100, 0, 0, "pistol", SHOT_CHARGE_HEARD | SHOT_PRESS_WAITS | SHOT_SEEKS | 8, -1, -1},	/* LASER */
	{0, 500, 200, 0, 2, 240, BL01, NO_SOUND, 3, 6, NO_SOUND, 100, 0, 0, "pistol", SHOT_FIRES_WHEN_FULL | SHOT_PRESS_WAITS | SHOT_SEEKS, 3, 0},	/* RAPID */
	{2, 100, 200, 0, 0, 190, BL01, 9, NO_SOUND, 6, NO_SOUND, 100, 0, 0, "flames", SHOT_NOT_UNDER_WATER | SHOT_LONG_SOUND | SHOT_FIRES_WHEN_FULL | SHOT_SEEKS, -1, -1},	/* FLAME */
	{0, 300, 10, 1, 10, 150, BL01, 2, 4, 6, NO_SOUND, 625, 0, "NUKE2", "heatskr", SHOT_TURNED | 8, 2, 0},	/* HEAT */
	{45, 50, 3, 1, 1, 125, BL01, 20, 7, 6, NO_SOUND, 0, 0, 0, "xenomtc", SHOT_NOT_UNDER_WATER | SHOT_CHARGE_HEARD, 4, 0},	/* INSTA */
	{0, 400, 200, 0, 4, 190, BL01, 9, NO_SOUND, 6, NO_SOUND, 200, 0, 0, "freezer", SHOT_LONG_SOUND | SHOT_FIRES_WHEN_FULL | SHOT_SEEKS, -1, -1},	/* FREEZE */
	{45, 130, 3, 1, 30, 125, BL01, 2, 5, 6, NO_SOUND, 0, 0, "NUKE2", "nuke", SHOT_NOT_UNDER_WATER | SHOT_CHARGE_HEARD, 0, 0},	/* NUKE */
	{0, 400, 5, 0, 30, 190, BL01, 46, NO_SOUND, 6, NO_SOUND, 1625, 0, "NUKE2", "defshot", SHOT_TURNED | SHOT_SEEKS, 1, 0},	/* MEGA */
	{0, 350, 0, 0, 0, 0, EN02, 5, 44, NO_SOUND, NO_SOUND, 800, 0, "SPEAR", "defshot", SHOT_TURNED | SHOT_ALONG_Z | SHOT_ENEMYS | SHOT_SEEKS, -1, -1},	/* SPEAR */
	{0, 600, 0, 0, 0, 0, EN01, 7, 3, NO_SOUND, NO_SOUND, 1800, 0, 0, "phlegm", SHOT_ALONG_Z | SHOT_ENEMYS | SHOT_SEEKS, -1, -1},	/* PHLEGM */
	{0, 500, 0, 0, 0, 0, EN01, CLASS_SOUND, 3, NO_SOUND, NO_SOUND, 400, 0, 0, "pistol", SHOT_ALONG_Z | SHOT_ENEMYS | SHOT_SEEKS, -1, -1},	/* PISTOL */
	{0, 100, 0, 0, 0, 0, BL01, 15, NO_SOUND, NO_SOUND, NO_SOUND, 6000, 0, 0, "flames", SHOT_LONG_SOUND | SHOT_ENEMYS, -1, -1},	/* ENEMY_FLAME */
	{0, 150, 0, 0, 0, 0, BL01, CLASS_SOUND | 2, 4, NO_SOUND, NO_SOUND, 800, 0, 0, "meatskr", SHOT_TURNED | SHOT_ALONG_Z | SHOT_TAKES_TARGET | SHOT_ENEMYS, 2, 0},	/* MEAT_SEEKER */
	{0, 150, 0, 0, 0, 0, BL01, CLASS_SOUND | 2, 4, NO_SOUND, NO_SOUND, 400, 0, 0, "meatskr", SHOT_TURNED | SHOT_ALONG_Z | SHOT_TAKES_TARGET | SHOT_ENEMYS, 2, 0},	/* SMALL_SEEKER */
	{0, 200, 0, 0, 0, 0, EN01, CLASS_SOUND | 2, 3, NO_SOUND, NO_SOUND, 400, 0, 0, "defshot", SHOT_ALONG_Z | SHOT_ENEMYS | SHOT_SEEKS, -1, -1},	/* GLOW */
	{0, 300, 0, 0, 0, 0, BL01, CLASS_SOUND | 2, 4, NO_SOUND, NO_SOUND, 1200, 0, 0, "fyrball", SHOT_ENEMYS, 2, 0},	/* FIREBALL */
	{0, 300, 0, 0, 0, 0, NO_SOUND, NO_SOUND, 4, NO_SOUND, NO_SOUND, 1200, 0, 0, "fyrball", SHOT_ENEMYS, 2, 0},	/* QUIET_FIREBALL */
	{0, 250, 0, 0, 0, 0, EN01, 0, 3, NO_SOUND, NO_SOUND, 400, 0, 0, "pistol", SHOT_ALONG_Z | SHOT_ENEMYS | SHOT_SEEKS, -1, -1},	/* LIGHTNING */
	{0, 250, 0, 0, 0, 0, EN01, CLASS_SOUND, 3, NO_SOUND, NO_SOUND, 400, 0, 0, "pistol", SHOT_ALONG_Z | SHOT_ENEMYS | SHOT_SEEKS, -1, -1},	/* BOLT */
	{0, 250, 0, 0, 0, 0, EN01, CLASS_SOUND, 3, NO_SOUND, NO_SOUND, 800, 0, 0, "defshot", SHOT_ALONG_Z | SHOT_ENEMYS | SHOT_SEEKS, -1, -1},	/* PLASMA */
	{0, 500, 0, 0, 0, 0, EN01, CLASS_SOUND, 3, NO_SOUND, NO_SOUND, 400, 0, 0, "pistol", SHOT_ALONG_Z | SHOT_ENEMYS | SHOT_SEEKS, -1, -1},	/* PUFF_PISTOL */
	{0, 50, 0, 0, 0, 0, EN01, NO_SOUND, NO_SOUND, NO_SOUND, NO_SOUND, 0, 0, "KFCEGG", "EGG", SHOT_ALONG_Z | SHOT_ENEMYS, -1, -1},	/* EGG */
	{0, 50, 0, 0, 0, 0, EN02, 5, 3, NO_SOUND, NO_SOUND, 3000, 0, "TYMBOMB", "tymbomb", SHOT_ALONG_Z | SHOT_ENEMYS | SHOT_SEEKS, -1, -1},	/* TIME_BOMB */
	{45, 265, 0, 0, 0, 0, AMFX, 23, 3, NO_SOUND, NO_SOUND, 3000, 0, "JELLO", "jello", SHOT_ALONG_Z | SHOT_ENEMYS | SHOT_SEEKS, -1, -1},	/* JELLO */
	{0, 185, 0, 0, 0, 0, BL01, CLASS_SOUND | 2, 4, NO_SOUND, NO_SOUND, 1600, 0, 0, "maltov", SHOT_ALONG_Z | SHOT_TAKES_TARGET | SHOT_ENEMYS, 2, 0},	/* ENEMY_FIRE_BOMB */
	{0, 185, 0, 0, 0, 0, BL01, CLASS_SOUND | 2, 4, NO_SOUND, NO_SOUND, 3000, 0, 0, "maltov", SHOT_ALONG_Z | SHOT_TAKES_TARGET | SHOT_ENEMYS, 2, 0},	/* ENEMY_ICE_BOMB */
	{0, 300, 0, 1, 0, 150, BL01, 2, 4, 6, NO_SOUND, 300, 0, "NUKE2", "heatskr", SHOT_ALONG_Z | SHOT_ENEMYS | SHOT_SEEKS, 2, 0},	/* ENEMY_HEAT */
	{0, 400, 0, 0, 0, 190, BL01, NO_SOUND, NO_SOUND, NO_SOUND, NO_SOUND, 300, 0, 0, "freezer", SHOT_ALONG_Z | SHOT_ENEMYS | SHOT_SEEKS, -1, -1},	/* ENEMY_FREEZE */
	{0, 300, 8, 1, 10, 125, BL01, 2, 4, 6, NO_SOUND, 825, 0, "NUKE2", "heatskr", 0, -1, -1},	/* HEAT_ONE */
	{45, 110, 2, 1, 30, 125, BL01, 2, 5, 6, NO_SOUND, 1500, 0, 0, "maltov", SHOT_NOT_UNDER_WATER | SHOT_CHARGE_HEARD, -1, -1},	/* FIRE_BOMB */
	{45, 110, 2, 1, 30, 125, BL01, 2, 5, 6, NO_SOUND, 1500, 0, 0, "maltov", SHOT_NOT_UNDER_WATER | SHOT_CHARGE_HEARD, -1, -1},	/* ICE_BOMB */
};

/* The three pictures of each gun flash. */
char *gun_texture_names[7][3] = {
	{"NUKE", "NUFIRE", "NFLASH"},
	{0, "FORCE", "EXP_16BW"},
	{0, "FIREGLOW", "FIREBALL"},
	{0, 0, "FLASH"},
	{0, 0, "RINGS"},
	{0, "JET", "JETPUFF"},
	{0, "STEAM1", "STEAM2"},
};

short gun_stays_when_empty = 0;
short laser_charge = -3;
short gun_charge = -3;
short laser_shot_waits = 0;
short gun_shot_waits = 0;
short shots_silent = 0;
u_short gun_timers = 0;
short charge_slot = 0;
int gun_charge_frame = 0;
int gun_unused_word = 0;
int gun_pressed_twice = 0;
int gun_press_frame = 0;
int gun_second_press_frame = 0;
short gun_ammunition_shown_time = 0;
short health_pending = 0;
short map_level_shown = 0;
int fire_history_next = 0;

/* The byte of a packed word. */
#define packed_byte(word, number) ((word) >> (number) * 8 & 0xFF)

/* Script native: keeps a word in the game state for the HUD (nothing reads it). */
int gp_hud_mode(void)
{
	MainGameData->hud_mode = gp_arg0;
	return GP_NEXT;
}

/* How many targets the gun has locked on to. */
int lockon_count(void)
{
	int number, count = 0;

	for (number = 0; number < 3; number++)
		if (locked_entities_array[number] != 0)
			count++;
	return count;
}

/* Forgets what the gun has locked on to. */
void lockon_clear(void)
{
	int number;

	for (number = 0; number < 3; number++)
		locked_entities_array[number] = 0;
}

/* 1 unless the gun has locked on to the entity. */
int lockon_absent(PlayerEntity *entity)
{
	int number;

	for (number = 0; number < 3; number++)
		if (locked_entities_array[number] == entity)
			return 0;
	return 1;
}

/* Counts each of the gun's two timers down, until it is 0. */
void gun_timers_tick(void)
{
	short second, first;

	second = gun_timers >> 8;
	if (second != 0)
		second--;
	first = gun_timers & 0xFF;
	if (first != 0)
		first--;
	gun_timers = first | second << 8;
}

/* Forgets what the gun was doing. */
void gun_state_reset(void)
{
	item_pick_frame = 0;
	gun_second_press_frame = 0;
	gun_press_frame = 0;
	gun_shot_waits = 0;
	laser_shot_waits = 0;
	memory_fill(fire_history_buffer, 0, 16);
	gun_unused_word = 0;
	gun_pressed_twice = 0;
	lockon_clear();
}

/* Starts one of the two timers; 0 when both are running. */
int gun_timer_start(int frames)
{
	if ((gun_timers & 0xFF) == 0)
		gun_timers |= frames;
	else if (gun_timers >> 8 == 0)
		gun_timers |= frames << 8;
	else
		return 0;
	return 1;
}

/* The player starts without a gun: the first health, the scripts of the empty hand and what the cheats give. */
void player_gun_init(void)
{
	gun_state_reset();
	gun_stays_when_empty = 0;
	gp_spawn_named(MainGameData->player, "pwrdown", "OBJ", 0);
	gp_spawn_named(MainGameData->player, "addgun", "OBJ", 0);
	if (MainGameData->player_invulnerable != 0)
		health_pending = health_boosted != 0 ? 8000 : 6000;
	else
		MainGameData->player->health = health_boosted != 0 ? 8000 : 6000;
	if (mailbox->cheats & CHEAT_MORE_GUNS)
		laser_grant();
	gun_number = 0;
	laser_level = 0;
	health_boosted = 0;
	laser_charge = -weapons[WEAPON_LASER].pause;
}

/* Script native: takes the gun away from the player; argument 0: only if it is this one, 0: any. */
int gp_gun_drop(void)
{
	if (gp_arg0 == 0 || gp_arg0 == gun_number) {
		gp_spawn_named(MainGameData->player, "addgun", "OBJ", 0);
		gun_number = 0;
		gun_ammunition = 0;
	}
	return GP_NEXT;
}

/* The player gets a power-up: an entity that runs the script for it. */
void powerup_spawn(int kind, int amount, int extra)
{
	PlayerEntity *entity = entity_spawn(0, 0);

	if (entity != 0) {
		gp_spawn_named(entity, "powerup", "OBJ", 0);
		entity->as.item.number = kind;
		entity->as.item.number_given = 3;
		entity->as.item.ammunition = amount;
		entity->as.item.options = extra;
	}
}

/* The gun's timers go on, but not while a menu is open. */
void gun_timers_run(void)
{
	if (MainGameData->menu_active == 0)
		gun_timers_tick();
}

/* The player loses the gun, which comes back as a power-up unless a cheat gives the laser; the plain shadow is made anew. */
void player_loadout_reset(void)
{
	gun_state_reset();
	gp_spawn_named(MainGameData->player, "addgun", "OBJ", 0);
	gp_spawn_named(MainGameData->player, "pwrdown", "OBJ", 0);
	if (mailbox->cheats & CHEAT_MORE_GUNS)
		laser_grant();
	else if (gun_number != 0)
		powerup_spawn(gun_number, gun_ammunition, gun_stays_when_empty != 0 ? ITEM_SILENT | ITEM_NO_GUN_SOUND | ITEM_STAYS : ITEM_SILENT | ITEM_NO_GUN_SOUND);
	gun_number = 0;
	gun_stays_when_empty = 0;
	lockon_clear();
	MainGameData->player->shadow_effect = 0;
	gun_ammunition = 0;
	item_pick_frame = 0;
	shadow_effect_spawn(MainGameData->player);
	MainGameData->player->shadow_enabled = 0;
}

/* How strong a weapon's hit is; 0: there is no such weapon. */
int weapon_damage(u_int weapon)
{
	return weapon < 32 ? weapons[weapon].damage : 0;
}

/* Shows an effect in one of the shots' colours, made darker and of this size. */
int coloured_effect_spawn(int type, VECTOR *position, int darker, int scale, int colour, int variant)
{
	u_char *rgb = effect_colours[colour + variant];
	int effect = effect_spawn(type, position, 0);

	if (effect != 0) {
		sprite_colour_set_by_handle(effect, rgb[0] >> darker, rgb[1] >> darker, rgb[2] >> darker);
		sprite_effect_rescale(effect, scale);
	}
	return effect;
}

/* Loads the textures a gun needs, for this entity or (0) for good. */
void gun_textures_load(PlayerEntity *entity, short texture)
{
	int number;
	char **name;

	if (texture != -1 && texture >= 0 && texture < 7) {
		name = gun_texture_names[texture];
		for (number = 0; number < 3; number++, name++)
			if (*name != 0) {
				if (entity == 0)
					texture_request(*name);
				else
					entity_texture_add(entity, *name);
			}
	}
}

/* Script native: gives the entity the pictures that the shot of weapon argument 0 is made of. */
int gp_shot_textures_attach(void)
{
	PlayerEntity *entity = driven_entity;

	switch (gp_arg0) {
	case WEAPON_MEAT_SEEKER:
	case WEAPON_SMALL_SEEKER:
	case WEAPON_QUIET_FIREBALL:
		entity_texture_add(entity, "FIREBALL");
		entity_texture_add(entity, "FIREGLOW");
		break;
	case WEAPON_GLOW:
	case WEAPON_BOLT:
		entity_texture_add(entity, "EXP_16BW");
		entity_texture_add(entity, "FIREGLOW");
		break;
	}
	return GP_NEXT;
}

/* Gives an entity the textures of a gun. */
void gun_textures_attach(PlayerEntity *entity, int gun)
{
	if ((u_short)gun < 32)
		gun_textures_load(entity, weapons[(short)gun].texture);
}

/* Ends the effect at the player's gun and the sound that goes with it. */
void gun_effect_stop(void)
{
	PlayerEntity *gun;

	if (MainGameData->player != 0) {
		gun = MainGameData->player->gun;
		if (gun != 0) {
			sprite_records_end(gun->effects);
			gun->effects = 0;
		}
		sound_stop(BL01, 1);
	}
}

/* Fires a weapon: the laser, the gun, or the other shot of a gun (WEAPON_FIRE_BOMB, WEAPON_ICE_BOMB).  Returns the shot as the scripts take it: the charge's
   slot, the laser's level, how far it was charged and the weapon, a byte each; 0 when the laser is not ready.  A gun that has
   become empty goes away, or hands over to the next one. */
int weapon_fire(int kind)
{
	short is_gun = kind != WEAPON_LASER;
	int charge, next, shot, number, targets;
	Weapon *weapon;

	if (is_gun)
		charge = gun_charge;
	else
		charge = laser_charge;
	weapon = &weapons[kind];
	gun_effect_stop();
	if (!is_gun) {
		if (laser_charge < 0)
			return 0;
		next = fire_history_next + 1;
		if (MainGameData->frames - fire_history_buffer[next < 4 ? next : 0] < 15)
			return 0;
		if (mailbox->cheats & CHEAT_LASER_FULL)
			charge = 15;
		fire_history_buffer[fire_history_next] = MainGameData->frames;
		if (++fire_history_next >= 4)
			fire_history_next = 0;
		laser_charge = -weapon->pause;
	} else
		gun_charge = -weapon->pause;
	shot = charge_slot << 24 | (mailbox->cheats & CHEAT_THIRD_LASER ? 2 << 16 : (laser_level & 0xFF) << 16);
	number = kind & 0xFF;
	if (weapon->charge_step != 0)
		charge = shot | (charge / weapon->charge_step & 0xFF) << 8 | number;
	else
		charge = shot | number;
	if (is_gun) {
		if (kind == WEAPON_FIRE_BOMB)
			gun_ammunition -= 20;
		else if (kind == WEAPON_ICE_BOMB)
			gun_ammunition -= 10;
		else
			gun_ammunition--;
		if (gun_number == WEAPON_HEAT) {
			targets = lockon_count() - 1;
			if (targets > 0)
				gun_ammunition -= targets;
		}
		gun_ammunition_shown_time = 85;
		if (gun_ammunition <= 0) {
			if (mailbox->cheats & CHEAT_MORE_GUNS || (gun_stays_when_empty && gun_number != WEAPON_NUKE)) {
				if (gun_number < WEAPON_NUKE)
					gun_number++;
				else
					gun_number = WEAPON_RAPID;
				if (gun_number == WEAPON_INSTA)
					gun_number++;
				powerup_spawn(gun_number, 0, ITEM_STAYS);
				gun_stays_when_empty = 0;
				gun_number = 0;
				gp_spawn_named(MainGameData->player, "addgun", "OBJ", 0);
			} else {
				gun_stays_when_empty = 0;
				if (gun_number != 0)
					gp_spawn_named(MainGameData->player, "addgun", "OBJ", 0);
				gun_number = 0;
				laser_charge = -2;
			}
		}
	}
	return charge;
}

/* Shows how much ammunition is left, fading out over the last 25 frames. */
void gun_ammunition_draw(void)
{
	char text[24];
	int brightness;

	if (gun_number == 0 || gun_ammunition <= 0)
		gun_ammunition_shown_time = 0;
	if (gun_ammunition_shown_time != 0) {
		gun_ammunition_shown_time--;
		brightness = gun_ammunition_shown_time < 25 ? gun_ammunition_shown_time * 5 : 127;
		menu_font_select(menu_font.slot, 1, 5120, 1, 1, 1);
		menu_rgb_set(brightness * 2, brightness, brightness);
		sprintf(text, "%d", gun_ammunition);
		text_draw_centred(256, 15, text, 0);
		menu_rgb_set(128, 128, 128);
	}
}

/* The flash of a hit at this height, on a joint that disappears. */
void hit_flash_spawn(PlayerEntity *entity, int joint, int height)
{
	VECTOR position = entity->position;

	position.vy -= height;
	entity->scaled_joint = joint;
	entity->joint_scale.vx = 0;
	entity->joint_scale.vy = 0;
	entity->joint_scale.vz = 0;
	sprite_spawn(2, &position, 16, 0);
	emitter_colour_set(sprite_spawn(15, &position, 16, 0), 150, 0, 0);
}

/* The player shoots: the shot leaves from the pose of frame 72. */
void player_shot_spawn(int weapon)
{
	PlayerEntity *player = MainGameData->player;
	int frame = player->frame;
	int next_frame = player->next_frame;
	int second_frame = player->second_frame;
	int second_next_frame = player->second_next_frame;

	if (player->companion == 0 && MainGameData->mode != MODE_SWIM)
		player->frame = player->next_frame = 72 * 256;
	player->second_frame = player->second_next_frame = 72 * 256;
	particles_spawn(player, weapon, 0, 0);
	player->frame = frame;
	player->next_frame = next_frame;
	player->second_frame = second_frame;
	player->second_next_frame = second_next_frame;
}

/* The sound of the blaster, its note a little higher by chance. */
void blaster_sound_play(int spread, short sound)
{
	short note;

	if (player_held_animation == 0) {
		note = sound_note_get(BL01, sound, -1);
		sound_note_set(BL01, sound, note + rand() % spread, 0, 2);
		sound_play(BL01, sound, -1, -2);
	}
}

/* A shot hits something that lives (vulnerable: the player, whom it can hurt now): what the shot's weapon shows there, its sound, and, for the
   player, what the last hit of some weapons does: the vehicle's shot leaves ashes, the cold one ice.  The player cries out in
   the end unless something else happens. */
void hit_react(PlayerEntity *entity, PlayerEntity *shot, int vulnerable)
{
	int kind = shot->weapon & 0xFF;
	int weapon, cries, slot;
	int red, green, blue, handle, left;
	int burst_red, burst_green, burst_blue, burst_handle;

	if (entity->health > 0) {
		weapon = shot->weapon;
		cries = vulnerable;
		switch (kind) {
		case WEAPON_ENEMY_FLAME:
		case WEAPON_MEAT_SEEKER:
		case WEAPON_SMALL_SEEKER:
		case WEAPON_FIREBALL:
		case WEAPON_QUIET_FIREBALL:
			sprite_spawn(1, &shot->position, 32, 0);
			sprite_spawn(9, &shot->position, 16, 0);
		case WEAPON_ENEMY_FIRE_BOMB:
			if (vulnerable && entity->health <= weapons[kind].damage) {
				player_hazard = HAZARD_FIRE;
				player_held_animation_start(0, 15);
				gp_spawn_named(entity, "blashto", "OBJ", 0);
				cries = 0;
				if (cd_busy_get() && voice_playing)
					xa_stop();
			}
			break;
		case WEAPON_SPEAR:
			if (MainGameData->camera->surface_height > MainGameData->camera->position.vy)
				sprite_spawn(2, &shot->position, 32, 0);
			else {
				gp_spawn_named(MainGameData->player, "RANDBUB", "OBJ", 0);
				sprite_spawn(0, &shot->position, 16, 0);
			}
			blaster_sound_play(4, 34);
			break;
		case WEAPON_ENEMY_HEAT:
			sprite_spawn(9, &shot->position, 16, 0);
			break;
		case WEAPON_ENEMY_ICE_BOMB:
		case WEAPON_ENEMY_FREEZE:
			if (vulnerable && entity->health <= shot->contact_damage) {
				cries = 0;
				if (cd_busy_get() && voice_playing)
					xa_stop();
				gp_spawn_named(entity, "bFrozen", "OBJ", 0);
				entity->health = 6666;
				entity->flags |= ENTITY_UNMARKED;
				player_held_animation_start(0, -90);
			}
			blaster_sound_play(3, 35);
			sprite_spawn(16, &shot->position, 8, 0);
			break;
		case WEAPON_PHLEGM:
		case WEAPON_GLOW:
		case WEAPON_LIGHTNING:
		case WEAPON_BOLT:
			if (vulnerable && shot->flags & ENTITY_UNMARKED) {
				cries = 0;
				if (cd_busy_get() && voice_playing)
					xa_stop();
				left = entity->health - shot->contact_damage;
				if (left < -2000) {
					hit_flash_spawn(entity, 15, 350);
					entity->gun->hidden = 1;
				} else if (left <= 0)
					hit_flash_spawn(entity, 18, 600);
			}
			slot = sprite_spawn(1, &shot->position, 8, 0);
			red = (weapon >> 24 & 0xFF) / 2;
			green = (weapon >> 16 & 0xFF) / 2;
			blue = (weapon >> 8 & 0xFF) / 2;
			emitter_colour_set(slot, red, green, blue);
			handle = effect_spawn(10, &shot->position, 0);
			if (handle != 0) {
				sprite_colour_set_by_handle(handle, red, green, blue);
				sprite_effect_rescale(handle, 80);
			}
			blaster_sound_play(2, 35);
			break;
		case WEAPON_PLASMA:
		case WEAPON_PUFF_PISTOL:
			sprite_spawn(11, &shot->position, 8, 0);
		case WEAPON_PISTOL:
			if (kind == WEAPON_PISTOL && shot->contact_damage == 672)
				gp_event_post(MainGameData->player, EVENT_STRONG_SHOT, 0);
			slot = sprite_spawn(1, &shot->position, 4, 0);
			burst_red = (weapon >> 24 & 0xFF) / 2;
			burst_green = (weapon >> 16 & 0xFF) / 2;
			burst_blue = (weapon >> 8 & 0xFF) / 2;
			emitter_colour_set(slot, burst_red, burst_green, burst_blue);
			burst_handle = effect_spawn(5, &shot->position, 0);
			if (burst_handle != 0) {
				sprite_colour_set_by_handle(burst_handle, burst_red, burst_green, burst_blue);
				sprite_effect_rescale(burst_handle, 100);
			}
			burst_handle = effect_spawn(10, &shot->position, 0);
			if (burst_handle != 0) {
				sprite_colour_set_by_handle(burst_handle, burst_red, burst_green, burst_blue);
				sprite_effect_rescale(burst_handle, 30);
			}
			blaster_sound_play(4, 34);
			break;
		}
		if (cries)
			hurt_voice_play(kind, entity->health - shot->contact_damage);
	}
}

/* The sound of a shot that hits: the weapon's own, or the common one with a note by chance. */
void hit_sound_play(PlayerEntity *shot, PlayerEntity *hit, int weapon)
{
	short note;

	if (shot->flags & ENTITY_OWN_HIT_SOUND) {
		note = weapons[weapon].hit_sound;
		if (note != NO_SOUND)
			entity_3d_sound_apply(hit, level_common_bank(), note);
	} else {
		sound_note_set(BL01, 34, sound_note_get(BL01, 34, -1) + rand() % 7, 0, 2);
		sound_3d_apply(shot, BL01, 34, -30);
		sound_play(BL01, 34, -2, -2);
	}
}

/* Freezes an entity: its script gets the kind when the player's gun timer could be started, else 2. */
void entity_freeze(PlayerEntity *entity, int kind)
{
	GpThread *thread = gp_spawn_named(entity, "frozen", "OBJ", 0);

	if (gun_timer_start(125) != 0)
		gp_thread_arguments_push(thread, 1, kind);
	else
		gp_thread_arguments_push(thread, 1, 2);
}

int shot_hits_unused[2] = {0, 0};	/* nothing uses them */

/* A shot hits something that lives and is not the player.  The charged laser may tear a joint off, which keeps the thing alive
   this once; otherwise it cries out, and the last hit of some weapons burns it to ashes or freezes it. */
void enemy_hit_react(PlayerEntity *entity, PlayerEntity *shot)
{
	int weapon, kind, charge, hit, joint, number, colours, slot, spurts, level;
	GpThread *thread, *head;

	if (entity->health <= 0)
		return;
	weapon = shot->weapon;
	kind = weapon & 0xFF;
	charge = weapon >> 8 & 0xFF;
	if (!(entity->flags & ENTITY_DYING) && kind == WEAPON_LASER && charge != 0 && (hit = hit_strength(entity, weapon, shot->contact_damage)) != 0) {
		joint = hit & 0xFF;
		entity->scaled_joint = joint;
		entity->joint_scale.vx = entity->joint_scale.vy = entity->joint_scale.vz = 0;
		number = shot->weapon >> 16 & 0xFF;
		spurts = hit >> 8 & 0xFF;
		colours = class_part_sprite(entity, number);
		slot = sprite_spawn(colours & 0xFF, &shot->position, 16, 50);
		if (colours & 0xFFFFFF00)
			emitter_colour_set(slot, colours >> 24 & 0xFF, colours >> 16 & 0xFF, colours >> 8 & 0xFF);
		sprite_spawn(9, &shot->position, 16, 0);
		head = gp_spawn_named(entity, "BYEHEAD", "OBJ", 0);
		gp_thread_arguments_push(head, 4, class_part_height(entity, number), spurts, joint, colours);
		entity->health += shot->contact_damage;
		monster_bark_play(-2, entity);
	} else if (!(kind == WEAPON_ENEMY_FLAME && entity->flags & ENTITY_FIRE_HEALS) && !(entity->flags & ENTITY_ARMOURED && (charge == 0 || kind == WEAPON_LASER) && kind == WEAPON_RAPID)) {
		if (shot->contact_damage >= entity->health)
			monster_bark_play(kind, entity);
		else if (kind == WEAPON_FLAME)
			monster_bark_play(-4, entity);
		else
			monster_bark_play(-3, entity);
	}
	switch (kind) {
	case WEAPON_LASER:
		if (!(entity->flags & ENTITY_ARMOURED) || charge != 0) {
			level = shot->weapon >> 16 & 0xFF;
			coloured_effect_spawn(5, &shot->position, 1, 100, charge, level);
			coloured_effect_spawn(8, &shot->position, 0, 30, charge, level);
			hit_sound_play(entity, shot, kind);
		}
		break;
	case WEAPON_ENEMY_FLAME:
		if (entity->flags & ENTITY_FIRE_HEALS) {
			entity->health += shot->contact_damage;
			break;
		}
	case WEAPON_FLAME:
	case WEAPON_FIRE_BOMB:
		if (!(MainGameData->frames & 3) && entity->shadow_effect != 0 && ABS(entity->bound_y - entity->position.vy) < 30)
			sprite_spawn(5, &entity->position, 16, 0);
		if (entity->health > 0 && shot->contact_damage >= entity->health && !(entity->flags & (ENTITY_DYING | ENTITY_KEEPS_BODY))) {
			thread = gp_spawn_named(entity, "toashes", "OBJ", 0);
			if (gun_timer_start(80))
				gp_thread_arguments_push(thread, 1, 0);
			else
				gp_thread_arguments_push(thread, 1, 1);
		}
		break;
	case WEAPON_ICE_BOMB:
		if (entity->health > 0 && shot->contact_damage >= entity->health && !(entity->flags & (ENTITY_DYING | ENTITY_KEEPS_BODY))) {
			entity->health += shot->contact_damage;
			entity_freeze(entity, 1);
		}
		break;
	case WEAPON_FREEZE:
		if (entity->health > 0 && shot->contact_damage >= entity->health && !(entity->flags & (ENTITY_DYING | ENTITY_KEEPS_BODY)))
			entity_freeze(entity, 0);
		sprite_spawn(16, &shot->position, 8, 0);
		break;
	case WEAPON_MEGA:
		gp_thread_arguments_push(gp_spawn_named(MainGameData, "megafx", "GLOBAL", 0), 3, shot->position.vx, shot->position.vy, shot->position.vz);
		break;
	case WEAPON_HEAT:
	case WEAPON_HEAT_ONE:
		sprite_spawn(9, &shot->position, 16, 0);
		break;
	case WEAPON_RAPID:
		sprite_spawn(9, &shot->position, 8, 0);
		hit_sound_play(entity, shot, kind);
		break;
	}
}

int lockon_last_frame = 0;
int lockon_frames = 0;
int gun_button_state = 0;
int flame_shot_frame = 0;	/* when the last flame left */
int shots_since_puff = 0;	/* every few shots leave a puff of smoke */

/* Takes a free slot for a charge in flight; 0 as well when all are taken. */
int charge_slot_allocate(void)
{
	int slot;

	for (slot = 0; slot < 32; slot++)
		if (charged_shot_slot_frames_left[slot] == 0) {
			charged_shot_slot_frames_left[slot] = 3;
			return slot;
		}
	return 0;
}

/* The mark around an entity the gun has locked on to: four dark triangles that make a diamond about its middle, each with a
   small blue arrow at its corner. */
void lockon_mark_draw(PlayerEntity *entity)
{
	SVECTOR center;
	int depth, corner, across, x, y, far_x, far_y;
	POLY_G3 *side;
	POLY_F3 *arrow;

	center.vx = center.vz = 0;
	center.vy = entity->middle.vy ? 0 : -((entity->height >> 1) + (entity->height >> 2));
	depth = entity_point_to_screen(entity, &center, (long *)&center);
	if (depth != 0) {
		for (corner = 0; corner < 4; corner++) {
			side = (POLY_G3 *)NextPrimitive;
			setPolyG3((POLY_G3 *)NextPrimitive);
			NextPrimitive += sizeof(POLY_G3);
			across = 3 - corner;
			side->x0 = center.vx;
			side->y0 = center.vy;
			x = center.vx;
			if (!(corner & 1))
				x += (corner - 1) * 22;
			side->x1 = x;
			y = center.vy;
			if (!(across & 1))
				y += (across - 1) * 11;
			side->y1 = y;
			far_x = center.vx;
			if (!(across & 1))
				side->x2 = far_x + (across - 1) * 22;
			else
				side->x2 = far_x;
			far_y = center.vy;
			if (!(corner & 1))
				side->y2 = far_y + (across - 2) * 11;
			else
				side->y2 = far_y;
			setRGB0(side, 0, 0, 0);
			setRGB1(side, 80, 80, 80);
			setRGB2(side, 80, 80, 80);
			setSemiTrans(side, 1);
			addPrim(&FrameOt[((depth >> 2) + 1) & 2047], side);
			arrow = (POLY_F3 *)NextPrimitive;
			setPolyF3((POLY_F3 *)NextPrimitive);
			NextPrimitive += sizeof(POLY_F3);
			if (!(corner & 1))
				x -= (corner - 1) * 4;
			if (corner & 1)
				y += (corner - 2) * 4 >> 1;
			arrow->x0 = !(corner & 1) ? x + (corner - 1) * 8 : x - 6;
			arrow->y0 = !(corner & 1) ? y + 3 : y + (corner - 2) * -4;
			arrow->x1 = !(corner & 1) ? x + (corner - 1) * 8 : x + 6;
			arrow->y1 = !(corner & 1) ? y - 3 : y + (corner - 2) * -4;
			arrow->x2 = x;
			if (!(corner & 1))
				arrow->x2 = x + (corner - 1) * -6;
			arrow->y2 = y;
			if (corner & 1)
				arrow->y2 = y + ((corner - 2) * 8 >> 1);
			setRGB0(arrow, 50, 50, 200);
			setSemiTrans(arrow, 1);
			addPrim(&FrameOt[(depth >> 2) & 2047], arrow);
		}
	}
}

/* Draws the marks on what the gun has locked on to, and forgets the dead. */
void lockon_draw(void)
{
	MATRIX matrix;	/* nothing uses it */
	int number;

	if (lockon_count() != 0) {
		PushMatrix();
		SetRotMatrix(&main_view_matrix);
		for (number = 0; number < 3; number++) {
			lockon_shown = locked_entities_array[number];
			if (lockon_shown != 0) {
				if (lockon_shown->dead != 0)
					locked_entities_array[number] = 0;
				else if (lockon_shown->on_screen != 0) {
					SetSpadStack(SPAD_STACK_ADDR);
					lockon_mark_draw(lockon_shown);
					ResetSpadStack();
				}
			}
		}
		PopMatrix();
	}
}

/* Every sixth frame in a row: the gun locks on to what is in front of the player, if it has not yet: the new one goes first in
   the list, which holds as many as there are shots, three at the most. */
void lockon_acquire(void)
{
	SVECTOR point;
	VECTOR direction;
	MATRIX matrix;	/* nothing uses it */
	PlayerEntity *entity;	/* the player, then the target */
	int number, last;

	if (lockon_last_frame != MainGameData->frames - 1)
		lockon_frames = 5;
	lockon_last_frame = MainGameData->frames;
	if (lockon_frames++ >= 5) {
		entity = MainGameData->player;
		if (MainGameData->mode == MODE_SWIM && entity->animation != 9 && entity->animation != 0 && entity->animation != 13
		    && entity->animation != 14) {
			point.vz = point.vx = 0;
			point.vy = -500;
		} else {
			point.vx = point.vy = 0;
			point.vz = 500;
		}
		PushMatrix();
		joint_point_place(MainGameData->player, &point, 0, &direction, 0);
		entity = weapon_target_acquire(&MainGameData->player->position, &direction, 500, KIND_LIVING, 2);
		if (entity != 0 && lockon_absent(entity) != 0) {
			sound_play(AMFX, 2, sound_volume_get(AMFX, 0, -1), -2);
			if (gun_ammunition >= 3)
				last = 2;
			else
				last = gun_ammunition - 1;
			for (number = last; number > 0; number--)
				locked_entities_array[number] = locked_entities_array[number - 1];
			locked_entities_array[0] = entity;
		}
		PopMatrix();
		lockon_frames = 0;
	}
}

/* what gun_buttons_read answers */
#define LASER_PRESSED 1
#define LASER_HELD 2
#define LASER_LET_GO 4
#define GUN_UP 8
#define GUN_PRESSED 16
#define GUN_HELD 32
#define GUN_LET_GO 64

/* What the two fire buttons do, the gun's before the laser's; without a gun the second gives a sound. */
int gun_buttons_read(void)
{
	int state, held, was_held, still_held;

	if (gun_number != 0 && (gun_button_state & (LASER_HELD | LASER_PRESSED)) == 0) {
		held = both_pads[0].buttons & PADRright;
		if (held != 0 || !(last_joypad_buttons[0].buttons & PADRright))
			state = held != 0 ? GUN_HELD : GUN_UP;
		else
			state = GUN_LET_GO;
		if (state != GUN_UP) {
			if (state == GUN_HELD && (gun_button_state & (GUN_HELD | GUN_PRESSED)) == 0)
				state = GUN_PRESSED;
			gun_button_state = state;
			return state;
		}
	} else if (!(last_joypad_buttons[0].buttons & PADRright) && both_pads[0].buttons & PADRright)
		sound_play(AMFX, 0, sound_volume_get(AMFX, 0, -1) * 325 >> 9, -2);
	was_held = last_joypad_buttons[0].buttons & PADRleft;
	return gun_button_state = was_held == 0 && both_pads[0].buttons & PADRleft ? LASER_PRESSED
	    : (still_held = both_pads[0].buttons & PADRleft) != 0 || was_held == 0 ? (still_held != 0 ? LASER_HELD : 0) : LASER_LET_GO;
}

/* The gun's sound rises with the charge: loud when the charging begins, then up to its old volume and note. */
#define charge_sound_play(weapon) { \
	int volume = sound_volume_get(BL01, 1, -1); \
	int start = volume * 75 >> 8; \
	sound_note_set(BL01, 1, 45, 0, 2); \
	sound_play(BL01, 1, start, -2); \
	sound_note_set(BL01, 1, 60, (weapon)->full_charge, 2); \
	sound_volume_set(BL01, 1, volume, (weapon)->full_charge, 2); \
}

/* What the two fire buttons do in this frame: the laser and the gun charge while theirs is held and shoot when it is let go
   or when they are full; a press in the pause behind a shot waits for the pause's end.  Two presses in a row give
   WEAPON_FLAME and WEAPON_FREEZE their other shot.  Returns what weapon_fire says, or 0. */
int weapon_charge_step(int unused_argument)
{
	Weapon *weapon;
	short state = gun_buttons_read();

	gun_charge_frame = MainGameData->frames;
	switch (state) {
	case GUN_PRESSED:
		if ((gun_number == WEAPON_FLAME && gun_ammunition >= 20) || (gun_number == WEAPON_FREEZE && gun_ammunition >= 10)) {
			if (MainGameData->frames - gun_second_press_frame > 30 && MainGameData->frames - gun_press_frame < 7) {
				gun_press_frame = 0;
				gun_pressed_twice = 1;
				gun_charge = 0;
				gun_second_press_frame = MainGameData->frames;
			} else {
				gun_press_frame = MainGameData->frames;
				if (gun_number == WEAPON_FLAME)
					charge_slot = charge_slot_allocate();
			}
		}
	case GUN_HELD:
		gun_shot_waits = 0;
		weapon = &weapons[gun_number];
		switch (gun_number) {
		case WEAPON_HEAT:
			if (gun_charge >= 0) {
				SetSpadStack(SPAD_STACK_ADDR);
				lockon_acquire();
				ResetSpadStack();
			}
			break;
		case WEAPON_FLAME:
			if (gun_pressed_twice == 1)
				weapon = &weapons[WEAPON_FIRE_BOMB];
			break;
		case WEAPON_FREEZE:
			if (gun_pressed_twice == 1)
				weapon = &weapons[WEAPON_ICE_BOMB];
			break;
		}
		if (weapon->shot_flags & SHOT_CHARGE_HEARD && gun_charge == 1)
			charge_sound_play(weapon);
		if (gun_charge >= weapon->full_charge) {
			if (!(weapon->shot_flags & SHOT_FIRES_WHEN_FULL))
				return 0;
			return weapon_fire(gun_number);
		}
		gun_charge++;
		return 0;
	case GUN_LET_GO:
		gun_effect_stop();
		weapon = &weapons[gun_number];
		switch (gun_number) {
		case WEAPON_FLAME:
			if (gun_pressed_twice == 1) {
				gun_pressed_twice = 0;
				return weapon_fire(WEAPON_FIRE_BOMB);
			}
			break;
		case WEAPON_FREEZE:
			if (gun_pressed_twice == 1) {
				gun_pressed_twice = 0;
				return weapon_fire(WEAPON_ICE_BOMB);
			}
			break;
		}
		if (gun_charge < 0) {
			if (weapon->shot_flags & SHOT_PRESS_WAITS)
				gun_shot_waits = 1;
			lockon_clear();
			return 0;
		}
		return weapon_fire(gun_number);
	case 0:
		if (gun_number != 0 && gun_charge < 0 && ++gun_charge == 0 && gun_shot_waits != 0) {
			gun_shot_waits = 0;
			return weapon_fire(gun_number);
		}
		if (laser_charge != 0) {
			if (laser_charge >= 0)
				break;
			if (++laser_charge != 0)
				return 0;
		}
		if (laser_shot_waits == 0)
			return 0;
		laser_shot_waits = 0;
		return weapon_fire(WEAPON_LASER);
	case LASER_PRESSED:
		if (laser_charge >= 0)
			return weapon_fire(WEAPON_LASER);
		laser_charge++;
		if (weapons[WEAPON_LASER].shot_flags & SHOT_PRESS_WAITS) {
			laser_shot_waits = 1;
			return 0;
		}
		break;
	case LASER_HELD:
		if (laser_shot_waits != 0 && laser_charge >= 0) {
			laser_shot_waits = 0;
			return weapon_fire(WEAPON_LASER);
		}
		weapon = &weapons[WEAPON_LASER];
		if (weapon->shot_flags & SHOT_CHARGE_HEARD && laser_charge == 1)
			charge_sound_play(weapon);
		if (laser_charge >= weapon->full_charge) {
			if (!(weapon->shot_flags & SHOT_FIRES_WHEN_FULL))
				return 0;
			return weapon_fire(WEAPON_LASER);
		}
		laser_charge++;
		return 0;
	case LASER_LET_GO:
		if (laser_charge >= 15)
			return weapon_fire(WEAPON_LASER);
		if (laser_charge <= 0)
			return 0;
		laser_charge = -weapons[WEAPON_LASER].pause;
		gun_effect_stop();
		break;
	}
	return 0;
}

/* For a hit by the charged laser that leaves the entity no health: how high the part that was hit spurts (class_part_height); else 0. */
int hit_bonus_field(PlayerEntity *entity, int hit, int damage)
{
	int part;

	if ((hit & 0xFF) == 1) {
		part = hit >> 16 & 0xFF;
		if ((hit >> 8 & 0xFF) != 0 && entity->health <= damage)
			return class_part_height(entity, part);
	}
	return 0;
}

/* What a hit by the laser tears off that would leave the entity no health: the joint in the lowest byte, how often it spurts above it; else 0. */
int hit_strength(PlayerEntity *entity, int contact, int damage)
{
	int part;

	if ((contact & 0xFF) == WEAPON_LASER) {
		part = contact >> 16 & 0xFF;
		if (class_part_height(entity, part) != 0 && damage >= entity->health)
			return class_part_spurts(entity, part) << 8 | class_part_joint(entity, part);
	}
	return 0;
}

/* Turns a shot towards the nearest living thing its weapon can hit that lies near enough to its way (reach: the square of the
   distance it may lie beside it, more the farther it is); the entity, or 0 when the shot flies on as before. */
PlayerEntity *homing_scan(VECTOR *position, VECTOR *direction, int shot, int reach)
{
	PlayerEntity *entity, *found = 0;
	Weapon *weapon = &weapons[shot & 0xFF];
	VECTOR way, flat;
	int nearest = 666666666;
	int speed = weapon->speed;
	int kinds = weapon->shot_flags & SHOT_ENEMYS ? KIND_PLAYER : KIND_LIVING;
	int distance, bonus;

	for (entity = MainGameData->entities; entity != 0; entity = entity->sibling) {
		if (entity->contact_kind & kinds && entity->health > 0 && !entity->dead) {
			vector_difference(position, &entity->position, &way);
			distance = vector_length_squared(&way);
			if (distance < nearest) {
				if (kinds != KIND_PLAYER && (bonus = hit_bonus_field(entity, shot, weapon->damage)) != 0)
					way.vy -= bonus;
				else
					way.vy = entity->middle.vy ? way.vy : way.vy - ((entity->height >> 1) + (entity->height >> 2));
				flat = way;
				flat.vy = 0;
				if (way.vy < vector_scale_to(&flat, speed)
				    && ground_distance_squared_clamped(&flat, direction) - reach < (flat.vx * flat.vx + flat.vz * flat.vz) * 81 >> 12) {
					vector_scale_to(&way, speed);
					nearest = distance;
					*direction = way;
					found = entity;
				}
			}
		}
	}
	return found;
}

/* The nearest living entity of these kinds that a shot flying this way meets, or 0; mode 1: in any direction, 2: only one
   the gun has not locked on to. */
PlayerEntity *weapon_target_acquire(VECTOR *position, VECTOR *velocity, short range, short kinds, int mode)
{
	PlayerEntity *entity, *found = 0;
	VECTOR way;
	int nearest = 666666666;
	int distance;

	vector_scale_to(velocity, range);
	for (entity = MainGameData->entities; entity != 0; entity = entity->sibling)
		if (entity->contact_kind & kinds && entity->health > 0 && entity->dead == 0 && (mode != 2 || lockon_absent(entity) != 0)) {
			vector_difference(position, &entity->position, &way);
			distance = vector_length_squared(&way);
			if (distance < nearest) {
				way.vy = 0;
				if (vector_scale_to(&way, range) != 0)
					if (mode == 1) {
						nearest = distance;
						found = entity;
					} else if (ground_distance_squared_clamped(&way, velocity) < (way.vx * way.vx + way.vz * way.vz) >> 1) {
						nearest = distance;
						found = entity;
					}
			}
		}
	return found;
}

/* A shot leaves faster by boost / 4096, with an effect of its own. */
void shot_boost(PlayerEntity *shot, int boost, int effect, int scale)
{
	if (effect != 0) {
		shot->effects = effect_spawn(effect, &shot->position, 0);
		if (scale != 0)
			sprite_effect_rescale(shot->effects, scale);
	}
	shot->velocity.vx += shot->velocity.vx * boost >> 12;
	shot->velocity.vy += shot->velocity.vy * boost >> 12;
	shot->velocity.vz += shot->velocity.vz * boost >> 12;
}

/* A shot under water sounds dull. */
void underwater_shot_sound_play(PlayerEntity *shot)
{
	if (MainGameData->player->surface_height < shot->position.vy)
		entity_3d_sound_apply(shot, BL01, 56);
}

/* A turn by chance, at most half of range / 4096 to either side. */
#define random_turn(range) (rand() % ((range) >> 12) - ((range) >> 13))
/* The first marker of an entity's class: with the frame -1 it names the sound of its shots. */
#define class_marker(entity) \
	(entity_classes[(entity)->class_index].marker_count > 0 ? &entity_class_motion_list[entity_classes[(entity)->class_index].markers_start].marker : &animation_marker_for_none)

/* Fires a shot of a weapon (the higher bytes: for the lasers the colour and its variant, for others red, green and blue in the
   highest) from this place at the shooter's joint, or, without a shooter, with this velocity.  It leaves along the joint's y axis
   (or z), turned to its target when the weapon seeks one; the shots of the enemies go astray, the first three while the shooter
   is not seen widely.  A shot whose way is blocked at once is marked.  Then come the weapon's effects at the muzzle, the shot's
   script and its sound.  Returns the shot. */
PlayerEntity *particles_spawn(PlayerEntity *shooter, int weapon, int joint, SVECTOR *offset)
{
	SVECTOR muzzle;
	SVECTOR direction;
	MATRIX matrix;
	VECTOR unused;	/* nothing uses it */
	long value;
	short pitch, heading;
	int red, green, blue;
	int kind = weapon & 0xFF, colour = weapon >> 8 & 0xFF, variant = weapon >> 16 & 0xFF;
	int small = 0;
	int reach = 0;
	int misfires, frames, effect, wide_shots, flags, range;
	GpThread *light;
	u_char *rgb;
	Weapon *gun;
	PlayerEntity *shot;

	if (kind < 1 || kind > 31)
		return 0;
	gun = &weapons[kind];
	shot = entity_spawn(0, gun->model);
	if (shot == 0)
		return 0;
	shot->flags |= ENTITY_NOT_PUT_BACK;
	if (shooter == 0) {
		shot->velocity.vx = offset->vx;
		shot->velocity.vy = offset->vy;
		shot->velocity.vz = offset->vz;
	} else {
		entity_joint_matrix(shooter, &matrix, gun->shot_flags & SHOT_ENEMYS ? joint : shooter->gun_joint);
		PushMatrix();
		SetTransMatrix(&matrix);
		SetRotMatrix(&matrix);
		if (offset != 0)
			RotTrans(offset, &shot->position, &value);
		else {
			muzzle.vy = gun->muzzle_distance;
			muzzle.vx = muzzle.vz = 0;
			RotTrans(&muzzle, &shot->position, &value);
		}
		if (gun->shot_flags & SHOT_ALONG_Z) {
			direction.vz = gun->speed;
			direction.vy = direction.vx = 0;
		} else {
			direction.vy = gun->speed;
			direction.vz = direction.vx = 0;
		}
		RotTrans(&direction, &shot->velocity, &value);
		shot->velocity.vx -= matrix.t[0];
		shot->velocity.vy -= matrix.t[1];
		shot->velocity.vz -= matrix.t[2];
		if (gun->shot_flags & SHOT_SEEKS && (shooter != MainGameData->player || !(both_pads[0].buttons & PADL1))) {
			if (colour != 0 && kind == WEAPON_LASER)
				reach = 15000;
			shot->other = homing_scan(&shot->position, &shot->velocity, weapon, reach);
		} else if (gun->shot_flags & SHOT_TAKES_TARGET)
			shot->other = weapon_target_acquire(&shot->position, &shot->velocity, gun->speed, gun->shot_flags & SHOT_ENEMYS ? KIND_PLAYER : KIND_LIVING, 0);
		if (gun->shot_flags & SHOT_ENEMYS) {
			if ((shooter != 0 && shooter->flags & ENTITY_NO_LEVEL) || MainGameData->player->flags & ENTITY_SHOTS_MISFIRE) {
				gp_thread_arguments_push(gp_spawn_named(shot, "misfire", "OBJ", 0), 1, 0);
				PopMatrix();
				return shot;
			}
			frames = class_shot_frames(shooter);
			if (frames == 0)
				frames = 100;
			flags = shooter->flags;
			if (shooter != 0) {
				if (shooter->on_screen == 0) {
					wide_shots = (flags & ENTITY_WIDE_SHOTS) / 4;
					if (wide_shots < 3) {
						wide_shots++;
						shooter->flags = flags & ~ENTITY_WIDE_SHOTS | wide_shots * 4;
						direction.vx = random_turn(frames * 4480);
						direction.vy = random_turn(frames * 24000);
						direction.vz = 0;
					} else {
						direction.vx = random_turn(frames * 4480);
						direction.vy = random_turn(frames * 13440);
						direction.vz = 0;
					}
				} else {
					range = frames * 4480;
					shooter->flags = flags & ~ENTITY_WIDE_SHOTS;
					direction.vx = random_turn(range);
					direction.vy = random_turn(range);
					direction.vz = 0;
				}
			}
			RotMatrix(&direction, &matrix);
			direction.vx = shot->velocity.vx;
			direction.vy = shot->velocity.vy;
			direction.vz = shot->velocity.vz;
			matrix.t[0] = matrix.t[1] = matrix.t[2] = 0;
			SetRotMatrix(&matrix);
			SetTransMatrix(&matrix);
			RotTrans(&direction, &shot->velocity, &value);
		}
		PopMatrix();
		if (gun->model != 0 || gun->shot_flags & SHOT_TURNED) {
			vector_angles(&shot->velocity, &pitch, &heading);
			shot->rotation.vx = pitch;
			if (shot->velocity.vy > 0)
				shot->rotation.vx = pitch * -1;
			shot->rotation.vy = heading;
			shot->rotation.vz = 0;
		}
	}
	shot->height = shot->width = shot->ray_radius = 80;
	shot->contact_kind = gun->shot_flags & SHOT_ENEMYS ? KIND_ENEMY_SHOT : KIND_SHOT;
	shot->health = 0;
	if (gun->shot_flags & SHOT_ENEMYS && shooter != 0 && (value = class_shot_damage(shooter)) != 0)
		shot->contact_damage = value;
	else
		shot->contact_damage = gun->damage;
	if (shooter != 0) {
		VECTOR start, ray;
		int to, from;

		if (shooter == MainGameData->player) {
			start.vx = shooter->position.vx;
			start.vy = shot->position.vy;
			start.vz = shooter->position.vz;
			ray.vx = shot->position.vx - start.vx;
			ray.vy = shot->position.vy - start.vy;
			ray.vz = shot->position.vz - start.vz;
		} else {
			start.vx = shot->position.vx - (shot->velocity.vx >> 3);
			start.vy = shot->position.vy - (shot->velocity.vy >> 3);
			start.vz = shot->position.vz - (shot->velocity.vz >> 3);
			ray.vx = MainGameData->player->position.vx - shot->position.vx;
			to = MainGameData->player->position.vy;
			from = shot->position.vy;
			ray.vy = MainGameData->player->middle.vy == 0
			    ? to - ((MainGameData->player->height >> 1) + (MainGameData->player->height >> 2)) - from : to - from;
			ray.vz = MainGameData->player->position.vz - shot->position.vz;
		}
		if (level_ray_test(&start, &ray, RAY_SHOT, 1) != 0)
			shot->as.shot.blocked = 1;
		else {
			near_entities_collect(shot, MainGameData->active_entities);
			if (near_entities_ray_test(&start, &ray, RAY_SHOT, 1) != 0)
				shot->as.shot.blocked = 1;
		}
	}
	misfires = 0;
	if (gun->shot_flags & SHOT_NOT_UNDER_WATER)
		misfires = MainGameData->player->surface_height < shot->position.vy;
	if (misfires)
		gun_charge = laser_charge = -3;
	switch (kind) {
	case WEAPON_RAPID:
		if ((shots_since_puff++ & 7) == 0) {
			sprite_spawn(1, &shot->position, 16, 0);
			sprite_spawn(9, &shot->position, 8, 0);
		}
		light = gp_spawn_named(MainGameData->player, "light", "OBJ", 0);
		rgb = effect_colours[colour + variant];
		gp_thread_arguments_push(light, 3, rgb[0], rgb[1], rgb[2]);
	case WEAPON_LASER:
		if (kind == WEAPON_LASER) {
			effect = coloured_effect_spawn(5, &shot->position, 0, 30, colour, variant);
			sprite_colour_get_by_handle(effect, &red, &green, &blue);
			gp_thread_arguments_push(gp_spawn_named(MainGameData->player, "light", "OBJ", 0), 3, red, green, blue);
		}
		if ((colour != 0 || variant != 0) && kind == WEAPON_LASER)
			shot->as.shot.trail_flags = TRAIL_PIECES;
		shot->as.shot.flight_time = kind == WEAPON_RAPID ? 15 : 20;
		shot->contact_damage += gun->damage * (colour + variant);
		sound_note_set(BL01, variant + 28, sound_note_get(BL01, variant + 28, -1) - colour * 3, 0, 2);
		sound_play(BL01, variant + 28, sound_volume_get(BL01, variant + 28, -1) * (colour * 10 + 90) * 5 >> 9, -2);
		underwater_shot_sound_play(shot);
		idle_line_play();
		break;
	case WEAPON_NUKE:
		if (misfires) {
			shot->hidden = 1;
			emitter_colour_set(sprite_spawn(8, &shot->position, 12, 0), 170, 170, 170);
			break;
		}
		shot_boost(shot, colour * 98, 4, 15);
		sprite_colour_set_by_handle(shot->effects, 140, 100, 0);
		shot->velocity.vy -= 200;
		gp_thread_arguments_push(gp_spawn_named(MainGameData->player, "light", "OBJ", 0), 3, 140, 100, 0);
		break;
	case WEAPON_INSTA:
		if (misfires)
			break;
		shot_boost(shot, colour * 546, 0, 0);
		break;
	case WEAPON_FIRE_BOMB:
		if (misfires)
			break;
		shot_boost(shot, colour * 82, 2, 18);
		shot->velocity.vy -= 250;
		gp_thread_arguments_push(gp_spawn_named(MainGameData->player, "light", "OBJ", 0), 3, 180, 180, 0);
		break;
	case WEAPON_ICE_BOMB:
		if (misfires)
			break;
		shot_boost(shot, colour * 82, 7, 18);
		sprite_colour_set_by_handle(shot->effects, 150, 150, 250);
		shot->velocity.vy -= 250;
		gp_thread_arguments_push(gp_spawn_named(MainGameData->player, "light", "OBJ", 0), 3, 0, 0, 180);
		break;
	case WEAPON_EGG:
		shot->as.egg.hostile = 1;
		break;
	case WEAPON_ENEMY_FIRE_BOMB:
		shot_boost(shot, rand() & 3 | 328, 2, 18);
		shot->velocity.vy -= (rand() & 127) + 70;
		break;
	case WEAPON_ENEMY_ICE_BOMB:
		shot_boost(shot, rand() & 3 | 328, 7, 18);
		sprite_colour_set_by_handle(shot->effects, 100, 100, 255);
		shot->velocity.vy -= (rand() & 127) + 70;
		break;
	case WEAPON_JELLO:
		shot->velocity.vy -= 250;
		break;
	case WEAPON_FLAME:
		if (!misfires) {
			shot->effects = effect_spawn(11, &shot->position, 0);
			sprite_effect_rescale(shot->effects, 20);
			if (flame_shot_frame >= MainGameData->frames - 4 && ++shots_since_puff < 6)
				shot->as.flame.only_seen = 1;
			else {
				sprite_spawn(14, &shot->position, 2, 0);
				shots_since_puff = 0;
			}
			gp_thread_arguments_push(gp_spawn_named(MainGameData->player, "flash", "OBJ", 0), 3, 150, 100, 0);
		}
		flame_shot_frame = MainGameData->frames;
		break;
	case WEAPON_FREEZE:
	case WEAPON_ENEMY_FREEZE:
		sprite_spawn(16, &shot->position, 4, 0);
		gp_thread_arguments_push(gp_spawn_named(shooter, "flash", "OBJ", 0), 3, 50, 50, 230);
		break;
	case WEAPON_MEGA:
		shot->effects = effect_spawn(4, &shot->position, 0);
		sprite_effect_rescale(shot->effects, 30);
		break;
	case WEAPON_HEAT:
		gp_thread_arguments_push(gp_spawn_named(MainGameData->player, "light", "OBJ", 0), 3, 150, 80, 0);
		shot->other = locked_entities_array[0];
		if ((shot->second_target = locked_entities_array[1]) == 0 || (shot->third_target = locked_entities_array[2]) == 0)
			MainGameData->player->flags |= 0x200;	/* ENTITY_SPEAKS in others; in the player nothing asks for it */
		lockon_clear();
		break;
	case WEAPON_HEAT_ONE:
		MainGameData->player->flags |= 0x200;	/* as above */
		break;
	case WEAPON_ENEMY_HEAT:
		if (shooter->contact_damage == 672)
			gp_event_post(MainGameData->player, EVENT_STRONG_SHOT, 0);
		shot->other = MainGameData->player;
		gp_thread_arguments_push(gp_spawn_named(shooter, "light", "OBJ", 0), 3, 150, 80, 0);
		break;
	case WEAPON_SMALL_SEEKER:
		small = 1;
	case WEAPON_MEAT_SEEKER:
	case WEAPON_FIREBALL:
	case WEAPON_QUIET_FIREBALL:
		shot->effects = (short)(effect_spawn(2, &shot->position, 0) << 8 | effect_spawn(22, &shot->position, 0));
		sprite_effect_rescale(packed_byte(shot->effects, 1), 10 >> small);
		sprite_effect_rescale(packed_byte(shot->effects, 0), 20 >> small);
		sprite_record_scale_set(packed_byte(shot->effects, 0), 0);
		if ((weapon & ~0xFF) == 0)
			weapon |= 150 << 24 | 90 << 16;
		break;
	case WEAPON_SPEAR:
		shot->scale.vx = shot->scale.vy = shot->scale.vz = 8192;
		if (MainGameData->camera->surface_height <= MainGameData->camera->position.vy) {
			gp_spawn_named(MainGameData->player, "RANDBUB", "OBJ", 0);
			sprite_spawn(0, &shot->position, 8, 0);
		}
		shot->as.shot.flight_time = 60;
		break;
	case WEAPON_PHLEGM:
		if ((weapon & ~0xFF) == 0)
			weapon |= 130 << 16 | 150 << 8;
		if ((shot->effects = effect_spawn(7, &shot->position, 0)) != 0) {
			sprite_effect_rescale(shot->effects, 35);
			sprite_colour_set_by_handle(shot->effects, 0, 0, weapon >> 8 & 0xFF);
		}
		shot->effects |= effect_spawn(6, &shot->position, 0) << 8;
		if ((shot->effects >> 8 & 0xFF) != 0) {
			sprite_effect_rescale(shot->effects >> 8 & 0xFF, 30);
			sprite_colour_set_by_handle(packed_byte(shot->effects, 1), 100, weapon >> 16 & 0xFF, 0);
		}
		break;
	case WEAPON_GLOW:
		if (shot->as.shot.blocked != 0)
			break;
		shot->as.shot.flight_time = 35;
		shot->as.shot.emitter = sprite_spawn(1, &shot->position, 30, 0);
		shot->effects = (short)(effect_spawn(11, &shot->position, 0) << 8 | effect_spawn(22, &shot->position, 0));
		sprite_effect_rescale(packed_byte(shot->effects, 1), 10);
		sprite_effect_rescale(packed_byte(shot->effects, 0), 20);
		sprite_colour_set_by_handle(packed_byte(shot->effects, 0), red = packed_byte((u_int)weapon, 3), green = packed_byte(weapon, 2), blue = packed_byte(weapon, 1));
		sprite_colour_set_by_handle(packed_byte(shot->effects, 1), red >> 1, green >> 1, blue >> 1);
		emitter_colour_set(shot->as.shot.emitter, blue + (blue >> 1), green + (green >> 1), red + (red >> 1));
		sprite_record_scale_set(packed_byte(shot->effects, 0), 0);
		break;
	case WEAPON_PLASMA:
		if (shot->as.shot.blocked != 0)
			break;
		shot->as.shot.flight_time = 50;
		sprite_spawn(11, &shot->position, 16, 0);
		red = (u_int)weapon >> 24;
		green = weapon >> 16 & 0xFF;
		blue = weapon >> 8 & 0xFF;
		if ((shot->effects = effect_spawn(7, &shot->position, 0)) != 0) {
			sprite_effect_rescale(shot->effects, 18);
			sprite_colour_set_by_handle(shot->effects, red, green, blue);
		}
		shot->effects |= effect_spawn(6, &shot->position, 0) << 8;
		if ((shot->effects >> 8 & 0xFF) != 0) {
			sprite_effect_rescale(shot->effects >> 8 & 0xFF, 15);
			sprite_colour_set_by_handle(packed_byte(shot->effects, 1), blue, green, red);
		}
		if (shooter != 0)
			gp_thread_arguments_push(gp_spawn_named(shooter, "light", "OBJ", 0), 3, red, green, blue);
		break;
	case WEAPON_PUFF_PISTOL:
		sprite_spawn(11, &shot->position, 16, 0);
	case WEAPON_PISTOL:
		if (shot->as.shot.blocked != 0)
			break;
		shot->as.shot.flight_time = 20;
		shot->as.shot.trail_flags = TRAIL_PIECES;
		effect = effect_spawn(5, &shot->position, 0);
		sprite_effect_rescale(effect, 15);
		if ((weapon & ~0xFF) == 0)
			weapon |= 200 << 16 | 100 << 8;
		red = (u_int)weapon >> 24;
		green = weapon >> 16 & 0xFF;
		blue = weapon >> 8 & 0xFF;
		sprite_colour_set_by_handle(effect, red, green, blue);
		if (shooter != 0)
			gp_thread_arguments_push(gp_spawn_named(shooter, "light", "OBJ", 0), 3, red, green, blue);
		break;
	case WEAPON_LIGHTNING:
		if (shot->as.shot.blocked != 0)
			break;
		shot->effects = (short)(effect_spawn(30, &shot->position, 0) << 8 | effect_spawn(31, &shot->position, 0));
		sprite_effect_rescale(packed_byte(shot->effects, 1), 35);
		sprite_effect_rescale(packed_byte(shot->effects, 0), 40);
		sprite_colour_set_by_handle(packed_byte(shot->effects, 1), 100, 150, 150);
		sprite_colour_set_by_handle(packed_byte(shot->effects, 0), 150, 100, 150);
		sprite_record_scale_set(packed_byte(shot->effects, 0), 0);
	case WEAPON_BOLT:
		shot->as.shot.flight_time = kind == WEAPON_LIGHTNING ? 40 : 20;
		if (shot->as.shot.blocked != 0)
			break;
		shot->as.shot.trail_flags = TRAIL_PIECES;
		effect = effect_spawn(5, &shot->position, 0);
		sprite_effect_rescale(effect, 15);
		if ((weapon & ~0xFF) == 0)
			weapon |= 150 << 24 | 90 << 16;
		red = (u_int)weapon >> 24;
		green = weapon >> 16 & 0xFF;
		blue = weapon >> 8 & 0xFF;
		sprite_colour_set_by_handle(effect, red, green, blue);
		if (shooter != 0)
			gp_thread_arguments_push(gp_spawn_named(shooter, "light", "OBJ", 0), 3, red, green, blue);
		if (shot->effects == 0) {
			shot->effects = (short)(effect_spawn(11, &shot->position, 0) << 8 | effect_spawn(22, &shot->position, 0));
			sprite_effect_rescale(packed_byte(shot->effects, 1), 10);
			sprite_effect_rescale(packed_byte(shot->effects, 0), 20);
			sprite_colour_set_by_handle(packed_byte(shot->effects, 1), red >> 1, green >> 1, blue >> 1);
			sprite_colour_set_by_handle(packed_byte(shot->effects, 0), red, green, blue);
			sprite_record_scale_set(packed_byte(shot->effects, 0), 0);
		}
		break;
	case WEAPON_ENEMY_FLAME:
		shot->effects = effect_spawn(11, &shot->position, 0);
		sprite_effect_rescale(shot->effects, 20);
		if (MainGameData->frames & 3)
			shot->as.flame.only_seen = 1;
		break;
	}
	shot->weapon = weapon;
	shot->as.shot.speed = gun->speed;
	gun_textures_attach(shot, kind);
	if (misfires)
		gp_thread_arguments_push(gp_spawn_named(shot, "misfire", "OBJ", 0), 1, 1);
	else
		gp_spawn_named(shot, gun->script, "OBJ", 0);
	if (!misfires && shots_silent == 0 && player_held_animation == 0 && shooter != 0 && ((gun->shot_flags & SHOT_ENEMYS) == 0 || shot->as.shot.blocked == 0)) {
		PlayerEntity *source = shooter == MainGameData->player ? 0 : shooter;
		int bank = 0;
		short sound;
		EntitySound *playing;

		if (gun->shot_sound & CLASS_SOUND) {
			if (shooter->class_index >= 0) {
				sound = class_marker(shooter)->parameter;
				if (class_marker(shooter)->frame != -1)
					sound = -1;
			} else
				sound = -1;
			if (sound != -1 || gun->shot_sound & NO_SOUND)
				bank = level_enemy_bank();
			else {
				sound = gun->shot_sound & 0xFF;
				bank = gun->sound_bank;
			}
		} else if (gun->shot_sound & NO_SOUND)
			sound = -1;
		else {
			sound = gun->shot_sound & 0xFF;
			bank = gun->sound_bank;
		}
		if (sound != -1) {
			underwater_shot_sound_play(shot);
			if (gun->shot_flags & SHOT_LONG_SOUND) {
				playing = sound_list_find(shooter->sounds, SOUND_DOPPLER);
				if (playing == 0)
					playing = entity_sound_attach(&shooter->sounds, bank, sound, SOUND_DOPPLER);
				if (playing != 0)
					playing->timer = gun->pause + 5;
			} else
				entity_3d_sound_apply(source, bank, sound);
		}
	}
	shot->culled = 0;
	return shot;
}

/* The player as a chicken lays an egg, one at a time. */
void chicken_egg_drop(void)
{
	VECTOR place;	/* nothing uses it */
	SVECTOR offset, *point = &offset;
	PlayerEntity *egg;

	if (MainGameData->eggs_out <= 0) {
		egg = entity_spawn(0, "KFCEGG");
		if (egg != 0 && named_node_lookup("CHICKEN") != 0) {
			gp_spawn_named(egg, "EGG", "OBJ", 0);
			egg->as.egg.hostile = 0;
			MainGameData->eggs_out++;
			offset.vx = 0;
			offset.vy = -300;
			offset.vz = -300;
			joint_point_place(MainGameData->player, point, 1, &egg->position, 0);
		}
	}
}

int flame_last_frame = -1;
int beam_last_frame = 0;
int beam_length = 0;

/* Draws a shot as a bright point with a tail: two triangles, one in the other, from where it is to trail_length steps behind it, and
 * with TRAIL_PIECES, up to ten pieces of tail behind them that fade out.  Its colour is in the upper bytes of the
 * weapon, or for WEAPON_LASER and WEAPON_RAPID in effect_colours. */
void shot_trail_draw(PlayerEntity *shot)
{
	SVECTOR corners[5];	/* the point, then the two or four corners behind it */
	int depths[3];
	u_int weapon = shot->weapon;
	short sideways;
	int red, green, blue, width, depth, number, count, next_red, next_green, next_blue;
	POLY_G3 *point;
	POLY_F3 *inner;
	POLY_G4 *piece;
	u_char *rgb;
	int variant = packed_byte(weapon, 2);
	int colour = packed_byte(weapon, 1);
	int length = shot->as.shot.trail_length;

	if (packed_byte(weapon, 0) == WEAPON_LASER || packed_byte(weapon, 0) == WEAPON_RAPID) {
		rgb = effect_colours[colour + variant];
		red = rgb[0];
		green = rgb[1];
		blue = rgb[2];
	} else {
		red = packed_byte(weapon, 3);
		green = packed_byte(weapon, 2);
		blue = packed_byte(weapon, 1);
	}
	PushMatrix();
	corners[0].vx = shot->position.vx - MainGameData->view_position.vx;
	corners[0].vy = shot->position.vy - MainGameData->view_position.vy;
	corners[0].vz = shot->position.vz - MainGameData->view_position.vz;
	corners[1] = corners[0];
	corners[1].vx -= length * shot->trail_position.vx;
	corners[1].vy -= length * shot->trail_position.vy;
	corners[1].vz -= length * shot->trail_position.vz;
	corners[2] = corners[1];
	sideways = abs(shot->trail_position.vx) > abs(shot->trail_position.vz);
	if (sideways) {
		width = length * 13;
		corners[1].vz += width;
		corners[2].vz -= width;
	} else {
		width = length * 13;
		corners[1].vx += width;
		corners[2].vx -= width;
	}
	gte_ldv3c(corners);
	gte_rtpt();
	gte_stsz3c(depths);
	depth = depths[0];
	if (depth > depths[1])
		depth = depths[1];
	if (depth > 10) {
		point = (POLY_G3 *)NextPrimitive;
		setPolyG3((POLY_G3 *)NextPrimitive);
		NextPrimitive += sizeof(POLY_G3);
		gte_stsxy3_g3(point);
		setRGB1(point, 0, 0, 0);
		setRGB2(point, 0, 0, 0);
		setRGB0(point, red >> 1, green >> 1, blue >> 1);
		SetSemiTrans(point, 1);
		addPrim(&FrameOt[(depth >> 3) & 2047], point);
		if (sideways) {
			corners[1].vz += 15 - width;
			corners[2].vz -= 15 - width;
		} else {
			corners[1].vx += 15 - width;
			corners[2].vx -= 15 - width;
		}
		gte_ldv3c(corners);
		gte_rtpt();
		inner = (POLY_F3 *)NextPrimitive;
		setPolyF3((POLY_F3 *)NextPrimitive);
		NextPrimitive += sizeof(POLY_F3);
		gte_stsxy3_f3(inner);
		setRGB0(inner, red, green, blue);
		SetSemiTrans(inner, 1);
		addPrim(&FrameOt[(depth >> 3) & 2047], inner);
	}
	if (shot->as.shot.trail_flags & TRAIL_PIECES) {
		corners[0].vx -= length * shot->trail_position.vx;
		corners[0].vy -= length * shot->trail_position.vy;
		corners[0].vz -= length * shot->trail_position.vz;
		if (shot->as.shot.trail_pieces > 10)
			shot->as.shot.trail_pieces = 10;
		count = shot->as.shot.trail_pieces;
		next_red = red * count * 409 >> 12;
		next_green = green * count * 409 >> 12;
		next_blue = blue * count * 409 >> 12;
		for (number = count - 1; number >= 0; number--) {
			piece = (POLY_G4 *)NextPrimitive;
			setPolyG4((POLY_G4 *)NextPrimitive);
			NextPrimitive += sizeof(POLY_G4);
			corners[1] = corners[2] = corners[0];
			if (sideways) {
				corners[1].vz += 30;
				corners[2].vz -= 30;
			} else {
				corners[1].vx += 30;
				corners[2].vx -= 30;
			}
			corners[3] = corners[0];
			corners[3].vx -= shot->trail_position.vx;
			corners[3].vy -= shot->trail_position.vy;
			corners[3].vz -= shot->trail_position.vz;
			corners[4] = corners[3];
			if (sideways) {
				corners[3].vz += 30;
				corners[4].vz -= 30;
			} else {
				corners[3].vx += 30;
				corners[4].vx -= 30;
			}
			depth = quad_project_second(piece, &corners[1], 1) - 120;
			if (depth > 10) {
				SetSemiTrans(piece, 1);
				setRGB0(piece, next_red, next_green, next_blue);
				setRGB1(piece, next_red, next_green, next_blue);
				next_red = red * number * 409 >> 12;
				next_green = green * number * 409 >> 12;
				next_blue = blue * number * 409 >> 12;
				setRGB2(piece, next_red, next_green, next_blue);
				setRGB3(piece, next_red, next_green, next_blue);
				addPrim(&FrameOt[(depth >> 3) & 2047], piece);
			}
			corners[0].vx -= shot->trail_position.vx;
			corners[0].vy -= shot->trail_position.vy;
			corners[0].vz -= shot->trail_position.vz;
		}
	}
	PopMatrix();
}

/* The parts of an amount for the charge (0 to 15) and for what is missing to a full one; and one of three values by the laser's level. */
#define charged(amount) ((charge) * 273 * (amount) >> 12)	/* 273: 4096 / 15 */
#define uncharged(amount) ((15 - charge) * 273 * (amount) >> 12)
#define of_level(second, first, none) (laser_level == 2 ? (second) : laser_level != 0 ? (first) : (none))

/* Sizes and colours the three sprites of the laser gun's light (their handles are the bytes of `handles`) after its charge,
   from 0 to 15, and its level; now and then a light in the colour of the last one is spawned. */
void laser_light_recolour(int handles)
{
	short charge = laser_charge > 0 ? laser_charge : 1;
	int red, green, blue;

	sprite_effect_rescale(handles & 0xFF, laser_charge + 8);
	sprite_effect_rescale(handles >> 8 & 0xFF, laser_charge + 10);
	sprite_effect_rescale(handles >> 16 & 0xFF, laser_charge > 0 ? laser_charge * 2 + 34 : 20);
	sprite_colour_set_by_handle(handles & 0xFF,
	    of_level(charged(150), uncharged(100), 150 - charged(50)),
	    of_level(charged(50) + 100, 150 - charged(50), charged(150)),
	    of_level(charged(50) + 100, charged(100), 0));
	sprite_colour_set_by_handle(handles >> 8 & 0xFF,
	    of_level(charged(50) + 50, 50, 250 - charged(200)),
	    of_level(charged(50) + 50, 250 - charged(200), charged(200) + 50),
	    of_level(250 - charged(150), charged(100) + 150, charged(100) + 50));
	sprite_colour_set_by_handle(handles >> 16 & 0xFF,
	    of_level(charged(100), uncharged(80), 80),
	    of_level(charged(100), uncharged(80), charged(80)),
	    of_level(charged(20) + 80, charged(80), 0));
	if (laser_charge == 1 || (laser_charge > 0 && (MainGameData->frames & 3) == 0)) {
		if (sprite_colour_get_by_handle(handles >> 16 & 0xFF, &red, &green, &blue) != 0)
			gp_thread_arguments_push(gp_spawn_named(MainGameData->player, "light", "OBJ", 0), 3, red, green, blue);
	}
}

/* A flame of the player's keeps the place it was at a frame ago in its slot; from then on it can have a second flame halfway
   between the two.  Returns 1 when there is a last place, 0 for a new one.  The first one in a frame lets the slots age. */
short flame_trail_tick(PlayerEntity *flame)
{
	VECTOR *last;
	VECTOR middle, spare;	/* nothing uses spare */
	int red, green, blue;
	u_long weapon = flame->weapon;
	u_long slot = weapon >> 24;
	int number;

	if (flame_last_frame != MainGameData->frames) {
		for (number = 0; number < 32; number++)
			if (charged_shot_slot_frames_left[number] != 0)
				charged_shot_slot_frames_left[number] = (charged_shot_slot_frames_left[number] & 0x7F) - 1;
		last_charge_positions[slot] = flame->position;
		flame_last_frame = MainGameData->frames;
		charged_shot_slot_frames_left[slot] = 130;
		return 0;
	}
	last = &last_charge_positions[slot];
	if ((charged_shot_slot_frames_left[slot] & 0x80) == 0) {
		*last = flame->position;
		charged_shot_slot_frames_left[slot] = 130;
		return 0;
	}
	if ((weapon & 0xFF) == WEAPON_FLAME || (weapon & 0xFF) == WEAPON_ENEMY_FLAME) {
		if (((u_char *)&flame->effects)[1] == 0)
			flame->effects |= effect_spawn(11, 0, 0) << 8;
		sprite_effect_rescale(((u_char *)&flame->effects)[1], sprite_effect_size(((u_char *)&flame->effects)[0]) + 2);
		middle.vx = (flame->position.vx + last->vx) >> 1;
		middle.vy = (flame->position.vy + last->vy) >> 1;
		middle.vz = (flame->position.vz + last->vz) >> 1;
		sprite_record_position_set(((u_char *)&flame->effects)[1], &middle);
		sprite_colour_get_by_handle(((u_char *)&flame->effects)[0], &red, &green, &blue);
		sprite_colour_set_by_handle(((u_char *)&flame->effects)[1], red, green, blue);
	}
	*last = flame->position;
	return 1;
}

/* The sine of the angle at which a strand stands at its triangle `number` in a frame: it turns once in eight. */
static __inline__ int strand_sine(int number, int frame, int angle)
{
	return rsin((((number - frame) & 7) * 512 + angle) & 4095);
}

/* The beam between two points of the screen: five strands of triangles that wind around the line and grow towards its end, one
   triangle longer every frame it is drawn, up to 25. */
void beam_spiral_emit(SVECTOR *start, int start_depth, SVECTOR *end, int end_depth)
{
	int strand, number, x, y, other_x, other_y, shade;
	POLY_G3 *triangle;

	if (beam_last_frame != MainGameData->frames - 1)
		beam_length = 0;
	if (beam_length < 25)
		beam_length++;
	beam_last_frame = MainGameData->frames;
	for (strand = 5; strand > 0; strand--) {
		for (number = 0; number < beam_length; number++) {
			triangle = (POLY_G3 *)NextPrimitive;
			setPolyG3((POLY_G3 *)NextPrimitive);
			NextPrimitive += sizeof(POLY_G3);
			x = (strand_sine(number, MainGameData->frames + 1, strand * 819) >> 7) * (number + 3) * 163 >> 12;
			y = (strand_sine(number, MainGameData->frames + 1, strand * 819 + 1024) >> 8) * (number + 3) * 163 >> 12;
			other_x = (strand_sine(number, MainGameData->frames - 1, strand * 819) >> 7) * (number + 3) * 163 >> 12;
			other_y = (strand_sine(number, MainGameData->frames - 1, strand * 819 + 1024) >> 8) * (number + 3) * 163 >> 12;
			triangle->x0 = triangle->x1 = triangle->x2 = start->vx + ((end->vx - start->vx) * number * 163 >> 12);
			triangle->y0 = triangle->y1 = triangle->y2 = start->vy + ((end->vy - start->vy) * number * 163 >> 12);
			triangle->x0 += x;
			triangle->y0 += y;
			triangle->x1 += other_x;
			triangle->y1 += other_y;
			triangle->x2 -= x + other_x;
			triangle->y2 -= y + other_y;
			shade = (((number - MainGameData->frames) & 15) + 2) * 12;
			setRGB0(triangle, shade, shade >> 2, shade >> 1);
			setRGB1(triangle, triangle->r0, triangle->g0, triangle->b0);
			setRGB2(triangle, triangle->r0 >> 1, triangle->g0 >> 1, triangle->b0 >> 1);
			SetSemiTrans(triangle, 1);
			addPrim(&FrameOt[((((end_depth - start_depth) * (number + 4) * 163 >> 12) + start_depth) >> 1) & 2047], triangle);
		}
	}
}

/* Where a point beside an entity is on the screen; returns its depth. */
int entity_point_to_screen(PlayerEntity *entity, SVECTOR *offset, long *screen)
{
	return world_to_screen(&entity->position, offset, screen);
}

/* Where a point of the player's gun is on the screen.  Nothing calls it. */
void gun_point_to_screen(SVECTOR *point, long *screen)
{
	long depth, flag;

	SetRotMatrix(&MainGameData->player->gun->matrix);
	SetTransMatrix(&MainGameData->player->gun->matrix);
	RotTransPers(point, screen, &depth, &flag);
}

/* The beam between an entity and the player. */
void player_beam_draw(PlayerEntity *entity, int kind)
{
	SVECTOR offset;
	SVECTOR start, end;
	int start_depth;

	if (kind == 3) {
		PushMatrix();
		offset.vx = offset.vz = 0;
		offset.vy = 400;
		start_depth = entity_point_to_screen(entity, &offset, (long *)&start);
		offset.vy = -600;
		beam_spiral_emit(&start, start_depth, &end, entity_point_to_screen(MainGameData->player, &offset, (long *)&end));
	}
	PopMatrix();	/* even without the push */
}

/* A light at the shot's place, of this size and colour. */
#define light_spawn(light, type, size, red, green, blue) \
	light = effect_spawn(type, &entity->position, 0); \
	sprite_effect_rescale(light, size); \
	sprite_colour_set_by_handle(light, red, green, blue)

/* What a shot of each weapon shows in this frame: its trail or beam, the sprites that fly along with it and the lights and
   puffs of smoke it leaves behind; the ones that seek their targets mark them. */
void shot_effects_tick(PlayerEntity *entity)
{
	VECTOR unused;	/* nothing uses it */
	int number, light;
	int small = 0;
	int weapon = packed_byte(entity->weapon, 0);

	switch (weapon) {
	case WEAPON_LASER:
	case WEAPON_RAPID:
	case WEAPON_PISTOL:
	case WEAPON_PUFF_PISTOL:
		drawn_shot = entity;
		SetSpadStack(SPAD_STACK_ADDR);
		shot_trail_draw(drawn_shot);
		ResetSpadStack();
		break;
	case WEAPON_BEAM:
		drawn_shot = entity;
		SetSpadStack(SPAD_STACK_ADDR);
		player_beam_draw(drawn_shot, 3);
		ResetSpadStack();
		break;
	case WEAPON_FREEZE:
	case WEAPON_ENEMY_FREEZE:
		light_spawn(light, 5, 30, 30, 20, 120);
		sprite_spawn(10, &entity->position, 1, 0);
		break;
	case WEAPON_FLAME:
	case WEAPON_ENEMY_FLAME:
		sprite_record_position_set(packed_byte(entity->effects, 0), &entity->position);
		if (flame_trail_tick(entity) == 0)
			for (number = 1; number < 4; number++)
				sprite_record_hide(1, entity->effects << number * 8 & 0xFF);
		sprite_effect_rescale(packed_byte(entity->effects, 0), entity->as.flame.size += weapon == WEAPON_ENEMY_FLAME ? 2 : 4);
		sprite_colour_set_by_handle(packed_byte(entity->effects, 0), 150, entity->as.flame.frames_left * 5, entity->as.flame.frames_left * 5);
		break;
	case WEAPON_ICE_BOMB:
		sprite_record_position_set(entity->effects, &entity->position);
		light_spawn(light, 5, 30, 0, 0, 120);
		sprite_spawn(10, &entity->position, 2, 0);
		break;
	case WEAPON_FIRE_BOMB:
		sprite_record_position_set(entity->effects, &entity->position);
		light_spawn(light, 5, 30, 130, 120, 0);
		sprite_spawn(10, &entity->position, 2, 0);
		break;
	case WEAPON_ENEMY_FIRE_BOMB:
	case WEAPON_ENEMY_ICE_BOMB:
		sprite_record_position_set(entity->effects, &entity->position);
		if ((MainGameData->frames & 1) == 0) {
			light = effect_spawn(5, &entity->position, 0);
			sprite_effect_rescale(light, 30);
			if (weapon == WEAPON_ENEMY_ICE_BOMB)
				sprite_colour_set_by_handle(light, 50, 50, 200);
			else
				sprite_colour_set_by_handle(light, 130, 120, 0);
		} else
			sprite_spawn(10, &entity->position, 2, 0);
		break;
	case WEAPON_INSTA:
		light_spawn(light, 13, 20, MainGameData->frames * 49 & 0xFF, MainGameData->frames * 49 + 80 & 0xFF,
		    MainGameData->frames * 49 + 160 & 0xFF);
		break;
	case WEAPON_LIGHTNING:
	case WEAPON_BOLT:
		drawn_shot = entity;
		SetSpadStack(SPAD_STACK_ADDR);
		shot_trail_draw(drawn_shot);
		ResetSpadStack();
		if (entity->as.shot.trail_flags & TRAIL_SPRITES_GO) {
			sprite_records_end(entity->effects);
			entity->effects = 0;
			entity->as.shot.trail_flags = entity->as.shot.trail_flags & ~TRAIL_SPRITES_GO | TRAIL_SPRITES_GONE;
		}
	case WEAPON_MEAT_SEEKER:
	case WEAPON_SMALL_SEEKER:
	case WEAPON_GLOW:
	case WEAPON_FIREBALL:
	case WEAPON_QUIET_FIREBALL:
		sprite_record_position_set(packed_byte(entity->effects, 1), &entity->position);
		sprite_record_position_set(packed_byte(entity->effects, 0), &entity->position);
		if ((entity->as.shot.trail_flags & TRAIL_SPRITES_GONE) == 0) {
			if (weapon == WEAPON_SMALL_SEEKER)
				small = 1;
			light_spawn(light, 5, 30 >> small, packed_byte(entity->weapon, 3), packed_byte(entity->weapon, 2), packed_byte(entity->weapon, 1));
		}
		break;
	case WEAPON_HEAT_ONE:
		if ((entity->flags & ENTITY_UNMARKED) == 0) {
			drawn_shot = entity->other;
			if (drawn_shot != 0 && drawn_shot->on_screen != 0) {
				PushMatrix();
				SetSpadStack(SPAD_STACK_ADDR);
				lockon_mark_draw(drawn_shot);
				ResetSpadStack();
				PopMatrix();
			}
		}
		break;
	case WEAPON_HEAT:
	case WEAPON_ENEMY_HEAT:
		if ((entity->flags & ENTITY_UNMARKED) == 0 && (entity->other != 0 || entity->second_target != 0 || entity->third_target != 0)) {
			drawn_shot = entity;
			PushMatrix();
			SetSpadStack(SPAD_STACK_ADDR);
			if (drawn_shot->other != 0 && drawn_shot->other->on_screen != 0)
				lockon_mark_draw(drawn_shot->other);
			if (drawn_shot->second_target != 0 && drawn_shot->second_target->on_screen != 0)
				lockon_mark_draw(drawn_shot->second_target);
			if (drawn_shot->third_target != 0 && drawn_shot->third_target->on_screen != 0)
				lockon_mark_draw(drawn_shot->third_target);
			ResetSpadStack();
			PopMatrix();
		}
		sprite_spawn(10, &entity->position, 2, 0);
		break;
	case WEAPON_NUKE:
		if ((MainGameData->frames & 3) == 0)
			sprite_spawn(9, &entity->position, 2, 0);
	case WEAPON_MEGA:
		sprite_record_position_set(entity->effects, &entity->position);
		break;
	case WEAPON_TIME_BOMB:
		sprite_spawn(10, &entity->position, 2, 0);
		break;
	case WEAPON_PHLEGM:
		light_spawn(light, 5, 28, 0, 120, 120);
		sprite_record_position_set(packed_byte(entity->effects, 0), &entity->position);
		sprite_record_position_set(packed_byte(entity->effects, 1), &entity->position);
		break;
	case WEAPON_PLASMA:
		sprite_record_position_set(packed_byte(entity->effects, 0), &entity->position);
		sprite_record_position_set(packed_byte(entity->effects, 1), &entity->position);
		if ((MainGameData->frames & 3) == 0) {
			light_spawn(light, 8, 16, 0, 0, 150);
		}
		break;
	}
}

/* Ends the charging of both guns and their effects. */
void gun_charges_reset(void)
{
	laser_charge = -3;
	if (gun_charge >= -2)
		gun_charge = -3;
	laser_shot_waits = 0;
	gun_shot_waits = 0;
	gun_charge_frame = 0;
	gun_unused_word = 0;
	gun_pressed_twice = 0;
	gun_press_frame = 0;
	gun_second_press_frame = 0;
	gun_effect_stop();
	lockon_clear();
}

/* The glow at a gun that is being charged, `size` large; every eighth frame its light falls on the shooter. */
void charge_glow_draw(PlayerEntity *shooter, PlayerEntity *gun, int effect, u_char *colour, VECTOR *position, int size)
{
	if (gun != 0) {
		if (gun->effects == 0) {
			gun->effects = effect_spawn(effect, position, gun);
			sprite_effect_rescale(gun->effects, 3);
			sprite_colour_set_by_handle(gun->effects, colour[0], colour[1], colour[2]);
			sprite_record_scale_set(gun->effects, 0);
		} else {
			if ((MainGameData->frames & 7) == 0)
				gp_thread_arguments_push(gp_spawn_named(shooter, "flash", "OBJ", 0), 3, colour[0], colour[1], colour[2]);
			sprite_effect_rescale(gun->effects, size + 3);
		}
	}
}

/* The effects at the muzzle of the player's gun, every frame: while the laser charges three sprites (a handle each in the low
   bytes of the gun's effects), else what the gun in hand shows as it charges.  The pauses after the last shots count down, and
   when the charging was not carried on since the last frame it ends. */
void player_gun_effects_tick(PlayerEntity *player)
{
	PlayerEntity *gun = player->gun;
	int created = 0;
	short handle, waited;
	VECTOR position;
	CVECTOR colour;
	VECTOR muzzle;
	PlayerEntity *flame;

	if (gun == 0)
		return;
	if (gun_charge_frame != MainGameData->frames) {
		if (gun_charge_frame == MainGameData->frames - 1) {
			laser_charge = -2;
			if (gun_charge >= 0)
				gun_charge = -1;
			gun_effect_stop();
			lockon_clear();
		} else {
			if (laser_charge < 0)
				laser_charge++;
			if (gun_charge < 0)
				gun_charge++;
		}
	}
	if (gun_number == WEAPON_HEAT)
		lockon_draw();
	if (gun_number == 0 || laser_charge > 0) {
		if (((u_char *)&gun->effects)[3] != 0)
			gun_effect_stop();
		if (((u_char *)&gun->effects)[0] == 0) {
			setVector(&muzzle, -10, 170, 25);
			gun->effects |= (((u_char *)&gun->effects)[2] == 0 ? (effect_spawn(4, &muzzle, gun) & 0xFF) << 16 : 0)
			    | (((u_char *)&gun->effects)[1] == 0 ? (effect_spawn(6, &muzzle, gun) & 0xFF) << 8 : 0)
			    | ((gun->effects & 0xFF) == 0 ? effect_spawn(7, &muzzle, gun) & 0xFF : 0);
			sprite_effect_rescale(gun->effects & 0xFF, 8);
			sprite_effect_rescale(((u_char *)&gun->effects)[1], 10);
			sprite_record_scale_set(((u_char *)&gun->effects)[0], 0);
			sprite_record_scale_set(((u_char *)&gun->effects)[1], 0);
			sprite_record_scale_set(((u_char *)&gun->effects)[2], 0);
			if (((u_char *)&gun->effects)[0] == 0)
				return;
			created = 1;
		}
		if (laser_charge != 0 || created)
			laser_light_recolour(gun->effects);
		return;
	}
	switch (gun_number) {
	case WEAPON_FLAME:
	case WEAPON_FREEZE:
		if (gun_pressed_twice != 0 && gun_charge > 0) {
			setVector(&position, -20, 250, 0);
			if (gun_number == WEAPON_FREEZE) {
				colour.r = 0;
				colour.g = 0;
				colour.b = 150;
			} else {
				colour.r = 100;
				colour.g = 100;
				colour.b = 100;
			}
			charge_glow_draw(player, gun, 6, &colour.r, &position, gun_charge >> 2);
		}
		break;
	case WEAPON_INSTA:
		if (gun_charge > 0) {
			setVector(&position, -20, 150, 0);
			colour.r = 145;
			colour.g = 0;
			colour.b = 100;
			charge_glow_draw(player, gun, 4, &colour.r, &position, gun_charge);
		}
		break;
	case WEAPON_NUKE:
		position.vx = -20;
		position.vz = 0;
		position.vy = 150;
		if (gun_charge < 0) {
			waited = weapons[WEAPON_NUKE].pause + gun_charge;
			flame = gun->child;
			if (flame != 0) {
				flame->scale.vx = flame->scale.vy = flame->scale.vz = waited * 4096 / 30;
				flame->position.vz = weapons[WEAPON_NUKE].muzzle_distance + gun_charge * 3;
			}
		} else if (gun_charge != 0) {
			setVector(&position, -20, 150, 0);
			colour.r = 145;
			colour.g = 120;
			colour.b = 0;
			charge_glow_draw(player, gun, 4, &colour.r, &position, gun_charge);
		}
		break;
	case WEAPON_RAPID:
		if (((u_char *)&gun->effects)[3] == 0) {
			VECTOR place;
			VECTOR here;

			setVector(&here, 0, weapons[WEAPON_RAPID].muzzle_distance, 0);
			here.pad = 0;
			place = here;
			handle = effect_spawn(14, &place, gun);
			gun->effects |= handle << 24;
			sprite_record_scale_set(handle, 0);
			sprite_effect_rescale(handle, 50);
			if (!(both_pads[0].buttons & PADRright))
				sprite_record_hide(1, handle);
		}
		if (gun_charge == -2) {
			if (both_pads[0].buttons & PADRright)
				sprite_record_hide(0, ((u_char *)&gun->effects)[3]);
			sprite_colour_set_by_handle(((u_char *)&gun->effects)[3],
			    laser_level == 2 ? 108 : laser_level != 0 ? 157 : 183,
			    laser_level == 2 ? 158 : laser_level != 0 ? 183 : 108,
			    laser_level == 2 ? 158 : 108);
		} else
			sprite_record_hide(1, ((u_char *)&gun->effects)[3]);
		break;
	}
}

/* The same as gun_textures_attach.  Nothing calls it. */
void entity_gun_textures_attach(PlayerEntity *entity, int gun)
{
	gun_textures_attach(entity, (short)gun);
}

/* The nuke goes off: everything in play that can be hit turns to ash; what cannot loses 1500 of its health or dies at once.  Of
   the two things nearest to the player that are on the screen the first gets the full effect, the second when a gun timer is
   free. */
void nuke_blast_damage(int shot)
{
	PlayerEntity *entity, *nearest = 0, *second = 0;
	GpThread *thread;

	for (entity = MainGameData->active_entities; entity != 0; entity = entity->next_active) {
		if (entity->health > 0 && entity->on_screen && entity->parent == 0 && entity->contact_kind & KIND_LIVING
		    && !(entity->flags & (ENTITY_NOT_NUKED | ENTITY_DYING | ENTITY_KEEPS_BODY))) {
			if (nearest == 0 || entity->player_distance_squared < nearest->player_distance_squared) {
				second = nearest;
				nearest = entity;
			} else if (second == 0 || entity->player_distance_squared < second->player_distance_squared)
				second = entity;
		}
	}
	for (entity = MainGameData->active_entities; entity != 0; entity = entity->next_active) {
		if (entity->contact_kind != KIND_MOUNT
		    && (entity->flags & ENTITY_NUKE_KILLS
			|| (entity->health > 0 && entity->parent == 0 && entity->contact_kind & KIND_LIVING && !(entity->flags & (ENTITY_NOT_NUKED | ENTITY_DYING))))) {
			if (entity->flags & (ENTITY_NUKE_KILLS | ENTITY_KEEPS_BODY) || entity->model == 0) {
				if (entity->flags & ENTITY_NUKE_KILLS || (entity->health -= 1500) <= 0)
					gp_event_post(entity, EVENT_KILLED, shot);
				else
					gp_event_post(entity, EVENT_HIT, shot);
			} else {
				thread = gp_spawn_named(entity, "nukeash", "OBJ", 0);
				if (thread != 0) {
					if (entity == nearest || (entity == second && gun_timer_start(30)))
						gp_thread_arguments_push(thread, 4, shot, 1, 1, entity->on_screen);
					else
						gp_thread_arguments_push(thread, 4, shot, 1, 0, entity->on_screen);
				}
			}
		}
	}
}

/* A shot hits something: its sound, the scripts of the faces it hit, and what its weapon shows there (the higher bytes of a shot
   are its colour). */
void weapon_hit(PlayerEntity *entity)
{
	int shot = entity->weapon;
	short kind = shot & 0xFF;
	int sound = weapons[kind].hit_sound;
	int half = 0;
	int level, charge, count;
	short handle;
	LevelFace *face;
	TaggedFaces *faces;
	int arguments[8];

	if (sound != NO_SOUND && player_held_animation == 0)
		entity_3d_sound_apply(entity, level_common_bank(), sound);
	if (entity->wall_face != 0) {
		face = touched_face_get(entity, TOUCHED_WALL);
		if (face->ground >> 10 != 0 && !(face->ground & FACE_OPEN)) {
			faces = tagged_faces_find(face->ground >> 10, face->tag & 0xFF, entity->wall_entity, 0);
			if (faces != 0) {
				arguments[0] = face->tag >> 8;
				arguments[1] = entity->position.vx;
				arguments[2] = entity->position.vy;
				arguments[3] = entity->position.vz;
				arguments[4] = (int)entity;
				call_frame_push(&faces->scripts, &entity->scripts, 1, arguments, 5);
			}
		}
	}
	switch (kind) {
	case WEAPON_SPEAR:
		if (MainGameData->camera->surface_height > MainGameData->camera->position.vy)
			sprite_spawn(1, &entity->position, 16, 0);
		else {
			gp_spawn_named(MainGameData->player, "RANDBUB", "OBJ", 0);
			sprite_spawn(0, &entity->position, 16, 0);
		}
		break;
	case WEAPON_PHLEGM:
	case WEAPON_GLOW:
	case WEAPON_LIGHTNING:
	case WEAPON_BOLT:
		handle = effect_spawn(10, &entity->position, 0);
		if (handle != 0) {
			sprite_colour_set_by_handle(handle, (shot >> 24 & 0xFF) / 2, (shot >> 16 & 0xFF) / 2, (shot >> 8 & 0xFF) / 2);
			sprite_effect_rescale(handle, 80);
		}
	case WEAPON_PISTOL:
	case WEAPON_PLASMA:
	case WEAPON_PUFF_PISTOL:
		sprite_spawn(rand() & 1 ? 11 : 1, &entity->position, 16, 0);
		handle = effect_spawn(5, &entity->position, 0);
		if (handle != 0) {
			sprite_effect_rescale(handle, 90);
			sprite_colour_set_by_handle(handle, (shot >> 24 & 0xFF) / 2, (shot >> 16 & 0xFF) / 2, (shot >> 8 & 0xFF) / 2);
		}
		break;
	case WEAPON_LASER:
		level = shot >> 16 & 0xFF;
		charge = shot >> 8 & 0xFF;
		count = level + charge + 1;
		sprite_spawn(rand() & 1 ? 11 : 1, &entity->position, count * 8, 0);
		handle = effect_spawn(5, &entity->position, 0);
		sprite_colour_set_by_handle(handle, shot >> 24 & 0xFF, level, charge);	/* as if they were a colour */
		sprite_effect_rescale(handle, 17);
		coloured_effect_spawn(5, &entity->position, 1, 90, charge, level);
		break;
	case WEAPON_SMALL_SEEKER:
		half = 1;
	case WEAPON_HEAT:
	case WEAPON_MEAT_SEEKER:
	case WEAPON_ENEMY_HEAT:
		handle = effect_spawn(1, &entity->position, 0);
		sprite_effect_rescale(handle, 80 >> half);
		break;
	case WEAPON_NUKE:
		nuke_blast_damage((int)entity);
		handle = effect_spawn(17, &entity->position, 0);
		sprite_effect_rescale(handle, 100);
		gp_thread_arguments_push(gp_spawn_named(MainGameData, "expvibe", "GLOBAL", 0), 1, 30);
		if (handle != 0)
			gp_thread_arguments_push(gp_spawn_named(MainGameData, "nukefx", "GLOBAL", 0), 1, handle);
		gp_thread_arguments_push(gp_spawn_named(MainGameData->player, "light", "OBJ", 0), 3, 200, 200, 200);
		break;
	case WEAPON_FLAME:
		sprite_spawn(5, &entity->position, 8, 0);
		break;
	case WEAPON_FREEZE:
	case WEAPON_ENEMY_FREEZE:
		sprite_spawn(16, &entity->position, 8, 0);
		break;
	case WEAPON_MEGA:
		gp_thread_arguments_push(gp_spawn_named(MainGameData, "megafx", "GLOBAL", 0), 3, entity->position.vx, entity->position.vy, entity->position.vz);
		break;
	case WEAPON_FIREBALL:
	case WEAPON_QUIET_FIREBALL:
		sprite_spawn(5, &entity->position, 16, 0);
		sprite_spawn(9, &entity->position, 8, 0);
		break;
	case WEAPON_RAPID:
		coloured_effect_spawn(5, &entity->position, 1, 90, shot >> 8 & 0xFF, shot >> 16 & 0xFF);
		sprite_spawn(rand() & 1 ? 11 : 1, &entity->position, 4, 0);
		break;
	}
}

/* A better laser for the player: the item and the script that shows it. */
void laser_grant(void)
{
	powerup_spawn(WEAPON_RAPID, 0, ITEM_STAYS);
	gp_thread_arguments_push(gp_spawn_named(MainGameData, "showLaz", "GLOBAL", 0), 1, 666);
}

/* Turns a place on a level's map into the cell there. */
void map_place_to_cell(int *x, int *z, int across, int down, MapPicture *map, LevelNode *level)
{
	int swap;

	*x = (map->scale_x * across >> 12) + map->offset_x;
	*z = (map->scale_z * down >> 12) + map->offset_z;
	if (map->flags & 1) {
		swap = *x;
		*x = *z;
		*z = swap;
	}
	*x -= level->header->origin_x;
	*x /= level->header->cell_size_x;
	*z -= level->header->origin_z;
	*z /= level->header->cell_size_z;
}

/* Covers what the player has not seen of a level's map, a square of 2 by 2 dots at a time: 192 across, 96 down. A square that
   lies in none of the level's cells is covered too. */
void map_fog_draw(MapPicture *map, LevelNode *level)
{
	POLY_F4 cover;
	int x, z;
	int across, down, done;
	int left, cell;

	done = across = down = 0;
	SetPolyF4(&cover);
	setRGB0(&cover, 255, 255, 255);
	setSemiTrans(&cover, 1);
	while (!done) {
		left = across * 2 + 1;
		map_place_to_cell(&x, &z, left, down * 2 + 1, map, level);
		if (x < 0 || x >= level->header->cells_x || z < 0 || z >= level->header->cells_z
		    || (cell = x + z * level->header->cells_x, !(level->map[cell / 8] >> (cell & 7) & 1))) {
			setXYWH(&cover, left, down * 2 + 1, 2, 2);
			DrawPrim(&cover);
		}
		across++;
		if (across == 192) {
			down++;
			if (down == 96)
				done = 1;
			else
				across = 0;
		}
	}
}

/* Selects a texture page for what is drawn next into this buffer, without clearing it. */
void draw_texture_page_set(int buffer, u_short page)
{
	u_char background = frame_draw_environment_table[buffer].isbg;
	u_short last_page = frame_draw_environment_table[buffer].tpage;
	u_char dither = frame_draw_environment_table[buffer].dtd;

	frame_draw_environment_table[buffer].isbg = 0;
	frame_draw_environment_table[buffer].tpage = page;
	frame_draw_environment_table[buffer].dtd = 0;
	PutDrawEnv(&frame_draw_environment_table[buffer]);
	frame_draw_environment_table[buffer].isbg = background;
	frame_draw_environment_table[buffer].tpage = last_page;
	frame_draw_environment_table[buffer].dtd = dither;
}

/* Marks a part of the level's map as seen: number 0 to 5, three in a row, 128 by 96. */
void map_pin_mark_visited(int number, MapPicture *map)
{
	int left = number % 3 * 128;
	int right, top, bottom, across, down, x, z, cell;

	if (number % 3 == 2)
		right = 384;
	else
		right = left + 128;
	top = number < 3 ? 0 : number < 6 ? 96 : 0;
	bottom = number < 3 ? 96 : 192;
	for (down = top; down < bottom; down++)
		for (across = left; across < right; across++) {
			map_place_to_cell(&x, &z, across, down, map, MainGameData->level);
			if (x >= 0 && x < MainGameData->level->header->cells_x && z >= 0 && z < MainGameData->level->header->cells_z) {
				cell = x + z * MainGameData->level->header->cells_x;
				MainGameData->level->map[cell / 8] |= 1 << (cell & 7);
			}
		}
}

/* Script native: opens the map at level argument 0 (0 to 8). */
int gp_map_open(void)
{
	int level = gp_arg0;

	level &= 15;
	if ((u_int)level < 9 && MainGameData->level != 0) {
		map_level_shown = level + 1;
		MainGameData->map_shown = MainGameData->level->number + 1;
	}
	return GP_NEXT;
}

/* A map tile: 128 wide, `height` high, its texture from (u, v). */
void map_tile_set(POLY_FT4 *polygon, int x, int y, int u, int v, int height)
{
	polygon->x0 = x;
	polygon->y0 = y;
	polygon->x1 = x + 128;
	polygon->y1 = y;
	polygon->x2 = x;
	polygon->y2 = y + height;
	polygon->x3 = x + 128;
	polygon->y3 = y + height;
	polygon->u0 = u;
	polygon->v0 = v;
	polygon->u1 = u + 128;
	polygon->v1 = v;
	polygon->u2 = u;
	polygon->v2 = v + height;
	polygon->u3 = u + 128;
	polygon->v3 = v + height;
}

/* Opens the map: the picture of the level's map with the cells the player has not seen covered, the player's place and direction on
   it, and, when a script asked for it (map_level_shown), the part of the map it is about unfolds and is called a bonus. Waits until
   the player leaves it. */
void map_screen(void)
{
	POLY_F4 cover;			/* the whole screen */
	POLY_FT4 tiles[6];
	LINE_F3 arrow[2];		/* where the player looks, and its shadow */
	LINE_F2 cross[2];		/* where the player is */
	char name[104];
	LINE_F2 line;
	POLY_FT4 *unfolding[2];		/* one after the other */
	POLY_F4 text_background;
	DVECTOR place, step;
	int index = -1, frames = 0, seen = 1, known = 0;	/* seen: the level has a picture; known: its scale as well */
	MapPicture *file, *pictures;
	int grid = 1;			/* the lines over the picture are to be drawn */
	POLY_FT4 *tile;
	int number, count, x, z, map_x, map_y, busy, column, y, colour;

	if (draw_frame == 1)
		return;
	DrawSync(0);
	VSync(0);
	PutDispEnv(&frame_display_settings_table[1]);
	exception_step = 0;
	SetPolyFT4(&tiles[0]);
	setXY4(&tiles[0], -10, -10, -10, -10, -10, -10, -10, -10);
	tiles[0].tpage = GetTPage(0, 2, 0, 0);
	DrawPrim(&tiles[0]);
	SetPolyF4(&cover);
	setRGB0(&cover, 0, 0, 0);
	setXY4(&cover, 0, 0, 512, 0, 0, 240, 512, 240);
	file = file_load2("level1\\maps\\mapinfo");
	if (file != 0) {
		count = file_get_size("level1\\maps\\mapinfo") / sizeof(MapPicture);
		for (number = 0, pictures = file; number < count; number++, pictures++)
			if (pictures->level == MainGameData->map_shown - 1)
				index = number;
	}
	if (index != -1)
		known = 1;
	pictures = file;
	if (known) {
		LevelNode *level;
		MapPicture *picture;

		setLineF3(&arrow[0]);
		setLineF3(&arrow[1]);
		setLineF2(&cross[0]);
		setLineF2(&cross[1]);
		setRGB0(&arrow[1], 0, 0, 0);
		x = MainGameData->player->position.vx;
		z = MainGameData->player->position.vz;
		picture = &pictures[index];
		for (level = first_of_levels; level != 0; level = level->next)
			if (level->number == MainGameData->level->number) {
				x += level->offset.vx;
				z += level->offset.vz;
				break;
			}
		if (picture->scale_x >> 12 != 0)
			map_x = ((picture->flags & 1 ? z : x) - picture->offset_x) / (picture->scale_x >> 12) + 64;
		else
			map_x = 64;
		if (picture->scale_z >> 12 != 0)
			map_y = ((picture->flags & 1 ? x : z) - picture->offset_z) / (picture->scale_z >> 12) + 24;
		else
			map_y = 24;
		step.vx = -(rsin(MainGameData->view_rotation.vy + picture->flags * 1024) >> 8);
		step.vy = rcos(MainGameData->view_rotation.vy + picture->flags * 1024) >> 9;
		place.vx = map_x - step.vx;
		place.vy = map_y - step.vy;
		setXY3(&arrow[0], -1, -1, -1, -1, -1, -1);
		setXY3(&arrow[1], -1, -1, -1, -1, -1, -1);
		setXY2(&cross[0], map_x - 4, map_y, map_x + 4, map_y);
		setXY2(&cross[1], map_x, map_y - 2, map_x, map_y + 2);
	}
	unfolding[0] = unfolding[1] = 0;
	if (map_level_shown != 0) {
		if (map_level_shown >= 1 && map_level_shown <= 6) {
			unfolding[0] = &tiles[map_level_shown - 1];
		} else if (map_level_shown >= 7 && map_level_shown <= 9) {
			unfolding[0] = &tiles[map_level_shown - 7];
			unfolding[1] = &tiles[map_level_shown - 4];
		}
		map_pin_mark_visited(map_level_shown - 1, &pictures[index]);
		map_level_shown = 0;
	}
	DrawPrim(&cover);
	text_draw_immediate_set(1);
	menu_font_select(menu_font.slot, 1, 4096, 1, 1, 1);
	text_draw_centred(256, 215, "Press X to exit the map.", 0);
	text_draw_immediate_set(0);
	SetSemiTrans(&cover, 0);
	for (number = 0; number < 2; number++) {
		sprintf(name, "level1\\maps\\MAP%d%s.TIM", MainGameData->map_shown, number ? "B" : "A");
		if (file_load_whole(name, (void *)PRIMITIVE_AREA) == 0) {
			sprintf(name, "level1\\maps\\NOMAP%d%s.TIM", rand() % 1, number ? "B" : "A");
			seen = 0;
			if (file_load_whole(name, (void *)PRIMITIVE_AREA) == 0) {
				MainGameData->map_shown = 0;
				file_load2(0);
				return;
			}
		}
		tim_parse_upload((unsigned long *)PRIMITIVE_AREA);
		DrawSync(0);
	}
	draw_texture_page_set(1, GetTPage(0, 2, 0, 0));
	if (index != -1 && seen)
		map_fog_draw(&pictures[index], first_of_levels);
	draw_texture_page_set(0, GetTPage(0, 1, 0, 0));
	DrawSync(0);
	for (number = 0; number < 6; number++) {
		column = number % 3;
		y = number / 3;
		SetPolyFT4(&tiles[number]);
		setRGB0(&tiles[number], 128, 128, 128);
		map_tile_set(&tiles[number], column * 128 + 64, y * 96 + 24, 0, y * 96, 96);
		tiles[number].tpage = GetTPage(2, 1, column * 128, 256);
	}
	setPolyF4(&text_background);
	setRGB0(&text_background, 0, 0, 0);
	setXY4(&text_background, -1, -1, -1, -1, -1, -1, -1, -1);
	MainGameData->menu_active = 1;
	input_pump_frame();
	sound_effects_pause(1);
	while (pad_just_pressed(0, PADRdown | PADselect) == 0) {
		DrawSync(0);
		VSync(0);
		input_pump_frame();
		frames++;
		if (grid) {
			grid = 0;
			setLineF2(&line);
			setRGB0(&line, 0, 20, 0);
			for (number = 0; number < 16; number++) {
				setXY2(&line, number * 24 + 76, 24, number * 24 + 76, 216);
				DrawPrim(&line);
			}
			setRGB0(&line, 0, 13, 0);
			for (number = 0; number < 12; number++) {
				setXY2(&line, 64, number * 16 + 32, 448, number * 16 + 32);
				DrawPrim(&line);
			}
		}
		if (known) {
			setRGB0(&arrow[0], 0, 0, 0);
			DrawPrim(&arrow[0]);
			DrawPrim(&arrow[1]);
		}
		busy = 0;
		DrawPrim(&text_background);
		setXY4(&text_background, -1, -1, -1, -1, -1, -1, -1, -1);
		if (((tile = unfolding[0]) != 0 && (y = frames * 2) <= 96)
		    || ((tile = unfolding[1]) != 0 && (y = frames * 2 - 96) <= 96)) {
			busy = 1;
			map_tile_set(tile, tile->x0, tile->y0, tile->u0, tile->v0, y);
		} else if (unfolding[0] != 0 || unfolding[1] != 0) {
			grid = 1;
			tile = 0;
			unfolding[0] = unfolding[1] = 0;
		}
		for (number = 0; number < 6; number++)
			DrawPrim(&tiles[number]);
		if (tile != 0 && frames >> 2 & 1) {
			text_draw_immediate_set(1);
			text_draw_centred((tile->x0 + tile->x1) >> 1, tile->y0 + 42, "Map Bonus", 0);
			text_draw_immediate_set(0);
			setXY4(&text_background, tile->x0, tile->y0 + 42, tile->x0 + 128, tile->y0 + 42,
			       tile->x0, tile->y0 + 54, tile->x0 + 128, tile->y0 + 54);
		}
		if (!busy && known) {
			MapPicture *picture;
			map_x = place.vx;
			map_y = place.vy;
			picture = &pictures[index];
			arrow[0].x1 = map_x + (rsin(MainGameData->view_rotation.vy + picture->flags * 1024) >> 8);
			arrow[0].y1 = map_y - (rcos(MainGameData->view_rotation.vy + picture->flags * 1024) >> 9);
			arrow[0].x2 = map_x + (rsin(MainGameData->view_rotation.vy + picture->flags * 1024 + 1536) >> 9);
			arrow[0].y2 = map_y - (rcos(MainGameData->view_rotation.vy + picture->flags * 1024 + 1536) >> 10);
			arrow[0].x0 = map_x + (rsin(MainGameData->view_rotation.vy + picture->flags * 1024 - 1536) >> 9);
			arrow[0].y0 = map_y - (rcos(MainGameData->view_rotation.vy + picture->flags * 1024 - 1536) >> 10);
			setXY3(&arrow[1], arrow[0].x0 - 1, arrow[0].y0 + 1, arrow[0].x1 - 1, arrow[0].y1 + 1, arrow[0].x2 - 1, arrow[0].y2 + 1);
			if (frames >> 3 & 1) {
				setRGB0(&arrow[0], 255, 255, 255);
				DrawPrim(&arrow[1]);
				DrawPrim(&arrow[0]);
			}
			for (number = 0; number < 2; number++) {
				colour = frames >> 2 & 1 ? 255 : 0;
				setRGB0(&cross[number], colour, colour, colour);
				DrawPrim(&cross[number]);
			}
		}
		for (number = 0; number < 2; number++) {
			DrawSync(0);
			VSync(0);
		}
	}
	file_load2(0);
	MainGameData->map_shown = 0;
	sound_effects_pause(0);
	input_pump_frame();
	gun_charges_reset();
	MainGameData->menu_active = 0;
}

/* Takes the player's guns away. */
void guns_reset(void)
{
	gun_state_reset();
	gun_number = 0;
	laser_level = 0;
	gun_stays_when_empty = 0;
	laser_charge = -8;
	gun_charge = -8;
	laser_shot_waits = 0;
	gun_shot_waits = 0;
	gun_ammunition = 0;
}

/* Script native: the entity fires weapon argument 1 from its joint argument 0; result = the shot. */
int gp_shoot(void)
{
	gp_thread->result = (int)particles_spawn(driven_entity, gp_arg1, gp_arg0, 0);
	return GP_NEXT;
}

/* Script native: from now on the shots make no sound (argument 0: 1), or do again (0). */
int gp_shots_silence(void)
{
	shots_silent = gp_arg0;
	return GP_NEXT;
}

/* Script native: result = particles_spawn: argument 0 the joint, 1 the weapon, 2 to 4 the place at the joint. */
int gp_particles_spawn(void)
{
	SVECTOR offset;

	if (scriptArgumentTotal >= 3) {
		offset.vx = gp_arg2;
		offset.vy = gp_arg3;
		offset.vz = gp_arg4;
	} else {
		offset.vx = offset.vy = offset.vz = 0;
	}
	gp_thread->result = (int)particles_spawn(driven_entity, gp_arg1, gp_arg0, &offset);
	return GP_NEXT;
}

/* Script native: the same, weapon argument 0, from a place (arguments 1 to 3) relative to joint argument 4. */
int gp_shoot_from_joint(void)
{
	SVECTOR offset;
	u_char *self = gp_self_pointer;

	offset.vx = gp_arg1;
	offset.vy = gp_arg2;
	offset.vz = gp_arg3;
	gp_thread->result = (int)particles_spawn((PlayerEntity *)(self - 16), gp_arg0, gp_arg4, &offset);
	return GP_NEXT;
}

/* Script native: the shot hits what it touched last (weapon_hit). */
int gp_weapon_hit(void)
{
	weapon_hit(driven_entity);
	return GP_NEXT;
}

/* Script native: what the shot shows in this frame (shot_effects_tick). */
int gp_shot_effects_tick(void)
{
	shot_effects_tick(driven_entity);
	return GP_NEXT;
}

/* Draws one side of a spark: a see-through picture between four corners, one of the four in the texture, a new one each
   frame. */
void spark_tile_draw(POLY_FT4 *primitive, TextureImage *texture, SVECTOR *corners)
{
	int depth = (quad_project((POLY_G4 *)primitive, corners, 0) >> 2) - 40;
	u_int pixels;
	int column, width, height;

	if (depth > 0) {
		primitive->u0 = (texture->x & 63) * (texture->bits == 4 ? 4 : 2);
		primitive->v0 = texture->y & 255;
		column = MainGameData->frames & 1;
		pixels = texture->width;
		if (texture->bits == 4)
			width = pixels;
		else
			width = pixels >> 1;
		primitive->u0 += column * width;
		height = texture->height >> 1;
		primitive->v0 += ((MainGameData->frames & 3) >> 1) * height;
		primitive->u1 = primitive->u0 + width - 1;
		primitive->v2 = primitive->v0 + height - 1;
		primitive->v1 = primitive->v0;
		primitive->u2 = primitive->u0;
		primitive->u3 = primitive->u1;
		primitive->v3 = primitive->v2;
		primitive->tpage = GetTPage(texture->bits != 4, 1, texture->x & ~63, texture->y & 256);
		primitive->clut = GetClut(CLUT_X(texture->clut), CLUT_Y(texture->clut));
		setRGB0(primitive, 128, 128, 128);
		SetSemiTrans(primitive, 1);
		addPrim(&FrameOt[(depth >> 1) & 2047], primitive);
	}
}

/* Draws a flame under this place: two pictures that cross, wider and longer with the size. */
void spark_pair_draw(int size, int x, int y, int z)
{
	SVECTOR corners[4];
	TextureImage *texture = texture_node_find("JET");
	POLY_FT4 *primitive;
	int length, bottom, half;

	if (texture != 0) {
		length = size * 10 + 40;
		bottom = y + length;
		half = size * 3 + 10;
		primitive = (POLY_FT4 *)NextPrimitive;
		setPolyFT4((POLY_FT4 *)NextPrimitive);
		NextPrimitive += sizeof(POLY_FT4);
		corners[0].vx = x - half;
		corners[1].vy = corners[0].vy = y;
		corners[1].vz = corners[0].vz = z;
		corners[1].vx = x + half;
		corners[2].vx = x - half;
		corners[3].vy = corners[2].vy = bottom;
		corners[3].vx = x + half;
		corners[3].vz = corners[2].vz = z;
		spark_tile_draw(primitive, texture, corners);
		primitive = (POLY_FT4 *)NextPrimitive;
		setPolyFT4((POLY_FT4 *)NextPrimitive);
		NextPrimitive += sizeof(POLY_FT4);
		corners[1].vx = corners[0].vx = x;
		corners[1].vy = corners[0].vy = y;
		corners[0].vz = z - half;
		corners[1].vz = z + half;
		corners[3].vx = corners[2].vx = x;
		corners[3].vy = corners[2].vy = bottom;
		corners[2].vz = z - half;
		corners[3].vz = z + half;
		spark_tile_draw(primitive, texture, corners);
	}
}

/* Script native: the flames of the player's jets, one on each side, as long as their thrust; every fourth frame with smoke. */
int gp_thruster_flames_draw(void)
{
	PlayerEntity *entity = driven_entity;
	MATRIX matrix;
	VECTOR place;
	SVECTOR point, *place_from = &point;
	long flag;
	int left, right;

	hud_meter3_tick(entity->as.vehicle.fuel);
	if (entity->on_screen != 0 && entity->hidden == 0) {
		PushMatrix();
		left = entity->as.vehicle.left_thrust * 4;
		right = entity->as.vehicle.right_thrust * 4;
		SetTransMatrix(&entity->matrix);
		SetRotMatrix(&entity->matrix);
		spark_pair_draw(left, -40, 20, -150);
		spark_pair_draw(right, 35, 20, -150);
		if ((left | right) != 0 && (MainGameData->frames & 3) == 0) {
			entity_joint_matrix(MainGameData->player, &matrix, 0);
			SetTransMatrix(&matrix);
			SetRotMatrix(&matrix);
			setVector(place_from, -40 - left, -450, -155);
			RotTrans(place_from, &place, &flag);
			sprite_effect_rescale(effect_spawn(19, &place, 0), left + 7);
			setVector(place_from, right + 35, -450, -155);
			RotTrans(place_from, &place, &flag);
			sprite_effect_rescale(effect_spawn(19, &place, 0), right + 7);
		}
		PopMatrix();
	}
	return GP_NEXT;
}

/* Script native: draws a pair of sparks of size argument 0 at the entity, with their light every fourth frame; arguments 1
   to 3: where. */
int gp_spark_pair_draw(void)
{
	PlayerEntity *entity = driven_entity;
	int size, sparks;
	MATRIX pose;
	VECTOR position;
	SVECTOR offset, *point = &offset;
	long flag;

	PushMatrix();
	size = gp_argument(0);
	SetTransMatrix(&entity->matrix);
	SetRotMatrix(&entity->matrix);
	sparks = size * 4;
	spark_pair_draw(sparks, gp_argument(1), gp_argument(2), gp_argument(3));
	if (sparks != 0 && (MainGameData->frames & 3) == 0) {
		entity_joint_matrix(entity, &pose, 0);
		SetTransMatrix(&pose);
		SetRotMatrix(&pose);
		offset.vx = gp_argument(1);
		offset.vy = gp_argument(2) + sparks * 10;
		offset.vz = gp_argument(3);
		RotTrans(point, &position, &flag);
		sprite_effect_rescale(effect_spawn(19, &position, 0), sparks + 7);
	}
	PopMatrix();
	return GP_NEXT;
}

/* Gives the player a gun with this ammunition (0: what the gun comes with); options: ITEM_STAYS,
   ITEM_NO_GUN_SOUND. */
void gun_select(short gun, int ammunition, int options)
{
	Weapon *weapon;

	if (gun > 0 && gun < 32) {
		weapon = &weapons[gun];
		if (gun != WEAPON_LASER) {
			gp_thread_arguments_push(gp_spawn_named(MainGameData->player, "getGun", "OBJ", 0), 1, gun);
			if (gun_charge > -weapon->pause)
				gun_charge = -weapon->pause;
			laser_charge = -2;
			gun_pressed_twice = 0;
			lockon_clear();
			gun_number = gun;
			gun_stays_when_empty = options & ITEM_STAYS;
			if (ammunition == 0)
				gun_ammunition = weapon->ammunition;
			else
				gun_ammunition = ammunition;
			gun_ammunition_shown_time = 85;
		}
		if (!(options & ITEM_NO_GUN_SOUND))
			sound_play(level_common_bank(), weapon->select_sound, -1, -2);
	}
}

/* Script native: result = does the entity's weapon find a target?  It becomes the entity's other. */
int gp_weapon_target_find(void)
{
	PlayerEntity *entity = driven_entity;
	Weapon *weapon = &weapons[(u_char)entity->weapon];

	entity->other = weapon_target_acquire(&entity->position, &entity->velocity, weapon->speed, weapon->shot_flags & SHOT_ENEMYS ? KIND_PLAYER : KIND_ENEMY, 1);
	gp_thread->result = entity->other != 0;
	return GP_NEXT;
}

/* The models of the items that lie about for good. */
char *item_model_names[3] = {"PUZ666", "PUHS666", "PUCS666"};

/* Script native: result = the nearest item of those that lie about for good, or 0. */
int gp_item_find(void)
{
	int nearest = 666666666;
	PlayerEntity *entity, *found = 0;
	int distance;
	int number;

	for (entity = MainGameData->active_entities; entity != 0; entity = entity->next_active)
		for (number = 0; number < 3; number++)
			if (entity->model != 0 && strcmp(entity->model->name, item_model_names[number]) == 0 && entity->weapon == ITEM_NOTHING) {
				distance = ground_distance_squared_clamped(&entity->position, &driven_entity->position);
				if (distance < nearest) {
					nearest = distance;
					found = entity;
				}
			}
	gp_thread->result = (int)found;
	return GP_NEXT;
}

/* The weapon or item (WEAPON_LASER ..., ITEM_HEALTH ...) a letter in the name of a model stands for, or ITEM_NOTHING. */
short item_letter_weapon(u_char letter)
{
	switch (letter) {
	case 'S':
		return WEAPON_LASER;
	case 'N':
		return WEAPON_NUKE;
	case 'X':
		return WEAPON_INSTA;
	case 'F':
		return WEAPON_FLAME;
	case 'H':
		return WEAPON_HEAT;
	case 'R':
		return WEAPON_RAPID;
	case 'C':
		return WEAPON_FREEZE;
	case 'M':
		return WEAPON_MEGA;
	case 'J':
		return ITEM_JET_PACK;
	case 'G':
		return ITEM_FUEL;
	case 'V':
		return ITEM_HEALTH;
	case 'E':
		return ITEM_LIFE;
	case 'I':
		return ITEM_GODMODE;
	case 'Z':
		return ITEM_CASPER;
	}
	return ITEM_NOTHING;
}

/* Script native: the player is well again, and so are the gun and the vehicle; an invulnerable player gets the health later. */
int gp_player_restore(void)
{
	PlayerEntity *player = MainGameData->player;
	PlayerEntity *vehicle = player->vehicle;

	if (MainGameData->player_invulnerable != 0) {
		if (health_boosted != 0)
			health_pending = 8000 - player->health;
		else
			health_pending = 6000 - player->health;
	} else
		if (health_boosted != 0)
			player->health = 8000;
		else
			player->health = 6000;
	health_bar_timer = 70;
	if (gun_number != 0)
		gun_ammunition = weapons[gun_number].ammunition;
	if (vehicle != 0)
		vehicle->as.vehicle.fuel = 3000;
	return GP_NEXT;
}

#define BLUE_SPARKS 0x80000000	/* with the size */

/* A burst of sparks at a point of the level: eight shaded triangles around it that end in black.  The scripts give its size and
   the point; BLUE_SPARKS makes it blue, not orange. */
void spark_burst_draw(void)
{
	int size = gp_arg0;
	VECTOR position;
	SVECTOR center;
	int blue, depth, across, down, number;
	POLY_G3 *triangle;

	blue = size & BLUE_SPARKS;
	if (blue)
		size &= ~BLUE_SPARKS;
	position.vx = gp_arg1;
	position.vy = gp_arg2;
	position.vz = gp_arg3;
	PushMatrix();
	SetRotMatrix(&main_view_matrix);
	depth = world_to_screen(&position, 0, (long *)&center);
	if (depth != 0) {
		across = size * rsin(0) >> 12;
		down = size * rsin(1024) >> 13;
		for (number = 0; number < 8; number++) {
			triangle = (POLY_G3 *)NextPrimitive;
			setPolyG3((POLY_G3 *)NextPrimitive);
			triangle->x0 = center.vx;
			triangle->y0 = center.vy;
			triangle->x1 = center.vx + across;
			NextPrimitive += sizeof(POLY_G3);
			triangle->y1 = center.vy + down;
			across = size * rsin((number + 1) * 512 - 1) >> 12;
			triangle->x2 = center.vx + across;
			down = size * rsin(((number + 3) * 512 - 1) & 4095) >> 13;
			triangle->y2 = center.vy + down;
			if (blue) {
				setRGB0(triangle, 0, 0, 240);
			} else {
				setRGB0(triangle, 240, 170, 0);
			}
			setRGB1(triangle, 0, 0, 0);
			setRGB2(triangle, 0, 0, 0);
			SetSemiTrans(triangle, 1);
			addPrim(&FrameOt[(depth >> 2) & 2047], triangle);
		}
	}
	PopMatrix();
}

/* Script native: draws the spark burst, with the stack in the scratchpad during the call. */
int gp_spark_burst_draw(void)
{
	SetSpadStack(SPAD_STACK_ADDR);
	spark_burst_draw();
	ResetSpadStack();
	return GP_NEXT;
}

/* Script native: gives the player an item.  Argument 0 says which: 0: the one the letter in its model's name stands for, 3: the
   one its own number names, 4: the laser; 1 only finds out which item it is and plays the sound.  The thread learns what to
   show: the item's number, ITEM_NOTHING, ITEM_NO_USE or ITEM_HAS_IT. */
int gp_item_apply(void)
{
	PlayerEntity *entity = driven_entity;
	int praised = 1, sound = 0;
	int how, item, size, health;
	PlayerEntity *vehicle, *player;

	gp_thread->result = ITEM_NOTHING;
	how = gp_arg0;
	if (how != 0) {
		if (how == 4) {
			laser_grant();
			return GP_NEXT;
		}
		if (how == 3)
			item = entity->as.item.number;
		else {
			item = item_letter_weapon(entity->model->name[2]);
			gp_thread->result = item;
			if (how == 1)
				sound_play(AMFX, 47, -2, -2);
			return GP_NEXT;
		}
	} else
		item = item_letter_weapon(entity->model->name[2]);
	switch (item) {
	case WEAPON_LASER:		/* the laser: one level more */
		if (laser_level < 2) {
			laser_level++;
			gp_thread_arguments_push(gp_spawn_named(MainGameData, "showLaz", "GLOBAL", 0), 1, 1);
			laser_charge = -weapons[WEAPON_LASER].pause;
		}
		gun_select(WEAPON_LASER, 0, 0);
		gp_thread->result = ITEM_NOTHING;
		break;
	case WEAPON_RAPID:
	case WEAPON_FLAME:
	case WEAPON_HEAT:
	case WEAPON_FREEZE:
	case WEAPON_NUKE:		/* a gun */
		gun_stays_when_empty = 0;
		gp_thread->result = gun_number == item ? ITEM_NOTHING : item;
		gun_select(item, entity->as.item.ammunition, entity->as.item.options);
		break;
	case WEAPON_INSTA:
		gp_thread->result = item;
		gun_stays_when_empty = 0;
		gun_select(item, entity->as.item.ammunition, entity->as.item.options);
		break;
	case WEAPON_MEGA:
		gun_stays_when_empty = 0;
		gp_thread->result = gun_number == item ? ITEM_HAS_IT : item;
		gun_select(item, entity->as.item.ammunition, entity->as.item.options);
		break;
	case ITEM_HEALTH:	/* health */
		gp_thread->result = ITEM_NOTHING;
		size = entity_info_number(entity);
		if (size == 2 || mailbox->cheats & CHEAT_BEST_HEALTH) {
			health_boosted = 1;
			if (MainGameData->player_invulnerable)
				health_pending = 8000;
			else
				MainGameData->player->health = 8000;
		} else if (MainGameData->player_invulnerable)
			health_pending = (size + 1) * 3000;
		else {
			MainGameData->player->health += (size + 1) * 3000;
			health = MainGameData->player->health;
			if (health_boosted ? health > 8000 : health > 6000)
				MainGameData->player->health = health_boosted ? 8000 : 6000;
		}
		health_bar_timer = 70;
		sound = 47;
		break;
	case ITEM_LIFE:	/* one life, or two */
		gp_spawn_named(MainGameData, "drawman", "GLOBAL", 0);
		sound = 47;
		if (entity_info_number(entity) == 3)
			MainGameData->lives += 2;
		else
			MainGameData->lives++;
		gp_thread->result = ITEM_NOTHING;
		break;
	case 21:	/* no letter stands for it */
		sound = 47;
		gp_thread->result = ITEM_NOTHING;
		break;
	case ITEM_JET_PACK:
		sound = 47;
		gp_thread->result = ITEM_JET_PACK;
		break;
	case ITEM_FUEL:	/* for the vehicle */
		vehicle = MainGameData->player->vehicle;
		if (vehicle != 0) {
			sound = 47;
			gp_thread->result = ITEM_FUEL;
			vehicle->as.vehicle.fuel = 3000;
		} else {
			praised = 0;
			gp_thread->result = ITEM_NO_USE;
		}
		break;
	case ITEM_GODMODE:	/* nothing hurts the player for a while */
		player = MainGameData->player;
		if (player->health <= 0 || player->flags & ENTITY_CHANGED) {
			praised = 0;
			gp_thread->result = ITEM_NO_USE;
		} else {
			gp_spawn_named(player, "godmode", "OBJ", 0);
			sound = 47;
			gp_thread->result = ITEM_NOTHING;
		}
		break;
	case ITEM_CASPER:	/* the player cannot be seen for a while */
		gp_spawn_named(MainGameData->player, "casper", "OBJ", 0);
		sound = 47;
		gp_thread->result = ITEM_NOTHING;
		break;
	default:
		gp_thread->result = ITEM_NOTHING;
		praised = 0;
		break;
	}
	if (!(entity->as.item.options & ITEM_SILENT)) {
		if (praised)
			bark_set_play(item);
		if (sound != 0)
			sound_play(AMFX, sound, -2, -2);
	}
	return GP_NEXT;
}

/* Script native: the player gets the health that was put aside, up to the most there can be. */
int gp_pending_health_give(void)
{
	if (health_pending != 0)
		health_bar_timer = 70;
	MainGameData->player->health += health_pending;
	health_pending = 0;
	if (MainGameData->player->health > (health_boosted != 0 ? 8000 : 6000))
		MainGameData->player->health = health_boosted != 0 ? 8000 : 6000;
	return GP_NEXT;
}

/* Script native: result = a free slot for a charge in flight (charge_slot_allocate). */
int gp_charge_slot_allocate(void)
{
	gp_thread->result = charge_slot_allocate();
	return GP_NEXT;
}

/* Draws a ring of light around a place, lying flat: a disc of 16 see-through triangles and around it a band of 16 pieces that
   fades out.  Script arguments: 0 the disc's radius; 1 the band's width, in hundredths (nearly) of the radius; 2 and 3 the
   colours of the band and of the disc (0: not drawn; under 256 a grey, else red, green and blue from the top byte down; a
   disc's colour that is odd is brightest in the middle, others at the edge); 4 to 6 the place; 7 how much nearer it is sorted;
   8 how far the middle stands above the disc's edge and the band's outside below it (negative: the edge trembles by as much);
   9, when not 0: the light grows and fades along the ring, by twice so much from one piece to the next. */
void light_ring_draw(void)
{
	SVECTOR points[3];
	long depths[4];
	long screen_even[4], screen_odd[4];
	int x, y, z, nearer, step, light, width, radius, number, tremble, odd = 0;
	int red, green, blue, outer_red, outer_green, outer_blue;
	int outer, inner, height, angle, phase = 0, last_light, grey;
	long *last, *now;
	POLY_G3 *triangle;
	POLY_G4 *piece;

	PushMatrix();
	SetRotMatrix(&main_view_matrix);
	SetTransMatrix(&main_view_matrix);
	radius = gp_arg0;
	width = gp_arg1;
	outer = gp_arg2;
	inner = gp_arg3;
	x = gp_arg4 - MainGameData->view_position.vx;
	y = gp_arg5 - MainGameData->view_position.vy;
	z = gp_arg6 - MainGameData->view_position.vz;
	nearer = gp_arg7;
	height = gp_arg8;
	if (height < 0) {
		tremble = -height;
		height = 0;
	} else
		tremble = 0;
	points[0].vx = x;
	points[0].vy = y - height;
	points[0].vz = z;
	points[1].vy = y;
	points[2].vy = y + height;
	step = gp_arg9 * 2;
	light = 0;
	angle = 0;
	if ((u_int)inner >= 256) {
		red = inner >> 24 & 0xFF;
		green = inner >> 16 & 0xFF;
		blue = inner >> 8 & 0xFF;
	} else
		red = green = blue = inner;
	if ((u_int)outer >= 256) {
		outer_red = outer >> 24 & 0xFF;
		outer_green = outer >> 16 & 0xFF;
		outer_blue = outer >> 8 & 0xFF;
	} else
		outer_red = outer_green = outer_blue = outer;
	for (number = 0; number < 17; number++) {
		angle += 256;
		if (angle > 4096)
			angle -= 4096;
		points[1].vx = x + rcos(angle) * radius / 4096;
		points[1].vz = z + rsin(angle) * radius / 4096;
		points[2].vx = points[1].vx + ((points[1].vx - x) * width * 40 >> 12);
		points[2].vz = points[1].vz + ((points[1].vz - z) * width * 40 >> 12);
		if (tremble != 0)
			points[1].vy = y - rand() % tremble;
		gte_ldv3c(points);
		gte_rtpt();
		odd = !odd;
		gte_stsxy3c(odd ? screen_even : screen_odd);
		last = odd ? screen_odd : screen_even;
		now = odd ? screen_even : screen_odd;
		if (number == 0)
			continue;
		gte_stsz3c(depths);
		last_light = light;
		phase += step;
		if (phase > 256)
			phase -= 256;
		if (phase <= 128)
			light = phase;
		else
			light = 256 - phase;
		if (inner != 0 && depths[1] != 0) {
			triangle = (POLY_G3 *)NextPrimitive;
			setPolyG3((POLY_G3 *)NextPrimitive);
			NextPrimitive += sizeof(POLY_G3);
			*(long *)&triangle->x0 = last[1];
			*(long *)&triangle->x1 = now[1];
			*(long *)&triangle->x2 = last[0];
			if (step != 0) {
				grey = inner * last_light * 40 >> 12;
				setRGB0(triangle, grey, grey, grey);
				grey = inner * light * 40 >> 12;
				setRGB1(triangle, grey, grey, grey);
				setRGB2(triangle, 0, 0, 0);
			} else if (inner >= 256 && inner & 1) {
				setRGB0(triangle, 0, 0, 0);
				setRGB1(triangle, 0, 0, 0);
				setRGB2(triangle, red, green, blue);
			} else {
				setRGB0(triangle, red, green, blue);
				setRGB1(triangle, red, green, blue);
				setRGB2(triangle, 0, 0, 0);
			}
			SetSemiTrans(triangle, 1);
			addPrim(&FrameOt[(depths[1] >> 4) - nearer & 2047], triangle);
		}
		if (outer != 0 && depths[1] != 0) {
			piece = (POLY_G4 *)NextPrimitive;
			setPolyG4((POLY_G4 *)NextPrimitive);
			NextPrimitive += sizeof(POLY_G4);
			*(long *)&piece->x0 = last[1];
			*(long *)&piece->x1 = now[1];
			*(long *)&piece->x2 = last[2];
			*(long *)&piece->x3 = now[2];
			if (step != 0) {
				grey = outer * (128 - last_light) * 40 >> 12;
				setRGB0(piece, grey, grey, grey);
				grey = outer * (128 - light) * 40 >> 12;
				setRGB1(piece, grey, grey, grey);
			} else if (outer >= 256) {	/* the same in both cases */
				setRGB0(piece, outer_red, outer_green, outer_blue);
				setRGB1(piece, outer_red, outer_green, outer_blue);
			} else {
				setRGB0(piece, outer_red, outer_green, outer_blue);
				setRGB1(piece, outer_red, outer_green, outer_blue);
			}
			setRGB2(piece, 0, 0, 0);
			setRGB3(piece, 0, 0, 0);
			SetSemiTrans(piece, 1);
			addPrim(&FrameOt[(depths[1] >> 4) - nearer & 2047], piece);
		}
	}
	PopMatrix();
}

/* Script native: draws a ring of light (light_ring_draw), with the stack in the scratchpad during the call. */
int gp_light_ring_draw(void)
{
	SetSpadStack(SPAD_STACK_ADDR);
	light_ring_draw();
	ResetSpadStack();
	return GP_NEXT;
}

/* Script native: gives the entity the pictures of gun flash argument 0 (an index of gun_texture_names). */
int gp_gun_texture_set_attach(void)
{
	gun_textures_load(driven_entity, gp_arg0);
	return GP_NEXT;
}

/* Script native: a shot of weapon argument 0 that nobody fired; its velocity is arguments 1 to 3. */
int gp_shot_place(void)
{
	SVECTOR velocity;

	velocity.vx = gp_arg1;
	velocity.vy = gp_arg2;
	velocity.vz = gp_arg3;
	gp_thread->result = (int)particles_spawn(0, gp_arg0, 0, &velocity);
	return GP_NEXT;
}

/* Script native: gives the entity the pictures of weapon argument 0's flash. */
int gp_gun_textures_attach(void)
{
	gun_textures_attach(driven_entity, (short)gp_arg0);
	return GP_NEXT;
}

/* Script native: gives an entity that is a gun to pick up the texture of its kind. */
int gp_item_texture_attach(void)
{
	PlayerEntity *entity = driven_entity;
	short kind;

	if (entity == 0)
		return GP_NEXT;
	kind = item_letter_weapon(entity->model->name[2]);
	if (kind >= WEAPON_RAPID && (kind < WEAPON_FREEZE || kind == WEAPON_NUKE))
		gun_textures_attach(driven_entity, kind);
	return GP_NEXT;
}

/* Script native: result = an entity with the model of this name, whose number is the entity's own; 0: the entity itself has it
   or there is none. */
int gp_entity_with_model_find(void)
{
	PlayerEntity *entity = driven_entity;
	PlayerEntity *other;
	Model *model;

	model = named_node_lookup(name_with_number(entity->model->name, (char *)getScratchAddr(3)));	/* the first argument's text */
	gp_thread->result = (int)model;
	if (entity->model == model) {
		gp_thread->result = 0;
		return GP_NEXT;
	}
	if (gp_thread->result == 0)
		return GP_NEXT;
	for (other = MainGameData->active_entities; other != 0; other = other->next_active)
		if ((int)other->model == gp_thread->result) {
			gp_thread->result = (int)other;
			break;
		}
	return GP_NEXT;
}

/* Script native: turns script_vectors[1] by the entity's rotation; the result is script_vectors[0]. */
int gp_vector_turn(void)
{
	PlayerEntity *entity = driven_entity;
	SVECTOR unturned;
	MATRIX matrix;
	long flag;

	PushMatrix();
	RotMatrixZYX(&entity->rotation, &matrix);
	matrix.t[0] = matrix.t[1] = matrix.t[2] = 0;
	SetTransMatrix(&matrix);
	SetRotMatrix(&matrix);
	unturned.vx = entity->script_vectors[1].vx;
	unturned.vy = entity->script_vectors[1].vy;
	unturned.vz = entity->script_vectors[1].vz;
	RotTrans(&unturned, &entity->script_vectors[0], &flag);
	PopMatrix();
	return GP_NEXT;
}

/* Script native, not finished: number 53 does nothing. */
int gp_unfinished_native_53(void)
{
	return GP_NEXT;
}

/* Turns a point of an entity's joint into the entity's space, with the joint's own place or without. */
void joint_point_place(PlayerEntity *entity, SVECTOR *point, int with_place, VECTOR *placed, int joint)
{
	MATRIX pose;
	long flag;

	PushMatrix();
	entity_joint_matrix(entity, &pose, joint);
	SetRotMatrix(&pose);
	if (with_place == 0)
		pose.t[0] = pose.t[1] = pose.t[2] = 0;
	SetTransMatrix(&pose);
	RotTrans(point, placed, &flag);
	PopMatrix();
}

/* Script native: turns the point in arguments 0 to 2 as argument 3 says into the entity's place, and writes it back. */
int gp_point_place(void)
{
	VECTOR placed;
	SVECTOR point;

	point.vx = gp_argument(0);
	point.vy = gp_argument(1);
	point.vz = gp_argument(2);
	joint_point_place(driven_entity, &point, gp_argument(3), &placed, 0);
	gp_result_store(0, placed.vx);
	gp_result_store(1, placed.vy);
	gp_result_store(2, placed.vz);
	return GP_NEXT;
}

/* Script native: result = 1 while something is read from the disc or waits for the next frame. */
int gp_reads_wait(void)
{
	gp_thread->result = cd_queue_head != 0 || frame_callback_count() != 0;
	return GP_NEXT;
}

/* A part of an entity bursts: its joint disappears in a flash, and the player's voice stops. */
void joint_burst(PlayerEntity *entity, int joint)
{
	VECTOR position;
	SVECTOR offset = {0, 0, 0};

	if (cd_busy_get() != 0 && voice_playing != 0)
		xa_stop();
	sound_play(BL01, 39, -2, -2);
	entity->scaled_joint = joint;
	entity->joint_scale.vx = entity->joint_scale.vy = entity->joint_scale.vz = 0;
	joint_point_place(entity, &offset, 1, &position, joint);
	sprite_spawn(2, &position, 16, 0);
}

/* Something heavy moves towards a point (moving): whatever lives between it and the point is pushed along or, direction -1, drawn
   to it, the more the nearer it is; what it reaches is crushed. */
void crush_probe(PlayerEntity *crusher, int force, int direction, VECTOR *moving)
{
	PlayerEntity *entity;
	int gap = 666;
	int reached, x, z, beside;

	if (crusher->as.press.force < 163)
		return;
	for (entity = MainGameData->active_entities; entity != 0; entity = entity->next_active) {
		reached = 0;
		if (entity->parent == 0 && entity->contact_kind & (KIND_LIVING | KIND_PLAYER) && entity->health > 0) {
			if (ABS(entity->position.vy - crusher->position.vy) < (crusher->height >> 2) * 3) {
				x = moving->vx;
				z = moving->vz;
				if (ABS(x) > ABS(z)) {
					beside = crusher->position.vz - entity->position.vz;
					if (crusher->position.vx < x) {
						if (ABS(beside) < 3000 && entity->position.vx < x && crusher->position.vx < entity->position.vx) {
							gap = entity->position.vx - crusher->position.vx;
							entity->velocity.vx -= direction * ((40 - (ABS(gap) * 4160 >> 18)) * force * 12 >> 12);
							reached = 1;
						}
					} else {
						if (ABS(beside) < 3000 && entity->position.vx > x && crusher->position.vx > entity->position.vx) {
							gap = entity->position.vx - crusher->position.vx;
							entity->velocity.vx += direction * ((40 - (ABS(gap) * 4160 >> 18)) * force * 12 >> 12);
							reached = 1;
						}
					}
				} else {
					beside = crusher->position.vx - entity->position.vx;
					if (crusher->position.vz < z) {
						if (ABS(beside) < 3000 && entity->position.vz < z && crusher->position.vz < entity->position.vz) {
							gap = entity->position.vz - crusher->position.vz;
							entity->velocity.vz -= direction * ((40 - (ABS(gap) * 4160 >> 18)) * force * 12 >> 12);
							reached = 1;
						}
					} else {
						if (ABS(beside) < 3000 && entity->position.vz > z && crusher->position.vz > entity->position.vz) {
							gap = entity->position.vz - crusher->position.vz;
							entity->velocity.vz += direction * ((40 - (ABS(gap) * 4160 >> 18)) * force * 12 >> 12);
							reached = 1;
						}
					}
				}
			}
			if (direction == 1 && reached && ABS(gap) < 300) {
				if (entity == MainGameData->player) {
					if (player_held_animation == 0 && !MainGameData->player_invulnerable) {
						entity->health = 0;
						animation_blend(entity, 15);
						player_held_animation_start(0, 15);
						entity->velocity.vx = entity->velocity.vy = entity->velocity.vz = entity->frame_step = 0;
						entity->probe_reach = 0;
						joint_burst(entity, 18);
					}
				} else {
					gp_event_post(entity, EVENT_HIT, (int)crusher);
					entity->health = 0;
					gp_event_post(entity, EVENT_KILLED, (int)crusher);
				}
			}
		}
	}
}

/* Script native: a script's press (how hard: attribute 16) crushes what is between its two sides; its sound rises and grows louder with it. */
int gp_press_crush(void)
{
	PlayerEntity *entity = driven_entity;
	int force = entity->as.press.force;
	EntitySound *sound = sound_list_find(entity->sounds, 2112);
	int loudness;

	if (sound != 0) {
		loudness = force * 1200 >> 12;
		if (loudness > 20)
			sound->volume_adjust = 0;
		else
			sound->volume_adjust = loudness * 5 - 100;
		sound->note_adjust = (force * 360 >> 12) - 30;
	}
	crush_probe(entity, force, 1, &entity->script_vectors[0]);
	crush_probe(entity, force, -1, &entity->script_vectors[1]);
	return GP_NEXT;
}

/* Script native: moves the light of a shot, three effects in the bytes of argument 4, on from colour argument 0 to argument 1:
   step argument 2 of argument 3. */
int gp_shot_light_step(void)
{
	int from = gp_arg0;
	int to = gp_arg1;
	int part = gp_arg2;
	int steps = gp_arg3;
	int second = ((u_char *)&gp_arg4)[1];
	int third = ((u_char *)&gp_arg4)[2];
	int first = ((u_char *)&gp_arg4)[0];
	VECTOR place;	/* nothing uses it */
	int red, green, blue, size;

	if (steps != 0) {
		part = (part << 12) / steps;
		red = (from >> 24) & 0xFF;
		red += (((to >> 24) & 0xFF) - red) * part >> 12;
		green = (from >> 16) & 0xFF;
		green += (((to >> 16) & 0xFF) - green) * part >> 12;
		blue = (from >> 8) & 0xFF;
		blue += (((to >> 8) & 0xFF) - blue) * part >> 12;
		size = part * 15 >> 12;
		sprite_effect_rescale(first, size + 25);
		sprite_effect_rescale(second, size + 7);
		sprite_effect_rescale(third, size + 10);
		sprite_colour_set_by_handle(first, red, green, blue);
		sprite_colour_set_by_handle(second, red >> 1, green >> 1, blue >> 1);
		sprite_colour_set_by_handle(third, green, red, blue);
	}
	return GP_NEXT;
}

/* A blue line on the screen, half transparent; each shade is half as bright. */
void hud_line_draw(int x, int y, int width, int height, int shade)
{
	LINE_F2 *line = (LINE_F2 *)NextPrimitive;

	setLineF2((LINE_F2 *)NextPrimitive);
	setXY2(line, x, y, x + width, y + height);
	NextPrimitive += sizeof(LINE_F2);
	setRGB0(line, 50 >> shade, 50 >> shade, 160 >> shade);
	SetSemiTrans(line, 1);
	addPrim(&FrameOt[5], line);
}

/* An angle between -2048 and 2048, for one that is a turn too large or too small. */
#define ANGLE_WRAP(angle) ((angle) > 2048 ? (angle) - 4096 : (angle) < -2048 ? (angle) + 4096 : (angle))

/* The marks on the screen that show where the player aims: two bars with ticks, moved by the camera's turn and tilt; not while
   the camera is under water or an animation holds the player. */
void crosshair_draw(void)
{
	int angle = CameraFollowAngles.vy - aim_base_heading;
	int tilt = MainGameData->camera->rotation.vx;
	int x, y;

	if (MainGameData->camera->surface_height >= MainGameData->camera->position.vy && player_held_animation == 0) {
		x = 171 - (ANGLE_WRAP(angle) >> 5);
		y = 48 - ((tilt > 2048 ? tilt - 4096 : tilt) >> 4);
		hud_line_draw(x + 1, y, 168, 0, 1);
		hud_line_draw(x, y + 1, 0, 10, 0);
		hud_line_draw(x + 170, y + 1, 0, 10, 0);
		hud_line_draw(x + 1, y + 80, 168, 0, 1);
		hud_line_draw(x, y + 79, 0, -10, 0);
		hud_line_draw(x + 170, y + 79, 0, -10, 0);
		hud_line_draw(x + 85, y - 1, 0, -10, 0);
		hud_line_draw(x + 85, y + 81, 0, 10, 0);
	}
}

/* What the player's guns, WEAPON_RAPID to WEAPON_MEGA, are called: their models, and what is shown when one is picked up. */
char *gun_short_names[7] = {"RAPID", "FLAME", "HEAT", "INSTA", "FREEZE", "NUKE1", "MEGA"};
char *gun_long_names[7] = {
	"ATOMDICER& Rapid-fire plasmatik",
	"KRISPI 500& Flamespitter",
	"LOKENBURN& Heatseek 360",
	"XENOMATIK& Instant alien generator",
	"CHILCO 350& Ice-Blaster",
	"NUKE-O-MATIK& Atomscatter 9000",
	"FISSION& One Shot Mega-blast",
};

/* Script native: an item the player picked up is shown with its name (kind 1: a level of the laser, 666: the Blastomatik, others:
   a gun), growing for the first 25 frames; at frame 666 the gun's model is made.  Nothing is shown while a menu is open. */
int gp_item_pick(void)
{
	char text[40];
	int kind, frame, shown, shade, brightness;
	u_char *colour;
	PlayerEntity *entity;

	gp_thread->result = 1;
	kind = gp_arg0;
	frame = gp_arg1;
	shown = MainGameData->menu_active == 0;
	menu_font_select(menu_font.slot, 1, 5120, 1, 1, 1);
	if (kind == WEAPON_LASER && shown) {
		colour = effect_colours[laser_level];
		shade = frame < 25 ? frame * 16384 >> 12 : 100;
		menu_rgb_set(colour[0] * shade * 40 >> 12, colour[1] * shade * 40 >> 12, colour[2] * shade * 40 >> 12);
		sprintf(text, "%d00 tetrawatt charge-up", laser_level + 1);
		text_draw_centred(256, 95, text, 0);
	} else if (kind == 666 && shown) {
		shade = frame < 25 ? frame * 16384 >> 12 : 100;
		menu_rgb_set(230 * shade * 40 >> 12, 60 * shade * 40 >> 12, 69 * shade * 40 >> 12);
		text_draw_centred(256, 40, "BLASTOMATIK& Death Merchant 220 (Deluxe)", 0);
	} else {
		if (item_pick_frame == MainGameData->frames)
			item_pick_frame = MainGameData->frames + 2;
		else if (item_pick_frame == MainGameData->frames + 1) {
			item_pick_frame = 0;
			gp_thread->result = 0;
		} else if (frame >= 3)
			item_pick_frame = MainGameData->frames;
		if (frame == 666) {
			entity = entity_spawn(0, gun_short_names[kind - WEAPON_RAPID]);
			if (entity != 0) {
				gp_spawn_named(entity, "rotGun", "OBJ", 0);
				entity->scale.vx = entity->scale.vz = 1024;
				entity->as.item.number = kind;
				entity->scale.vy = 512;
				if (!shown)
					entity->hidden = 1;
			}
		} else {
			entity = driven_entity;
			if (shown) {
				entity->hidden = 0;
				if (frame < 25) {
					entity->scale.vy = (entity->scale.vx = entity->scale.vz = frame * 40) >> 1;
					brightness = frame * 5;
				} else
					brightness = 125;
				menu_rgb_set(brightness, brightness * 2, brightness);
				text_draw_centred(256, 80, gun_long_names[kind - WEAPON_RAPID], 0);
			} else
				entity->hidden = 1;
		}
	}
	return GP_NEXT;
}

/* Script native: result = a seeking shot whose target is marked and that has no second or third one: the last one in play, but
   one that is after this entity before all others; 0: there is none. */
int gp_seeking_shot_find(void)
{
	PlayerEntity *entity, *found = 0;
	PlayerEntity *target = driven_entity;
	u_char kind;

	for (entity = MainGameData->active_entities; entity != 0; entity = entity->next_active) {
		if (entity->model != 0 && strcmp(entity->model->name, "NUKE2") == 0) {
			kind = entity->weapon;
			if ((kind == WEAPON_HEAT || kind == WEAPON_HEAT_ONE) && entity->second_target == 0 && entity->third_target == 0 && !(entity->flags & ENTITY_UNMARKED)) {
				found = entity;
				if (entity->other == target)
					break;
			}
		}
	}
	gp_thread->result = (int)found;
	return GP_NEXT;
}
