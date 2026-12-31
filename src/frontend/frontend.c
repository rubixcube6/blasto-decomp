/* FRONTEND.EXE, the game's front end.  SCUS_944.12 starts it at power-on, and BLASTO and BABES come back to it through
 * BOOTUP; it shows the splash screens and the intro movies, runs the menus and the memory-card screens, and starts BLASTO
 * or BABES through BOOTUP with the hand-off block at 0x80010000 (exec.c).
 * This file is the main module: start-up and the program hand-off (main), the loading and splash
 * screens, the menu sequence and its screens, the front end's music and sample lines, the menu triangle fan, the
 * controller calibration screen, and two error reports that nothing calls. */
#include <sys/types.h>		/* u_long; u_char & co. for libgte.h */
#include <libgte.h>		/* CVECTOR; SVECTOR & co. for libgpu.h */
#include <libgpu.h>		/* DRAWENV, DISPENV, the POLY_* primitives, LoadImage, DrawSync */
#include <libetc.h>		/* VSync, PADLup & co. */
#include <libcd.h>		/* CdlFILE, for frontend.h's OpenFile */
#include <stdio.h>		/* sprintf */
#include <string.h>		/* strcmp */
#include "frontend.h"	/* the front end's shared types and declarations */
#include "../engine/gpvm.h"	/* gp_thread, the running script thread in $s7 */

/* Allocation arena handed to the heap allocator at start-up (1,236,992 bytes). */
char heap_bytes[1236992];
HandlePool *TextureNodes;
/* nothing reads or writes these 32 bytes */
unsigned char spare_workspace_bytes[32];
void front_end_sequence(void);
void menu_frame_commit(void);

void front_end_vsync_wait(int base, int limit);
/* Front-end cheat codes: each entry is a d-pad sequence that toggles one bit of the cheat mask (mailbox->cheats).  cheat_codes_step()
 * steps every entry's progress on each new d-pad press and draws the enabled letters. */
struct Cheat {
	unsigned char letter;            /* 0x00: shown when enabled */
	unsigned int flag;               /* 0x04: cheat-mask bit; 0 ends the table */
	unsigned short sequence[16];     /* 0x08: PADL* presses, 0-terminated */
	int progress;                    /* 0x28: presses matched so far */
};

void front_end_audio_init(void);
void movie_hook_music_start(int);
void movie_hook_music_stop(int);
void background_primitives_build(short x, short y, u_long clut_x, u_long clut_y);
void button_binding_swap(short from, short to);
void stick_calibration_screen(void);
unsigned char fade_overlay_step(signed char step);
void menu_screen_run(MenuScreen *screen);
void front_end_art_load(void);
void front_end_files_free(void);
/* a menu screen's picture and how many sprites it makes */
struct ScreenArt {
	char *name;
	short count;
	short pad_6;
};

/* where each sprite of a menu screen sits, and its part of the texture */
struct SpriteLayout {
	short x, y, width, height;
	short u_start, v_start, u_end, v_end;
	short depth;
	unsigned char animated, pad_13;
};

void sample_voice_play(void);
/* where each text row of the controller screen is drawn */
struct RowPosition { short x, y; };
typedef struct { char *file[9]; } SplashNames;
/* cardai.c's save record number, unsigned there and signed here */
extern signed char chosen_file_id;
void loaded_save_apply(MenuScreen **cursor);
void splash_pictures_show(MenuScreen **cursor);
typedef struct {
    short x, y;
} ScreenPoint;

typedef struct {
    short corner[4];
} MarkerShape;

/* the module's first small-data word (the menu art block, freed by front_end_files_free) */
u_long *menu_art_block = 0;

/* nothing reads these 12 bytes */
u_char front_end_unused_bytes[12] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11 };

/* the controller screen's texts: key names, then row labels (8 and 9 are rewritten with the swim keys) */
unsigned char *controller_screen_texts[] = {
	"WALK/HOVER", "DODGE RIGHT", "CAMERA/SNIPER", "DODGE LEFT", "BUTTON PRESS", "SPECIAL", "JUMP/SWIM/JET", "SHOOT", "NULAXXXXXXXXX", "NULBXXXXXXXXX", "DEFAULT", "DONE", "CONFIG", "EXIT", "ANALOG",
};

/* where each of the controller screen's rows is drawn */
struct RowPosition controller_row_positions[13] = {
	{ 334, 33 }, { 380, 65 }, { 180, 33 }, { 134, 65 }, { 436, 97 }, { 436, 129 }, { 436, 161 }, { 436, 193 }, { 76, 97 }, { 76, 129 }, { 60, 179 }, { 60, 191 }, { 60, 216 },
};

/* the sprites of the title screens */
struct SpriteLayout title_screen_sprites[35] = {
	{ 96, 88, 120, 32, 0, 96, 120, 128, 2, 0, 0 },
	{ 98, 192, 128, 32, 0, 0, 128, 32, 2, 0, 0 },
	{ 303, 56, 32, 32, 96, 32, 128, 64, 2, 0, 0 },
	{ 399, 56, 32, 32, 96, 64, 128, 96, 2, 0, 0 },
	{ 303, 168, 32, 32, 64, 64, 96, 96, 2, 0, 0 },
	{ 399, 160, 32, 32, 64, 32, 96, 64, 2, 0, 0 },
	{ 439, 88, 64, 64, 0, 32, 64, 96, 2, 0, 0 },
	{ 443, 51, 57, 11, 0, 53, 57, 64, 2, 0, 0 },
	{ 452, 103, 37, 11, 0, 65, 37, 76, 1, 0, 0 },
	{ 441, 64, 48, 52, 0, 0, 48, 52, 2, 0, 0 },
	{ 447, 121, 47, 38, 51, 0, 98, 38, 2, 0, 0 },
	{ 24, 92, 46, 39, 0, 0, 46, 39, 2, 0, 0 },
	{ 24, 92, 46, 39, 0, 39, 46, 78, 2, 0, 0 },
	{ 340, 41, 48, 48, 2, 2, 0, 0, 2, 1, 0 },
	{ 340, 156, 48, 48, 2, 2, 0, 0, 2, 1, 0 },
	{ 340, 41, 48, 48, 2, 2, 0, 0, 2, 1, 0 },
	{ 340, 156, 48, 48, 2, 2, 0, 0, 2, 1, 0 },
	{ 340, 41, 48, 48, 2, 2, 0, 0, 2, 1, 0 },
	{ 340, 156, 48, 48, 2, 2, 0, 0, 2, 1, 0 },
	{ 340, 41, 48, 48, 2, 2, 0, 0, 2, 1, 0 },
	{ 340, 156, 48, 48, 2, 2, 0, 0, 2, 1, 0 },
	{ 340, 41, 48, 48, 1, 1, 0, 0, 2, 1, 0 },
	{ 340, 156, 48, 48, 1, 1, 0, 0, 2, 1, 0 },
	{ 156, 20, 16, 56, 0, 0, 0, 0, 8, 0, 0 },
	{ 156, 120, 16, 56, 0, 0, 0, 0, 8, 0, 0 },
	{ 53, 25, 100, 52, 0, 0, 100, 52, 9, 0, 0 },
	{ 152, 25, 113, 52, 0, 52, 113, 104, 9, 0, 0 },
	{ 53, 126, 100, 52, 0, 0, 100, 52, 9, 0, 0 },
	{ 152, 126, 113, 52, 0, 52, 113, 104, 9, 0, 0 },
	{ 53, 25, 100, 52, 0, 0, 100, 52, 7, 0, 0 },
	{ 152, 25, 113, 52, 0, 52, 113, 104, 7, 0, 0 },
	{ 53, 126, 100, 52, 0, 0, 100, 52, 7, 0, 0 },
	{ 152, 126, 113, 52, 0, 52, 113, 104, 7, 0, 0 },
	{ 68, 199, 128, 19, 0, 0, 128, 19, 2, 0, 0 },
	{ 195, 199, 69, 19, 0, 19, 69, 38, 2, 0, 0 },
};

/* the art of the options screens: TIM name and sprite count */
struct ScreenArt options_screen_art[12] = {
	{ "S_OVERLY", 7 },
	{ "S_MONO", 4 },
	{ "S_ARROW", 2 },
	{ "S_BKNOB1", 2 },
	{ "S_BKNOB2", 2 },
	{ "S_BKNOB3", 2 },
	{ "S_BKNOB4", 2 },
	{ "S_BKNOB5", 2 },
	{ "M_NEEDLE", 1 },
	{ "S_NEEDLE", 1 },
	{ "S_DIAL", 4 },
	{ "S_GLASS", 4 },
};

struct ScreenArt voice_screen_art[13] = {
	{ "V_OVERLY", 7 },
	{ "S_MONO", 4 },
	{ "S_ARROW", 2 },
	{ "S_BKNOB1", 2 },
	{ "S_BKNOB2", 2 },
	{ "S_BKNOB3", 2 },
	{ "S_BKNOB4", 2 },
	{ "S_BKNOB5", 2 },
	{ "M_NEEDLE", 1 },
	{ "S_NEEDLE", 1 },
	{ "S_DIAL", 4 },
	{ "S_GLASS", 4 },
	{ "V_VERBOS", 2 },
};

struct SpriteLayout controller_exit_button_sprites[2] = {
	{ 43, 177, 32, 32, 0, 0, 0, 0, 2, 0, 0 },
	{ 43, 177, 32, 32, 0, 0, 0, 0, 2, 0, 0 },
};

/* the controller screen's exit button, off and on */
struct ScreenArt controller_exit_button[2] = {
	{ "C_EXITOF", 1 },
	{ "C_EXITON", 1 },
};

struct SpriteLayout title_exit_button_sprites[2] = {
	{ 430, 177, 32, 32, 0, 0, 0, 0, 2, 0, 0 },
	{ 430, 177, 32, 32, 0, 0, 0, 0, 2, 0, 0 },
};

struct ScreenArt title_exit_button[2] = {
	{ "C_EXITOF", 1 },
	{ "C_EXITON", 1 },
};

/* the menu screens and the ways out of each */
extern MenuScreen title_screen, splash_screen, sound_screen, voice_screen, load_game_screen, controller_screen;	/* each leads to others */

void title_screen_menus(MenuScreen **cursor);
void sound_options_screen(MenuScreen **cursor);
void controller_setup_screen(MenuScreen **cursor);

MenuLink title_screen_links[5] = { { &load_game_screen, 3 }, { &sound_screen, 3 }, { 0, 0 }, { &splash_screen, 3 }, { &controller_screen, 3 } };

MenuLink sound_screen_links[3] = { { &voice_screen, 0 }, { 0, 0 }, { &title_screen, 2 } };

MenuLink voice_screen_links[3] = { { &sound_screen, 3 }, { 0, 0 }, { &title_screen, 2 } };

MenuLink load_game_screen_links[3] = { { 0, 0 }, { 0, 0 }, { &title_screen, 2 } };

MenuLink controller_screen_links[3] = { { 0, 0 }, { 0, 0 }, { &title_screen, 2 } };

MenuLink splash_screen_links[3] = { { 0, 0 }, { 0, 0 }, { &title_screen, 2 } };

MenuScreen title_screen = { 0, title_screen_links, title_screen_menus };

MenuScreen sound_screen = { 0, sound_screen_links, sound_options_screen };

MenuScreen voice_screen = { 0, voice_screen_links, sound_options_screen };

MenuScreen load_game_screen = { 0, load_game_screen_links, loaded_save_apply };

MenuScreen controller_screen = { 0, controller_screen_links, controller_setup_screen };

MenuScreen splash_screen = { 0, splash_screen_links, splash_pictures_show };

u_long *sound_screen_picture = 0;
u_long *controller_screen_picture = 0;
u_char *voice_screen_picture = 0;	/* bytes, unlike sound_screen_picture: sound_options_screen's choice between the two needs it */

