/* blasto.h: the types and declarations of the game's own files, for BLASTO and BABES.  What the front end has too stands in engine/engine.h. */
#include "../engine/engine.h"	/* the types and declarations all the programs share */
#include <stdarg.h>	/* va_list (gp_arguments_push) */
#ifndef BLASTO_H
#define BLASTO_H

#define WORD(member)	(*(u_long *)&(member))	/* four bytes at once, for the C versions: x and y, a colour with its code, or u, v and what stands above them */

/* Two steps the C versions of the drawing functions share. */

/* The three corners of a triangle, x and y in one word each. */
#define SET_POINTS(triangle, first, second, third) do { \
	WORD((triangle)->x0) = first; \
	WORD((triangle)->x1) = second; \
	WORD((triangle)->x2) = third; \
} while (0)

/* Puts a triangle, so many words long, in front of a list. */
#define ADD_TO_LIST(list, triangle, words) do { \
	(triangle)->tag = list & 0xFFFFFF | (words) << 24; \
	list = (u_long)(triangle) & 0xFFFFFF; \
} while (0)

/* An array scripts share by number (script_array_allocate): `count` values follow. */
typedef struct ScriptArray {
	struct ScriptArray *next, *previous;
	int number;
	int count;
	int values[1];
} ScriptArray;

/* A thread's two stacks (pathkern.c): the arguments and local variables, and the positions to return to with the values an
   operator saves. */
void gp_stack_push(StackSegment **stack, int value, void *address);
int gp_stack_pop(StackSegment **stack);
int gp_stack_value(StackSegment **stack, int depth);
void *gp_stack_address(StackSegment **stack, int depth);
void gp_section_load(ScriptSection *section, void *exports, void *code);
void gp_thread_arguments_push(GpThread *thread, int count, ...);
void gp_event_post(void *owner, int event, int argument);
void gp_thread_spawn(GpThread *parent, ScriptOwner *owner);
/* Two words of text that are copied and compared as such: the names scripts give threads and records. */
typedef struct {
	int words[2];
} ShortName;

/* The stack in the scratchpad for one call: the macros of Sony's sample SPADSTK.H (GRAPHICS/TEXADDR/WAVE), which keeps
   24 bytes free under the saved stack pointer where the game keeps 4.  Used only around the calls that draw the
   effects. */
#define SPAD_STACK_ADDR getScratchAddr(255)	/* the last word; needs <libetc.h> */
#define SetSpadStack(address) { \
	__asm__ volatile ("move $8,%0" : : "r" (address) : "$8", "memory"); \
	__asm__ volatile ("sw $29,0($8)" : : : "$8", "memory"); \
	__asm__ volatile ("addiu $8,$8,-4" : : : "$8", "memory"); \
	__asm__ volatile ("move $29,$8" : : : "$8", "memory"); \
}
#define ResetSpadStack() { \
	__asm__ volatile ("addiu $29,$29,4" : : : "$29", "memory"); \
	__asm__ volatile ("lw $29,0($29)" : : : "$29", "memory"); \
}

extern int face_script_data[10];		/* what tagged_face_scripts_call gives the scripts */
extern VECTOR ground_surface_normal, sliding_floor_normal;	/* the normals of the floor under the player and of what it slides on */

/* A texture a cell uses; the list follows the cell's faces. */
typedef struct CellTexture {
	short width, height;
	short bits;		/* 4 or 8 a pixel */
	short texture;		/* index in the level's texture_slots */
	int data_offset;
} CellTexture;

/* A coloured face as it stands in the level: a LevelFace up to its colours, 44 bytes long. */
typedef struct ColouredFace {
	short normal_x, normal_y, normal_z;
	short plane_distance;
	short x0, y0, z0;
	short ground;
	short x1, y1, z1;
	unsigned short tag;
	short x2, y2, z2;
	unsigned short farther_back;
	CVECTOR colours[3];
} ColouredFace;

/* The corners of a level's faces are counted from the corner of the block of 16384 units that their cell lies in: a place in its block, and
   the block's corner.  1048576, 64 blocks, keeps what is masked positive. */
#define IN_BLOCK(place) (((place) + 1048576) & 16383)
#define BLOCK_CORNER(place) ((((place) + 1048576) & ~16383) - 1048576)

/* One of the same in an .NMC file; its attributes stand behind it (nmc_spawn_record). */
typedef struct NmcRecord {
	char model[8], script[8];
	unsigned char attribute_mask[8];	/* 5 are used */
} NmcRecord;

/* A colour with an int for each part, as the background's is kept. */
typedef struct WideColour {
	int red, green, blue, pad;
} WideColour;

/* What a finished background read needs: the uses of a 24-byte record of read_copy_pool. */
typedef struct CellRead {	/* blf_cell_stream, blf_group_stream, blf_textures_stream */
	CellState *cell_state;	/* for a block of four cells: the first cell read | the last << 4 */
	int x, z;
	int level_serial;
	int unused_zero;	/* set to 0; nothing reads it */
	int data_offset;	/* where the data begins in the buffer */
} CellRead;

typedef struct ModelRead {	/* spawn_entry_prepare */
	SpawnEntry *entry;
	LevelNode *level;
	int x, y, z;
	int data_offset;
} ModelRead;

/* AssetRecord.state */
#define ASSET_ABSENT 0
#define ASSET_READING 1
#define ASSET_LOADED 2
#define ASSET_FAILED 3	/* there is no such file; a .BLO file is asked for again when the level has it */
typedef struct AssetRecord {	/* known_asset_slots: what is known of a model's file, by name */
	char name[8];
	unsigned char solid;	/* 0: a .BOF file; else a .BLO file */
	unsigned char state;	/* ASSET_ABSENT ... */
	unsigned char preloaded;	/* 1: it came with the preloaded data and stays in memory */
	unsigned char unused_priority;	/* 128, for some enemies from 70 to 200 (object_register); nothing reads it */
} AssetRecord;

typedef struct AssetRead {	/* spawn_entry_prepare, for a model nobody waits for */
	AssetRecord *asset;	/* 0: used up */
	int pad_04[4];
	int data_offset;
} AssetRead;

typedef struct ObjectRead {	/* object_load_in_background */
	ScriptOwner *owner;	/* gets EVENT_LOADED when it is done */
	struct Model *(*done)();
	char *name;
	char pad_0C[4];
	int request_serial;
	int data_offset;
} ObjectRead;

typedef struct LevelRead {	/* blf_level_load */
	int level_serial;
	int pad_04[4];
	int data_offset;
} LevelRead;

typedef struct NmcRead {	/* nmc_level_read */
	LevelNode *level;
	int pad_04[4];
	int data_offset;
} NmcRead;

typedef struct BackgroundRead {	/* bground_load */
	int number;		/* -1: it has been used */
	int pad_04[4];
	int data_offset;
} BackgroundRead;

