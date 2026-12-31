/* The program itself: the screens it shows, the loading of the modules and of the levels, the links of a level, and the game's loop. */
#include <stdio.h>	/* sprintf */
#include <string.h>	/* strcmp, strlen */
#include <sys/types.h>	/* u_char & co. for libcd.h */
#include <libcd.h>	/* CdlFILE, CdSearchFile */
#include "blasto.h"	/* the shared types and declarations */
#include <libgte.h>	/* SVECTOR, which libgpu.h needs */
#include <libgpu.h>	/* DRAWENV, DISPENV, setRGB0, PutDrawEnv, DrawSync */
#include <kernel.h>	/* HwCPU, EvSpTRAP */
#include <libapi.h>	/* OpenEvent, EnableEvent */
#include <libetc.h>	/* VSync */
#include "../engine/gpvm.h"	/* gp_thread, the running script thread in $s7 */

void previous_picture_draw(int colour);
void preload_assets(void);
void main_loop_unfinished(void);
void ui_image_draw(char *name, int x, int y, int width, int height);
void loadin_cycle(void);
void level_entities_free(void);
void entities_level_forget(LevelNode *level);
void level_node_unload(LevelNode *level);
void level_environment_apply(LevelNode *level);
void level_environment_tick(void);
LevelNode *level_node_allocate(int number);
void level_link_check(void);
void pad_event_dispatch(void);
void game_end_unfinished(void);
void object_pools_init(void);
void audio_pools_init(void);
long exception_report(void);
void player_link_reset(void);
void heap_compact_tick(int everything);

/* The program */
int unusedSetupWord, unused_boot_value_6, unused_setup_long_9;	/* set to 0 when the game is set up; nothing reads them */
int programGp;					/* the program's $gp: kept when it starts, put back where the kernel calls into it */
int level_unload_time;				/* the frame in which a level was last let go */
u_long *gp_loaded_data;				/* the part of BLASTO.DAT that is loaded in one piece */
int span_preloaded_position;			/* and where that begins in BLASTO.DAT */
NameEntry object_name_entries[160];		/* the names of the models and the scripts */
char heap_bytes[1153024];			/* the heap */

/* What is drawn */
u_long primitive_ordering_table_pair[2][2048];	/* the ordering tables of the two pictures drawn in turn */
char error_text_for_texture[4];			/* where the message for a full video memory is written; it is longer */
ModelTexture global_texture_list[190];		/* the textures that stay, whatever level is loaded */
SVECTOR wave_normals[128];			/* the waves of a floor that moves */
short wave_lift[128];
VECTOR rotated_cell_center;			/* the middle of a cell of the level as the camera sees it */
int model_timing_num, shadow_profile_number;	/* the profiler's numbers for the drawing of a jointed model and of its shadow */
int ActiveMenu;					/* the menu that is shown */

/* The pads */
int MouseMoveInX[2], MouseMoveOnY[2];	/* how far each pad's mouse moved, along x and y */
int MousePosX[2];				/* where each mouse is along x */
int MousePosY[2];				/* and along y */
int center_readings[4];				/* how the sticks read at rest */
char sticks_min_max_table[40];			/* and at their ends: for each stick its smallest and largest x and y */

/* Files, sounds and the memory card */
unsigned char one_sector_data[2048];		/* one sector of the disc */
XaTable *TablesForXa[2];			/* the tables of the loaded .XA files */
CardProbe cardProbes[2];			/* what was found out about the card in each slot */
unsigned char shown_file_numbers_list[24];	/* the numbers of the files that are shown */
int save_game_script_flags[240];		/* the flags the scripts keep of every level, as they are saved */
SavedVariable saved_variable_records[SAVED_VARIABLES];	/* the variables of the scripts that are saved */
SavedLevel stored_level_records[32];		/* what is saved of each level */
SavedMap stored_automap_extents[32];		/* where each level's saved map lies in the next variable, and its size */
unsigned char save_map_data[968];		/* the parts of the maps the player has seen */

/* The scripts */
int scriptArgumentTotal;			/* how many arguments the script's call has */
int script_global_variables[12];		/* variables the scripts share by number */
int broadcast_event_values[8];			/* the arguments of the event that all scripts are told of */
Cue cue_table_for_spoken_line_1[64];		/* the cues of the first six spoken lines */
Cue cue_table_for_spoken_line_2[64];
Cue voice_cues_of_line_3[92];
Cue cue_list_in_spoken_line_4[32];
Cue cues_of_line_5[48];
Cue cues_of_line_six[32];

/* The levels */
unsigned int header_sizes_of_level_files_list[64];	/* how long the head of each level's .BLF file is */
AssetRecord known_asset_slots[300];		/* the models that were asked for */
int dead_bitmask[200];				/* a bit for each entity of a level: it is gone */

/* What moves and what it meets */
LevelFace *first_face_to_try[2];		/* [0]: the face that is tried first */
MATRIX ray_entity_to_level, world_to_entity;	/* how an entity stands, and the way back from there */
PlayerEntity *contact_objects[64], *objects_met_by_blasto[64];	/* the entities others can touch, by kinds */
PlayerEntity *neighbouring_entity_table[32];	/* the ones near the way of what moves now */
VECTOR entity_push_out;				/* how far it is pushed back */
VECTOR mover_swept_area_extent_min;		/* the box around its way: the smallest x, y, z */
VECTOR mover_swept_area_extent_max;		/* and the largest */
int face_script_data[10];			/* what the script of a tagged face is given */
TouchedEntity touched_now[1];			/* what a mover touched last; touched_entities_resolve walks 16 of them */
AnimationRecord entity_class_motion_list[1050];	/* the animations, markers and parts of all classes of entities */
AnimationMarker animation_marker_for_none;	/* what a class without markers has: none */

/* The player, its gun and the camera */
AnimationSet animation_bank_slots[14];		/* the player's sets of animations */
unsigned char player_animation_urgency_list[16];	/* how urgently each is needed: 0 or 1 */
VECTOR ground_surface_normal;			/* the way the floor under the player looks */
VECTOR sliding_floor_normal;			/* the way the face looks that the player slides on */
VECTOR ridden_face_normal_vector;		/* and the one the player rides on */
Breadcrumb player_past_steps[9];		/* where the player stood free of walls; 7 are used */
int ride_pitch_now[4];				/* [0]: how steep the player's ride stands; 2048: level */
VECTOR player_saved_point;			/* where the player goes on after a game was loaded */
SVECTOR saved_place_rotation;			/* and which way it looks there */
PlayerEntity *locked_entities_array[3];		/* what the gun has locked on to */
int fire_history_buffer[4];			/* the frames of the last laser shots */
u_char charged_shot_slot_frames_left[32];	/* how long each charge still shows; 0: free */
VECTOR last_charge_positions[32];		/* where each flame was a frame ago */
VECTOR desired_camera_place;			/* where the camera is */
VECTOR chase_distance_for_camera;		/* how far out from there it should stand: up and back */
/* how fast the view turns and how fast the camera turns after it, how fast the camera moves along the ground and up, and
   how fast its distance changes */
int follow_turn_rates[4], rates_of_camera_heading[4], camera_move_rate[4], speeds_for_camera_distance[4];
int held_view[4];				/* how the view was turned when the right stick was pressed, and its distance */

/* Nothing uses these. */
int unused_program_long, unused_program_value, unused_game_slot, unused_game_field, unused_game_word_2;
int UnusedMainInt6, UnusedMainInt8, unused_program_number_5, unused_main_field_5, unused_game_value_5, unusedMainLong;
int UnusedMainWord6, UnusedMainWord9, unusedGameLong9, unusedGameWord2, unusedMainWord2, UnusedGameValue;
int unusedLevelInt7, unused_global_int_6, unused_program_number_9, unused_main_field_2, unused_program_int;
int unused_program_int_2, unused_level_word_2;
int unused_common_longs[2], unused_level_words_8[2], unused_program_pair_7[2], unused_game_pair_7[2];
int unused_game_two_words_3[2], unused_level_pair_2[2], unused_main_words_6[2], unusedCommonStorage[2];
int unused_global_longs[2], unused_level_two_words_3[2];
char unused_common_bytes[8], unused_level_bytes_3[16], unused_level_slots_6[96], unused_game_buffer[64];

int passage_entered = 0;	/* the passage the player came through last; -1: none */
int main_unused_1 = 0, main_unused_2 = 0;
int script_instructions_run = 0;
int main_unused_3 = 14500, main_unused_4 = 0;