/* Show frame buffer pair 0/1 with a black background; only the first call lets PutDrawEnv clear it. */
void screen_environment_commit() {
    frame_draw_environment_table[0].isbg = !loading_screen_ready;
    setRGB0(&frame_draw_environment_table[0], 0, 0, 0);
    setRGB0(&frame_draw_environment_table[1], 0, 0, 0);
    PutDrawEnv(&frame_draw_environment_table[0]);
    PutDispEnv(&frame_display_settings_table[1]);
    DrawSync(0);
    VSync(0);
    loading_screen_ready = 1;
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

/* Front-end main: init heap, game state, renderer, VRAM (cleared in
 * four 512x256 quadrants), card events and prim pools; run the menu
 * sequence; clear VRAM again and launch the selected executable. */
void main(void)
{
    DRAWENV unused_environment;
    RECT area;

    save_global_pointer();
    heap_free_list_init((struct FreeBlock *)heap_bytes, sizeof(heap_bytes));
    MainGameData = (GameState *)heap_allocate_array(1256, 1);
    MainGameData->error_flag = 0;
    MainGameData->next_level = 999;
    mailbox->once_flags = 0;
    render_init(512, 240);
    VSyncCallback(vsync_overlay_callback);
    setRECT(&area, 0, 0, 512, 256);
    ClearImage(&area, 0, 0, 0);
    setRECT(&area, 512, 0, 512, 256);
    ClearImage(&area, 0, 0, 0);
    setRECT(&area, 0, 256, 512, 256);
    ClearImage(&area, 0, 0, 0);
    setRECT(&area, 512, 256, 512, 256);
    ClearImage(&area, 0, 0, 0);
    DrawSync(0);
    SetDispMask(1);
    pad_memory_card_init();
    InitializeCardAndEvents();
    vram_allocator_init();
    cd_request_pool = pool_create(2 * sizeof(CdRequest), 12);	/* each with a copy behind it */
    open_files = pool_create(sizeof(OpenFile), 10);
    read_copy_pool = pool_create(sizeof(SoundLoadTask), 12);
    entity_sound_pool = pool_create(sizeof(EntitySound), 10);
    entity_texture_pool = pool_create(sizeof(EntityTexture), 20);
    TextureNodes = pool_create(sizeof(TextureNode), 50);
    musicHeap = pool_create(11400, 1);	/* room for the head of a music bank, a .VH file: the largest of the game's levels has 11,296 bytes */
    cd_drive_reset();
    game_files_open();
    if (ending_select < 2 && boot_once_flag != 0) {
        loadin_cycle();
        screen_environment_commit(255, 255, 255);
        boot_once_flag = 1;
    }
    audio_init_enabled();
    GameLoading = -1;
    front_end_sequence();
    draw_state_flag_clear();
    setRECT(&area, 0, 0, 512, 256);
    ClearImage(&area, 0, 0, 0);
    setRECT(&area, 512, 0, 512, 256);
    ClearImage(&area, 0, 0, 0);
    setRECT(&area, 0, 256, 512, 256);
    ClearImage(&area, 0, 0, 0);
    setRECT(&area, 512, 256, 512, 256);
    ClearImage(&area, 0, 0, 0);
    DrawSync(0);
    loading_animation_frame = 292;
    loadin_cycle();
    screen_environment_commit(255, 255, 255);
    game_shutdown();
    if (mailbox_ending != 0) {
        exec_program("BABES");
    } else {
        exec_program("BLASTO");
    }
    VSync(0);
}

u_long pictures_shown = 0;
u_long picture_shown_frame = 0;

/* Shows a full-screen picture between menus (the LOADIN cycle when `name` is 0), fading in on the first boot. */
void full_screen_picture_show(char *name)
{
    int done;
    u_char *buffer;
    char *file;
    char *cache;

    buffer = 0;
    done = 0;
    if (boot_once_flag == 0) {
        if (name == 0) {
            front_end_vsync_wait(picture_shown_frame, 120);
            if (boot_once_flag == 0) {
                while (!fade_overlay_step(7)) {
                    menu_frame_commit();
                }
                menu_frame_commit();
            }
        } else {
            cache = "TIM";
            buffer = heap_allocate_array(file_get_size(file_lookup(name, cache)), 1);
            file = file_lookup(name, cache);
            front_end_file_load(file, buffer, 0, file_get_size(file_lookup(name, cache)), &done, 0);
            if (pictures_shown != 0) {
                front_end_vsync_wait(picture_shown_frame, 120);
                while (!fade_overlay_step(7)) {
                    cd_queue_pump(0);
                    menu_frame_commit();
                }
                menu_frame_commit();
            }
            while (done == 0) {
                cd_queue_pump(0);
            }
            tim_parse_upload((u_long *)buffer);
            while (!fade_overlay_step(-7)) {
                menu_frame_commit();
            }
            menu_frame_commit();
            picture_shown_frame = VSync(-1);
            pictures_shown++;
        }
    }
    if (buffer != 0) {
        heap_free_if_set(buffer);
    }
    file_load2(0);
}

/* The front end's small shared variables (8 bytes or less).  Their names decide the order they have in
 * memory.  open_files, GameLoading, MainGameData, TextureNodes and musicHeap are defined in the files
 * that use them.  Nothing in the program uses the ones marked unused. */
CardProbe cardProbes[2];                 /* what each card slot holds */
u_long unused_common_longs[2];           /* unused */
char unused_common_bytes[8];             /* unused */
u_long draw_frame;                       /* which of the two display buffers is current */
u_long unused_level_words_8[2];          /* unused */
XaTable *TablesForXa[2];                 /* the two XA headers sound_load_callback registered (xa_header_register) */
u_long unused_int;                       /* unused */
u_long unused_program_value;             /* unused */
int MouseMoveInX[2];                     /* each port's mouse motion across (pad_read_port) */
int MouseMoveOnY[2];                     /* and down */
u_long unused_main_word;                 /* unused */
u_long unused_level_int;                 /* unused */
u_long unused_main_slot;                 /* unused */
u_long unused_main_value;                /* unused */
u_long unused_level_two_words[2];        /* unused */
int sticks_calib_stage;                  /* controller-calibration step (low byte), and CALIBRATION_STARTED */
#define CALIBRATION_STARTED 0x100         /* sticks_calib_stage: this run's ranges were reset to +-40 */
char error_text_for_texture[4];          /* texture_upload_step's message buffer; the message overruns it */
u_long unused_common_storage_5[2];       /* unused */
u_char *title_picture;                   /* the front end's TIM block, copied out of the data file (front_end_tim_load) */
int MousePosX[2];                        /* where each mouse is along x */
int MousePosY[2];                        /* and along y */
int programGp;                           /* the program's $gp: saved at program entry, restored at callback entry */
u_long UnusedMainWord6;                  /* unused */
u_long unusedCommonStorage[2];           /* unused */
int scriptArgumentTotal;                 /* how many arguments the script's call has; nothing sets it here */
u_long unused_global_longs[2];           /* unused */
u_long unused_program_int, unused_game_value_5, unusedMainLong; /* unused */
int animation_bank_slots[56];            /* unused: here the game has the player's animations */
int unused_level_slots_6[20];            /* unused */
/* text_width (text.c) gives a short, and the calls below take it as one; cardai.c's take it as an int */
short text_width(unsigned char *text);
u_long *tim_pointer_table[128];
u_char one_sector_data[2048];            /* the CD sector staging buffer (cd.c) */
static short title_pulse_phase;
static int title_idle_frames;
static short title_exit_sprite_count;
static MenuScreen *title_next_screen;
static u_char upper_slider_selected;
static u_char other_layout_button_selected;
static u_char audio_mode_button_selected;
static u_char lower_slider_selected;
static u_char exit_button_selected;
static u_char knob_highlight_active;
static short knob_highlight_frames;
static short sound_screen_sprite_count;
static signed char knob_highlight_shown;
static signed char knob_highlight_wanted;
static signed char lower_slider_step_shown;
static signed char upper_slider_step_shown;
static short upper_slider_level;
static short lower_slider_level;
static signed char key_row_cursor;  /* 0x668 key-row cursor */
static signed char binding_value;  /* 0x66C live bind value */
static signed char main_menu_cursor;  /* 0x670 main-menu cursor */
static u_char binding_edit_mode;  /* 1 while the key bindings are edited, 0 on the three buttons */
static short sprite_build_count;  /* 0x678 sprite build count */
static u_short saved_rectangle;  /* 0x67C saved rect */
static u_short saved_font_clut;
static u_short saved_font_u;
static u_short saved_font_v;
static u_char saved_font_clut_slot;
static TextureNode *saved_font_node;
static u_long **sound_screen_images;
static u_long **voice_screen_images;
static u_long **controller_exit_button_images;
static u_long **title_exit_button_images;
static u_char menu_loop_done;
static SpriteNode **menu_sprites;
static u_long *controller_font_file;
static u_long *menu_backdrop_file;
static u_char title_backdrop_shown;
static u_char menu_screen_leaving;
static u_char menu_fading_in;
static u_char voice_layout_shown;
u_long primitive_ordering_table_pair[2][2048];	/* the ordering tables of the two pictures drawn in turn */
/* The front end's GPU primitives, one set for each picture buffer. */
static POLY_FT4 clut_quad[2][2];   /* [display buffer][2], textured quads built by background_primitives_build; menu_frame_commit links them into the OT */
static POLY_F4 fade_quad[2];         /* fade overlay quads */
static POLY_F4 white_quad[2];        /* see-through white and grey quads of the background screens */
static POLY_F4 grey_quad[2];
static DR_MODE fade_draw_mode[2];    /* draw mode ahead of the fade, per display buffer */

/* Plays the front end start-up and menu session: loads the menu assets, runs the intro movies and the menu screens, then frees the assets and
   plays the closing movies. */
void front_end_sequence(void)
{
    int movie_number;
    int result;

    debug_hook();
    menu_loop_done = 0;
    title_backdrop_shown = 0;
    ClearOTagR(primitive_ordering_table_pair[0], 2048);
    ClearOTagR(primitive_ordering_table_pair[1], 2048);
    front_end_audio_init();
    if (ending_select >= 2) {
        if (ending_select == 2) {
            debug_hook();
            movie_number = 4;
        } else {
            debug_hook();
            movie_number = 5;
        }
        movie_rectangle_set(320, 240);
        movie_window_set(0, 0, 0, 0);
        movie_open(&movie_table[movie_number], movie_paths[movie_number]);
        movie_hook(20, movie_hook_music_stop);
        cd_volume_fade_end();
        movie_play(&movie_table[movie_number]);
        debug_hook();
    }
    background_primitives_build(768, 256, 768, 498);
    setPolyF4(&fade_quad[0]);
    setRGB0(&fade_quad[0], 255, 255, 255);
    setXY4(&fade_quad[0], 0, 0, 512, 0, 0, 240, 512, 240);
    setSemiTrans(&fade_quad[0], 1);
    fade_quad[1] = fade_quad[0];
    controller_font_file = file_load(file_lookup("BFNTCTRL", "TIM"));
    full_screen_picture_show("WARNING2");
    menu_sprites = (SpriteNode **)heap_allocate_clear(156, 0, 1);
    sound_screen_images = (u_long **)heap_allocate_clear(48, 0, 1);
    voice_screen_images = (u_long **)heap_allocate_clear(52, 0, 1);
    controller_exit_button_images = (u_long **)heap_allocate_clear(8, 0, 1);
    title_exit_button_images = (u_long **)heap_allocate_clear(8, 0, 1);
    menu_text_init(400, 1);
    menu_picture_texture_init(&big_menu_font_glyphs, "BFNTLGSM", 0);
    menu_picture_texture_init(&menu_font, "BFNTSMSM", 0);
    big_menu_font_glyphs.slot = menu_slot_allocate(&big_menu_font_glyphs);
    menu_font.slot = menu_slot_allocate(&menu_font);
    menu_backdrop_file = file_load(file_lookup("BLST0466", "TIM"));
    menu_font_select(big_menu_font_glyphs.slot, 1, 4096, 1, 0, 1);
    sound_screen_picture = file_load(file_lookup("S_SCREEN", "TIM"));
    mailbox->save_loaded = 0;
    audio_mode_set(mailbox_audio_mode);
    current_voice_level = mailbox_voice_level;
    if (boot_once_flag == 0)
        memory_card_settings_scan();
    front_end_art_load();
    full_screen_picture_show("L_BLASTO");
    debug_hook();
    audio_stream_wait();
    full_screen_picture_show(0);
    if (boot_once_flag == 0) {
        movie_rectangle_set(320, 240);
        movie_window_set(0, 0, 0, 0);
        movie_open(&movie_table[0], movie_paths[0]);
        cd_volume_fade_end();
        movie_hook(105, movie_hook_music_start);
        movie_play(&movie_table[0]);
    }
    movie_hook_music_start(0);
    debug_hook();
    memory_card_art_load();
    debug_hook();
    menu_art_block = file_load(file_lookup("M_SCREEN", "TIM"));
    controller_screen_picture = file_load(file_lookup("C_SCREEN", "TIM"));
    voice_screen_picture = (u_char *)file_load(file_lookup("V_SCREEN", "TIM"));
    debug_hook();
    if (ending_select >= 2) {
        menu_screen_run(&splash_screen);
        ending_select = 1;
    }
    debug_hook();
    menu_screen_run(&title_screen);
    DrawSync(0);
    ClearOTagR(primitive_ordering_table_pair[0], 2048);
    ClearOTagR(primitive_ordering_table_pair[1], 2048);
    front_end_files_free();
    heap_free_if_set(menu_backdrop_file);
    menu_slot_free(big_menu_font_glyphs.slot);
    menu_picture_texture_release(&big_menu_font_glyphs);
    menu_slot_free(menu_font.slot);
    menu_picture_texture_release(&menu_font);
    menu_text_buffers_free();
    heap_free_if_set(title_exit_button_images);
    heap_free_if_set(controller_exit_button_images);
    heap_free_if_set(voice_screen_images);
    heap_free_if_set(sound_screen_images);
    heap_free_if_set(menu_sprites);
    heap_free_if_set(controller_font_file);
    if (attract_mode_flag == 0 && mailbox->save_loaded == 0 && mailbox_ending == 0) {
        movie_rectangle_set(320, 240);
        movie_window_set(0, 0, 0, 0);
        movie_open(&movie_table[1], movie_paths[1]);
        movie_hook(20, movie_hook_music_stop);
        cd_volume_fade_end();
        result = movie_play(&movie_table[1]);
    } else {
        result = 0;
    }
    movie_hook_music_stop(0);
    if (result != 0 && attract_mode_flag == 0 && mailbox->save_loaded == 0 && mailbox_ending == 0) {
        movie_rectangle_set(320, 240);
        movie_window_set(0, 0, 0, 0);
        movie_open(&movie_table[2], movie_paths[2]);
        cd_volume_fade_end();
        result = movie_play(&movie_table[2]);
        if (result != 0) {
            movie_rectangle_set(320, 240);
            movie_window_set(0, 0, 0, 0);
            movie_open(&movie_table[3], movie_paths[3]);
            cd_volume_fade_end();
            movie_play(&movie_table[3]);
        }
    }
    boot_once_flag = 1;
    debug_hook();
}

/* Waits, keeping the sound going, until `limit` frames have passed since frame `base`. */
void front_end_vsync_wait(int base, int limit)
{
	int elapsed;

	elapsed = VSync(-1) - base;
	audio_command_tick();
	while (elapsed < limit) {
		VSync(0);
		audio_command_tick();
		elapsed = VSync(-1) - base;
	}
}

/* Run one menu screen until it is left, first putting the background picture into both display buffers. */
void menu_screen_run(MenuScreen *screen)
{
    RECT rectangle;
    MenuScreen *current = screen;

    ClearOTagR(primitive_ordering_table_pair[0], 2048);
    ClearOTagR(primitive_ordering_table_pair[1], 2048);
    mailbox_ending = 0;
    if (current != &splash_screen) {
        setRECT(&rectangle, frame_display_settings_table[drawn_buffer].disp.x, frame_display_settings_table[drawn_buffer].disp.y, 512, 240);
        LoadImage(&rectangle, menu_backdrop_file + 5);
        frame_present(&primitive_ordering_table_pair[drawn_buffer][2048] - 1);
        setRECT(&rectangle, frame_display_settings_table[drawn_buffer].disp.x, frame_display_settings_table[drawn_buffer].disp.y, 512, 240);
        LoadImage(&rectangle, menu_backdrop_file + 5);
        frame_present(&primitive_ordering_table_pair[drawn_buffer][2048] - 1);
        setRECT(&rectangle, frame_display_settings_table[drawn_buffer].disp.x, frame_display_settings_table[drawn_buffer].disp.y, 512, 240);
        LoadImage(&rectangle, menu_backdrop_file + 5);
    }
    SetDispMask(1);
    ClearOTagR(primitive_ordering_table_pair[drawn_buffer], 2048);
    FrameOt = primitive_ordering_table_pair[drawn_buffer];
    input_pump_frame();
    while (menu_loop_done == 0) {
        current->update(&current);
        menu_frame_commit();
    }
}

/* Starts the front end's music and sound bank and takes the volumes and audio mode the previous program handed over. */
void front_end_audio_init(void)
{
	char *level_name = "SHELL";

	music_load(level_name);
	sound_level_init_by_name(level_name);
	audio_volume_set(0, (*(short *)&mailbox_group0_volume));
	audio_volume_set(1, (*(short *)&mailbox_group1_volume));
	audio_volume_set(2, (*(short *)&mailbox_group2_volume));
	audio_mode_set(mailbox_audio_mode);
	current_voice_level = mailbox_voice_level;
}

/* TIM file names, 0 at the end */
char *front_end_tim_names[] = {
	"S_OVERLY", "S_MONO", "S_ARROW", "S_BKNOB1", "S_BKNOB2", "S_BKNOB3", "S_BKNOB4", "S_BKNOB5", "M_NEEDLE", "S_NEEDLE", "S_DIAL", "S_GLASS", "V_OVERLY", "C_EXITOF", "C_EXITON", "V_VERBOS", "M_CARD1B", "M_CARD1C", "M_CARD2A", "M_CARD2B", "M_CARD2C", "M_MESS1", "M_MESS2", "M_OVERLY", "M_SWITCH", 0,
};

struct Cheat cheat_table[16] = {
	{ 'B', CHEAT_OTHER_BODY,
	  { PADLup, PADLdown, PADLup, PADLdown, PADLleft, PADLright, PADLup, PADLdown, PADLright, PADLleft } },
	{ 'O', CHEAT_MORE_GUNS,
	  { PADLup, PADLup, PADLdown, PADLdown, PADLright, PADLup, PADLright, PADLdown, PADLleft, PADLleft } },
	{ 'S', CHEAT_AIR,
	  { PADLdown, PADLdown, PADLdown, PADLleft, PADLright, PADLdown, PADLright, PADLup, PADLright, PADLright } },
	{ 'C', CHEAT_SMALL,
	  { PADLright, PADLright, PADLleft, PADLdown, PADLup } },
	{ 'R', CHEAT_BEST_HEALTH,
	  { PADLup, PADLright, PADLright, PADLleft, PADLdown } },
	{ 'U', CHEAT_THIRD_LASER,
	  { PADLright, PADLup, PADLdown, PADLleft, PADLdown, PADLleft, PADLright, PADLup, PADLdown, PADLright } },
	{ 'L', CHEAT_LASER_FULL,
	  { PADLleft, PADLleft, PADLright, PADLleft, PADLup, PADLleft, PADLdown, PADLdown, PADLleft, PADLleft } },
	{ 'E', CHEAT_WATER,
	  { PADLleft, PADLdown, PADLleft, PADLright, PADLdown, PADLright, PADLleft, PADLup, PADLup, PADLright } },
	{ 'S', CHEAT_PICTURE_STAYS,
	  { PADLleft, PADLdown, PADLleft, PADLright, PADLleft, PADLup, PADLdown, PADLdown, PADLdown, PADLleft, PADLleft } },
	{ '!', CHEAT_SEE_THROUGH,
	  { PADLup, PADLright, PADLright, PADLleft, PADLdown } },
	{ 0 },
	{ 0 },
	{ 0 },
	{ 0 },
	{ 0 },
	{ 0 },
};

/* the XA clips of the menu music, by track */
short menu_music_xa_clips[10] = { 38, 50, 261, 71, 57, 47, 42, 222, 103, 249 };
/* five spoken lines to hear the volume of the voices by */
short sample_voice_lines[5] = { 103, 262, 84, 48, 101 };

/* The alphabetically first string of a zero-terminated list of strings. */
int string_list_first(int *list)
{
	int *entry = list;
	int min;
	min = *entry;
	if (min != 0) {
		while (*entry) {
			if (min == 0 || strcmp((char *)min, (char *)*entry) > 0)
				min = *entry;
			entry++;
		}
	}
	debug_hook();
	return min;
}

/* Loads the front end's TIM files, which sit together in the data file, in one read, and notes where each starts. */
void front_end_tim_load(void)
{
    char path[128];
    char first[128];
    int index;
    int total;
    int base;
    u_char *data;

    sprintf(first, "LEVEL1\\TIM\\FRONTEND\\%s.TIM", (char *)string_list_first((int *)front_end_tim_names));
    debug_hook();
    total = 0;
    for (index = 0; front_end_tim_names[index] != 0; index++) {
        sprintf(path, "LEVEL1\\TIM\\FRONTEND\\%s.TIM", front_end_tim_names[index]);
        total += lfs_file_size(path) + 4;
    }
    total += 10240;
    base = lfs_dat_offset(first);
    debug_hook();
    data = file_load_span(first, total);
    total += 10240;
    title_picture = heap_allocate_array(total, 1);
    memory_copy(title_picture, data, total);
    file_load_span(0, 0);
    for (index = 0; front_end_tim_names[index] != 0; index++) {
        sprintf(path, "LEVEL1\\TIM\\FRONTEND\\%s.TIM", front_end_tim_names[index]);
        tim_pointer_table[index] = (u_long *)(title_picture + lfs_dat_offset(path) - base);
    }
    debug_hook();
}

/* Where the front-end TIM of this name sits in the loaded TIM block; 0 when there is none. */
u_long *front_end_tim_lookup(char *name)
{
	int index;

	for (index = 0; front_end_tim_names[index] != 0; index++) {
		if (strcmp(name, front_end_tim_names[index]) == 0)
			return tim_pointer_table[index];
	}
	debug_hook();
	return 0;
}

/* Loads the front end's pictures: the TIM block, the palette, the first screen and every menu screen's art. */
void front_end_art_load(void)
{
    TIM_IMAGE tim;
    char unused[100]; /* nothing uses it */
    u_short index;

    front_end_tim_load();
    tim_stream_set(sound_screen_picture);
    tim_stream_next(&tim);
    background_primitives_build(tim.prect->x, tim.prect->y, tim.crect->x, tim.crect->y);
    full_screen_picture_show("L_SCEA");
    for (index = 0; index < 12; index++) {
        sound_screen_images[index] = front_end_tim_lookup(options_screen_art[index].name);
        if (sound_screen_images[index] == 0)
            debug_hook();
    }
    for (index = 0; index < 13; index++) {
        voice_screen_images[index] = front_end_tim_lookup(voice_screen_art[index].name);
        if (voice_screen_images[index] == 0)
            debug_hook();
    }
    for (index = 0; index < 2; index++) {
        controller_exit_button_images[index] = front_end_tim_lookup(controller_exit_button[index].name);
        if (controller_exit_button_images[index] == 0)
            debug_hook();
    }
    for (index = 0; index < 2; index++) {
        title_exit_button_images[index] = front_end_tim_lookup(title_exit_button[index].name);
        if (title_exit_button_images[index] == 0)
            debug_hook();
    }
    full_screen_picture_show("L_SISA");
    loader_run_until_idle("frontend.c", 1750, "LoadFrontEndArt");
}

/* Builds the primitives of a 510 x 240 background held in video memory at (x, y) as two 8-bit halves, for both
   display buffers, and the two flat see-through quads that are drawn over it. */
void background_primitives_build(short x, short y, u_long clut_x, u_long clut_y)
{
    char unused[24];    /* nothing uses it */
    POLY_FT4 *quad;

    quad = clut_quad[0];
    setPolyFT4(quad);
    setRGB0(quad, 128, 128, 128);
    setXYWH(quad, 0, 0, 255, 240);
    setUVWH(quad, 0, 0, 255, 240);
    quad->tpage = getTPage(1, 0, x, y);
    quad->clut = getClut(clut_x, clut_y);
    quad++;
    setPolyFT4(quad);
    setRGB0(quad, 128, 128, 128);
    setXYWH(quad, 255, 0, 255, 240);
    setUVWH(quad, 0, 0, 255, 240);
    quad->tpage = getTPage(1, 0, x + 128, y);
    quad->clut = getClut(clut_x, clut_y);
    clut_quad[1][0] = clut_quad[0][0];
    clut_quad[1][1] = clut_quad[0][1];
    setPolyF4(&white_quad[0]);
    setRGB0(&white_quad[0], 255, 255, 255);
    setSemiTrans(&white_quad[0], 1);
    white_quad[1] = white_quad[0];
    setPolyF4(&grey_quad[0]);
    setRGB0(&grey_quad[0], 128, 128, 128);
    SetSemiTrans(&grey_quad[0], 1);
    grey_quad[1] = grey_quad[0];
}

/* Frees the front end's loaded files and its TIM block. */
void front_end_files_free(void)
{
	if (voice_screen_picture)
		heap_free_if_set(voice_screen_picture);
	if (controller_screen_picture)
		heap_free_if_set(controller_screen_picture);
	if (menu_art_block)
		heap_free_if_set(menu_art_block);
	if (sound_screen_picture)
		heap_free_if_set(sound_screen_picture);
	heap_free_if_set(title_picture);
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

/* Step every cheat's d-pad sequence on a new press, toggling a cheat when its sequence is complete, and show the
   letters of the cheats that are on. */
void cheat_codes_step(void)
{
    char letters[16] = "---------------";
    char text[80];
    int index;
    int count;
    u_long pressed;

    for (index = 0, count = 0; index < 16; index++) {
        if (cheat_table[index].flag == 0)
            break;
        if (mailbox->cheats & cheat_table[index].flag) {
            letters[index] = cheat_table[index].letter;
            count++;
        }
    }
    letters[index] = 0;
    if (count != 0) {
        sprintf(text, "CHEAT: %s\n", letters);
        menu_font_select(big_menu_font_glyphs.slot, 1, 3072, 0, 0, 1);
        text_draw_centred(256, 150, text, 0);
        menu_font_select(big_menu_font_glyphs.slot, 1, 4096, 1, 0, 1);
    }
    pressed = both_pads[0].buttons & ~last_joypad_buttons[0].buttons & (PADLup | PADLright | PADLdown | PADLleft);
    if (pressed != 0) {
        for (index = 0; index < 16; index++) {
            if (cheat_table[index].flag == 0)
                break;
            if (pressed & ~cheat_table[index].sequence[cheat_table[index].progress])
                cheat_table[index].progress = 0;
            else
                cheat_table[index].progress++;
            if (cheat_table[index].sequence[cheat_table[index].progress] == 0) {
                mailbox->cheats ^= cheat_table[index].flag;
                debug_hook();
                for (count = 0; count < 16; count++)
                    cheat_table[count].progress = 0;
                xa_voice_play(index);
                break;
            }
        }
    }
}

u_char title_menu_page;
signed char title_menu_row;
u_char  sound_screen_first_frame;

/* the title menus' state (title_screen_menus) */
u_char title_menu_state = 1;
u_char title_screen_first_frame = 1;
u_char title_menu_page = 0;
signed char title_menu_row = 0;
u_char front_end_unused_flag1 = 0;

/* The title screen's menus, drawn and driven one frame at a time: START / OPTIONS, the options menu (LOAD, SOUND,
 * CONTROLLER, CREDITS) and the START GAME / VIEW BABES menu; after the fade *cursor receives the node the screen leaves
 * through. */
void title_screen_menus(MenuScreen **cursor)
{
	MenuScreen *node = *cursor;
	u_char just_loaded = 0;
	short index;	/* picture, then sprite number */
	short value;	/* sprite part of a picture, then the highlight's wobble offset */
	short slot, count;
	short height, x, y;
	u_char row_count = 2;
	u_long up_button = 0;
	u_long down_button = 0;
	SpriteNode *sprite;
	struct SpriteLayout *entry;
	unsigned char *start_label = "START";
	unsigned char *options_label = "OPTIONS";
	unsigned char *load_label = "LOAD";
	unsigned char *sound_label = "SOUND";
	unsigned char *credits_label = "CREDITS";
	unsigned char *controller_label = "CONTROLLER";
	unsigned char *start_game_label = "START GAME";
	unsigned char *view_babes_label = "VIEW BABES";

	if (title_screen_first_frame) {
		slot = 37;
		for (index = 0; index < 2; index++) {
			tim_to_vram(title_exit_button[index].name, title_exit_button_images[index]);
			sprite = sprite_node_new(title_exit_button[index].name);
			count = title_exit_button[index].count;
			for (value = 0; value < count; value++) {
				menu_sprites[slot] = sprite;
				entry = &title_exit_button_sprites[title_exit_sprite_count];
				sprite->x = entry->x;
				sprite->y = entry->y;
				sprite->width = entry->width;
				sprite->height = entry->height;
				sprite->depth = entry->depth;
				sprite->flags = NODE_HIDDEN;
				if (count != 1) {
					sprite->u_start = entry->u_start;
					sprite->v_start = entry->v_start;
					sprite->u_end = entry->u_end;
					sprite->v_end = entry->v_end;
					if (value + 1 < count)
						sprite = sprite_node_new(title_exit_button[index].name);
				}
				title_exit_sprite_count++;
				slot++;
			}
		}
		title_screen_first_frame = 0;
		title_menu_state = 1;
		just_loaded = 1;
	}
	if (title_menu_state) {
		title_backdrop_shown = 1;
		menu_font_select(-1, -1, 4096, 1, -1, -1);
		title_idle_frames = 0;
		title_pulse_phase = 0;
		if (just_loaded == 0)
			menu_fading_in = 1;
		else
			title_menu_state = 0;
		if (title_menu_page == 1) {
			menu_sprites[38]->flags |= NODE_HIDDEN;
			menu_sprites[37]->flags &= ~NODE_HIDDEN;
		}
	}
	if (title_idle_frames++ > 2100) {
		menu_loop_done = 1;
		title_screen_first_frame = 1;
		attract_mode_flag = 1;
	}
	if (both_pads[0].buttons != 0)
		title_idle_frames = 0;
	switch (title_menu_page) {
	case 0:
		row_count = 2;
		break;
	case 1:
		row_count = 5;
		break;
	case 2:
		row_count = 2;
		break;
	}
	if (title_pulse_phase > 7)
		value = 12 - title_pulse_phase;
	else
		value = title_pulse_phase - 4;
	height = font_line_height(big_menu_font_glyphs.slot);
	switch (title_menu_page) {
	case 0:
		up_button = PADLup;
		down_button = PADLdown;
		switch (title_menu_row) {
		case 0:
			menu_font_select(-1, -1, -1, 0, -1, -1);
			y = 220 - height;
			x = 256 - (text_width(start_label) >> 1);
			text_draw(x, y, "%j%s", value, start_label);
			menu_font_select(-1, -1, -1, 1, -1, -1);
			x = 256 - (text_width(options_label) >> 1);
			text_draw(x, 20, "%s", options_label);
			menu_font_select(-1, -1, 4096, 1, -1, -1);
			break;
		case 1:
			y = 220 - height;
			x = 256 - (text_width(start_label) >> 1);
			text_draw(x, y, "%s", start_label);
			menu_font_select(-1, -1, -1, 0, -1, -1);
			x = 256 - (text_width(options_label) >> 1);
			text_draw(x, 20, "%j%s", value, options_label);
			menu_font_select(-1, -1, 4096, 1, -1, -1);
			break;
		}
		break;
	case 1:
		up_button = PADLright;
		down_button = PADLleft;
		switch (title_menu_row) {
		case 0:
			menu_sprites[38]->flags |= NODE_HIDDEN;
			menu_sprites[37]->flags &= ~NODE_HIDDEN;
			menu_font_select(-1, -1, -1, 0, -1, -1);
			y = 120 - (height >> 1);
			text_draw(512 - text_width(load_label), y, "%j%s", value, load_label);
			menu_font_select(-1, -1, -1, 1, -1, -1);
			y = 220 - height;
			x = 256 - (text_width(credits_label) >> 1);
			text_draw(x, y, "%s", credits_label);
			y = 120 - (height >> 1);
			text_draw(0, y, "%s", sound_label);
			x = 256 - (text_width(controller_label) >> 1);
			text_draw(x, 20, "%s", controller_label);
			break;
		case 2:
			y = 120 - (height >> 1);
			text_draw(512 - text_width(load_label), y, "%s", load_label);
			y = 220 - height;
			x = 256 - (text_width(credits_label) >> 1);
			text_draw(x, y, "%s", credits_label);
			menu_font_select(-1, -1, -1, 0, -1, -1);
			y = 120 - (height >> 1);
			text_draw(0, y, "%j%s", value, sound_label);
			menu_font_select(-1, -1, -1, 1, -1, -1);
			x = 256 - (text_width(controller_label) >> 1);
			text_draw(x, 20, "%s", controller_label);
			break;
		case 1:
			y = 120 - (height >> 1);
			text_draw(512 - text_width(load_label), y, "%s", load_label);
			y = 220 - height;
			x = 256 - (text_width(credits_label) >> 1);
			text_draw(x, y, "%s", credits_label);
			y = 120 - (height >> 1);
			text_draw(0, y, "%s", sound_label);
			menu_font_select(-1, -1, -1, 0, -1, -1);
			x = 256 - (text_width(controller_label) >> 1);
			text_draw(x, 20, "%j%s", value, controller_label);
			menu_font_select(-1, -1, -1, 1, -1, -1);
			break;
		case 3:
			menu_sprites[38]->flags |= NODE_HIDDEN;
			menu_sprites[37]->flags &= ~NODE_HIDDEN;
			y = 120 - (height >> 1);
			text_draw(512 - text_width(load_label), y, "%s", load_label);
			menu_font_select(-1, -1, -1, 0, -1, -1);
			y = 220 - height;
			x = 256 - (text_width(credits_label) >> 1);
			text_draw(x, y, "%j%s", value, credits_label);
			menu_font_select(-1, -1, -1, 1, -1, -1);
			y = 120 - (height >> 1);
			text_draw(0, y, "%s", sound_label);
			x = 256 - (text_width(controller_label) >> 1);
			text_draw(x, 20, "%s", controller_label);
			break;
		case 4:
			sprite = menu_sprites[37];
			sprite->flags |= NODE_HIDDEN;
			sprite = menu_sprites[38];
			sprite->flags &= ~NODE_HIDDEN;
			y = 120 - (height >> 1);
			text_draw(512 - text_width(load_label), y, "%s", load_label);
			y = 220 - height;
			x = 256 - (text_width(credits_label) >> 1);
			text_draw(x, y, "%s", credits_label);
			y = 120 - (height >> 1);
			text_draw(0, y, "%s", sound_label);
			x = 256 - (text_width(controller_label) >> 1);
			text_draw(x, 20, "%s", controller_label);
			break;
		}
		break;
	case 2:
		up_button = PADLup;
		down_button = PADLdown;
		switch (title_menu_row) {
		case 0:
			y = 220 - height;
			x = 256 - (text_width(start_game_label) >> 1);
			menu_font_select(-1, -1, -1, 0, -1, -1);
			text_draw(x, y, "%j%s", value, start_game_label);
			menu_font_select(-1, -1, -1, 1, -1, -1);
			x = 256 - (text_width(view_babes_label) >> 1);
			text_draw(x, 20, "%s", view_babes_label);
			break;
		case 1:
			y = 220 - height;
			x = 256 - (text_width(start_game_label) >> 1);
			text_draw(x, y, "%s", start_game_label);
			menu_font_select(-1, -1, -1, 0, -1, -1);
			x = 256 - (text_width(view_babes_label) >> 1);
			text_draw(x, 20, "%j%s", value, view_babes_label);
			menu_font_select(-1, -1, -1, 1, -1, -1);
			break;
		}
		break;
	}
	title_pulse_phase = (title_pulse_phase + 1) & 15;
	if (menu_screen_leaving) {
		if (fade_overlay_step(7) == 0)
			return;
		*cursor = title_next_screen;
		menu_sprites[38]->flags |= NODE_HIDDEN;
		menu_sprites[37]->flags |= NODE_HIDDEN;
		title_menu_state = 1;
		menu_screen_leaving = 0;
		return;
	}
	if (menu_fading_in) {
		if (fade_overlay_step(-7) == 0)
			return;
		menu_fading_in = 0;
		title_menu_state = 0;
		return;
	}
	if (pad_just_pressed(0, up_button)) {
		if (++title_menu_row > row_count - 1)
			title_menu_row = 0;
		title_pulse_phase = 0;
		sound_play(level_common_bank(), 0, -2, -2);
	} else if (pad_just_pressed(0, down_button)) {
		if (--title_menu_row < 0)
			title_menu_row = row_count - 1;
		title_pulse_phase = 0;
		sound_play(level_common_bank(), 0, -2, -2);
	} else if (pad_just_pressed(0, PADRdown)
		   || (pad_just_pressed(0, PADstart) && title_menu_page == 0 && title_menu_row == 0)) {
		switch (title_menu_page) {
		case 0:
			switch (title_menu_row) {
			case 0:
				sound_play(level_common_bank(), 1, -2, -2);
				if (mailbox->last_level == 0) {
					for (index = 0; index < title_exit_sprite_count; index++)
						sprite_node_free_value(menu_sprites[37 + index]);
					sprite_list_draw();
					for (index = 0; index < 2; index++)
						texture_node_release(texture_node_lookup(title_exit_button[index].name));
					menu_loop_done = 1;
					title_screen_first_frame = 1;
					title_menu_page = 0;
				} else
					title_menu_page = 2;
				break;
			case 1:
				sound_play(level_common_bank(), 1, -2, -2);
				title_menu_page = 1;
				menu_sprites[38]->flags |= NODE_HIDDEN;
				title_menu_row = 3;
				menu_sprites[37]->flags &= ~NODE_HIDDEN;
				break;
			}
			return;
		case 1:
			switch (title_menu_row) {
			case 0:
				title_next_screen = node->links[0].next;
				sound_play(level_common_bank(), 0, -2, -2);
				menu_screen_leaving = 1;
				setRGB0(&fade_quad[0], 0, 0, 0);	/* both calls colour fade_quad[0] */
				setRGB0(&fade_quad[0], 0, 0, 0);
				return;
			case 2:
				title_next_screen = node->links[1].next;
				sound_play(level_common_bank(), 0, -2, -2);
				voice_layout_shown = 0;
				menu_screen_leaving = 1;
				setRGB0(&fade_quad[0], 0, 0, 0);
				setRGB0(&fade_quad[0], 0, 0, 0);
				return;
			case 1:
				title_next_screen = node->links[4].next;
				sound_play(level_common_bank(), 0, -2, -2);
				menu_screen_leaving = 1;
				setRGB0(&fade_quad[0], 0, 0, 0);
				setRGB0(&fade_quad[0], 0, 0, 0);
				return;
			case 3:
				title_next_screen = node->links[3].next;
				sound_play(level_common_bank(), 0, -2, -2);
				menu_screen_leaving = 1;
				setRGB0(&fade_quad[0], 0, 0, 0);
				setRGB0(&fade_quad[0], 0, 0, 0);
				return;
			case 4:
				title_menu_page = 0;
				title_menu_row = 0;
				sound_play(level_common_bank(), 0, -2, -2);
				menu_sprites[38]->flags |= NODE_HIDDEN;
				menu_sprites[37]->flags |= NODE_HIDDEN;
				return;
			}
			return;
		case 2:
			switch (title_menu_row) {
			case 0:
				mailbox_ending = 0;
				sound_play(level_common_bank(), 0, -2, -2);
				break;
			case 1:
				mailbox_ending = 1;
				sound_play(level_common_bank(), 0, -2, -2);
				break;
			}
			for (index = 0; index < title_exit_sprite_count; index++)
				sprite_node_free_value(menu_sprites[37 + index]);
			sprite_list_draw();
			for (index = 0; index < 2; index++)
				texture_node_release(texture_node_lookup(title_exit_button[index].name));
			title_screen_first_frame = 1;
			title_menu_page = 0;
			menu_loop_done = 1;
			return;
		}
		return;
	} else if (pad_just_pressed(0, PADRup) && (title_menu_page == 1 || title_menu_page == 2)) {
		title_menu_page = 0;
		title_menu_row = 0;
		sound_play(level_common_bank(), 0, -2, -2);
		menu_sprites[38]->flags |= NODE_HIDDEN;
		menu_sprites[37]->flags |= NODE_HIDDEN;
	}
	if (ending_select != 0)
		cheat_codes_step();
}

u_char sound_screen_first_frame = 1;
u_char controller_screen_first_frame = 1;	/* the controller screen's first-frame flag */

/* The sound options screen (two layouts, picked by voice_layout_shown), one frame: on entry it loads the art and builds the
 * sprites; then it shows the highlighted row and the two volume bars, fades in or out, and handles the pad. */
void sound_options_screen(MenuScreen **cursor)
{
    MenuScreen *node = *cursor;
    TIM_IMAGE tim;
    struct ScreenArt *overlays;
    u_long **images;
    int count;
    u_short overlay, piece;
    SpriteNode *sprite;
    struct SpriteLayout *entry;
    u_char step;
    short pieces;
    u_char bar;

    if (sound_screen_first_frame) {
        if (voice_layout_shown == 0) {
            upper_slider_level = mailbox->group1_volume;
            lower_slider_level = mailbox->group0_volume;
        } else {
            upper_slider_level = mailbox->group2_volume;
            lower_slider_level = (mailbox->voice_level << 7) / 10;
        }
        if (upper_slider_level == 127)
            upper_slider_level = 128;
        if (lower_slider_level == 127)
            lower_slider_level = 128;
        menu_font_select(-1, -1, 2048, 0, -1, -1);
        tim_stream_set(voice_layout_shown == 0 ? sound_screen_picture : voice_screen_picture);
        tim_stream_next(&tim);
        LoadClut(tim.caddr, tim.crect->x, tim.crect->y);
        DrawSync(0);
        LoadImage(tim.prect, tim.paddr);
        DrawSync(0);
        upper_slider_selected = 0;
        lower_slider_selected = 1;
        audio_mode_button_selected = 0;
        exit_button_selected = 0;
        other_layout_button_selected = 0;
        knob_highlight_active = 0;
        knob_highlight_shown = -1;
        knob_highlight_wanted = -1;
        sound_screen_sprite_count = 0;
        lower_slider_step_shown = -1;
        upper_slider_step_shown = -1;
        sound_screen_first_frame = 0;
        title_backdrop_shown = 0;
        menu_fading_in = 1;
        if (voice_layout_shown == 0) {
            count = 12;
            overlays = options_screen_art;
            images = sound_screen_images;
        } else {
            count = 13;
            overlays = voice_screen_art;
            images = voice_screen_images;
        }
        for (overlay = 0; overlay < count; overlay++) {
            tim_to_vram(overlays[overlay].name, images[overlay]);
            sprite = sprite_node_new(overlays[overlay].name);
            pieces = overlays[overlay].count;
            for (piece = 0; piece < pieces; piece++) {
                menu_sprites[sound_screen_sprite_count] = sprite;
                entry = &title_screen_sprites[sound_screen_sprite_count];
                if (sound_screen_sprite_count < 11)
                    sprite->flags |= NODE_HIDDEN;
                else if (sound_screen_sprite_count == 11 || sound_screen_sprite_count == 12)
                    sprite->flags |= NODE_HIDDEN;
                else if (sound_screen_sprite_count >= 29 && sound_screen_sprite_count <= 32)
                    sprite->flags |= NODE_HALF;
                else if (sound_screen_sprite_count == 23 || sound_screen_sprite_count == 24) {
                    sprite->half_width = 8;
                    sprite->half_height = 56;
                    sprite->flags |= NODE_TURNED;
                }
                sprite->x = entry->x;
                sprite->y = entry->y;
                sprite->width = entry->width;
                sprite->height = entry->height;
                sprite->depth = entry->depth;
                if (voice_layout_shown == 1 && overlay == 0 && piece == 0) {
                    sprite->x = 88;
                    sprite->y = 90;
                    sprite->width = 128;
                }
                if (entry->animated) {
                    sprite->flags |= NODE_HIDDEN | NODE_UNUSED;
                    sprite->rows = entry->u_start;
                    sprite->columns = entry->v_start;
                    sprite->frame = 0;
                    sprite->unused_minus_one = -1;
                    if (pieces != 1 && piece + 1 < pieces)
                        sprite = sprite_node_new(overlays[overlay].name);
                } else if (pieces != 1) {
                    sprite->u_start = entry->u_start;
                    sprite->v_start = entry->v_start;
                    sprite->u_end = entry->u_end;
                    sprite->v_end = entry->v_end;
                    if (voice_layout_shown == 1 && overlay == 0 && piece == 0)
                        sprite->u_end = 128;
                    if (piece + 1 < pieces)
                        sprite = sprite_node_new(overlays[overlay].name);
                }
                sound_screen_sprite_count++;
            }
        }
    }
    knob_highlight_frames--;
    if (upper_slider_selected) {
        menu_sprites[0]->flags &= ~NODE_HIDDEN;
        if (voice_layout_shown == 0) {
            menu_sprites[8]->flags |= NODE_HIDDEN;
            menu_sprites[7]->flags |= NODE_HIDDEN;
            menu_sprites[1]->flags |= NODE_HIDDEN;
            menu_sprites[10]->flags |= NODE_HIDDEN;
        } else {
            menu_sprites[33]->flags |= NODE_HIDDEN;
            menu_sprites[34]->flags |= NODE_HIDDEN;
            menu_sprites[6]->flags |= NODE_HIDDEN;
        }
        menu_sprites[11]->flags |= NODE_HIDDEN;
        menu_sprites[12]->flags &= ~NODE_HIDDEN;
    } else if (lower_slider_selected) {
        menu_sprites[0]->flags |= NODE_HIDDEN;
        if (voice_layout_shown == 0) {
            menu_sprites[1]->flags &= ~NODE_HIDDEN;
            menu_sprites[10]->flags |= NODE_HIDDEN;
            menu_sprites[8]->flags |= NODE_HIDDEN;
            menu_sprites[7]->flags |= NODE_HIDDEN;
        } else {
            menu_sprites[33]->flags &= ~NODE_HIDDEN;
            menu_sprites[34]->flags &= ~NODE_HIDDEN;
            menu_sprites[6]->flags |= NODE_HIDDEN;
        }
        menu_sprites[11]->flags |= NODE_HIDDEN;
        menu_sprites[12]->flags &= ~NODE_HIDDEN;
    } else if (exit_button_selected) {
        menu_sprites[0]->flags |= NODE_HIDDEN;
        if (voice_layout_shown == 0) {
            menu_sprites[1]->flags |= NODE_HIDDEN;
            menu_sprites[10]->flags &= ~NODE_HIDDEN;
            menu_sprites[8]->flags |= NODE_HIDDEN;
            menu_sprites[7]->flags |= NODE_HIDDEN;
        } else {
            menu_sprites[33]->flags |= NODE_HIDDEN;
            menu_sprites[34]->flags |= NODE_HIDDEN;
            menu_sprites[6]->flags &= ~NODE_HIDDEN;
        }
        menu_sprites[1]->flags |= NODE_HIDDEN;
        menu_sprites[11]->flags |= NODE_HIDDEN;
        menu_sprites[12]->flags &= ~NODE_HIDDEN;
    } else if (audio_mode_button_selected) {
        menu_sprites[0]->flags |= NODE_HIDDEN;
        if (voice_layout_shown == 0) {
            menu_sprites[1]->flags |= NODE_HIDDEN;
            menu_sprites[10]->flags |= NODE_HIDDEN;
            menu_sprites[1]->flags |= NODE_HIDDEN;
            menu_sprites[11]->flags |= NODE_HIDDEN;
            menu_sprites[12]->flags &= ~NODE_HIDDEN;
            if (mailbox->audio_mode) {
                menu_sprites[7]->flags &= ~NODE_HIDDEN;
                menu_sprites[8]->flags |= NODE_HIDDEN;
            } else {
                menu_sprites[8]->flags &= ~NODE_HIDDEN;
                menu_sprites[7]->flags |= NODE_HIDDEN;
            }
        }
    } else if (other_layout_button_selected) {
        menu_sprites[0]->flags |= NODE_HIDDEN;
        if (voice_layout_shown == 0) {
            menu_sprites[1]->flags |= NODE_HIDDEN;
            menu_sprites[10]->flags |= NODE_HIDDEN;
            menu_sprites[8]->flags |= NODE_HIDDEN;
            menu_sprites[7]->flags |= NODE_HIDDEN;
        } else {
            menu_sprites[33]->flags |= NODE_HIDDEN;
            menu_sprites[34]->flags |= NODE_HIDDEN;
            menu_sprites[6]->flags |= NODE_HIDDEN;
        }
        menu_sprites[12]->flags |= NODE_HIDDEN;
        menu_sprites[11]->flags &= ~NODE_HIDDEN;
    }
    if (voice_layout_shown == 0) {
        if (mailbox->audio_mode)
            menu_sprites[9]->flags |= NODE_HIDDEN;
        else
            menu_sprites[9]->flags &= ~NODE_HIDDEN;
    }
    step = upper_slider_level / 8;
    if (upper_slider_step_shown != step) {
        if (upper_slider_step_shown != -1) {
            bar = (upper_slider_step_shown >> 2) * 2;
            menu_sprites[bar + 13]->flags |= NODE_HIDDEN;
        }
        upper_slider_step_shown = step;
        bar = (step >> 2) * 2;
        sprite = menu_sprites[bar + 13];
        sprite->frame = step % 4;
        sprite->flags &= ~NODE_HIDDEN;
        menu_sprites[23]->angle = step * 128 - 1024;
    }
    step = lower_slider_level / 8;
    if (lower_slider_step_shown != step) {
        if (lower_slider_step_shown != -1) {
            bar = (lower_slider_step_shown >> 2) * 2 + 1;
            menu_sprites[bar + 13]->flags |= NODE_HIDDEN;
        }
        lower_slider_step_shown = step;
        bar = (step >> 2) * 2 + 1;
        sprite = menu_sprites[bar + 13];
        sprite->frame = step % 4;
        sprite->flags &= ~NODE_HIDDEN;
        menu_sprites[24]->angle = step * 128 - 1024;
    }
    if (menu_fading_in) {
        if (fade_overlay_step(-7))
            menu_fading_in = 0;
        mark_variable_set(7, 1);
        return;
    }
    if (menu_screen_leaving) {
        mark_variable_set(7, 0);
        if (!fade_overlay_step(7))
            return;
        if (other_layout_button_selected)
            *cursor = node->links[0].next;
        else
            *cursor = node->links[2].next;
        sound_screen_first_frame = 1;
        menu_screen_leaving = 0;
        for (overlay = 0; overlay < sound_screen_sprite_count; overlay++)
            sprite_node_free_value(menu_sprites[overlay]);
        sprite_list_draw();
        if (upper_slider_level == 128)
            upper_slider_level = 127;
        if (lower_slider_level == 128)
            lower_slider_level = 127;
        if (voice_layout_shown == 0) {
            count = 12;
            overlays = options_screen_art;
            mailbox->group1_volume = upper_slider_level;
            mailbox->group0_volume = lower_slider_level;
        } else {
            count = 13;
            overlays = voice_screen_art;
            mailbox->group2_volume = upper_slider_level;
            mailbox->voice_level = lower_slider_level * 10 / 128;
        }
        for (overlay = 0; overlay < count; overlay++)
            texture_node_release(texture_node_lookup(overlays[overlay].name));
        if (other_layout_button_selected) {
            if (voice_layout_shown == 0)
                voice_layout_shown = 1;
            else
                voice_layout_shown = 0;
        }
        return;
    }
    if (knob_highlight_active) {
        if (knob_highlight_frames < 0) {
            menu_sprites[knob_highlight_shown]->flags |= NODE_HIDDEN;
            knob_highlight_active = 0;
            knob_highlight_shown = -1;
            knob_highlight_wanted = -1;
        } else if (knob_highlight_shown != knob_highlight_wanted) {
            if (knob_highlight_shown != -1)
                menu_sprites[knob_highlight_shown]->flags |= NODE_HIDDEN;
            knob_highlight_shown = knob_highlight_wanted;
            menu_sprites[knob_highlight_shown]->flags &= ~NODE_HIDDEN;
        }
    }
    if (pad_just_pressed(0, PADLup)) {
        if (lower_slider_selected) {
            lower_slider_selected = 0;
            other_layout_button_selected = 1;
        } else if (other_layout_button_selected) {
            other_layout_button_selected = 0;
            upper_slider_selected = 1;
        } else if (upper_slider_selected) {
            if (voice_layout_shown == 0)
                audio_mode_button_selected = 1;
            else
                exit_button_selected = 1;
            upper_slider_selected = 0;
        } else if (exit_button_selected) {
            lower_slider_selected = 1;
            exit_button_selected = 0;
        } else if (audio_mode_button_selected) {
            exit_button_selected = 1;
            audio_mode_button_selected = 0;
        }
        sound_play(level_common_bank(), 0, -2, -2);
    } else if (pad_just_pressed(0, PADLdown)) {
        if (lower_slider_selected) {
            lower_slider_selected = 0;
            exit_button_selected = 1;
        } else if (other_layout_button_selected) {
            other_layout_button_selected = 0;
            lower_slider_selected = 1;
        } else if (upper_slider_selected) {
            other_layout_button_selected = 1;
            upper_slider_selected = 0;
        } else if (exit_button_selected) {
            if (voice_layout_shown == 0)
                audio_mode_button_selected = 1;
            else
                upper_slider_selected = 1;
            exit_button_selected = 0;
        } else if (audio_mode_button_selected) {
            upper_slider_selected = 1;
            audio_mode_button_selected = 0;
        }
        sound_play(level_common_bank(), 0, -2, -2);
    } else if (both_pads[0].buttons & PADLright) {
        if (upper_slider_selected) {
            if (upper_slider_level != 128)
                knob_highlight_wanted = 3;
            upper_slider_level += 8;
            if (upper_slider_level > 128)
                upper_slider_level = 128;
            else {
                sound_play(level_common_bank(), 0, -2, -2);
                if (voice_layout_shown == 0)
                    audio_volume_set(1, upper_slider_level);
                else {
                    audio_volume_set(2, upper_slider_level);
                    sample_voice_play();
                }
            }
        } else if (lower_slider_selected) {
            if (lower_slider_level != 128)
                knob_highlight_wanted = 5;
            lower_slider_level += 8;
            if (lower_slider_level > 128)
                lower_slider_level = 128;
            else {
                if (voice_layout_shown == 0) {
                    audio_volume_set(0, lower_slider_level);
                    blip_random_play();
                }
                sound_play(level_common_bank(), 0, -2, -2);
            }
        }
    } else if (both_pads[0].buttons & PADLleft) {
        if (upper_slider_selected) {
            if (upper_slider_level)
                knob_highlight_wanted = 2;
            upper_slider_level -= 8;
            if (upper_slider_level < 0)
                upper_slider_level = 0;
            else {
                sound_play(level_common_bank(), 0, -2, -2);
                if (voice_layout_shown == 0)
                    audio_volume_set(1, upper_slider_level);
                else {
                    audio_volume_set(2, upper_slider_level);
                    sample_voice_play();
                }
            }
        } else if (lower_slider_selected) {
            if (lower_slider_level)
                knob_highlight_wanted = 4;
            lower_slider_level -= 8;
            if (lower_slider_level < 0)
                lower_slider_level = 0;
            else {
                if (voice_layout_shown == 0) {
                    audio_volume_set(0, lower_slider_level);
                    blip_random_play();
                }
                sound_play(level_common_bank(), 0, -2, -2);
            }
        }
    } else if (pad_just_pressed(0, PADRdown) && (lower_slider_selected || upper_slider_selected)) {
        if (lower_slider_selected && voice_layout_shown == 0)
            blip_random_play();
        else if (upper_slider_selected && voice_layout_shown)
            sample_voice_play();
    } else if ((pad_just_pressed(0, PADRdown) && exit_button_selected) || pad_just_pressed(0, PADstart) || pad_just_pressed(0, PADRup)) {
        menu_screen_leaving = 1;
        sound_play(level_common_bank(), 0, -2, -2);
    } else if (pad_just_pressed(0, PADRdown) && other_layout_button_selected) {
        menu_screen_leaving = 1;
        sound_play(level_common_bank(), 0, -2, -2);
    } else if (pad_just_pressed(0, PADRdown) && audio_mode_button_selected) {
        mailbox->audio_mode ^= 1;
        sound_play(level_common_bank(), 0, -2, -2);
    }
    if (knob_highlight_wanted != knob_highlight_shown) {
        knob_highlight_frames = 5;
        knob_highlight_active = 1;
    }
}

/* The controller set-up screen: the main menu (key set-up, analog flip, calibration)
 * and the key-binding list; up/down move, left/right change a binding, X confirms. */
void controller_setup_screen(MenuScreen **cursor)
{
	MenuScreen *node;
	TIM_IMAGE tim;
	short index;	/* picture, then text row, then sprite or key number */
	short item;	/* sprite part of a picture, then the text number of a row label */
	short slot, count, width, x, y;
	short height;
	SpriteNode *sprite;
	struct SpriteLayout *entry;
	RECT box;
	POLY_FT4 *fade;
	POLY_G4 *veil;

	node = *cursor;
	if (controller_screen_first_frame != 0) {
		menu_font_select(menu_font.slot, 1, 3584, 1, 1, 3);
		saved_rectangle = menu_font.tpage;
		saved_font_clut = menu_font.clut;
		saved_font_u = menu_font.u;
		saved_font_v = menu_font.v;
		saved_font_clut_slot = menu_font.clut_slot;
		slot = 35;
		/* slot is 35 here, so neither test is ever true */
		if (slot == 36)
			count = 1;
		else if (slot == 37)
			count = 2;
		saved_font_node = menu_font.node;
		tim_stream_set(controller_screen_picture);
		tim_stream_next(&tim);
		LoadClut(tim.caddr, tim.crect->x, tim.crect->y);
		DrawSync(0);
		LoadImage(tim.prect, tim.paddr);
		DrawSync(0);
		menu_fading_in = 1;
		controller_screen_first_frame = 0;
		title_backdrop_shown = 0;
		key_row_cursor = 7;
		binding_edit_mode = 0;
		main_menu_cursor = 0;
		sprite_build_count = 0;
		binding_value = mailbox_table_7;
		for (index = 0; index < 2; index++) {
			tim_to_vram(controller_exit_button[index].name, controller_exit_button_images[index]);
			sprite = sprite_node_new(controller_exit_button[index].name);
			count = controller_exit_button[index].count;
			for (item = 0; item < count; item++) {
				entry = &controller_exit_button_sprites[sprite_build_count];
				menu_sprites[slot] = sprite;
				sprite->x = entry->x;
				sprite->y = entry->y;
				sprite->width = entry->width;
				sprite->height = entry->height;
				sprite->depth = entry->depth;
				sprite->flags = 0;
				if (slot == 36)
					sprite->flags = NODE_HIDDEN;
				if (count != 1) {
					sprite->u_start = entry->u_start;
					sprite->v_start = entry->v_start;
					sprite->u_end = entry->u_end;
					sprite->v_end = entry->v_end;
					if (item + 1 < count)
						sprite = sprite_node_new(controller_exit_button[index].name);
				}
				sprite_build_count++;
				slot++;
			}
		}
	}
	menu_font_select(menu_font.slot, 1, 3584, 1, 1, 3);
	height = font_line_height(menu_font.slot);
	if (binding_edit_mode == 0) {
		width = text_width(controller_screen_texts[main_menu_cursor + 12]);
		box.x = controller_row_positions[main_menu_cursor + 10].x - width / 2;
		box.y = controller_row_positions[main_menu_cursor + 10].y - height;
		box.w = width;
		box.h = height;
	} else {
		width = text_width(controller_screen_texts[binding_value]);
		box.x = controller_row_positions[key_row_cursor].x - width / 2;
		box.y = controller_row_positions[key_row_cursor].y - height;
		box.w = width;
		box.h = height;
	}
	if (main_menu_cursor == 1 && binding_edit_mode == 0) {
		menu_sprites[35]->flags |= NODE_HIDDEN;
		menu_sprites[36]->flags &= ~NODE_HIDDEN;
	} else {
		if (sticks_calib_stage == 0) {
			setXYWH(&white_quad[drawn_buffer], box.x - 2, box.y - 1, box.w + 4, box.h + 2);
			SetDrawMode(&fade_draw_mode[drawn_buffer], 0, 0, GetTPage(2, 3, 0, 0), 0);
			addPrim(FrameOt + 5, &white_quad[drawn_buffer]);
			setXYWH(&grey_quad[drawn_buffer], box.x - 4, box.y - 2, box.w + 8, box.h + 4);
			addPrim(FrameOt + 5, &grey_quad[drawn_buffer]);
			addPrim(FrameOt + 5, &fade_draw_mode[drawn_buffer]);
		}
		menu_sprites[36]->flags |= NODE_HIDDEN;
		if (binding_edit_mode == 0)
			menu_sprites[35]->flags &= ~NODE_HIDDEN;
		else
			menu_sprites[35]->flags |= NODE_HIDDEN;
	}
	menu_rgb_set(100, 200, 200);
	for (index = 0; index < 10; index++) {
		x = controller_row_positions[index].x;
		y = controller_row_positions[index].y - height;
		if (index != key_row_cursor)
			text_draw_centred(x, y, controller_screen_texts[mailbox_table[index]], 0);
		else
			text_draw_centred(x, y, controller_screen_texts[binding_value], 0);
	}
	for (index = 10; index < 12; index++) {
		x = controller_row_positions[index].x;
		y = controller_row_positions[index].y - height;
		item = index;
		if (binding_edit_mode == 0) {
			item = index + 2;
			index = 12;
		}
		text_draw_centred(x, y, controller_screen_texts[item], 0);
	}
	if (binding_edit_mode == 0) {
		index--;
		y = controller_row_positions[index].y - height;
		item += 2;
		text_draw_centred(controller_row_positions[index].x, y, controller_screen_texts[item], 0);
	}
	if (mailbox->analog_flip == 0) {
		memcpy(controller_screen_texts[8], "DIVE-SWIM/JET", 14);
		memcpy(controller_screen_texts[9], "RISE-SWIM/JET", 14);
	} else {
		memcpy(controller_screen_texts[8], "RISE-SWIM/JET", 14);
		memcpy(controller_screen_texts[9], "DIVE-SWIM/JET", 14);
	}
	menu_rgb_set(-1, -1, -1);
	if (menu_fading_in != 0) {
		if (fade_overlay_step(-7) != 0)
			menu_fading_in = 0;
		return;
	}
	if (menu_screen_leaving != 0) {
		if (fade_overlay_step(7) == 0)
			return;
		*cursor = node->links[2].next;
		controller_screen_first_frame = 1;
		menu_screen_leaving = 0;
		for (index = 0; index < sprite_build_count; index++)
			sprite_node_free_value(menu_sprites[35 + index]);
		sprite_list_draw();
		for (index = 0; index < 2; index++)
			texture_node_release(texture_node_lookup(controller_exit_button[index].name));
		menu_font_select(big_menu_font_glyphs.slot, 1, 4096, 1, 0, 1);
		menu_font.tpage = saved_rectangle;
		menu_font.clut = saved_font_clut;
		menu_font.u = saved_font_u;
		menu_font.v = saved_font_v;
		menu_font.clut_slot = saved_font_clut_slot;
		menu_font.node = saved_font_node;
		return;
	}
	if (sticks_calib_stage != 0) {
		fade = (POLY_FT4 *)NextPrimitive;
		setPolyFT3((POLY_FT3 *)NextPrimitive);
		NextPrimitive += sizeof(POLY_FT3);
		SetSemiTrans(fade, 1);
		setXY3((POLY_FT3 *)fade, -10, -10, -10, -10, -10, -10);
		((POLY_FT3 *)fade)->tpage = GetTPage(2, 2, 0, 0);
		addPrim(FrameOt + 2, fade);
		veil = (POLY_G4 *)NextPrimitive;
		setPolyG4((POLY_G4 *)NextPrimitive);
		NextPrimitive += sizeof(POLY_G4);
		SetSemiTrans(veil, 1);
		setXY4(veil, 0, 0, 512, 0, 0, 240, 512, 240);
		setRGB0(veil, 190, 190, 190);
		setRGB1(veil, 190, 190, 190);
		setRGB2(veil, 190, 190, 190);
		setRGB3(veil, 190, 190, 190);
		addPrim(FrameOt + 2, veil);
		fade = (POLY_FT4 *)NextPrimitive;
		setPolyFT3((POLY_FT3 *)NextPrimitive);
		NextPrimitive += sizeof(POLY_FT3);
		SetSemiTrans(fade, 1);
		setXY3((POLY_FT3 *)fade, -10, -10, -10, -10, -10, -10);
		((POLY_FT3 *)fade)->tpage = GetTPage(0, 2, 0, 0);
		addPrim(FrameOt + 2, fade);
		stick_calibration_screen();
		return;
	}
	if (pad_just_pressed(0, PADLdown)) {
		if (binding_edit_mode != 0) {
			if (binding_value != mailbox_table[key_row_cursor])
				button_binding_swap(key_row_cursor, binding_value);
			if (++key_row_cursor > 11)
				key_row_cursor = 0;
			binding_value = mailbox_table[key_row_cursor];
		} else {
			if (++main_menu_cursor > 2)
				main_menu_cursor = 0;
		}
		sound_play(level_common_bank(), 0, -2, -2);
		return;
	}
	if (pad_just_pressed(0, PADLup)) {
		if (binding_edit_mode != 0) {
			if (binding_value != mailbox_table[key_row_cursor])
				button_binding_swap(key_row_cursor, binding_value);
			if (--key_row_cursor < 0)
				key_row_cursor = 11;
			binding_value = mailbox_table[key_row_cursor];
		} else {
			if (--main_menu_cursor < 0)
				main_menu_cursor = 2;
		}
		sound_play(level_common_bank(), 0, -2, -2);
		return;
	}
	if (pad_just_pressed(0, PADLright) && binding_edit_mode != 0) {
		if (key_row_cursor < 8) {
			if (--binding_value < 0)
				binding_value = 7;
		} else if (key_row_cursor < 10)
			mailbox->analog_flip ^= 1;
		sound_play(level_common_bank(), 0, -2, -2);
		return;
	}
	if (pad_just_pressed(0, PADLleft) && binding_edit_mode != 0) {
		if (key_row_cursor < 8) {
			if (++binding_value > 7)
				binding_value = 0;
		} else if (key_row_cursor < 10)
			mailbox->analog_flip ^= 1;
		sound_play(level_common_bank(), 0, -2, -2);
		return;
	}
	if (pad_just_pressed(0, PADRdown) && key_row_cursor == 10 && binding_edit_mode != 0) {
		for (index = 0; index < 10; index++)
			mailbox_table[index] = index;
		mailbox->analog_flip = 0;
	} else if (pad_just_pressed(0, PADRdown) && key_row_cursor == 11 && binding_edit_mode != 0)
		binding_edit_mode = 0;
	else if (pad_just_pressed(0, PADRdown) && binding_edit_mode == 0) {
		if (main_menu_cursor == 1)
			menu_screen_leaving = 1;
		else if (main_menu_cursor == 0)
			binding_edit_mode = 1;
		else if (main_menu_cursor == 2)
			sticks_calib_stage = 1;
	} else {
		if (!pad_just_pressed(0, PADstart) && !pad_just_pressed(0, PADRup))
			return;
		if (binding_edit_mode != 0 && key_row_cursor != 10 && key_row_cursor != 11
		    && binding_value != mailbox_table[key_row_cursor])
			button_binding_swap(key_row_cursor, binding_value);
		menu_screen_leaving = 1;
	}
	sound_play(level_common_bank(), 1, -2, -2);
}

/* Gives pad action `from` the button `to`, and the action that had `to` the old button of `from`. */
void button_binding_swap(short from, short to)
{
	unsigned char displaced = mailbox_table[from];
	short action;

	for (action = 0; action < 8; action++) {
		if (mailbox_table[action] == to)
			break;
	}
	mailbox_table[action] = displaced;
	mailbox_table[from] = to;
}

/* The memory-card load screen: hands a loaded saved game to the next program, then moves on to the next menu. */
void loaded_save_apply(MenuScreen **cursor)
{
    MenuScreen *node = *cursor;

    title_backdrop_shown = 0;
    menu_font_select(menu_font.slot, 1, 4096, 0, 1, 3);
    save_request_init(-1, 0, -1);
    if (memory_card_shell(CARD_TO_LOAD, 0, menu_art_block)) {
        memory_copy(mailbox->saved_game, saveGameData, saveFileSize);
        mailbox->save_loaded = 1;
        mailbox->save_record = chosen_file_id;
        heap_free_if_set(saveGameData);
        menu_loop_done = 1;
    }
    *cursor = node->links[2].next;
    menu_font_select(big_menu_font_glyphs.slot, 1, 4096, 1, 0, 1);
}

/* Shows the nine splash pictures in turn, each faded in and out, then goes on to the menu node after this one and
   loads the front end's two pictures again.  Cross moves to the next picture; triangle or start ends the show. */
void splash_pictures_show(MenuScreen **cursor)
{
    SplashNames names = {{ "FINAL1", "FINAL2", "FINAL3", "FINAL4", "FINAL5", "FINAL6", "FINAL7", "FINAL8", "FINAL9" }};
    MenuScreen *node;
    short picture;
    u_char skipped;
    int started, elapsed;
    int buffer;

    node = *cursor;
    title_backdrop_shown = 1;
    skipped = 0;
    if (sound_screen_picture)
        heap_free_if_set(sound_screen_picture);
    heap_free_if_set(menu_backdrop_file);
    for (picture = 0; picture < 9; picture++) {
        menu_backdrop_file = file_load2(file_lookup(names.file[picture], "TIM"));
        if (menu_backdrop_file == 0)
            continue;
        while (fade_overlay_step(-7) == 0) {
            menu_frame_commit();
            if (pad_just_pressed(0, PADRup) || pad_just_pressed(0, PADstart)) {
                skipped = 1;
                break;
            }
        }
        started = VSync(-1);
        while (skipped == 0) {
            pad_just_pressed(0, PADRdown);
            menu_frame_commit();
            elapsed = VSync(-1) - started;
            if (pad_just_pressed(0, PADRdown))
                break;
            if (pad_just_pressed(0, PADRup) || pad_just_pressed(0, PADstart)) {
                skipped = 1;
                break;
            }
            if (elapsed >= 480)
                break;
        }
        while (fade_overlay_step(7) == 0) {
            menu_frame_commit();
            if (pad_just_pressed(0, PADRup) || pad_just_pressed(0, PADstart))
                skipped = 1;
        }
        if (skipped) {
            setRGB0(&fade_quad[0], 255, 255, 255);
            setRGB0(&fade_quad[1], 255, 255, 255);
            break;
        }
        menu_frame_commit();
    }
    *cursor = node->links[2].next;
    file_load2(0);
    menu_backdrop_file = file_load(file_lookup("BLST0466", "TIM"));
    sound_screen_picture = file_load(file_lookup("S_SCREEN", "TIM"));
    SetDrawMode(&fade_draw_mode[drawn_buffer ^ 1], 0, 0, GetTPage(2, 2, 0, 0), 0);
    buffer = drawn_buffer ^ 1;
    addPrim(FrameOt, &fade_quad[buffer]);
    addPrim(FrameOt, &fade_draw_mode[buffer]);
}

/* Brighten or darken the fade overlay by one step and queue it; returns 1 once it is fully dark or white. */
unsigned char fade_overlay_step(signed char step)
{
    unsigned char done = 0;

    if (step < 0) {
        if (fade_quad[0].r0 + step < 0) {
            setRGB0(&fade_quad[0], 0, 0, 0);
            done = 1;
        } else {
            fade_quad[0].r0 += step;
            fade_quad[0].g0 += step;
            fade_quad[0].b0 += step;
        }
    } else {
        if (fade_quad[0].r0 + step >= 256) {
            setRGB0(&fade_quad[0], 255, 255, 255);
            done = 1;
        } else {
            fade_quad[0].r0 += step;
            fade_quad[0].g0 += step;
            fade_quad[0].b0 += step;
        }
    }
    fade_quad[1].r0 = fade_quad[0].r0;
    fade_quad[1].g0 = fade_quad[0].g0;
    fade_quad[1].b0 = fade_quad[0].b0;
    SetDrawMode(&fade_draw_mode[drawn_buffer], 0, 0, GetTPage(2, 2, 0, 0), 0);
    addPrim(FrameOt, &fade_quad[drawn_buffer]);
    addPrim(FrameOt, &fade_draw_mode[drawn_buffer]);
    return done;
}

/* Finish a menu frame: show it (over the background picture when one is up) and start the next one. */
void menu_frame_commit(void)
{
    RECT rectangle;

    if (title_backdrop_shown == 0) {
        addPrim(&FrameOt[6], &clut_quad[drawn_buffer][1]);
        addPrim(&FrameOt[6], &clut_quad[drawn_buffer][0]);
        sprite_list_draw();
        frame_present(&primitive_ordering_table_pair[drawn_buffer][2048] - 1);
    } else {
        sprite_list_draw();
        DrawSync(0);
        VSync(0);
        PutDrawEnv(&frame_draw_environment_table[drawn_buffer]);
        PutDispEnv(&frame_display_settings_table[drawn_buffer]);
        setRECT(&rectangle, frame_draw_environment_table[drawn_buffer].clip.x, frame_draw_environment_table[drawn_buffer].clip.y, 512, 240);
        LoadImage(&rectangle, menu_backdrop_file + 5);
        DrawSync(0);
        DrawOTag(&primitive_ordering_table_pair[drawn_buffer][2048] - 1);
        drawn_buffer ^= 1;
    }
    cd_queue_service();
    ClearOTagR(primitive_ordering_table_pair[drawn_buffer], 2048);
    FrameOt = primitive_ordering_table_pair[drawn_buffer];
    input_pump_frame();
    text_tick();
    /* the two primitive buffers share the RAM below the program image */
    NextPrimitive = PRIMITIVE_AREA + ((int)_text_obj - PRIMITIVE_AREA) / 2 * drawn_buffer;
}

/* the calibration screen's prompts, one per step from step 1; 0 after the last */
char *calibration_prompts[] = {
	"MOVE BOTH STICKS TO MAXIMUM LEFT", "MOVE BOTH STICKS TO MAXIMUM RIGHT", "MOVE BOTH STICKS TO MAXIMUM DOWN", "MOVE BOTH STICKS TO MAXIMUM UP", "REST BOTH STICKS in CENTER", 0,
};

/* Empty in this program: the game's event delivery (it starts the threads bound to `event` of `owner`, with `count` arguments); the sound code
   still calls it. */
void gp_event_dispatch(ScriptOwner *owner, int event, int count, ...)
{
}

u_long sample_voices_played = 0;
u_char movie_music_started = 0;
u_char movie_music_stopped = 0;
u_char front_end_unused_flag2 = 0;
u_char front_end_unused_flag3 = 0;
MarkerShape calibration_limit_marker = {{-32, 64, 32, -64}};	/* limit marker: four corner offsets */
MarkerShape calibration_stick_marker = {{-2, 4, 2, -4}};	/* stick marker */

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

/* Always 1 in this program: the game's dialogue dispatcher, with its body left out of the front end. */
int dialogue_command(int line, int angle) { return 1; }

/* Always 0 in this program: the game's lookup of the wall an entity touches. */
LevelFace *wall_face_get(PlayerEntity *entity) { return 0; }

/* Movie frame hook: starts the menu music once (-1 re-arms it). */
void movie_hook_music_start(int id)
{
	if (id == -1) {
		movie_music_started = 0;
		return;
	}
	if (movie_music_started)
		return;
	music_play(level_music,
	           level_sound_banks[music_level].track,
	           -2, -2);
	movie_music_started = 1;
}

/* Movie frame hook: stops the music once (-1 re-arms it). */
void movie_hook_music_stop(int mode)
{
	if (mode == -1) {
		movie_music_stopped = 0;
	} else if (movie_music_stopped == 0) {
		music_stop();
		movie_music_stopped = 1;
	}
}

/* An unfinished movie frame hook, after the two music hooks: empty, nothing calls it. */
void movie_hook_unfinished(void) {}

/* Draws a fan of four shaded triangles around a point of the screen: bright in the middle, a quarter as bright at its rim, whose four
   corners stand `offsets` from the middle, above, right, below and left. */
void menu_triangle_fan(int red, int green, int blue, ScreenPoint *center, MarkerShape *offsets)
{
	POLY_G3 *triangle;
	int index;

	for (index = 0; index < 4; index++) {
		triangle = (POLY_G3 *)NextPrimitive;
		setPolyG3(NextPrimitive);
		NextPrimitive += sizeof(POLY_G3);
		setRGB0(triangle, red, green, blue);
		setRGB1(triangle, red >> 2, green >> 2, blue >> 2);
		setRGB2(triangle, red >> 2, green >> 2, blue >> 2);
		if ((index & 1) == 0) {
			setXY3(triangle, center->x, center->y,
			       center->x, center->y + offsets->corner[index],
			       center->x + offsets->corner[(index + 1) % 4], center->y);
		} else {
			setXY3(triangle, center->x, center->y,
			       center->x + offsets->corner[index], center->y,
			       center->x, center->y + offsets->corner[(index + 1) % 4]);
		}
		addPrim(FrameOt + 1, triangle);
	}
}

/* stick_calibration_screen: the controller stick calibration screen.  Draws the prompts and the two stick markers, widens each
 * stick's limits from the live axis words, and on confirm saves them for the next executable. */

int center_readings[4];

/* the limit words of one stick */
enum { X_MIN, X_MAX, Y_MIN, Y_MAX };
/* per stick {x min, x max, y min, y max}, two sticks */
int analog_min_max_pairs[2][4];

/* The stick calibration screen: the player holds both sticks at each limit in turn and presses X (triangle goes back);
   after the last step the ranges and the centre readings go to the hand-off block for the game. */
void stick_calibration_screen(void)
{
    ScreenPoint position;
    MarkerShape limit_marker = calibration_limit_marker;
    MarkerShape marker;
    MarkerShape stick_marker = calibration_stick_marker;
    int stick;

    menu_font_select(menu_font.slot, 1, 5120, 1, 1, 1);
    text_draw_centred(256, 64, "CALIBRATE CONTROLLER", 0);
    text_draw_centred(256, 168, calibration_prompts[(sticks_calib_stage & 0xFF) - 1], 0);
    text_draw_centred(256, 184, "THEN RELEASE CONTROLS AND PRESS X", 0);
    menu_font_select(menu_font.slot, 1, 4096, 1, 1, 1);
    text_draw_centred(256, 208, "# TO GO BACK", 0);
    if (analog_min_max_pairs[0][X_MIN] == analog_min_max_pairs[0][X_MAX] || !(sticks_calib_stage & CALIBRATION_STARTED)) {
        analog_min_max_pairs[0][X_MIN] = -40;
        analog_min_max_pairs[0][X_MAX] = 40;
        analog_min_max_pairs[0][Y_MIN] = -40;
        analog_min_max_pairs[0][Y_MAX] = 40;
        analog_min_max_pairs[1][X_MIN] = -40;
        analog_min_max_pairs[1][X_MAX] = 40;
        analog_min_max_pairs[1][Y_MIN] = -40;
        analog_min_max_pairs[1][Y_MAX] = 40;
        sticks_calib_stage |= CALIBRATION_STARTED;
    }
    position.x = (stick_x_1 >> 1) + 160;
    position.y = (-stick_y_1 >> 2) + 128;
    menu_triangle_fan(200, 200, 200, &position, &stick_marker);
    position.x = (stick_x_2 >> 1) + 352;
    position.y = (-stick_y_2 >> 2) + 128;
    menu_triangle_fan(200, 200, 200, &position, &stick_marker);
    position.y = 128;
    for (stick = 0; stick < 2; stick++) {
        marker.corner[0] = -analog_min_max_pairs[stick][Y_MIN] >> 2;
        marker.corner[1] = analog_min_max_pairs[stick][X_MAX] >> 1;
        marker.corner[2] = -analog_min_max_pairs[stick][Y_MAX] >> 2;
        marker.corner[3] = analog_min_max_pairs[stick][X_MIN] >> 1;
        position.x = 160 + stick * 192;
        menu_triangle_fan(0, 200, 0, &position, &marker);
        menu_triangle_fan(200, 0, 0, &position, &limit_marker);
    }
    switch ((sticks_calib_stage & 0xFF) - 1) {
    case 2:
        if (stick_y_1 < analog_min_max_pairs[0][Y_MIN])
            analog_min_max_pairs[0][Y_MIN] = stick_y_1;
        if (stick_y_2 < analog_min_max_pairs[1][Y_MIN])
            analog_min_max_pairs[1][Y_MIN] = stick_y_2;
        break;
    case 1:
        if (stick_x_1 > analog_min_max_pairs[0][X_MAX])
            analog_min_max_pairs[0][X_MAX] = stick_x_1;
        if (stick_x_2 > analog_min_max_pairs[1][X_MAX])
            analog_min_max_pairs[1][X_MAX] = stick_x_2;
        break;
    case 3:
        if (stick_y_1 > analog_min_max_pairs[0][Y_MAX])
            analog_min_max_pairs[0][Y_MAX] = stick_y_1;
        if (stick_y_2 > analog_min_max_pairs[1][Y_MAX])
            analog_min_max_pairs[1][Y_MAX] = stick_y_2;
        break;
    case 0:
        if (stick_x_1 < analog_min_max_pairs[0][X_MIN])
            analog_min_max_pairs[0][X_MIN] = stick_x_1;
        if (stick_x_2 < analog_min_max_pairs[1][X_MIN])
            analog_min_max_pairs[1][X_MIN] = stick_x_2;
        break;
    }
    if (pad_just_pressed(0, PADRdown)) {
        sound_play(level_common_bank(), 0, -2, -2);
        sticks_calib_stage++;
        if (!calibration_prompts[(sticks_calib_stage & 0xFF) - 1]) {
            sticks_calib_stage = 0;
            center_readings[0] = stick_x_1;
            center_readings[1] = stick_y_1;
            center_readings[2] = stick_x_2;
            center_readings[3] = stick_y_2;
            memory_copy(mailbox->analog_ranges[0], analog_min_max_pairs[0], 16);
            memory_copy(mailbox->analog_ranges[1], analog_min_max_pairs[1], 16);
            memory_copy(mailbox->calibration_centre, center_readings, 16);
            mailbox->calibration_axes[0] = stick_x_1;
            mailbox->calibration_axes[1] = stick_y_1;
            mailbox->calibration_axes[2] = stick_x_2;
            mailbox->calibration_axes[3] = stick_y_2;
        }
    } else if (pad_just_pressed(0, PADRup)) {
        sound_play(level_common_bank(), 0, -2, -2);
        if ((sticks_calib_stage & 0xFF) < 5) {
            analog_min_max_pairs[0][(sticks_calib_stage & 0xFF) - 1] = analog_min_max_pairs[1][(sticks_calib_stage & 0xFF) - 1] =
                (sticks_calib_stage & 1) ? -40 : 40;
        }
        sticks_calib_stage--;
        if ((sticks_calib_stage & 0xFF) > 0) {
            analog_min_max_pairs[0][(sticks_calib_stage & 0xFF) - 1] = analog_min_max_pairs[1][(sticks_calib_stage & 0xFF) - 1] =
                (sticks_calib_stage & 1) ? -40 : 40;
        } else {
            sticks_calib_stage = 0;
        }
    }
}

/* Reports an error without a message; nothing calls it (an error path left unfinished, most likely). */
void error_report_without_message(void) { error_report(); }

/* An unfinished stub beside the error reports: empty, nothing calls it. */
void error_unfinished(void) {}