/* A joint of a BOF, in the order of a walk through its tree (28 bytes). */
#define JOINT_STAYS 1	/* BofJoint.flags: at its own place; else the frame has it */
typedef struct BofJoint {
	unsigned short frame_offset;
	unsigned short vertices_offset;	/* its vertices, behind the header's vertices_offset */
	unsigned short first_child;	/* the number of the first joint that hangs on it; 0: none */
	unsigned char last;		/* 255: the last one on its parent */
	unsigned char flags;		/* JOINT_STAYS */
	int number;
	short place_x, place_y, place_z;	/* on its parent */
	unsigned char pad_12[10];
} BofJoint;

/* A value between the ones of two frames: `part` of 256 of the way. */
#define between(from, to, part) ((from) + (((to) - (from)) * (part) >> 8))
int joint_turn_x_decode(signed char *turns);
int joint_turn_y_decode(signed char *turns);
int joint_turn_z_decode(signed char *turns);
int joint_place_x_decode(BofJoint *joint, signed char *frame);
int joint_place_y_decode(BofJoint *joint, signed char *frame);
int joint_place_z_decode(BofJoint *joint, signed char *frame);

/* ---- characters (anims.c) ---- */
/* A point of a character that is not the origin: the muzzle and the like. */
typedef struct ClassSocket {
	int x, y, z;
	int weapon;		/* what is fired from it */
} ClassSocket;

/* What all entities of a kind share, set by the script CHARDEF (class_register; 81 records of 100 bytes). */
typedef struct EntityClass {
	char name[8];
	ClassSocket sockets[2];
	short markers[8];		/* frames of its animations */
	short width, height, ray_radius;
	char pad_3E[2];
	SVECTOR damping;		/* 4096: it stops at once */
	short animation_rate;		/* 256: one frame a tick */
	short animation_flags;
	short health;
	short contact_damage;
	short shot_damage;		/* +0x50; 0: its weapon's */
	short active_range;		/* farther from the player and from home it goes away */
	short sight_range, near_range;
	unsigned char shot_frames;	/* how long its shots fly to their target; 0: 100 */
	unsigned char gravity;
	unsigned int clips_start : 11;	/* where its AnimationClips start in entity_class_motion_list */
	unsigned int marker_count : 5;
	short sight_angle;		/* how far to each side it sees; 4096: all around */
	unsigned int parts_start : 11;	/* where its ClassParts start there */
	unsigned int markers_start : 11;	/* where its AnimationMarkers start there */
	unsigned int clip_count : 6;
	unsigned int part_count : 4;
} EntityClass;

/* A frame of an animation at which something happens; the lists of all classes lie in one array
   (entity_class_motion_list). */
typedef struct AnimationMarker {
	short frame;
	short parameter;
} AnimationMarker;

/* Where an animation of a class lies among its model's frames. */
typedef struct AnimationClip {
	unsigned number : 8;
	int first : 12;		/* frames, from 1 */
	int last : 12;
} AnimationClip;

/* The classes' records of animations stand in one array (entity_class_motion_list, main.c; 1050 of them); a ClassPart
   takes two. */
typedef union AnimationRecord {
	AnimationClip clip;
	AnimationMarker marker;
} AnimationRecord;

extern AnimationRecord entity_class_motion_list[];
extern AnimationMarker animation_marker_for_none;	/* main.c: what a class without markers has: none */

/* What happens when the laser tears off a part of an entity of the class.  The script BYEHEAD shows it (enemy_hit_react, weapons.c; class_part_height to class_part_sprite read the four). */
typedef struct ClassPart {
	short height;		/* how high above the entity's place it spurts */
	short spurts;		/* how often before the rest falls apart */
	short joint;		/* the one torn off; 0: all of it falls apart at once */
	short sprite;		/* the kind of sprites that spurt */
} ClassPart;

/* The name of a model or a script, and how many use it (object_name_entries). */
typedef struct NameEntry {
	char name[8];
	unsigned char users;
} NameEntry;

/* A set of the player's animations in memory (animation_bank_slots, 14 of them). */
typedef struct AnimationSet {
	int frames_offset;
	int class_index;	/* whose animations */
	int number;
	int in_use;
} AnimationSet;

/* A picture of a level's map: what turns a place on it into one in the level. */
typedef struct MapPicture {
	int unused_mark;		/* 666 in the file */
	int level;			/* its number */
	int scale_x, offset_x;		/* 1.0 = 4096 */
	int scale_z, offset_z;
	int flags;			/* bit 0: x and z change places; all: the picture's quarter turns */
	char pad_1C[12];
} MapPicture;

/* the weapons, by their place in weapons[]; those of the enemies by what their shots do */
#define WEAPON_LASER 1	/* the Blastomatik */
#define WEAPON_RAPID 2	/* the guns the player finds: 2 to 8, called as their models are */
#define WEAPON_FLAME 3
#define WEAPON_HEAT 4	/* its shots seek up to three targets */
#define WEAPON_INSTA 5
#define WEAPON_FREEZE 6
#define WEAPON_NUKE 7
#define WEAPON_MEGA 8
#define WEAPON_SPEAR 9	/* the enemies' */
#define WEAPON_PHLEGM 10
#define WEAPON_PISTOL 11
#define WEAPON_ENEMY_FLAME 12
#define WEAPON_MEAT_SEEKER 13
#define WEAPON_SMALL_SEEKER 14	/* half as strong */
#define WEAPON_GLOW 15	/* an enemy's, in any colour */
#define WEAPON_FIREBALL 16
#define WEAPON_QUIET_FIREBALL 17	/* the same without a sound */
#define WEAPON_LIGHTNING 18
#define WEAPON_BOLT 19	/* as WEAPON_LIGHTNING, but nearer */
#define WEAPON_PLASMA 20	/* two glows, the second with the colour turned round */
#define WEAPON_PUFF_PISTOL 21	/* as WEAPON_PISTOL, with smoke */
#define WEAPON_EGG 22
#define WEAPON_TIME_BOMB 23
#define WEAPON_JELLO 24
#define WEAPON_ENEMY_FIRE_BOMB 25
#define WEAPON_ENEMY_ICE_BOMB 26
#define WEAPON_ENEMY_HEAT 27
#define WEAPON_ENEMY_FREEZE 28
#define WEAPON_HEAT_ONE 29	/* as WEAPON_HEAT with one target */
#define WEAPON_FIRE_BOMB 30	/* what WEAPON_FLAME throws after two quick presses */
#define WEAPON_ICE_BOMB 31	/* and WEAPON_FREEZE */
#define WEAPON_BEAM 100	/* not in the table */
/* Weapon.shot_flags; nothing asks for 8 */
#define SHOT_SEEKS 1	/* it is turned to a target (homing_scan) */
#define SHOT_PRESS_WAITS 2	/* a press in the pause fires when the pause is over */
#define SHOT_FIRES_WHEN_FULL 4	/* else it goes on waiting for the button */
#define SHOT_CHARGE_HEARD 0x10
#define SHOT_ENEMYS 0x20
#define SHOT_TAKES_TARGET 0x40	/* the script follows it (weapon_target_acquire) */
#define SHOT_ALONG_Z 0x80	/* of the joint, not along y */
#define SHOT_TURNED 0x100	/* to its way, as a shot with a model is */
#define SHOT_LONG_SOUND 0x200	/* that lasts from shot to shot */
#define SHOT_NOT_UNDER_WATER 0x400
/* Weapon.shot_sound, hit_sound and select_sound: numbers in a bank, or */
#define NO_SOUND 256
#define CLASS_SOUND 512		/* shot_sound: the one the class of the shooter gives, and without one the number beside it */