/* The pictures behind the levels, by their number (BLACK is none). */
char *background_names[] = {
	"BLACK", "SPORT1", "SPORT2", "SPORT3", "DESERT", "SPIRE", "CITY", "NULL",
	0
};

int main_unused_5 = 10500;
/* The levels by their number; "------" is a number without a level. */
char *level_names[] = {
	"SPORT1", "SPORT2", "SPORT3", "BABES", "------", "------", "------", "DESERT1",
	"DESRTANT", "DESRTSWM", "------", "------", "CITY1", "------", "CITY3", "SPIRE1",
	"------", "FORT1", "------", "------", "------", "FORT5", "------", "FORT7",
	"FORT8", "DES2ANT1", "DES2ANT2", "DES2SWM1", "DES2SWM2", "DES2SWM3", "TEST1", "TEST2",
	"SWP2DES1", "------", "FRT7TO1", "------", "------", "SPR2FRT", "JET2CIT", "CIT2JET",
	"CIT2SEWR", "SEW2SPIR", "------", "------", "FRT2RCV", "FRT2LCV", "FRT2THN", "SP3TOSWP",
	"DES2CIT", "SWPTOEND",
	0
};

/* The script modules every level needs. */
char *script_modules[] = {
	"PATHS", "DYLAN", "MENU", "DAVE", "MATT", "CHARDEF", "LEVELS", "BUZZ",
	0
};

VECTOR view_origin = { 0, 0, 0, 0 };
/* What the scripts are told when a button of the first pad goes down (pad_event_dispatch): the buttons, each with its event, and a 0. */
int button_events[] = {
	PADLleft, EVENT_LEFT,
	PADLup, EVENT_UP,
	PADLdown, EVENT_DOWN,
	PADLright, EVENT_RIGHT,
	PADRup, EVENT_TRIANGLE,
	PADRdown, EVENT_CROSS,
	PADRleft, EVENT_SQUARE,
	PADRright, EVENT_CIRCLE,
	PADselect, EVENT_SELECT,
	PADstart, EVENT_START,
	PADL1, EVENT_L1,
	PADR1, EVENT_R1,
	PADL2, EVENT_L2,
	PADR2, EVENT_R2,
	0
};

/* Shows the second picture and gets the first ready for drawing, on black; only the first call clears it.  It has no parameters:
   its callers give it a colour, which it does not take. */
void screen_environment_commit()
{
	frame_draw_environment_table[0].isbg = !loading_screen_ready;
	setRGB0(&frame_draw_environment_table[0], 0, 0, 0);
	setRGB0(&frame_draw_environment_table[1], 0, 0, 0);
	PutDrawEnv(&frame_draw_environment_table[0]);
	PutDispEnv(&frame_display_settings_table[1]);
	DrawSync(0);
	VSync(0);
	loading_screen_ready = 1;
}

/* two words each: whether what follows is drawn over masked pixels, and masks the pixels it draws */
static DR_STP trail_mask_set[2];	/* one per draw buffer */
static DR_STP trail_mask_clear[2];

/* Lays the picture of the frame before, in one of eight colours and half transparent, over the new one (a trail behind all that
   moves): two textured faces, each half of the screen wide, between two words that change how pixels are masked. */
void previous_picture_draw(int colour)
{
	u_char colours[8][4] = {
		{ 0, 0, 0 }, { 96, 92, 88 }, { 110, 20, 20 }, { 20, 96, 20 }, { 20, 20, 110 }, { 20, 96, 96 }, { 96, 20, 96 }, { 96, 96, 20 }
	};
	POLY_FT4 *primitive;
	int x = -4, y = -2;

	MainGameData->cover_red = colours[colour][0];
	MainGameData->cover_green = colours[colour][1];
	MainGameData->cover_blue = colours[colour][2];
	MainGameData->cover_blend = 1;
	SetPriority(&trail_mask_set[draw_frame], 0, 1);
	SetPriority(&trail_mask_clear[draw_frame], 0, 0);
	addPrim(FrameOt + 2047, &trail_mask_set[draw_frame]);
	addPrim(FrameOt + 1, &trail_mask_clear[draw_frame]);

	primitive = (POLY_FT4 *)NextPrimitive;
	setPolyFT4((POLY_FT4 *)NextPrimitive);
	NextPrimitive += sizeof(POLY_FT4);
	setRGB0(primitive, MainGameData->cover_red, MainGameData->cover_green, MainGameData->cover_blue);
	SetSemiTrans(primitive, 1);
	primitive->tpage = GetTPage(2, MainGameData->cover_blend, 0, 256 - draw_frame * 256);
	setUV4(primitive, 0, 0, 255, 0, 0, 255, 255, 255);
	setXYWH(primitive, x, y, 260, 260);
	addPrim(FrameOt + 1, primitive);

	primitive = (POLY_FT4 *)NextPrimitive;
	setPolyFT4((POLY_FT4 *)NextPrimitive);
	NextPrimitive += sizeof(POLY_FT4);
	setRGB0(primitive, MainGameData->cover_red, MainGameData->cover_green, MainGameData->cover_blue);
	SetSemiTrans(primitive, 1);
	primitive->tpage = GetTPage(2, MainGameData->cover_blend, 256, 256 - draw_frame * 256);
	setXYWH(primitive, 256, y, 260, 260);
	setUV4(primitive, 0, 0, 255, 0, 0, 255, 255, 255);
	AddPrim(FrameOt + 1, primitive);
}

/* Reads ahead what every level needs, each kind of file with one read: the pictures and models of PRELOAD, the common models (a
   list of the names only: asset_flush reads them) and the script modules; then the player's model. */
void preload_assets(void)
{
	char path[128];
	char *name;
	char *first = 0;	/* the module that comes first in BLASTO.DAT */
	u_long *data;
	int size, module;
	int phase = AssetsLoaded;

	sprintf(path, "LEVEL1\\PRELOAD\\ASPLAT.TIM");
	size = 0;
	name = path;
	do {
		size += lfs_file_size(name) + 4;
		name = lfs_next_sibling(name);
	} while (name != 0);
	size += 10240;
	span_preloaded_position = lfs_dat_offset(path);
	gp_loaded_data = file_load_span(path, size);
	sprintf(path, "LEVEL1\\PRELOAD\\ASPLAT.TIM");
	name = path;
	do {
		data = gp_loaded_data + (lfs_dat_offset(name) - span_preloaded_position) / 4;
		if (strcmp(lfs_extension(name), "TIM") == 0)
			tim_to_vram(lfs_file_base_name(name), data);
		if (strcmp(lfs_extension(name), "BLO") == 0)
			object_register(lfs_file_base_name(name), 1);
		if (strcmp(lfs_extension(name), "BOF") == 0)
			object_register(lfs_file_base_name(name), 0);
		if (strcmp(lfs_extension(name), "BLH") == 0)
			blh_load(data);
		name = lfs_next_sibling(name);
	} while (name != 0);
	asset_flush(phase, 1);
	file_load_span(0, 0);
	file_load2(0);

	phase = AssetsLoaded;
	sprintf(path, "LEVEL1\\BOF\\ANT.BOF");
	name = path;
	do {
		if (strcmp(lfs_extension(name), "BOF") == 0)
			object_register(lfs_file_base_name(name), 0);
		name = lfs_next_sibling(name);
	} while (name != 0);
	sprintf(path, "LEVEL1\\BLO\\BARB.BLO");
	name = path;
	do {
		if (strcmp(lfs_extension(name), "BLO") == 0)
			object_register(lfs_file_base_name(name), 1);
		name = lfs_next_sibling(name);
	} while (name != 0);
	asset_flush(phase, 0);
	levels_lk_parse();
	file_load2(0);
	file_load_span(0, 0);

	size = 0;
	for (module = 0; script_modules[module] != 0; module++) {
		sprintf(path, "MODULES\\%s.gp", script_modules[module]);
		if (first == 0 || strcmp(first, script_modules[module]) > 0)
			first = script_modules[module];
		size += lfs_file_size(path);
	}
	sprintf(path, "MODULES\\%s.gp", first);
	span_preloaded_position = lfs_dat_offset(path);
	gp_loaded_data = file_load_span(path, size);
	for (module = 0; script_modules[module] != 0; module++) {
		sprintf(path, "MODULES\\%s.gp", script_modules[module]);
		lfs_file_size(path);
		data = gp_loaded_data + (lfs_dat_offset(path) - span_preloaded_position) / 4;
		if (data != 0)
			gp_module_add(data, script_modules[module]);
	}
	loaded_game_apply();
#ifndef BABES
	if (mailbox->cheats & CHEAT_OTHER_BODY)
		sprintf(path, "LEVEL1\\BOF\\BLASBLK.BOF");
	else if (MainGameData->player_undressed == 1)
		sprintf(path, "LEVEL1\\BOF\\BLASNUD.BOF");
	else
		sprintf(path, "LEVEL1\\BOF\\BLASTO.BOF");
	bof_load(file_load2(path), "BLASTO");
#endif
	if (mailbox->attract_mode) {
		sprintf(path, "LEVEL1\\TIM\\DEMO.TIM");
		tim_to_vram("DEMO", file_load2(path));
	}
	file_load2(0);
	file_load_span(0, 0);
}

int exception_step;
HandlePool *cellRecords;	/* the levels' cells, a block of them for each */
HandlePool *TextureNodes;	/* the TextureNodes; draw.c uses it */
HandlePool *store_for_entities;	/* the entities */
HandlePool *pool_for_all_levels;	/* the LevelNodes */
static POLY_FT4 background_picture[2];	/* what lies behind a screen: its left and right half */

/* Finds a file on the disc by its name; nothing calls it. */
CdlFILE *cd_file_search(CdlFILE *file, char *name)
{
	return CdSearchFile(file, name);
}

/* Unfinished: the game's loop calls it when the camera has moved. */
void main_loop_unfinished(void)
{
}

/* Draws a picture of 64 by 32 texels by its name in this place and size, if it is in video memory. */
void ui_image_draw(char *name, int x, int y, int width, int height)
{
	TextureImage *texture = texture_node_find(name);
	POLY_FT4 *picture;

	if (texture == 0)
		return;
	picture = (POLY_FT4 *)NextPrimitive;
	setPolyFT4(NextPrimitive);
	NextPrimitive += sizeof(POLY_FT4);
	setXYWH(picture, x, y, width, height);
	setRGB0(picture, 255, 255, 255);
	setSemiTrans(picture, 1);
	picture->tpage = GetTPage(1, 1, texture->x & ~63, texture->y & ~255);
	picture->clut = GetClut(768, texture->clut);
	setUVWH(picture, texture->column, texture->row, 63, 31);
	addPrim(FrameOt + 1, picture);
}

/* Ends a frame of a screen with the background picture (in two halves, set up the first time) and starts the next: shows it,
   clears the other ordering table and takes the other half of the room for primitives. */
void background_frame_show(void)
{
	int half;

	if (background_picture[0].tpage == 0)
		for (half = 0; half < 2; half++) {
			setPolyFT4(&background_picture[half]);
			setRGB0(&background_picture[half], 128, 128, 128);
			setXY4(&background_picture[half], half * 255, 0, half * 255 + 255, 0, half * 255, 240, half * 255 + 255, 240);
			setUV4(&background_picture[half], 0, 0, 255, 0, 0, 240, 255, 240);
			background_picture[half].tpage = getTPage(1, 0, 768 + half * 128, 256);
			background_picture[half].clut = getClut(768, 498);
		}
	addPrim(FrameOt, &background_picture[1]);
	addPrim(FrameOt, &background_picture[0]);
	frame_present(primitive_ordering_table_pair[drawn_buffer] + 2048 - 1);
	DrawSync(0);
	cd_queue_service();
	ClearOTagR(primitive_ordering_table_pair[drawn_buffer], 2048);
	FrameOt = primitive_ordering_table_pair[drawn_buffer];
	NextPrimitive = PRIMITIVE_AREA + ((int)_text_obj - PRIMITIVE_AREA) / 2 * drawn_buffer;
}

/* Shows one of the eight LOADIN pictures, picked by the frame counter. */
void loadin_cycle(void)
{
	char name[16];
	u_long *data;

	sprintf(name, "LOADIN%d", (VSync(-1) & 7) + 1);
	screen_environment_commit(128, 95, 64);
	data = file_load2(file_lookup(name, "TIM"));
	if (data != 0) {
		tim_parse_upload(data);
		VSync(0);
		VSync(0);
		loading_picture_shown = 1;
	}
	file_load2(0);
}

/* Takes the level that is to go out of memory, once the disc is quiet; when no such level is loaded any more the wish is done. */
void CheckForRemoveableLevels(void)
{
	LevelNode *level, *next;
	int unloaded;

	if (MainGameData->level_to_unload != -1) {
		loader_run_until_idle("main.c", 858, "CheckForRemoveableLevels");
		unloaded = 0;
		for (level = first_of_levels; level != 0; level = next) {
			next = level->next;
			if (level->number == MainGameData->level_to_unload && level->loaded > 0) {
				unloaded = 1;
				level_node_unload(level);
			}
		}
		if (!unloaded)
			MainGameData->level_to_unload = -1;
	}
}

/* Everything the game sets up once: the hardware, the memory, the files, what is read ahead, the camera and the player. */
void SetupGame(int *exception_event, int argc, char **argv)
{
	ResetCallback();
	unused_boot_value_6 = 0;
	unusedSetupWord = 0;
	unused_setup_long_9 = 0;
	NextPrimitive = PRIMITIVE_AREA;
	save_global_pointer();
	exception_event[0] = OpenEvent(HwCPU, EvSpTRAP, EvMdINTR, exception_report);
	EnableEvent(exception_event[0]);
	render_init(512, 240);
	VSyncCallback(vsync_overlay_callback);
	SetDispMask(1);
	pad_memory_card_init();
	InitializeCardAndEvents();
	vram_allocator_init();
	object_pools_init();
	cd_drive_reset();
	MainGameData->draw_distance = 3500;
	MainGameData->cell_distance = 10500;
	game_files_open();
	audio_pools_init();
	audio_init_enabled();
	loadin_cycle();
	loader_run_until_idle("main.c", 1063, "SetupGame");
	screen_environment_commit(255, 255, 255);
	preload_assets();
	GameLoading = -1;
	audio_volume_set(0, mailbox->group0_volume);
	audio_volume_set(1, mailbox->group1_volume);
	audio_volume_set(2, mailbox->group2_volume);
	audio_mode_set(mailbox->audio_mode);
	current_voice_level = mailbox->voice_level;
	pad_remap_build();
	profiler_init(1);
	gp_spawn_named(MainGameData, "GLOBAL", "GLOBAL", 0);
	gp_spawn_named(MainGameData, "chardef", "GLOBAL", 0);
	PushMatrix();
	gp_threads_run();
	PopMatrix();
	MainGameData->camera = entity_spawn(0, 0);
	MainGameData->camera->think = camera_start;
#ifdef BABES
	MainGameData->player = entity_spawn(0, 0);
	MainGameData->player->contact_kind = KIND_PLAYER;
	MainGameData->player->hidden = 1;
	gp_spawn_named(MainGameData->player, "BABVIEW", "OBJ", 0);
#else
	MainGameData->player = entity_spawn(0, "BLASTO");
	MainGameData->player->contact_kind = KIND_PLAYER;
	MainGameData->player->think = player_start;
	player_animations_init(MainGameData);
#endif
	passage_entered = -1;
	loader_run_until_idle("main.c", 1115, "SetupGame");
#ifndef BABES
	gp_spawn_named(MainGameData->player, "TESTPAT", "OBJ", 0);
#endif
	VSync(0);
	stream_reset();
	save_game_restore();
	backdrop_clut_get();
	unused_boot_word_8 = 128;
	SetBackColor(100, 100, 100);
	SetFarColor(16, 16, 58);
	SetFogNear(3000, 500);
	menu_text_init(400, 0);
	menu_picture_texture_init(&menu_font, "BFNTSMSM", 0);
	menu_font.slot = 0;
	file_load2(0);
	NextPrimitive = PRIMITIVE_AREA;
	music_buffer_allocate();
}

/* The program: sets the machine up, then for each level loads it and runs the game's loop, a round for a picture, until the
   player leaves the level; at the end the front end is started again. */