/* What a weapon does (40 bytes). */
typedef struct Weapon {
	short full_charge;		/* frames the button is held until the shot goes off */
	short speed;			/* of its shots; also how far ahead a target is looked for */
	unsigned char ammunition;	/* what picking it up gives */
	unsigned char charge_step;
	unsigned char pause;		/* frames between two shots */
	unsigned char muzzle_distance;	/* how far in front of the gun's joint a shot starts */
	int sound_bank;			/* the name of the bank its sound lies in */
	unsigned short shot_sound;	/* NO_SOUND, CLASS_SOUND */
	short hit_sound;
	short select_sound;
	short unused_sound;		/* 256, as the other two have it for none */
	short damage;			/* of a hit */
	short unused_number;		/* 0 */
	char *model;			/* 0: none */
	char *script;
	int shot_flags;			/* SHOT_SEEKS ... */
	short texture;			/* the gun's (gun_textures_attach) */
	short unused_texture;		/* 0 with a texture, else -1 */
} Weapon;

/* what there is to pick up besides the weapons 1 to 8 (gp_item_apply); 21 has only a sound */
#define ITEM_HEALTH 19
#define ITEM_LIFE 20
#define ITEM_GODMODE 22	/* nothing hurts the player for a while */
#define ITEM_CASPER 23	/* the player cannot be seen for a while */
#define ITEM_JET_PACK 24
#define ITEM_FUEL 25	/* for the vehicle */
/* what the script that shows an item is told instead of its number */
#define ITEM_NOTHING 666	/* nothing to show */
#define ITEM_NO_USE 69	/* of no use now */
#define ITEM_HAS_IT 70	/* the player has that gun */

/* what a ray looks for (level_ray_test, near_entities_ray_test); faces with a script are told it */
#define RAY_SHOT 1	/* it goes through FACE_LETS_SHOTS_THROUGH */
#define RAY_WALL 3
#define RAY_FLOOR 4	/* and the ceiling */
#define RAY_RIDE 8
#define RAY_WALL_2 16	/* as RAY_WALL; nothing asks for it */
#define RAY_WAY 32	/* everything in the way of what is no shot */

/* A primitive that sets how those behind it are drawn: whether they ask for the mask bit of each pixel, and whether they set it.
   In Sony's library, but in none of its headers. */
void SetPriority(DR_STP *primitive, int ask, int set);

/* Where a saved game keeps a level's parts (stored_level_records; count 0: nothing is saved). */
typedef struct SavedLevel {
	unsigned short dead_first;	/* the words of dead_bitmask: the entities that are gone */
	unsigned short spawn_count;	/* a bit of them for each entity of the level */
	unsigned short flags_first;	/* the 16 words of save_game_script_flags: the level's flags */
} SavedLevel;

/* The same for its map (stored_automap_extents): bytes of save_map_data. */
typedef struct SavedMap {
	unsigned short first, size;
} SavedMap;

/* Eight letters, as the scripts name a variable. */
typedef struct {
	int letters[2];
} VariableName;

/* A script variable that is kept in the saved game: its name, its place in the array of that name, the level it belongs to
   and its value.  A record without a name is free. */
typedef struct {
	VariableName name;
	short index;
	short level;
	int value;
} SavedVariable;

#define SAVED_GAME_MAGIC 0x9276FEED	/* the first word of a SavedGame */
/* A saved game as the memory card holds it: 3372 bytes, then the script variables (save_game_write). */
typedef struct SavedGame {
	unsigned int magic;		/* SAVED_GAME_MAGIC */
	int version;			/* 8 */
	int size;			/* 3372 */
	int highest_level;		/* the player has been in */
	int level;			/* the player is in */
	unsigned char babes[64];	/* +0x14: GameState.babes */
	SavedLevel levels[32];		/* +0x54: stored_level_records */
	int dead_words[192];		/* +0x114: dead_bitmask */
	int level_flags[240];		/* +0x414: save_game_script_flags */
	unsigned char map_bits[968];	/* +0x7D4: save_map_data */
	SavedMap maps[32];		/* +0xB9C: stored_automap_extents */
	int dead_used, flags_used, map_used;	/* +0xC1C: how much of the three is in use */
	VECTOR place;			/* +0xC28: the player's, from the level's own origin */
	SVECTOR rotation;		/* +0xC38 */
	int variable_count;		/* +0xC40 */
	int pad_C44;
	int health, health_boosted;	/* +0xC48 */
	int flags;			/* +0xC50: SAVED_... */
	int laser_level, gun_number, gun_ammunition;	/* +0xC54 */
	int lives;			/* +0xC60 */
	int continues;			/* GameState.continues */
	int hud_bars_pinned;		/* +0xC68 */
	unsigned char hand_off[192];	/* +0xC6C: the start of the block the programs hand to each other */
	SavedVariable variables[0];	/* +0xD2C */
} SavedGame;

#define SAVED_COMPANION 1		/* the player had a companion */
#define SAVED_VEHICLE 2			/* the player sat in a vehicle */
#define SAVED_UNDRESSED 4		/* GameState.player_undressed */
#define SAVED_ENDING 8			/* the player has seen an ending */
#define SAVED_GUN_STAYS 16		/* gun_stays_when_empty */
#define SAVED_BUTTONS_SWAPPED 32	/* button_groups_swapped */
SavedGame *loaded_game_get(void);
#define SAVED_VARIABLES 220
extern SavedVariable saved_variable_records[SAVED_VARIABLES];	/* main.c */
SavedVariable *saved_variable_find(VariableName *name, int level, int index);
void saved_variable_register(VariableName *name, int level, int index, int value);
extern int player_level_number;	/* levgrid.c: the number of the level the player is in */
void *entity_faces_tint(PlayerEntity *entity, int translucent, int red, int green, int blue, int amount);
/* A shaded triangle of a jointed model: the numbers of its vertices, their normals and its colour. */
typedef struct ShadedFace {
	short vertices[4];		/* the last one is not used */
	SVECTOR normals[3];
	CVECTOR colour;			/* +32: cd is the primitive's code */
} ShadedFace;

/* A textured triangle of a jointed model. */
typedef struct TexturedFace {
	short vertices[4];		/* the last one is not used */
	SVECTOR normals[3];
	CVECTOR colour;			/* +32 */
	struct { unsigned char u, v; } corners[3];	/* +36: in the texture, as the file has them */
	short texture;			/* its number in the model's textures */
	unsigned char u0, v0;		/* +44: in the texture page, as the primitive wants them */
	unsigned short clut;
	unsigned char u1, v1;
	unsigned short texture_page;
	unsigned char u2, v2;
	short texture_movement;		/* which of the entity's two texture movements it follows, 1 or 2; 0: none */
} TexturedFace;