int main(int argc, char **argv)
{
	DRAWENV unused_environment;
	int exception_event = 0;
	LevelNode *level;
	GpThread *thread;
	int mark, leaving;	/* leaving: for how many rounds everything has been shut down */

	heap_free_list_init((struct FreeBlock *)heap_bytes, sizeof(heap_bytes));
	MainGameData = heap_allocate_array(sizeof(GameState), 1);
	MainGameData->error_flag = 0;
	MainGameData->debug_every_frame = 0;
	MainGameData->frames = 0;
	MainGameData->distance_step = 10;
#ifdef BABES
	MainGameData->next_level = 3;
#else
	MainGameData->next_level = 0;
#endif
	if (mailbox->attract_mode != 0) {
		if (mailbox->demos_shown < 0)
			mailbox->demos_shown = 0;
		switch (mailbox->demos_shown++ % 4) {
		case 1:
			MainGameData->next_level = 15;
			break;
		case 2:
			MainGameData->next_level = 17;
			break;
		case 3:
			MainGameData->next_level = 8;
			break;
		default:
			MainGameData->next_level = 1;
			break;
		}
		gameDemoActive = 1;
	}
	SetupGame(&exception_event, argc, argv);
	for (;;) {
		char name[8];

		open_file_count = 0;
		GameLoading = 0;
		MainGameData->frames = 0;
		cosine_table_build();
		InitLevel(&drawn_buffer);
		if (gameDemoActive == 1)
			demo_load_key();
		first_of_levels = level_node_allocate(MainGameData->level_number);
		last_game_mode = -1;
		MainGameData->mode = MODE_FOOT;
		MainGameData->player->companion = 0;
		camera_mode_accept();
		gp_spawn_named(MainGameData->player, "surface", "OBJ", 0);
		for (level = first_of_levels; level != 0; level = level->next) {
			blf_level_load(level);
			while (level->loaded == LEVEL_READING) {
				cd_queue_pump(0);
				frame_callbacks_run();
			}
		}
		loader_run_until_idle("main.c", 1383, "main");
		audio_stream_wait();
		leaving = 0;
		loader_run_until_idle("main.c", 1393, "main");
		player_loadout_reset();
		player_link_reset();
		level_environment_apply(first_of_levels);
		MainGameData->level_to_unload = -1;
		MainGameData->level_changes_on = 1;
		MainGameData->player->velocity.vx = 0;
		MainGameData->player->velocity.vy = 0;
		MainGameData->player->velocity.vz = 0;
		MainGameData->player->hidden = 0;
		MainGameData->player->surface_height = FAR_BELOW;
		cells_loading = 0;
		cell_reads_running = 0;
		spawn_load_gate = 0;
		MainGameData->both_levels_kept = 0;
		camera_mode_accept();
		camera_speeds_reset();
		MainGameData->level_over = 0;
		MainGameData->menu_active = 0;
		MainGameData->next_level = -1;
		do {
			static int restart_frame = 0;		/* when player_restart_pending was seen first */
#ifdef BABES
			static int debug_colour;		/* 0: the picture before is not shown */
#else
			static int debug_colour = 1;
#endif

			level_environment_tick();
			if (player_restart_pending != 0) {
				if (restart_frame == 0)
					restart_frame = MainGameData->frames;
				if (cd_queue_head == 0 && cd_busy_get() == 0) {
					player_restart_pending = 0;
					restart_frame = 0;
				}
				if (MainGameData->frames - restart_frame > 450) {
					restart_frame = 0;
					player_restart_pending = 0;
				}
			}
			NextPrimitive = PRIMITIVE_AREA + ((int)_text_obj - PRIMITIVE_AREA) / 2 * drawn_buffer;
			level_link_check();
			profiler_frame();
			ClearOTagR(primitive_ordering_table_pair[drawn_buffer], 2048);
			draw_frame = drawn_buffer;
			FrameOt = primitive_ordering_table_pair[drawn_buffer];
			frame_callbacks_run();
			texture_upload_step();
			mark = profiler_begin(0, 0, 40);
			audio_command_tick();
			profiler_end(mark);
			{
				int part = profiler_begin(100, 100, 100);

				cd_queue_pump(0);
				frame_callbacks_run();
				profiler_end(part);
			}
			mark = profiler_begin(255, 100, 64);
			{
				int next_level = MainGameData->next_level;

				if (MainGameData->frames > 20 && next_level != -1 && MainGameData->next_level_joins == 0)
					MainGameData->player_locked = 1;
			}
			camera_update(0, 0, &main_view_matrix);
			cd_queue_service();
			main_loop_unfinished();
			profiler_end(mark);
#ifdef BABES
			if (pad_just_pressed(0, PADRup))
				debug_colour = debug_colour == 0;
			if (debug_colour != 0) {
				previous_picture_draw(debug_colour);
				if ((MainGameData->frames & 7) == 0) {
					debug_colour = debug_colour + 1 & 7;
					if (debug_colour == 0)
						debug_colour = 1;
				}
			}
#else
			if (MainGameData->frames >= 20 && player_restart_pending == 0 && MainGameData->next_level == -1)
				game_tick();
			if (mailbox->cheats & CHEAT_PICTURE_STAYS) {
				previous_picture_draw(debug_colour);
				if ((MainGameData->frames & 255) == 0) {
					debug_colour = debug_colour + 1 & 7;
					if (debug_colour == 0)
						debug_colour = 1;
				}
			}
#endif
			mark = profiler_begin(0, 255, 64);
			for (level = first_of_levels; level != 0; level = level->next)
				level_spawn_tick(level);
			profiler_end(mark);
			mark = profiler_begin(0, 255, 128);
			if ((MainGameData->frames & 127) == 0)
				unused_models_free(0);
			if (heap_free_largest() < 120000)
				unused_models_free(1);
			profiler_end(mark);
			if (player_restart_pending == 0 && MainGameData->menu_active == 0) {
				PushMatrix();
				gp_threads_run();
				PopMatrix();
			}
			heap_compact_tick(0);
			cd_queue_pump(0);
			frame_callbacks_run();
			if (player_restart_pending == 0)
				entity_tree_draw(&main_view_matrix, MainGameData->entities);
			cd_queue_pump(0);
			frame_callbacks_run();
			if (MainGameData->frames >= 20 && (MainGameData->next_level == -1 || MainGameData->next_level_joins != 0) && player_restart_pending == 0) {
				gun_timers_run();
				cd_queue_pump(0);
				frame_callbacks_run();
				{
					int part = profiler_begin(255, 255, 255);

					sprite_bank_draw(&main_view_matrix);
					profiler_end(part);
				}
				solid_models_draw_unfinished();
				{
					int part = profiler_begin(0, 0, 255);

					sprite_frame_draw(&main_view_matrix);
					profiler_end(part);
				}
				gun_ammunition_draw();
				mark = profiler_begin(100, 0, 40);
				backdrop_draw(primitive_ordering_table_pair[drawn_buffer], drawn_buffer, MainGameData->view_rotation.vy >> 2,
				    72 - (MainGameData->view_rotation.vx << 20 >> 20) / 4);
				profiler_end(mark);
			}
			if (player_restart_pending != 0)
				ui_image_draw("LOADINS", 384, 192, 92, 32);
			if (MainGameData->next_level == -1 || MainGameData->next_level_joins != 0)
				DrawBLF(&main_view_matrix, primitive_ordering_table_pair[drawn_buffer], drawn_buffer,
				    (MainGameData->view_position.vy >> 7) - (short)((MainGameData->view_rotation.vx << 20 >> 20) / 4 - 64));
			cd_queue_pump(0);
			frame_callbacks_run();
			if (MainGameData->menu_active != 0 || player_restart_pending != 0)
				gun_charges_reset();
			else {
				contact_lists_make(MainGameData->active_entities);
				entities_tick(MainGameData->active_entities);
				entity_moves_measure();
			}
			mask_primitives_add();
			MainGameData->faces_drawn = 0;
			if (MainGameData->frames >= 20)
				profiler_draw(primitive_ordering_table_pair[drawn_buffer], drawn_buffer);
			cd_queue_pump(0);
			frame_callbacks_run();
			vram_unfinished_hook();
			text_tick();
			if (ticks_since_frame < 2)
				VSync(0);
			ticks_since_frame = 0;
			cd_queue_pump(0);
			frame_callbacks_run();
			if (mailbox->attract_mode != 0)
				ui_image_draw("DEMO", 430, 18, 64, 16);
			if (MainGameData->frames == 12) {
				loading_picture_shown = 0;
				render_reinit(512, 240);
			}
			if (leaving == 0 && MainGameData->frames > 20)
				frame_show_and_swap(&primitive_ordering_table_pair[drawn_buffer][2047]);
			if (save_requested != 0) {
				DrawSync(0);
				save_game_write();
				save_requested = 0;
			}
			if (MainGameData->player_locked == 0 && pad_just_pressed(0, PADselect) && MainGameData->level != 0)
				MainGameData->map_shown = MainGameData->level->number + 1;
			if (MainGameData->map_shown != 0)
				map_screen();
#ifdef BABES
			if (pad_just_pressed(0, PADstart))
				MainGameData->next_level = -2;
#endif
			if (MainGameData->debug_every_frame != 0)
				debug_hook();
			CheckForRemoveableLevels();
			if (MainGameData->frames > 100 && MainGameData->next_level != -1) {
				if (MainGameData->next_level_joins != 0) {
					if (level_unload_time + 30 < MainGameData->frames) {
						if (first_of_levels == 0) {
							first_of_levels = level_node_allocate(MainGameData->next_level);
							blf_level_load(first_of_levels);
						} else {
							first_of_levels->next = level_node_allocate(MainGameData->next_level);
							blf_level_load(first_of_levels->next);
						}
						MainGameData->next_level = -1;
					}
				} else if (MainGameData->next_level == MainGameData->level_number)
					MainGameData->next_level = -1;
				else {
					if (player_held_animation == 0)
						MainGameData->level_over = 1;
					if (cd_queue_head == 0 && frame_callback_count() == 0
					    && (player_held_animation == 0 || (MainGameData->lives < 0 && MainGameData->continues == 0))) {
						if (leaving == 0)
							for (thread = MainGameData->scripts.threads; thread != 0; thread = thread->older)
								thread->ended = 1;
						if (leaving >= 5)
							level_entities_free();
						leaving++;
					}
				}
			}
			if (spawn_load_gate < 0)
				spawn_load_gate = 0;
			MainGameData->frames++;
		} while (leaving < 18);
		MainGameData->player_invulnerable = 0;
		sprintf(name, "ripples");
		name[7] = 0;
		thread = gp_thread_find(MainGameData->player->scripts.threads, name);
		if (thread != 0)
			thread->ended = 1;
		unused_models_free(2);
		spawn_load_gate = 0;
		first_of_levels = 0;
		MainGameData->player_locked = 0;
		if (MainGameData->next_level >= 0)
			start_number = MainGameData->next_level >> 6;
		else
			start_number = 0;
		if (MainGameData->next_level > 0)
			MainGameData->next_level &= 0x3F;
		MainGameData->frames = 0;
		MainGameData->player->gun = 0;
		MainGameData->player->gun_joint = 0;
		MainGameData->player->frame = 0;
		MainGameData->player->next_frame = 0;
		MainGameData->player->second_frame = 0;
		MainGameData->player->second_next_frame = 0;
		sprite_bank_release();
		emitters_free_all();
		level_leave_unfinished();
		if (MainGameData->next_level == -4)
			MainGameData->next_level = MainGameData->level_number;
		loader_run_until_idle("main.c", 1984, "main");
		if (MainGameData->next_level == -3 || MainGameData->next_level == -2)
			break;
		loadin_cycle();
		loader_run_until_idle("main.c", 1994, "main");
		screen_environment_commit(255, 255, 255);
	}
	debug_hook();
	game_end_unfinished();
	heap_free_if_set(never_used_memory);
	heap_free_if_set(UnsetExitMem);
	draw_state_flag_clear();
	EnterCriticalSection();
	DisableEvent(exception_event);
	CloseEvent(exception_event);
	ExitCriticalSection();
	if (MainGameData->next_level == -3)
		if (MainGameData->player_undressed != 0)
			mailbox->ending_earned = 3;
		else
			mailbox->ending_earned = 2;
	mailbox->attract_mode = 0;
	game_shutdown();
	debug_hook();
	exec_program("FRONTEND");
	VSync(0);
	return 0;
}

/* Takes every entity away but the player, the camera, the vehicle the player rides and, while the player has lives left, its
   jetpack and its undressed double; then lets go of the levels that are loaded. */
void level_entities_free(void)
{
	PlayerEntity *entity, *next_entity;
	LevelNode *level, *next;

	for (entity = MainGameData->active_entities; entity != 0; entity = next_entity) {
		next_entity = entity->next_active;
		if (entity != MainGameData->player && entity != MainGameData->camera && entity != MainGameData->player->companion) {
			if (strcmp(entity->model->name, "BLASNUD") == 0 && MainGameData->lives > 0)
				continue;
			if (strcmp(entity->model->name, "JETPACK") == 0) {
				if (MainGameData->lives > 0)
					continue;
				MainGameData->player->vehicle = 0;
				MainGameData->player->vehicle_joint = 0;
			}
			if (!entity->dead)
				entity_free(entity, 0);
		}
	}
	for (level = first_of_levels; level != 0; level = next) {
		next = level->next;
		if (level->loaded > 0)
			level_node_unload(level);
	}
}

/* Takes a level out of the entities that remember it. */
void entities_level_forget(LevelNode *level)
{
	PlayerEntity *entity;

	for (entity = MainGameData->active_entities; entity != 0; entity = entity->next_active) {
		if (entity->floor_level == level)
			entity->floor_level = 0;
		if (entity->wall_level == level)
			entity->wall_level = 0;
		if (entity->ridden_level == level)
			entity->ridden_level = 0;
	}
}

/* Lets go of a level: first the objects it would still have placed, ten frames later everything that is its: the models only it
   used, its cells, its entities but the player's vehicle, its textures, its scripts and its memory. */
void level_node_unload(LevelNode *level)
{
	PlayerEntity *entity, *next;

	if (level != 0 && level->loaded != LEVEL_READING) {
		level->visible = 0;
		if (MainGameData->title_level != 0 && MainGameData->title_level == level->number + 1)
			MainGameData->title_level = 0;
		if (MainGameData->level == level) {
			if (first_of_levels->next != 0) {
				if (level == first_of_levels)
					MainGameData->level = first_of_levels->next;
				else
					MainGameData->level = first_of_levels;
			} else {
				MainGameData->level = 0;
			}
		}
		if (level->leaving_since == -1) {
			level_spawns_free(level);
			level->leaving_since = MainGameData->frames;
			level->loaded = LEVEL_LEAVING;
		} else if (MainGameData->frames >= level->leaving_since + 10) {
			entities_level_forget(level);
			unused_models_free(0);
			level_objects_release(level);
			blf_cells_update(1, level);
			level_unload_time = MainGameData->frames;
			file_close(&level->file);
			for (entity = MainGameData->active_entities; entity != 0; entity = next) {
				next = entity->next_active;
				if (entity->level == level && !entity->dead && entity->watched != MainGameData->player)
					entity_free(entity, 0);
			}
			if (level == first_of_levels) {
				first_of_levels = level->next;
				if (first_of_levels != 0)
					first_of_levels->previous = 0;
			} else {
				if (level->previous != 0)
					level->previous->next = level->next;
				if (level->next != 0)
					level->next->previous = level->previous;
			}
			level_textures_release(level);
			if (level->texture_names != 0) {
				heap_free_if_set(level->texture_names);
				level->texture_names = 0;
			}
			if (level->cell_files != 0) {
				heap_free_if_set(level->cell_files);
				level->cell_files = 0;
			}
			if (level->cell_states != 0) {
				heap_free_if_set(level->cell_states);
				level->cell_states = 0;
			}
			if (level->objects != 0) {
				heap_free_if_set(level->objects);
				level->objects = 0;
			}
			if (level->markers != 0) {
				heap_free_if_set(level->markers);
				level->markers = 0;
			}
			if (level->cells != 0) {
				handle_pool_free(cellRecords, level->cells);
				level->cells = 0;
			}
			if (level->header != 0) {
				heap_free_if_set(level->header);
				level->header = 0;
			}
			if (level->links != 0) {
				heap_free_if_set(level->links);
				level->links = 0;
			}
			if (level->tag_names != 0) {
				heap_free_if_set(level->tag_names);
				level->tag_names = 0;
			}
			if (level->flag_numbers != 0) {
				heap_free_if_set(level->flag_numbers);
				level->flag_numbers = 0;
			}
			if (level->flags != 0) {
				heap_free_if_set(level->flags);
				level->flags = 0;
			}
			if (level->map != 0) {
				heap_free_if_set(level->map);
				level->map = 0;
			}
			gp_owner_end(&level->scripts);
			if (level->sounds != 0)
				entity_sounds_stop(&level->sounds);
			level_saved_free(level);
			level->saved = 0;
			handle_pool_free(pool_for_all_levels, level);
			if (first_of_levels != 0)
				MainGameData->level_number = first_of_levels->number;
			if (level->read_buffer != 0)
				heap_free_if_set(level->read_buffer);
		}
	}
}

/* The loaded level of this number, or 0.  Nothing calls it. */
LevelNode *level_by_number(int number)
{
	LevelNode *level;

	for (level = first_of_levels; level != 0; level = level->next)
		if (level->number == number)
			return level;
	return 0;
}