/* What entity_pose_draw and ground_shadow_draw (models.c) set for the drawing functions of models (mesh.c). */
extern BofHeader *cur_model;	/* the model */
extern void *next_triangle_record;	/* its next face: each drawing function begins where the one before it stopped */
extern int picture_scrolls;	/* the two movements its textures can follow */
extern int eye_beneath_sea;			/* -1: the camera is under water, 0: it is not */
extern int water_surface_picture_y;		/* the height of the water's surface on the screen; 100000: no water */
extern u_long *model_shadow_faces;		/* the list of its shadow; 0: it throws none */
extern int shadow_place_x, model_shadow_y;	/* the shadow's place on the screen, x and y */
extern short arc_cosines[1024];	/* the arc cosine of -1 to 1 as an angle, 4095 for half a turn (blf_emit.c) */
extern int vertex_depths[];		/* how far the model's points lie from the camera, in the order of the points on the screen (scratchpad.asm) */
extern int vertex_fog[];		/* and how much of the fog's colour each takes */
/* These functions draw the model's faces: mesh_emit_g3 the gouraud ones, mesh_emit_gt3 the textured ones, draw_env_mapped the ones that mirror their
   surroundings.  They are called with the entity and the number of faces to draw (negative: all the model has of the kind).  draw_env_mapped has
   empty brackets because entity_pose_draw calls it once with the entity alone. */
void mesh_emit_g3(PlayerEntity *entity, int count);
void mesh_emit_gt3(PlayerEntity *entity, int count);
void draw_env_mapped();
/* These functions draw the faces of a cell: the coloured ones or, gt3, the textured ones, of which two_sided chooses those seen from both sides.  far
   is for the distance and for models, near cuts large faces up.  camera_y is the camera's height in the level; sort_offset puts the faces farther back. */
void blf_emit_g3_far(LevelCell *cell, int unused_argument, int camera_y, int sort_offset);	/* mesh.c */
void blf_emit_gt3_far(LevelCell *cell, int two_sided, int camera_y, int sort_offset);		/* these three: level_faces.c */
void blf_emit_g3_near(LevelCell *cell, int unused_argument, int camera_y, int sort_offset);
void blf_emit_gt3_near(LevelCell *cell, int two_sided, int camera_y, int sort_offset);
void sky_dome_emit(int clut, int page, int scroll, int colour);	/* sky.c: draws the sky */
/* A face of three corners with a colour each, as a model without joints keeps it; a textured one has the texture's words behind it. */
typedef struct ShadedTriangle {
	char pad_00[8];			/* the normal and the plane of a LevelFace; not filled for a baked pose */
	SVECTOR corners[3];
	CVECTOR colours[3];
} ShadedTriangle;

typedef struct TexturedTriangle {
	ShadedTriangle shaded;
	unsigned long texture[3];
} TexturedTriangle;

extern int animation_set_of_mode[8];	/* anims.c */
int animation_marker_play(int once, int last_time, int time, int frame, PlayerEntity *entity, int marker);
void player_hazard_tick(PlayerEntity *entity, int set, int variant);
int player_special_animation_tick(PlayerEntity *entity);
int class_animation_flags(PlayerEntity *entity, int animation);
int class_animation_rate(PlayerEntity *entity, int animation);
int animation_step_round(PlayerEntity *entity, int animation, int step, int rate);
int animation_step(PlayerEntity *entity, int animation, int step, int rate);
void enemy_hit_react(PlayerEntity *entity, PlayerEntity *shot);
void hit_react(PlayerEntity *entity, PlayerEntity *shot, int vulnerable);
extern VECTOR entity_push_out;	/* main.c: how far it is pushed back */
extern PlayerEntity *moving_entity;	/* levgrid.c: the one entity_move moves, or that thinks */
extern LevelNode *LastLevel;	/* levgrid.c: the level whose face level_ray_test found last, */
extern int hit_cell_x, hit_cell_z;	/* and the face's cell there */
#define NO_HOME_YET 1234567890	/* home_position.vy: its home is where it stands when it ticks first (entities_tick) */
#define VERY_FAR 0x3FFFFFFF	/* more than any distance: where a search for the nearest begins */
extern LevelNode *level_under_player;	/* levgrid.c: the level of the last face a ray met */
extern MATRIX ray_entity_to_level, world_to_entity;	/* main.c: entity_ray_test's: how the entity stands, and the way back */
extern int player_held_animation;	/* player.c: not 0: the player stands still for an animation (player_held_animation_start) */
extern int player_low_ceiling;	/* player.c: how high the ceiling is above the player where there is no room under it */
extern int breadcrumb_index, breadcrumb_age;	/* player.c: the place in player_past_steps and how long ago it was written */
extern PlayerEntity *contact_objects[64], *objects_met_by_blasto[64];	/* main.c: the entities others can touch, by kinds */
extern HandlePool *cellRecords, *store_for_entities, *pool_for_all_levels;	/* main.c: of the levels' cells, of the entities, of the levels */
extern PlayerEntity *neighbouring_entity_table[32];	/* main.c: the ones near the way of what moves now */
extern u_long *gp_loaded_data;	/* main.c: the part of BLASTO.DAT that is loaded in one piece */
/* A place where the player stood with at most one side at a wall (player_past_steps): where entity_move takes a stuck player back to. */
typedef struct Breadcrumb {
	int x, y, z;
	int heading;
} Breadcrumb;

extern Breadcrumb player_past_steps[9];	/* main.c */
extern VECTOR mover_swept_area_extent_min, mover_swept_area_extent_max;	/* main.c: the box around the way of what moves now: its smallest x, y, z and its largest */
void hurt_voice_play(int source, int health);

void idle_line_play(void);	/* dialog.c */

void ambient_line_play(void);

void player_gun_init(void);
/* where a point beside a joint of an entity is, seen from the entity (weapons.c); with_place 0: only turned as the joint is */
void joint_point_place(PlayerEntity *entity, SVECTOR *point, int with_place, VECTOR *placed, int joint);
int weapon_charge_step();	/* weapons.c: it takes an argument it does not use, and nobody gives it one */
void player_shot_spawn(int weapon);
void player_gun_effects_tick(PlayerEntity *player);
void player_conveyor_push(PlayerEntity *entity);
void weapon_hit(PlayerEntity *entity);
void shot_effects_tick(PlayerEntity *entity);
void crosshair_draw(void);
void chicken_egg_drop(void);
void second_animation_start_again(PlayerEntity *entity, int animation);
/* player_hazard */
#define HAZARD_DEADLY_GROUND 1
#define HAZARD_DEADLY_WALL 2
#define HAZARD_HURTING_GROUND 3	/* or wall */
#define HAZARD_FIRE 4	/* of a shot */
extern int player_hazard;	/* player.c: what hurts the player this frame (player_hazard_tick) */

/* Only what lies between these two y is drawn, relative to what is drawn (entity_faces_draw); low, the smaller, is the upper
   end (y grows downwards); low == high: all of it. */
typedef struct ClipHeights {
	int low, high;
} ClipHeights;