/* The loaded level with this name; 0 when there is none. */
LevelNode *level_object_by_name(char *name)
{
	LevelNode *level;

	for (level = first_of_levels; level != 0; level = level->next) {
		if (strcmp(level_names[level->number], name) == 0)
			return level;
	}
	return 0;
}

/* A level becomes the present one: its background, how far it is drawn, and the place where the player starts. */
void level_environment_apply(LevelNode *level)
{
	int distance, background;

	if (level->ready != 0) {
		MainGameData->wanted_red = MainGameData->background_red = level->background_red;
		MainGameData->wanted_green = MainGameData->background_green = level->background_green;
		MainGameData->wanted_blue = MainGameData->background_blue = level->background_blue;
		MainGameData->player->position = level->start_position;
		PlayerStartPositionX = MainGameData->player->position.vx;
		PlayerStartPositionZ = MainGameData->player->position.vz;
		distance = level->draw_distance;
		MainGameData->wanted_distance = distance;
		MainGameData->draw_distance = distance;
		MainGameData->cell_distance = distance + 7000;
		MainGameData->backdrop_brightness = 128;
		MainGameData->wanted_brightness = 128;
		MainGameData->last_background = MainGameData->background;
		background = level->background;
		MainGameData->background = background;
		bground_load(background_names[background], background);
	}
}

/* Moves the draw distance, the background's colour and its picture's brightness a step towards what the level asks for: the one
   after the first while that one is not read yet.  In the first frames the player is put where the level starts. */
void level_environment_tick(void)
{
	LevelNode *level;

	if (first_of_levels != 0 && first_of_levels->loaded == LEVEL_LOADED) {
		if (MainGameData->frames > 120) {
			if (MainGameData->wanted_distance - MainGameData->distance_step >= MainGameData->draw_distance)
				MainGameData->draw_distance += MainGameData->distance_step;
			if (MainGameData->wanted_distance + MainGameData->distance_step <= MainGameData->draw_distance)
				MainGameData->draw_distance -= MainGameData->distance_step;
			if (first_of_levels->next == 0 || first_of_levels->ready != 0)
				level = first_of_levels;
			else
				level = first_of_levels->next;
			if (level->ready != 0) {
				if (level == first_of_levels && MainGameData->frames < 20) {
					MainGameData->player->position = level->start_position;
					PlayerStartPositionX = MainGameData->player->position.vx;
					PlayerStartPositionZ = MainGameData->player->position.vz;
					safe_places_restart();
				}
				MainGameData->wanted_red = level->background_red;
				MainGameData->wanted_green = level->background_green;
				MainGameData->wanted_blue = level->background_blue;
				MainGameData->wanted_distance = level->draw_distance;
				if (level == first_of_levels)
					MainGameData->wanted_brightness = 128;
				MainGameData->last_background = MainGameData->background;
				MainGameData->background = level->background;
				bground_load(background_names[MainGameData->background], MainGameData->background);
			} else {
				if (level->number == 26)
					MainGameData->backdrop_brightness = 0;
				MainGameData->wanted_red = 0;
				MainGameData->wanted_green = 0;
				MainGameData->wanted_blue = 0;
				MainGameData->wanted_brightness = 0;
				MainGameData->wanted_distance = 3500;
			}
			if (background_reading != 0)
				MainGameData->wanted_brightness = 0;
			if (MainGameData->backdrop_brightness < MainGameData->wanted_brightness)
				MainGameData->backdrop_brightness++;
			if (MainGameData->backdrop_brightness > MainGameData->wanted_brightness)
				MainGameData->backdrop_brightness--;
			if (level_object_by_name("SP3TOSWP") != 0 && level_object_by_name("DESERT1") != 0)
				MainGameData->backdrop_brightness = 0;
			if (MainGameData->background_red < MainGameData->wanted_red)
				MainGameData->background_red++;
			if (MainGameData->background_green < MainGameData->wanted_green)
				MainGameData->background_green++;
			if (MainGameData->background_blue < MainGameData->wanted_blue)
				MainGameData->background_blue++;
			if (MainGameData->background_red > MainGameData->wanted_red)
				MainGameData->background_red--;
			if (MainGameData->background_green > MainGameData->wanted_green)
				MainGameData->background_green--;
			if (MainGameData->background_blue > MainGameData->wanted_blue)
				MainGameData->background_blue--;
			{
				WideColour colour = { MainGameData->background_red, MainGameData->background_green,
				                      MainGameData->background_blue };

				fog_colour_set(colour);
			}
		}
		MainGameData->cell_distance = MainGameData->draw_distance + 7000;
	}
}

int level_next_serial = 1;

/* A record for a level that gets loaded, at the end of the list, with its cells, links, names and flags empty and the level's
   script started.  The player's title changes when the level has one. */
LevelNode *level_node_allocate(int number)
{
	LevelNode *level = handle_pool_allocate(pool_for_all_levels);
	LevelNode *last;
	int cell;

	level->cell_states = 0;
	level->objects = 0;
	level->file = 0;
	level->cell_files = 0;
	level->markers = 0;
	level->number = number;
	level->start_time = MainGameData->frames;
	level->game = MainGameData;
	level->next_spawn = 0;
	level->leaving_since = -1;
	level->texture_names = 0;
	level->markers = 0;
	level->texture_reads_running = 0;
	level->serial = level_next_serial++;
	level->enemies_left = -2;
	level->enemy_count = -2;
	level->cells = handle_pool_allocate(cellRecords);
	level->header = heap_allocate_array(sizeof(BlfHeader), 1);
	level->links = heap_allocate_array(sizeof(LevelLink), 150);
	level->tag_names = heap_allocate_array(8, 64);
	level->flag_numbers = heap_allocate_array(sizeof(short), 64);
	level->flags = heap_allocate_array(1, 512);
	level->ready = 0;
	level_flags_restore(level);
	for (cell = 0; cell < 100; cell++) {
		level->cells[cell].x = -1;
		level->cells[cell].z = -1;
	}
	level->next = 0;
	level->previous = 0;
	level->visible = 1;
	last = first_of_levels;
	if (last != 0) {
		while (last->next != 0)
			last = last->next;
		last->next = level;
		level->previous = last;
	}
	if (strlen(level_names[number]) < 8)
		gp_spawn_named(level, level_names[number], "LEVEL", 0);
	else
		gp_spawn_named(level, level_names[number] + 1, "LEVEL", 0);
	level->start_time = MainGameData->frames;
	if (level_title_lookup(level->number) != 0)
		MainGameData->title_level = level->number + 1;
	debug_hook();
	return level;
}

int main_unused_6 = 0, main_unused_7 = 0, main_unused_8 = 4096;	/* nothing reads them */

/* Prepares the view of a frame: takes the controller's input from the 20th frame on, sets the light and gives the matrix that
   turns and scales the world into the view.  Returns its second argument. */
int camera_update(PlayerEntity *player, int unused_argument, MATRIX *view)
{
	MATRIX unused_matrix;	/* nothing uses it */
	MATRIX turned;

	if (MainGameData->frames >= 20) {
		input_pump_frame();
		pad_event_dispatch();
	}
	lighting_colour_matrix.m[0][0] = MainGameData->light_colour.m[0][0];
	lighting_colour_matrix.m[1][0] = MainGameData->light_colour.m[0][1];
	lighting_colour_matrix.m[2][0] = MainGameData->light_colour.m[0][2];
	lighting_colour_matrix.m[0][1] = MainGameData->light_colour.m[1][0];
	lighting_colour_matrix.m[1][1] = MainGameData->light_colour.m[1][1];
	lighting_colour_matrix.m[2][1] = MainGameData->light_colour.m[1][2];
	lighting_colour_matrix.m[0][2] = MainGameData->light_colour.m[2][0];
	lighting_colour_matrix.m[1][2] = MainGameData->light_colour.m[2][1];
	lighting_colour_matrix.m[2][2] = MainGameData->light_colour.m[2][2];
	SetLightMatrix(&shared_light_direction_matrix);
	SetColorMatrix(&lighting_colour_matrix);
	RotMatrixYXZ(&MainGameData->view_rotation, &turned);
	ScaleMatrix(&turned, &MainGameData->view_scale);
	*view = turned;
	view->m[0][1] = turned.m[1][0];
	view->m[0][2] = turned.m[2][0];
	view->m[1][2] = turned.m[2][1];
	view->m[1][0] = turned.m[0][1];
	view->m[2][0] = turned.m[0][2];
	view->m[2][1] = turned.m[1][2];
	view_origin.vx = 0;
	view_origin.vy = 0;
	view_origin.vz = 0;
	TransMatrix(view, &view_origin);
	SetRotMatrix(view);
	SetTransMatrix(view);
	return unused_argument;
}