extern ClipHeights model_part;	/* drawblf.c and blf_emit_gt3.c */
extern int fog_near_dist, FrameFacesDrawnTotal;	/* drawblf.c */
extern MATRIX unit_matrix;	/* blf_emit.c: turns and moves nothing */
/* The waves of the water, filled by blf_wave_table_init: how far a corner moves, and the light's turn (main.c). */
extern short wave_lift[128];
extern SVECTOR wave_normals[128];
void blf_emit_g3(LevelCell *cell, int unused_argument);
void blf_emit_gt3(LevelCell *cell, int unused_argument);
void blf_emit_two_sided_unfinished();	/* blf_floor.c: it is given what blf_emit_g3_far takes, and names nothing of it */
/* blf_emit.c and blf_emit_gt3.c: what the GTE says about a face, kept in the scratchpad. */
#define SCREEN_DEPTH (*(int *)getScratchAddr(1))	/* the mean of its corners' depths, for the ordering table */
#define TURN (*(int *)getScratchAddr(2))		/* over 0: its front is seen */
#define CORNER_DEPTH(n) (*(int *)getScratchAddr((4 + (n))))
#define AWAY (*(int *)getScratchAddr(7))		/* how much farther it is than where fading starts */
#define FOG_WORD (*(int *)getScratchAddr(11))		/* distanceColour: DrawBLF copies it there */
/* How far a corner's colour is faded: 0 (not at all) up to 4095, over 1,024 from `distance` on. */
#define CORNER_FADE(n, amount) \
	amount = (CORNER_DEPTH(n) - distance) * 4; \
	if (amount >= 4096) \
		amount = 4095; \
	if (amount < 0) \
		amount = 0;
/* Fades the three colours of a face into those of its primitive: to the fog colour, to black for one that is half transparent. */
#define FADE_CORNERS(primitive, face, amount, first, second, third) { \
	int fog; \
	gte_ldrgb(first); \
	CORNER_FADE(0, amount) \
	if (!(face->colours[0].cd & 2)) { \
		fog = FOG_WORD; \
		gte_SetFarColor(fog & 0xFF, fog >> 8 & 0xFF, fog >> 16 & 0xFF); \
	} else \
		gte_SetFarColor(0, 0, 0); \
	gte_lddp(amount); \
	gte_dpcs(); \
	CORNER_FADE(1, amount) \
	gte_strgb(&primitive->r0); \
	gte_ldrgb(second); \
	gte_lddp(amount); \
	gte_dpcs(); \
	CORNER_FADE(2, amount) \
	gte_strgb(&primitive->r1); \
	gte_ldrgb(third); \
	gte_lddp(amount); \
	gte_dpcs(); \
	gte_strgb(&primitive->r2); \
}
#define FADE_COLOURS(primitive, face, amount) \
	FADE_CORNERS(primitive, face, amount, &face->colours[0], &face->colours[1], &face->colours[2])
/* The same for a cut face, whose primitive holds its colours already. */
#define FADE_OWN_COLOURS(primitive, face, amount) \
	FADE_CORNERS(primitive, face, amount, &primitive->r0, &primitive->r1, &primitive->r2)
/* The camera's angles behind the player: x pitch, y heading, z roll (player.c defines both): those it has, and those the game last wanted. */
extern SVECTOR CameraFollowAngles, target_camera_rotation;
extern SVECTOR saved_place_rotation;	/* main.c: how the player stands after a game was loaded */
extern SVECTOR KeptCellsCorner;	/* model_cleanup.c: the first column and row of the cells around the player that stay loaded */
extern VECTOR desired_camera_place, chase_distance_for_camera;	/* the place the camera is moved out from; how far out it should stand: vy: up, vz: back */
extern int follow_turn_rates[4], rates_of_camera_heading[4];	/* [0]: how fast the view turns, and how fast the camera does (camera_speeds) */
extern int camera_move_rate[4];	/* how fast the camera moves, along the ground and up (main.c) */
extern int speeds_for_camera_distance[4];	/* [0]: how fast camera_distance changes */
extern int held_view[4];	/* how the view was turned from the player when the right stick was pressed (VIEW_TURNED), and its distance */
extern int ride_pitch_now[4];	/* main.c: [0]: the pitch of the ride, 2048: level */
extern VECTOR ridden_face_normal_vector;	/* main.c: the way the face looks that the player rides on */
extern int player_restart_pending;	/* player.c: 1: the player was put back into the game and the level is not there yet */
extern int aim_base_heading;	/* the heading the player's aim starts from */
extern short health_boosted;	/* weapons.c */

extern CVECTOR distanceColour;	/* what far things fade to: red, green, blue */
extern int exception_step;	/* main.c: set to 0 and never read */
extern int button_groups_swapped;	/* pad.c: the pad's two groups of buttons change places */
extern SavedLevel stored_level_records[32];
extern SavedMap stored_automap_extents[32];
extern int save_game_script_flags[240];
extern unsigned char save_map_data[968];

/* A texture in a model's file (12 bytes): its pixels follow the table, its palette follows its pixels. */
typedef struct ModelTextureUse {
	short width, height;
	short bits;			/* of a pixel: 4 or 8 */
	short texture;			/* its number in the model's or the level's textures */
	int pixels_offset;		/* from this record */
} ModelTextureUse;

Model *blo_instantiate(BloHeader *file, char *name);
void solid_models_draw_unfinished(void);	/* solid_model.c: unfinished, it draws nothing */
Model *bof_load(BofHeader *file, char *name);
void bof_textures_upload(ModelTexture *textures, void *file, int count, int offset, void *owner);

int save_name_area_index(int area);
void game_frame(void);	/* game_frame.c: the menu's screens draw a frame of the game behind them */

/* ---- entities, levels and scripts ---- */
int entity_move(PlayerEntity *entity, int mask, int (*contact)(PlayerEntity *mover, PlayerEntity *hit, int mode));
void entity_move_frame(PlayerEntity *entity, int mask, int (*contact)(PlayerEntity *mover, PlayerEntity *hit, int mode));	/* the same */
int level_ray_test(VECTOR *start, VECTOR *ray, int kind, int flags);
LevelFace *cell_face_find(LevelNode *level, int cell_x, int cell_z, int face);
void near_entities_collect(PlayerEntity *entity, PlayerEntity *other);
int near_entities_ray_test(VECTOR *start, VECTOR *ray, int kind, int flags);
int entity_contact_react(PlayerEntity *mover, PlayerEntity *hit, int mode);
void probe_ray_set(int pitch, int yaw, int roll, int length, VECTOR *vector);	/* a vector of this length, turned */
void velocity_from_angles(PlayerEntity *entity, int pitch, int yaw, int roll, int length);	/* the same into its velocity */
int heading_of(int x, int z);
int player_animation_set_change(PlayerEntity *entity, int set, int number);
int animation_frames_step(PlayerEntity *entity, int first, int last, int step, int rate, int wrap);
void entity_think_default(PlayerEntity *entity);
void entity_think_first(PlayerEntity *entity);
int entity_damage(PlayerEntity *entity, PlayerEntity *attacker, int damage);
void entity_tint_set(PlayerEntity *entity, u_char red, u_char green, u_char blue, u_char translucent);
void camera_mode_set(int pitch, int heading, int height, int unused, int distance);
void babes_and_enemies_count(void);
/* what touched_face_get gives; the scripts ask for it by number */
#define TOUCHED_FLAGS 0	/* contact_flags, no face */
#define TOUCHED_FLOOR 1
#define TOUCHED_WALL 2
#define TOUCHED_RIDDEN 3	/* the face it rides on or hangs from */
#define TOUCHED_OTHER_FLOOR 4	/* other_floor_face */
LevelFace *touched_face_get(PlayerEntity *entity, unsigned int which);
int player_held_animation_start(int set, int variant);
GpThread *gp_spawn_named(void *owner, char *script, char *kind, GpThread *parent);	/* kind: "OBJ" */
int shadow_effect_spawn(PlayerEntity *entity);
void monster_bark_play(int occasion, PlayerEntity *entity);
void bark_set_play(int occasion);
int blf_floor_height(int x, int z);
int ground_kind_get(PlayerEntity *entity);
void track_latch_angles(PlayerEntity *entity);
void player_death_trigger(void);
char *level_title_lookup(int level);
void bof_vertices_number(BofJoint *joints, BofJoint *joint);
int entity_joint_matrix(PlayerEntity *entity, MATRIX *matrix, int joint);
int record_is_alive(void *record);
void bof_vertex_numbers_apply(Model *model);
void bof_vertices_in_drawing_order(BofHeader *header, Model *model);
/* What gp_export_lookup and gp_export_find_typed return: a script in its section. */
typedef struct FoundExport {
	ScriptSection *section;
	int index;
} FoundExport;

/* What an entity touched when its contacts were last collected. */
typedef struct TouchedEntity {
	PlayerEntity *entity;
	int pad_04[5];
	VECTOR position;
	int flags;	/* 2: not to be met again */
} TouchedEntity;

extern TouchedEntity touched_now[];	/* main.c */
extern u_long primitive_ordering_table_pair[2][2048];	/* main.c: the ordering tables of the two pictures */
extern HandlePool *call_frame_pool;	/* pathkern.c */
extern GpThread *thread_list;		/* pathkern.c */
/* The arrays the scripts share by number. */
extern ScriptArray *script_array_list;
extern int script_array_next_number;
ScriptArray *script_array_allocate(int count);
ScriptArray *script_array_find(int number);
void script_array_free(ScriptArray *array);
/* The player's animation sets. */
extern AnimationSet animation_bank_slots[14];
extern unsigned char player_animation_urgency_list[16];	/* main.c: how urgent the reading of each set is: 0 or 1 */
/* The player's gun (weapons.c). */
extern PlayerEntity *locked_entities_array[3];	/* what the gun has locked on to */
extern int fire_history_buffer[4];		/* the frames of the last laser shots */
extern u_char charged_shot_slot_frames_left[32];	/* 0: free */
extern VECTOR last_charge_positions[32];	/* where each flame was a frame ago */
extern Weapon weapons[];
extern short gun_number;			/* 0: none; an index of weapons */
extern short gun_ammunition;
extern short laser_level;
extern short gun_stays_when_empty;
extern short map_level_shown;			/* the level the map opens at, from 1; 0: the player's */
int lockon_count(void);
int lockon_absent(PlayerEntity *entity);
void lockon_clear(void);
void gun_timers_run(void);
void gun_state_reset(void);
void gun_charges_reset(void);
void gun_effect_stop(void);
void laser_grant(void);
int gun_timer_start(int frames);
void gun_timers_tick(void);
void gun_textures_load(PlayerEntity *entity, short texture);
void gun_textures_attach(PlayerEntity *entity, int gun);
int charge_slot_allocate(void);
void powerup_spawn(int kind, int amount, int extra);
int weapon_damage(unsigned int weapon);

extern int programGp;	/* main.c: the program's $gp */
int hit_bonus_field(PlayerEntity *entity, int hit, int damage);
PlayerEntity *particles_spawn(PlayerEntity *shooter, int weapon, int joint, SVECTOR *offset);
void entity_velocity_to_point(VECTOR *point, int speed);
extern TaggedFaces *tagged_faces_list;	/* all groups of tagged faces (tagged_faces.c) */
TaggedFaces *tagged_faces_make(int name, int number, VECTOR *place, LevelCell *cell, PlayerEntity *entity, LevelNode *level);
void tagged_faces_colour(TaggedFace *faces, int tag, int red, int green, int blue);

void baked_pose_free(PlayerEntity *entity);

extern LevelNode *first_of_levels;	/* the loaded levels (drawblf.c) */
void blh_load(void *file);
void DrawBLF(MATRIX *view, u_long *ordering_table, int buffer, int y);
extern u_int header_sizes_of_level_files_list[64];	/* main.c: how long the head of each level's .BLF file is */
extern int passage_entered;	/* main.c: the passage the player came through last; -1: none */
extern VECTOR rotated_cell_center;	/* main.c: DrawBLF: the middle of a cell as the camera sees it */
void level_map_restore(LevelNode *level);	/* save_game.c */
void blf_wave_table_init(int amplitude);	/* blf_floor.c */
void nmc_level_load(char *name, LevelNode *level);	/* levgrid.c */
void face_init();	/* levgrid.c: a face; its callers but one give a second argument, which it does not take */

void tagged_face_free(TaggedFace *face);	/* tagged_faces.c */
void tagged_faces_free(TaggedFaces *faces);
void tagged_face_add(TaggedFaces *group, int type, LevelFace *face, LevelCell *cell);

extern char *background_names[];
extern u_char effect_colours[4][4];	/* red, green, blue, unused */
extern NameEntry object_name_entries[160];	/* main.c */
extern int broadcast_event_values[8];	/* the arguments of the event being broadcast (main.c) */

extern AssetRecord known_asset_slots[300];	/* main.c */
extern char *level_names[];	/* the last is 0 */
extern ModelTexture global_texture_list[190];	/* main.c */
void bground_load(char *name, int number);
void level_variable_get(LevelNode *level);
void bindings_suspend(EventBinding *binding, int except_event, int mark);
void bindings_resume(EventBinding *binding);
void bindings_free_except(ScriptOwner *owner, int event);
void gp_threads_suspend(GpThread *thread);
void gp_binding_free(EventBinding *binding);
void shared_object_free(ScriptObject *object);
ScriptSection *gp_section_find(char *module_name, char *name);
void gp_section_data_free(ScriptSection *section);
void background_part_show(u_char *buffer, BackgroundRead *read, int *callback);
/* The classes of entities that the CHARDEF scripts fill in (anims.c). */
extern EntityClass entity_classes[80];

int class_register(char *name);
void class_clip_add(int class_index, int number, int first, int last);
void class_marker_add(int class_index, int frame, int parameter);
#define CUE_CAMERA 5
/* What happens at which point of a speech or a piece of music (line_cues_send): scripts write the lists. */
typedef struct {
	int position;	/* -101: the end */
	int value;
	int kind;	/* CUE_CAMERA; the others are the scripts' own */
} Cue;