/* Reads and frees the levels beside the one the player is in.  With one level in memory, the one behind the first passage the
   player is near is read; with two, the farther one is freed once the player is far from both sides of a passage. */
void level_link_check(void)
{
	LevelNode *level;
	int link, any, dx, dy, dz, first, second, first_distance, other_distance;

	if (MainGameData->frames < 30)
		return;
	if (first_of_levels == 0 || (first_of_levels->loaded != LEVEL_LOADED && MainGameData->next_level_joins != 0))
		return;
	for (level = first_of_levels; level != 0; level = level->next) {
		if (level->loaded == LEVEL_READING) {
			cd_queue_pump(0);
			frame_callbacks_run();
			return;
		}
	}
	if (MainGameData->level_changes_on == 0)
		return;
	for (level = first_of_levels; level != 0; level = level->next)
		if (level->loaded == LEVEL_LEAVING)
			level_node_unload(level);
	any = 0;
	for (level = first_of_levels; level != 0; level = level->next)
		if (level->loaded != LEVEL_READING)
			any = 1;
	if (!any)
		return;
	if (first_of_levels->next == 0) {
		if (first_of_levels->loaded != LEVEL_LOADED || player_held_animation != 0)
			return;
		for (link = 100; link < 150; link++) {
			if (level_link_map[link - 100].direction == 1
			    && strcmp(level_link_map[link - 100].from, level_names[first_of_levels->number]) != 0)
				continue;
			if (level_link_map[link - 100].direction == 2
			    && strcmp(level_link_map[link - 100].to, level_names[first_of_levels->number]) != 0)
				continue;
			if (first_of_levels->links[link].x == 0 && first_of_levels->links[link].z == 0)
				continue;
			dx = first_of_levels->links[link].x - MainGameData->player->position.vx;
			dy = first_of_levels->links[link].y - MainGameData->player->position.vy;
			dz = first_of_levels->links[link].z - MainGameData->player->position.vz;
			if (abs(dx) > level_link_map[link - 100].distance || abs(dy) > level_link_map[link - 100].distance
			    || abs(dz) > level_link_map[link - 100].distance
			    || dx * dx + dy * dy + dz * dz >= level_link_map[link - 100].distance * level_link_map[link - 100].distance)
				continue;
			if (first_of_levels->loaded != LEVEL_LOADED || strlen(level_link_map[link - 100].from) == 0
			    || strlen(level_link_map[link - 100].to) == 0)
				continue;
			first = level_number_find(level_link_map[link - 100].from);
			second = level_number_find(level_link_map[link - 100].to);
			if (first_of_levels->number == first || first_of_levels->number == second) {
				level = level_node_allocate(first_of_levels->number == first ? second : first);
				passage_entered = link - 100;
				blf_level_load(level);
			}
		}
	} else {
		level = first_of_levels->next;
		if (level->loaded == LEVEL_READING || MainGameData->both_levels_kept != 0 || player_held_animation != 0)
			return;
		for (link = 100; link < 150; link++) {
			if (player_airborne != 0)
				continue;
			if (level->links[link].x == 0 && level->links[link].z == 0)
				continue;
			if (level_object_by_name(level_link_map[link - 100].from) == 0
			    || level_object_by_name(level_link_map[link - 100].to) == 0)
				continue;
			dx = level->links[link].x - MainGameData->player->position.vx;
			dy = level->links[link].y - MainGameData->player->position.vy;
			dz = level->links[link].z - MainGameData->player->position.vz;
			other_distance = dx * dx + dy * dy + dz * dz;
			dx = first_of_levels->links[link].x - MainGameData->player->position.vx;
			dy = first_of_levels->links[link].y - MainGameData->player->position.vy;
			dz = first_of_levels->links[link].z - MainGameData->player->position.vz;
			first_distance = dx * dx + dy * dy + dz * dz;
			if (other_distance < (level_link_map[link - 100].distance + 1024) * (level_link_map[link - 100].distance + 1024)
			    || first_distance < (level_link_map[link - 100].distance + 1024) * (level_link_map[link - 100].distance + 1024))
				continue;
			if (other_distance < first_distance)
				level = first_of_levels;
			if (level->loaded > 0)
				level_node_unload(level);
		}
	}
}

/* Tells the scripts which buttons of the first pad went down or up since the last frame: one event for any button, one for any
   direction and one for each button. */
void pad_event_dispatch(void)
{
	int changed = both_pads[0].buttons ^ last_joypad_buttons[0].buttons;
	int pressed = changed & both_pads[0].buttons;
	int released = changed & last_joypad_buttons[0].buttons;
	int place;

	if (pressed != 0)
		gp_event_post(0, EVENT_BUTTON, pressed);
	if (released != 0)
		gp_event_post(0, EVENT_BUTTON + EVENT_RELEASED, pressed);	/* not the released ones */
	if (pressed & (PADLup | PADLdown | PADLleft | PADLright))
		gp_event_post(0, EVENT_DIRECTION, pressed);
	if (released & (PADLup | PADLdown | PADLleft | PADLright))
		gp_event_post(0, EVENT_DIRECTION + EVENT_RELEASED, released);
	for (place = 0; button_events[place] != 0; place += 2) {
		if (pressed & button_events[place])
			gp_event_post(0, button_events[place + 1], pressed);
		if (released & button_events[place])
			gp_event_post(0, button_events[place + 1] + EVENT_RELEASED, released);
	}
}

/* Unfinished: main calls it when the player leaves the game. */
void game_end_unfinished(void)
{
}

/* The loaded level of this serial number, or 0 when it is gone. */
LevelNode *level_by_serial(int serial)
{
	LevelNode *level;

	for (level = first_of_levels; level != 0; level = level->next)
		if (level->serial == serial)
			return level;
	return 0;
}

/* Whether this is one of the loaded levels: a level itself or, as it is no address, a level's serial number. */
int level_node_valid(LevelNode *level)
{
	LevelNode *loaded;

	if (level == 0)
		return 0;
	if ((int)level < 0)
		for (loaded = first_of_levels; loaded != 0; loaded = loaded->next)
			if (loaded == level)
				return 1;
	return level_by_serial((int)level) != 0;
}

/* Makes the pools of the records the game keeps many of. */
void object_pools_init(void)
{
	char message[64];	/* nothing uses it */

	heap_free_total();
	cd_request_pool = pool_create(2 * sizeof(CdRequest), 12);	/* each with a copy behind it */
	open_files = pool_create(sizeof(OpenFile), 6);
	read_copy_pool = pool_create(sizeof(CellRead), 12);	/* every read in the background has a record of this size */
	store_for_entities = pool_create(sizeof(PlayerEntity), 20);
	thread_pool = pool_create(sizeof(GpThread), 40);
	binding_pool = pool_create(sizeof(EventBinding), 50);
	call_frame_pool = pool_create(sizeof(CallFrame), 10);
	stack_segment_pool = pool_create(sizeof(StackSegment), 40);
	tagged_faces_pool = pool_create(sizeof(TaggedFaces), 24);
	tagged_face_pool = pool_create(sizeof(TaggedFace), 80);
	entity_sound_pool = pool_create(sizeof(EntitySound), 10);
	entity_texture_pool = pool_create(sizeof(EntityTexture), 25);
	model_pool = pool_create(sizeof(Model), 24);
	pool_for_all_levels = pool_create(sizeof(LevelNode), 2);
	cellRecords = pool_create(100 * sizeof(LevelCell), 2);
	TextureNodes = pool_create(sizeof(TextureNode), 20);
}

/* Makes the room for the heads of the sound banks: two of effects, one of music. */
void audio_pools_init(void)
{
	EffectHeadPool = pool_create(effect_bank_header_maximum_size(), 2);
	musicHeap = pool_create(music_bank_header_maximum_size(), 1);
}

/* The kernel's table of tables (KERNEL.H's struct ToT): the second one lists the threads, the running one first. */
#define kernel_tables ((struct ToT *)0x100)

/* The kernel calls it when the processor meets an error (SetupGame's event): shows what it was, where, and the stack.  LIBAPI.H
   wants a function that gives a long; nothing is given. */