extern Cue *line_cues;	/* the one being written or played */
extern int current_line_cue_number;
extern Cue cue_table_for_spoken_line_1[64], cue_table_for_spoken_line_2[64], voice_cues_of_line_3[92], cue_list_in_spoken_line_4[32], cues_of_line_5[48],
	   cues_of_line_six[32];		/* main.c: the lists of the first six spoken lines */
int cue_next(void);
int class_shot_damage(PlayerEntity *entity);
int class_shot_frames(PlayerEntity *entity);
/* Reads a waypoint of a level.  No prototype: its callers pass the entity as well, which it does not read. */
void level_waypoint_read();
int level_node_valid(LevelNode *level);
LevelNode *level_with_object_find(char *name);
int level_object_find(char *name);
void level_saved_free(LevelNode *level);
void level_leave_unfinished(void);
void cells_update_unfinished(int, int, int);
void stream_reset(void);
void level_state_save(LevelNode *level);	/* save_game.c */
/* restored_game_flags: what of the loaded game is still to be put into the level */
#define GAME_RESTORED 1	/* who is dead in it, and its script flags */
#define PLACE_RESTORED 2	/* where the player stood */
extern int restored_game_flags;		/* save_game.c */
extern VECTOR player_saved_point;	/* main.c: where the player goes on after a game was loaded */
extern int dead_bitmask[200];	/* main.c: a bit for each entity of a level that is gone */
extern int span_preloaded_position;	/* main.c: where the preloaded data begins in BLASTO.DAT */
extern int start_number;	/* levgrid.c: at which of its three starts the player enters the next level */
extern int AssetsLoaded;		/* levgrid.c: how many of known_asset_slots are in use */
int distance_squared_clamped(VECTOR *first, VECTOR *second);
void entity_free_for_ticks(PlayerEntity *entity, int ticks);	/* it is spawned again after so many ticks; negative: never */
PlayerEntity *entity_tree_find(PlayerEntity *first, PlayerEntity *wanted);
void thread_tree_suspend_count(GpThread *first, int suspend);
void object_read_use(u_char *buffer, ObjectRead *read, int *callback);
void asset_read_use(u_char *buffer, void *argument, int *callback);
void object_load_in_background(char *path, ScriptOwner *owner, char *name, Model *(*done)(), int argument);
void object_read_done(u_char *buffer, ObjectRead *read);
void asset_read_done(u_char *buffer, AssetRead *read);
int spawn_attribute_get(SpawnEntry *entry, int number);
void spawn_attribute_set(SpawnEntry *entry, unsigned int number, int value);
LevelNode *level_by_number(int number);
LevelNode *level_by_serial(int serial);
LevelCell *level_cell_find(int x, int z, LevelNode *level);
int is_name_end(u_char *text);
void spawn_attributes_clear(SpawnEntry *entry);
void model_read_use(u_char *buffer, ModelRead *read, int *callback);
void model_read_done(u_char *buffer, ModelRead *read);
void blf_level_read_use(u_char *buffer, LevelRead *read);
void nmc_read_done(u_char *buffer, NmcRead *read);
void background_part_read_done(u_char *buffer, BackgroundRead *read);
void gp_threads_resume(GpThread *thread);
ScriptObject *shared_object_find(char *name, int argument);
void shared_object_leave(PlayerEntity *entity);
int background_number_find(char *name);
int global_texture_find(char *name);
int global_texture_register(char *name);
void global_texture_free(char *name);
void level_textures_register(LevelNode *level);
void level_textures_release(LevelNode *level);
void gp_event_send_arguments(ScriptOwner *owner, int event, int count, int *values);
int angle_difference(int first, int second, int period);
int number_approach(int value, int target, int rate);
unsigned int angle_approach();	/* player.c: the angle, its target and the rate, which levgrid.c forgets */
void entity_group_free(PlayerEntity *entity, int group);
void entity_class_apply(PlayerEntity *entity);
void entity_free(PlayerEntity *entity, int mode);
int safe_places_restart(void);
int blf_highest_priority(void);

void pad_setup_value_set(int value);
void player_state_reset(int death_kind);
/* player_death_show's `kind` */
#define DEATH_SQUASHED 2
#define DEATH_PLAIN 4
#define DEATH_FALL 8
#define DEATH_IN_WATER 16	/* after the swimmer's animation 4 */
#define DEATH_BODY_GONE 64	/* burnt to ashes or frozen (the scripts blashto, bFrozen) */
void player_death_show(int kind);
extern int camera_shake, player_standing;	/* player.c */
PlayerEntity *near_entity_find(PlayerEntity *entity, PlayerEntity *other, int contact_kinds, int distance);
int animation_blend(PlayerEntity *entity, int animation);
int animation_start(PlayerEntity *entity, int animation);
int animation_blend_again(PlayerEntity *entity, int animation);
int animation_start_again(PlayerEntity *entity, int animation);
int entity_animation_first_frame(PlayerEntity *entity, int animation);
int entity_animation_last_frame(PlayerEntity *entity, int animation);
int ground_distance_squared_clamped(VECTOR *first, VECTOR *second);
PlayerEntity *entity_spawn_at(PlayerEntity *place, char *model, char *script);
int entity_player_distance(PlayerEntity *entity);
int player_animation_set_request(unsigned int set, int number);
int camera_mode_accept(void);
int camera_mode_want(int pitch, int heading, int height, int distance);
void camera_speeds_set(int view, int rotation, int place, int look_at);
void camera_speeds_reset(void);
void camera_player_follow(void);
extern int last_game_mode;	/* the way the player moved in the frame before; -1: start afresh (player.c) */
int animation_set_in_use_set(int set, int in_use);
int animation_set_in_use_get(int set);
int animation_set_claim(int set);
int animation_set_release(int set);
int unused_word_reset(PlayerEntity *entity);
int vector_turn(VECTOR *turned, SVECTOR *vector, SVECTOR *rotation);
FoundExport *gp_export_find_typed(char *name, char *kind);
FoundExport *gp_export_lookup(char *name);
GpThread *gp_thread_allocate(ScriptOwner *owner, ScriptSection *section, int index, int position, GpThread *parent);
ScriptModule *gp_module_find(char *name);
void gp_section_unload(ScriptModule *module, ScriptSection *section);
void call_frame_free(ScriptOwner *owner, CallFrame *frame);
void gp_arguments_push(GpThread *thread, int count, va_list values);
void gp_threads_run(void);
void gp_module_add(void *data, char *name);
extern int (*script_natives[])(void);	/* by their numbers (pathkern.c) */
extern int script_instructions_run;	/* main.c */
void gp_thread_run(GpThread *thread);
void gp_thread_free(GpThread *thread);
GpThread *gp_thread_find(GpThread *thread, char *name);
void gp_owner_end(ScriptOwner *owner);
char *name_with_number(char *numbered, char *name);
int profiler_begin(int red, int green, int blue);
void profiler_end(int number);
AnimationClip *animation_clip_find(int class_index, int animation);
int animation_first_frame(int class_index, int animation);
int animation_last_frame(int class_index, int animation);
int class_part_height(PlayerEntity *entity, int number);
int class_part_spurts(PlayerEntity *entity, int number);
int class_part_joint(PlayerEntity *entity, int number);
int class_part_sprite(PlayerEntity *entity, int number);
PlayerEntity *entity_spawn(PlayerEntity *parent, unsigned char *name);
PlayerEntity *weapon_target_acquire(VECTOR *position, VECTOR *velocity, short range, short kinds, int mode);

int coloured_effect_spawn(int type, VECTOR *position, int darker, int scale, int colour, int variant);
void entity_freeze(PlayerEntity *entity, int kind);
int hit_strength(PlayerEntity *entity, int contact, int damage);
int second_animation_frames_step(PlayerEntity *entity, int first, int last, int step, int rate, int wrap);
ClassPart *class_part_add(int class_index);
int class_number_find(char *name);
int second_animation_blend(PlayerEntity *entity, int animation);
int second_animation_start(PlayerEntity *entity, int animation);
int second_animation_step(PlayerEntity *entity, int animation, int step, int rate);
int second_animation_step_round(PlayerEntity *entity, int animation, int step, int rate);
int animation_frame_wrap(PlayerEntity *entity, int first, int last, int wrap);
int second_animation_frame_wrap(PlayerEntity *entity, int first, int last, int wrap);
void spawn_distance_set(SpawnEntry *entry);
int model_read_priority(u_char *buffer, ModelRead *read);
int asset_state_get(char *name);
AssetRecord *asset_find(char *name);
int asset_solid_get(char *name);
SpawnEntry *spawn_entry_find(NmcLevel *level, char *name);
void level_objects_register(LevelNode *level);
int level_number_find(char *name);
void level_objects_release(LevelNode *level);
void object_register(char *name, int solid);
void asset_remove(char *name, int solid);
CallFrame *call_frame_push(ScriptOwner *called, ScriptOwner *caller, int event, int *arguments, int count);
void event_broadcast(PlayerEntity *entity, int count);
int tagged_faces_texture_add(TaggedFaces *faces, char *name);
void spawn_attributes_set(PlayerEntity *entity, int first, int second, int third);
TaggedFaces *tagged_faces_find(int name, int number, PlayerEntity *entity, LevelNode *level);
void dialogue_voice_play(void);
int object_name_find(char *name);
void object_name_release(unsigned char index);
int level_cell_empty(LevelNode *level, int x, int z);
PlayerEntity *entity_moves_measure(void);
int player_first_set_start(int animation);
void loaded_game_apply(void);
void model_faces_translucent_set(unsigned char *face, int translucent);	/* face: the model itself, whose faces it goes on to */
void vector_angles(VECTOR *vector, short *pitch, short *heading);
void player_animations_init(GameState *game);
LevelNode *level_object_by_name(char *name);
extern VECTOR camera_wait;	/* player.c: frames the camera does not follow whom it watches, vx: along the ground, vy: up */
void camera_mode_tick(PlayerEntity *camera);
void player_think(PlayerEntity *player);
extern int PlayerStartPositionX, PlayerStartPositionZ;	/* where the player starts */

/* The recorded games (pad.c). */
void demo_load_key(void);
extern int gameDemoActive;		/* 1: a recorded game is played back */
extern int save_requested;	/* set: the game's loop saves the game (gp_save_request) */

/* The models in memory (model_cleanup.c). */
void unused_models_free(int soon);
extern int unused_boot_word_8;		/* nothing reads it */
extern void *never_used_memory, *UnsetExitMem;	/* two blocks main frees at the end; nothing sets them */
/* The solid models (solid_model.c). */
extern HandlePool *model_pool;
void rider_delta_add(PlayerEntity *rider, PlayerEntity *ridden, VECTOR *delta);
void solid_model_free(Model *model, LevelNode *level);
void entity_faces_draw(PlayerEntity *entity, MATRIX *unused_place);
/* The jointed models and the profiler (models.c). */
void profiler_init(int on);
void profiler_frame(void);
void profiler_draw();	/* no parameters: main gives it the ordering table and the picture's number, which it does not take */
void model_free(Model *model);
void entity_pose_draw(PlayerEntity *entity, MATRIX *place);
/* The player, the camera and what moves (player.c). */
void player_start(PlayerEntity *entity);
void camera_start(PlayerEntity *camera);
void entities_tick(PlayerEntity *list);
extern int player_airborne;
extern int no_fall_before;
extern int player_body_turn;	/* which way the player's body faces; the player itself faces where it aims */
/* The saved game (save_game.c). */
void save_game_restore(void);
void save_game_write(void);
void level_flags_restore(LevelNode *level);
/* The background (bground.c). */
void backdrop_clut_get(void);
void backdrop_draw(u_long *ordering_table, int buffer, int x, int y);
extern int background_reading;	/* how many parts of the background are still read */

void text_draw_immediate_set(int value);

/* The levels as they are drawn (drawblf.c). */
void blf_level_load(LevelNode *level);
void blf_cells_update(int force, LevelNode *level);
void fog_colour_set(WideColour colour);
extern int cells_loading, cell_reads_running;
/* The levels as lists of objects (levgrid.c). */
void asset_flush(int first, int preloaded);
void levels_lk_parse(void);
void InitLevel(void *buffer);
void level_spawn_tick(LevelNode *level);
void level_spawns_free(LevelNode *level);
PlayerEntity *contact_lists_make(PlayerEntity *unused);
void solid_asset_unload(Model *model);
void jointed_asset_unload(Model *model);
void spawn_entry_release(PlayerEntity *entity);
/* The guns and the map (weapons.c). */
void player_loadout_reset(void);
void gun_ammunition_draw(void);
void map_screen(void);
/* The menu and what a frame of the game does (game_frame.c). */
void game_tick(void);
/* The entities as they are drawn (entity.c). */
void entity_tree_draw(MATRIX *view, PlayerEntity *entity);

/* The scripts (pathkern.c). */
extern HandlePool *thread_pool, *binding_pool, *stack_segment_pool;
extern ScriptModule *script_module_list;
extern BindingLink *first_binding;	/* the first of all bindings of scripts to events, whatever they belong to */
/* The tagged faces (tagged_faces.c). */
extern HandlePool *tagged_faces_pool, *tagged_face_pool;
/* The program, its loop and the loaded levels (main.c). */
int camera_update(PlayerEntity *player, int unused_argument, MATRIX *view);
extern int model_timing_num, shadow_profile_number;	/* the profiler's numbers for the drawing of a jointed model and of its shadow */
extern int ActiveMenu;		/* the menu that is shown: menu_tick's `menus` */
extern int center_readings[4];	/* how the sticks read at rest */

extern int script_global_variables[12];	/* variables the scripts share by number */
extern unsigned char shown_file_numbers_list[24];	/* the numbers of the files that are shown */
/* The spoken lines (dialog.c). */
void sample_voice_play(void);
/* The cues of spoken lines (spoken_lines.c). */
extern int line_playing;	/* 1 while a spoken line plays */
#endif