long exception_report(void)
{
	char text[128];
	int cause;
	char *what;
	struct TCB *thread;

	restore_global_pointer();
	exception_step = 0;
	MainGameData->error_flag = 1;
	cause = GetCr();
	switch (cause >> 2 & 0xF) {
	case 0:
		what = "External Interrupt";
		break;
	case 4:
		what = "Address read error";
		break;
	case 5:
		what = "Address write error";
		break;
	case 6:
		what = "Command bus error";
		break;
	case 7:
		what = "Data bus error";
		break;
	case 8:
		what = "System call";
		break;
	case 9:
		what = "Break point";
		break;
	case 10:
		what = "Undefined command";
		break;
	case 11:
		what = "Co-processor not mounted";
		break;
	case 12:
		what = "Math overflow";
		break;
	default:
		what = "Unknown";
		break;
	}
	thread = ((struct TCBH *)kernel_tables[1].head)->entry;
	sprintf(text, "'%s' at address %x [%x]\n", what, thread->reg[R_EPC], thread->reg[R_SP]);
	error_report(text);
}

/* The player touches nothing: no level, no floor, wall or entity it rides on. */
void player_link_reset(void)
{
	MainGameData->level = 0;
	MainGameData->player->unused_entity = 0;
	MainGameData->player->floor_entity = 0;
	MainGameData->player->wall_entity = 0;
	MainGameData->player->ridden_entity = 0;
	MainGameData->player->unused_cell_x = 0;
	MainGameData->player->floor_cell_x = 0;
	MainGameData->player->wall_cell_x = 0;
	MainGameData->player->ridden_cell_x = 0;
	MainGameData->player->unused_cell_z = 0;
	MainGameData->player->floor_cell_z = 0;
	MainGameData->player->wall_cell_z = 0;
	MainGameData->player->ridden_cell_z = 0;
	no_fall_before = 20;
}

/* The binding whose place in the list of all bindings a link is. */
#define binding_of(link) ((EventBinding *)((char *)(link) - (int)&((EventBinding *)0)->all))

/* Moves blocks of the heap towards its start so that its free memory comes together: all of them when the largest free block
   is small, else an eighth of them each frame, and none while there is enough or the disc is read.  Whatever points at a
   block that moved or into it is corrected. */
void heap_compact_tick(int everything)
{
	ScriptSection *section, *old_section;
	ScriptArray *array;
	LevelNode *level;
	Model *model;
	PlayerEntity *entity;
	TaggedFaces *group;
	TaggedFace *face;
	ScriptModule *module;
	GpThread *thread;
	BindingLink *link;
	LevelCell *cell;
	BlfCell *data;
	BloHeader *solid;
	int largest, total, enough, moved, place, z, distance, step, x, cell_x, cell_z, first_x, first_z;
	CellState *state;

	if (MainGameData->frames < 20 || frame_callback_count() != 0)
		return;
	if (cd_queue_head != 0 && (cd_queue_busy() != 0 || cd_queue_head->busy != CD_WAITING || cd_queue_head->state != CD_SEEK))
		return;
	largest = heap_free_largest();
	total = heap_free_total();
	enough = 250000;
	if (first_of_levels != 0 && first_of_levels->next == 0 && first_of_levels->ready == 0)
		enough = 350000;
	if (largest > enough)
		return;
	if (largest > 120000 && largest > total - (total >> 3))
		return;
	if (largest < 120000 && largest + 4096 < total)
		everything = 1;
	do {
		moved = 0;
		for (level = first_of_levels; level != 0; level = level->next) {
			if (level->loaded == LEVEL_LOADED) {
				moved |= memory_block_relocate(&level->flags, 0, 0, 0);
				moved |= memory_block_relocate(&level->links, 0, 0, 0);
				moved |= memory_block_relocate(&level->header, 0, 0, 0);
				moved |= memory_block_relocate(&level->tag_names, 0, 0, 0);
				moved |= memory_block_relocate(&level->map, 0, 0, 0);
				moved |= memory_block_relocate(&level->flag_numbers, 0, 0, 0);
				moved |= memory_block_relocate(&level->objects, 0, 0, 0);
				moved |= memory_block_relocate(&level->markers, 0, 0, 0);
				moved |= memory_block_relocate(&level->texture_names, 0, 0, 0);
				moved |= memory_block_relocate(&level->texture_slots, 0, 0, 0);
				moved |= memory_block_relocate(&level->cell_files, 0, 0, 0);
				moved |= memory_block_relocate(&level->saved, 0, 0, 0);
				moved |= memory_block_relocate(&level->cell_states, 0, 0, 0);
			}
		}
		for (model = named_node_list, place = 0; model != 0; model = model->next, place++) {
			if (everything != 0 || (place & 7) == (MainGameData->frames & 7)) {
				moved |= memory_block_relocate(&model->jointed, 0, 0, 0);
				solid = model->solid;
				if (memory_block_relocate(&model->solid, 0, 0, 0) == 1) {
					moved |= 1;
					distance = (char *)model->solid - (char *)solid;
					model->tag_names = (char (*)[8])((char *)model->solid + model->solid->textures_offset);
					for (entity = MainGameData->active_entities; entity != 0; entity = entity->next_active)
						if (entity->model == model)
							for (group = entity->tagged_groups; group != 0; group = group->next_sibling)
								for (face = group->faces; face != 0; face = face->next)
									face->face = (LevelFace *)((char *)face->face + distance);
				}
				moved |= memory_block_relocate(&model->textures, 0, 0, 0);
			}
		}
		for (entity = MainGameData->active_entities; entity != 0; entity = entity->next_active) {
			moved |= memory_block_relocate(&entity->baked_pose, 0, 0, 0);
			moved |= memory_block_relocate(&entity->other_faces, 0, 0, 0);
			moved |= memory_block_relocate(&entity->shown_face, 0, 0, 0);
		}
		for (module = script_module_list, place = 0; module != 0; module = module->next, place++) {
			if (everything != 0 || (place & 7) == (MainGameData->frames & 7)) {
				for (section = module->sections; section != 0; section = section->next) {
					if (section->loading)
						continue;
					moved |= memory_block_relocate(&section->exports, 0, 0, 0);
					moved |= memory_block_relocate(&section->code, 0, 0, 0);
					old_section = section;
					if (memory_block_relocate(&section, section->next != 0 ? &section->next->previous : 0,
					    section->previous != 0 ? &section->previous->next : &section->module->sections,
					    section->module->common == section ? &section->module->common : 0) == 1) {
						moved |= 1;
						for (thread = thread_list; thread != 0; thread = thread->next)
							if (thread->section == old_section)
								thread->section = section;
						for (link = first_binding; link != 0; link = link->next)
							if (binding_of(link)->section == old_section)
								binding_of(link)->section = section;
					}
				}
			}
		}
		for (level = first_of_levels; level != 0; level = level->next) {
			step = everything != 0 ? 1 : 8;
			if (level->loaded == LEVEL_LOADED) {
				cell_x = (MainGameData->player->position.vx + level->offset.vx - level->header->origin_x) / level->header->cell_size_x;
				cell_z = (MainGameData->player->position.vz + level->offset.vz - level->header->origin_z) / level->header->cell_size_z;
				first_x = cell_x - 5;
				first_z = cell_z - 5;
				KeptCellsCorner.vx = first_x;
				KeptCellsCorner.vz = first_z;
				for (z = first_z + (MainGameData->frames & step - 1); z < first_z + 10; z += step) {
					if (z >= level->header->cells_z)
						break;
					if (z < 0)
						continue;
					state = level->cell_states + z * level->header->cells_x + first_x;
					for (x = first_x; x < first_x + 10; x++, state++) {
						if (x >= level->header->cells_x)
							break;
						if (x < 0 || cell_step(state) != CELL_READY)
							continue;
						cell = level_cell_find(x, z, level);
						if (cell != 0 && (cell->x == x || cell->z == z)) {
							data = cell->data;
							if (memory_block_relocate(&cell->data, 0, 0, 0) == 1) {
								moved |= 1;
								for (face = cell->tagged_faces; face != 0; face = face->next_in_cell)
									if (face->face != 0)
										face->face = (LevelFace *)((char *)face->face + (int)cell->data - (int)data);
							}
						}
					}
				}
			}
		}
		if (everything != 0 || (MainGameData->frames & 63) == 0)
			for (array = script_array_list; array != 0; array = array->next)
				moved |= memory_block_relocate(&array, array->previous != 0 ? &array->previous->next : &script_array_list,
				    array->next != 0 ? &array->next->previous : 0, 0);
	} while (everything != 0 && moved != 0 && heap_free_total() - heap_free_largest() >= 4096 && heap_free_largest() <= 120000);
}
