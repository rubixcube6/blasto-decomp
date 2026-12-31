/* movie.c: the movie player, built on Sony's CD MOVIE sample (TUTO*.C): opening a .STR stream, the
   decode loop and its callbacks, and the two picture rectangles. */
#include <sys/types.h>	/* u_char, u_long */
#include <libgte.h>	/* SVECTOR & co.; libgpu.h needs them */
#include <libgpu.h>	/* RECT, DISPENV, LoadImage */
#include <libetc.h>	/* VSync, PADRdown, PADstart */
#include <libapi.h>	/* GetRCnt, RCntCNT1 */
#include <libcd.h>	/* CdlFILE, StHEADER, CdControl, the streaming ring */
#include <libpress.h>	/* DecDCT* */
#include "frontend.h"	/* the front end's shared types and declarations */
#include "../engine/gpvm.h"	/* gp_thread, the running script thread in $s7 */

extern int StCdIntrFlag;	/* the streaming library's flag; no header declares it */
/* the movie decoder's buffers and state (the DECENV of Sony's streaming sample) */
typedef struct {
	u_long *vlc_buffer[2];
	signed char vlc_index;
	u_char *image_buffer;
	short image_index;
	RECT rectangles[2];
	signed char rectangle_index;
	RECT slice;
	u_long *ring;
	volatile u_char is_done;
	u_char wide;
	u_short *vlc_table;
} MovieDecoder;

/* movie.c's small data */
volatile u_char movie_decode_done = 1;
volatile u_char movie_stream_ready = 0;
u_short movie_flags = 0;	/* MOVIE_...; 1 is set with every finished frame and never asked for */
#define MOVIE_NO_MORE_FRAMES	2	/* the last frame is decoded; the next turn ends the movie */
#define MOVIE_ENDED	4
#define MOVIE_SKIPPABLE	8	/* cross or start end it */
#define MOVIE_CLEARED_AFTER	16	/* the screen is cleared behind it */
#define MOVIE_CENTRED	32	/* in the middle of the screen when it has no place of its own */
#define MOVIE_NEVER_WAITS	64	/* a frame that is not there ends it; nothing sets this */
#define MOVIE_FIRST_FRAME	128	/* no frame was read yet */
#define MOVIE_NARROW_SLICE	256	/* room for 2 strips, not 16; the buffer it ended on stays on the screen */
short movie_window_x = 0;
short movie_window_y = 0;
short movie_window_width = 0;
short movie_window_height = 0;
u_short movie_x_offset = 0;
u_short movie_y_offset = 0;
u_char movie_clear_red = 0;
u_char movie_clear_green = 0;
u_char movie_clear_blue = 0;
short movie_screen_width = 320;
short movie_screen_height = 240;
short movie_start_frame = 1;
u_long movie_last_frame = 1;
u_char movie_unused_byte = 0;	/* nothing uses it */
u_char movie_closed = 1;
void (*movie_frame_hook)(int) = 0;
int movie_hook_frame = 0;
u_char movie_stream_restart = 1;
static u_long movie_read_position;
static RECT movie_slice_rectangle;  /* the decoded slice's rectangle, copied for LoadImage */
static u_long movie_start_sector;
static u_long movie_sector_count;
static u_long movie_unused_end_sector;
static u_short movie_frame_count;
static u_char movie_frames_decoded;
static u_char movie_buffers_ready;
static short movie_shown_rectangle;
static int movie_frames_ended;
static int movie_slice_bytes;
static short movie_slice_count;
int movie_stream_seek(int);
void movie_stream_close(void);
u_char movie_vlc_allocate(MovieDecoder *decoder, u_char wide, u_char narrow_slice);
void movie_rectangles_place(MovieDecoder *decoder, u_short x, u_short y, u_char wide);
int movie_decode_loop(int mode);
void movie_screen_clear(void);
short movie_frame_next(u_char mode);

/* Movie player state.  movie_stream_state: stream ring and decode state (two 8-byte rectangles at +18 and +26);
 * movie_display_environments: the display environment of each of the two picture buffers. */
static MovieDecoder movie_stream_state;
static u_char movie_unused_bytes[184];	/* nothing uses it */
static DISPENV movie_display_environments[2];
u_long movie_next_sector(MovieDecoder *decoder, u_char mode);
u_char movie_stream_init(void (*callback)(void), u_char mode, void (*end_callback)(void));
void movie_frame_end_callback(void);
void movie_strip_decoded(void);
void movie_frame_decode(MovieDecoder *decoder, u_char mode);
u_char movie_stream_kick(void);
void movie_flag_wait(MovieDecoder *decoder);

/* Sets the callback the player calls when the movie reaches frame `frame`, and calls it once now with -1. */
void movie_hook(int frame, void (*callback)(int))
{
	movie_hook_frame = frame;
	movie_frame_hook = callback;
	callback(-1);
}

/* Sets where the two movie frame buffers go on screen. */
void movie_window_set(short x, short y, short width, short height)
{
	movie_window_x = x;
	movie_window_y = y;
	movie_window_width = width;
	movie_window_height = height;
}

/* Sets the size of the movie picture shown on screen. */
void movie_rectangle_set(short width, short height)
{
    movie_screen_width = width;
    movie_screen_height = height;
}

/* The front end's movies, played by number from front_end_sequence: each one's description and its file on the disc. */
struct MovieHeader movie_table[6] = {
	{ 95, 24740, 467, 0, 0, 1, 1, 0, 0, 0, 1 },
	{ 95, 24740, 129, 0, 0, 1, 1, 1, 0, 0, 1 },
	{ 95, 24740, 1980, 0, 0, 1, 1, 1, 0, 0, 1 },
	{ 95, 24740, 1152, 0, 0, 1, 1, 1, 0, 0, 1 },
	{ 95, 24740, 1740, 0, 0, 1, 1, 1, 0, 0, 1 },
	{ 95, 24740, 1740, 0, 0, 1, 1, 1, 0, 0, 1 },
};

u_char *movie_paths[] = {
	"\\LEVEL1\\MOVIES\\INT.STR;1", "\\LEVEL1\\MOVIES\\EXIT.STR;1", "\\LEVEL1\\MOVIES\\BOSCINT.STR;1",
	"\\LEVEL1\\MOVIES\\BLASTINT.STR;1", "\\LEVEL1\\MOVIES\\ENDING.STR;1", "\\LEVEL1\\MOVIES\\ENDINGN.STR;1",
};

/* Prepares a movie for streaming: finds the file `name` on the disc when one is given, starts the stream at the
   movie's first sector, takes its settings from the header (or defaults for a file given by name alone) and allocates
   the decoder's buffers.  movie_buffers_ready is left 0 when it cannot. */
void movie_open(struct MovieHeader *movie, u_char *name)
{
	CdlFILE file;
	struct MovieHeader header;
	u_char own_header = 0;
	u_char by_name = 0;
	u_char wide;
	short tries;
	u_long sectors;

	movie_stream_ready = 1;
	movie_flags = 0;
	if (name)
		by_name = 1;
	if (!movie && by_name) {
		movie = &header;
		own_header = 1;
	}
	if (by_name) {
		for (tries = 0; tries < 3; tries++) {
			if (CdSearchFile(&file, (char *)name)) {
				movie_buffers_ready = 1;
				break;
			}
			debug_hook();
			CdControlB(CdlStop, 0, 0);
			CdReadyCallback(0);
			CdReadCallback(0);
			CdSyncCallback(0);
			VSync(0);
		}
		if (tries >= 3) {
			debug_hook();
			movie_buffers_ready = 0;
			return;
		}
		movie->start_sector = CdPosToInt(&file.pos);
		/* a size that is a whole number of 2336-byte sectors is a file of raw stream sectors */
		sectors = file.size / 2336;
		if (file.size == sectors * 2336)
			movie->sector_count = sectors;
		else
			movie->sector_count = (file.size + 2047) / 2048;
	}
	if (!movie_stream_seek(movie->start_sector)) {
		movie_buffers_ready = 0;
		return;
	}
	movie_last_frame = 1;
	movie_flags |= MOVIE_FIRST_FRAME;
	movie_start_sector = movie->start_sector;
	movie_sector_count = movie->sector_count;
	movie_unused_end_sector = movie_start_sector + movie_sector_count;
	movie_frame_count = movie->frame_count;
	wide = 1;
	if (!own_header) {
		if (movie->skippable)
			movie_flags |= MOVIE_SKIPPABLE;
		if (movie->narrow_slice)
			movie_flags |= MOVIE_NARROW_SLICE;
		if (movie->centred)
			movie_flags |= MOVIE_CENTRED;
		if (movie->cleared_after)
			movie_flags |= MOVIE_CLEARED_AFTER;
		movie_x_offset = movie->x;
		movie_y_offset = movie->y;
		wide = movie->wide;
	} else {
		movie_flags |= MOVIE_SKIPPABLE;
		movie_x_offset = 0;
		movie_y_offset = 0;
		movie->narrow_slice = wide;
		movie_flags |= MOVIE_NARROW_SLICE;
	}
	movie_frames_decoded = 0;
	if (!movie_vlc_allocate(&movie_stream_state, wide, movie->narrow_slice)) {
		CdSyncCallback(0);
		movie_stream_close();
		movie_buffers_ready = 0;
		return;
	}
	movie_rectangles_place(&movie_stream_state, movie_x_offset, movie_y_offset, wide);
	movie_decode_done = 1;
	movie_closed = 0;
	movie_frames_ended = 0;
	movie_hook_frame = 0;
	movie_frame_hook = 0;
}

/* Plays the opened movie to its end and closes it; 0 when it could not be opened or was skipped with start. */
int movie_play(struct MovieHeader *movie)
{
	int result;

	if (!movie_buffers_ready)
		return 0;
	result = movie_decode_loop(movie->wide);
	movie_stream_close();
	if (movie_flags & MOVIE_CLEARED_AFTER)
		movie_screen_clear();
	SetDispMask(1);
	return result;
}

/* Plays one step of the opened movie; at its end, reopens it when the header says it loops (unless paused). */
int movie_step(struct MovieHeader *movie, u_char *name, u_char paused)
{
	if (paused) {
		movie_flags |= MOVIE_ENDED;
		if (movie_closed)
			return 1;
	}
	if (!movie_frame_next(movie->wide)) {
		if (movie_flags & MOVIE_CLEARED_AFTER)
			movie_screen_clear();
		movie_stream_close();
		if (movie->loops) {
			if (!paused) {
				movie_open(movie, name);
				return movie_shown_rectangle;
			}
			return -1;
		}
		return -1;
	}
	return movie_shown_rectangle;
}

/* Allocates the decoder's buffers and builds its VLC table; 0 when the heap is short. */
u_char movie_vlc_allocate(MovieDecoder *decoder, u_char wide, u_char narrow_slice)
{
	int width;

	if (!(decoder->vlc_buffer[0] = (u_long *)heap_allocate_clear(61440, 0, 1)))
		return 0;
	if (!(decoder->vlc_buffer[1] = (u_long *)heap_allocate_clear(61440, 0, 1)))
		return 0;
	movie_slice_count = narrow_slice ? 2 : 16;
	width = wide ? 384 : 256;
	movie_slice_bytes = width * 2;
	if (!(decoder->image_buffer = (u_char *)heap_allocate_clear(movie_slice_bytes * movie_slice_count, 0, 1)))
		return 0;
	if (!(decoder->ring = (u_long *)heap_allocate_clear(65536, 0, 1)))
		return 0;
	if (!(decoder->vlc_table = (u_short *)heap_allocate_clear(sizeof(DECDCTTAB), 0, 1)))
		return 0;
	decoder->vlc_index = 0;
	decoder->image_index = 0;
	decoder->is_done = 0;
	DecDCTvlcBuild(decoder->vlc_table);
	return 1;
}

/* Places the two decode rectangles: on the display buffers, or at the movie window offset by (x, y). */
void movie_rectangles_place(MovieDecoder *decoder, u_short x, u_short y, u_char wide)
{
	u_short x0, y0, x1, y1;
	RECT *slice;

	if (movie_window_x == movie_window_width && movie_window_y == movie_window_height) {
		x0 = frame_display_settings_table[drawn_buffer].disp.x;
		y0 = frame_display_settings_table[drawn_buffer].disp.y;
		x1 = frame_display_settings_table[drawn_buffer ^ 1].disp.x;
		y1 = frame_display_settings_table[drawn_buffer ^ 1].disp.y;
		decoder->rectangle_index = 0;
	} else {
		x0 = wide ? (u_long)((movie_window_x + x) * 3) >> 1 : movie_window_x + x;
		y0 = movie_window_y + y;
		x1 = wide ? (u_long)((movie_window_width + x) * 3) >> 1 : movie_window_width + x;
		y1 = movie_window_height + y;
		decoder->rectangle_index = drawn_buffer;
	}
	decoder->rectangles[0].x = x0;
	decoder->rectangles[0].y = y0;
	decoder->rectangles[1].x = x1;
	decoder->rectangles[1].y = y1;
	slice = &decoder->slice;
	slice->w = wide ? 24 : 16;
	decoder->wide = wide;
	if (decoder->rectangle_index) {
		slice->x = x1;
		slice->y = y1;
	} else {
		slice->x = x0;
		slice->y = y0;
	}
}

/* Stops the stream, frees the decoder's buffers and, when asked, shows the last decoded frame buffer. */
void movie_stream_close(void)
{
	if (movie_closed)
		return;
	CdControl(CdlPause, 0, 0);
	DecDCToutCallback(0);
	StUnSetRing();
	heap_free_if_set(movie_stream_state.vlc_table);
	heap_free_if_set(movie_stream_state.ring);
	heap_free_if_set(movie_stream_state.image_buffer);
	heap_free_if_set(movie_stream_state.vlc_buffer[1]);
	heap_free_if_set(movie_stream_state.vlc_buffer[0]);
	CdSync(0, 0);
	movie_closed = 1;
	movie_decode_done = 1;
	if ((movie_flags & (MOVIE_NARROW_SLICE | MOVIE_CLEARED_AFTER)) == MOVIE_NARROW_SLICE)
		drawn_buffer = !drawn_buffer ? (signed char)(movie_stream_state.rectangle_index ^ 1) : movie_stream_state.rectangle_index;
}

/* Plays the opened movie until it ends.  Cross or start skips it once it may be skipped: the sound fades and the
   picture runs on for 18 more frames.  Returns 0 when it was start. */
int movie_decode_loop(int mode)
{
	int frames_left = 18;
	int countdown = 0;
	u_short y_offset;
	int result = 1;
	u_short x_offset;
	u_char buffer;
	/* nonzero for 24-bit output */
	u_char rgb24 = mode;

	movie_flags |= 1;
	if (!movie_stream_init(movie_strip_decoded, rgb24, 0))
		return 0;
	movie_frame_decode(&movie_stream_state, rgb24);
	x_offset = movie_x_offset;
	y_offset = movie_y_offset;
	movie_flags &= ~MOVIE_NO_MORE_FRAMES;
	do {
		input_pump_frame();
		DecDCTin(movie_stream_state.vlc_buffer[movie_stream_state.vlc_index], rgb24 ? 3 : 2);
		DecDCTout((u_long *)(movie_stream_state.image_buffer + movie_slice_bytes * movie_stream_state.image_index),
			  (movie_stream_state.slice.w << 4) * ((movie_stream_state.slice.h - 1) / 16 + 1) / 2);
		if (!(movie_flags & MOVIE_NO_MORE_FRAMES))
			movie_frame_decode(&movie_stream_state, rgb24);
		else
			movie_flags |= MOVIE_ENDED;
		if (movie_flags & MOVIE_ENDED) {
			DrawSync(0);
			break;
		}
		if ((pad_just_pressed(0, PADRdown) || pad_just_pressed(0, PADstart)) && (movie_flags & MOVIE_SKIPPABLE) && !countdown) {
			countdown = -1;
			cd_audio_fade_out(15);
			if (pad_just_pressed(0, PADstart))
				result = 0;
		}
		movie_flag_wait(&movie_stream_state);
		VSync(0);
		audio_command_tick();
		frames_left += countdown;
		buffer = !movie_stream_state.rectangle_index;
		SetDefDispEnv(&movie_display_environments[buffer],
			      movie_stream_state.rectangles[buffer].x - (rgb24 ? x_offset * 3 >> 1 : x_offset),
			      movie_stream_state.rectangles[buffer].y - y_offset,
			      rgb24 ? movie_screen_width * 3 >> 1 : movie_screen_width,
			      movie_screen_height);
		if (rgb24) {
			movie_display_environments[buffer].disp.w = movie_display_environments[buffer].disp.w * 2 / 3;
			movie_display_environments[buffer].isrgb24 = rgb24;
		}
		PutDispEnv(&movie_display_environments[buffer]);
		SetDispMask(1);
		if (movie_frames_decoded >= 4) {
			debug_hook();
			movie_flags |= MOVIE_ENDED;
		}
		cd_queue_service();
	} while (frames_left);
	DrawSync(0);
	audio_command_tick();
	return result;
}

/* Starts the stream on first use, then decodes the next frame when one is ready; 0 when the movie ended. */
short movie_frame_next(u_char mode)
{
	if (movie_stream_restart) {
		movie_flags |= 1;
		movie_flags &= ~MOVIE_NO_MORE_FRAMES;
		if (!movie_stream_init(movie_strip_decoded, mode, movie_frame_end_callback)) {
			movie_stream_restart = 1;
			return -1;
		}
		movie_stream_restart = 0;
		movie_shown_rectangle = movie_stream_state.rectangle_index;
	}
	if (movie_frames_ended > 0) {
		GetRCnt(RCntCNT1);
		movie_decode_done = 0;
		movie_shown_rectangle = movie_stream_state.rectangle_index;
		movie_frame_decode(&movie_stream_state, mode);
		DecDCTin(movie_stream_state.vlc_buffer[movie_stream_state.vlc_index], mode ? 3 : 2);
		DecDCTout((u_long *)(movie_stream_state.image_buffer + movie_slice_bytes * movie_stream_state.image_index),
			  (movie_stream_state.slice.w << 4) * ((movie_stream_state.slice.h - 1) / 16 + 1) / 2);
		GetRCnt(RCntCNT1);
		debug_hook();
	}
	if (!(movie_flags & MOVIE_ENDED) && (!(movie_flags & MOVIE_NEVER_WAITS) || movie_frames_ended)) {
		if (movie_frames_decoded < 4)
			return 1;
		debug_hook();
	}
	movie_stream_restart = 1;
	return 0;
}

/* Resets the decoder, sets up the ring buffer and starts the CD stream, trying five times. */
u_char movie_stream_init(void (*callback)(void), u_char mode, void (*end_callback)(void))
{
	u_char tries = 5;

	DecDCTReset(0);
	DecDCToutCallback(callback);
	StSetRing(movie_stream_state.ring, 32);
	StSetStream(mode, movie_start_frame, -1, end_callback, 0);
	do {
		if (movie_stream_kick())
			return 1;
		VSync(0);
	} while (--tries);
	return 0;
}

/* The stream's end-of-frame callback: one more frame waiting. */
void movie_frame_end_callback(void)
{
	movie_frames_ended += 1;
}

/* A 16-line strip of the frame is decoded: queue the next one and upload this one to the frame buffer. */
void movie_strip_decoded(void)
{
	MovieDecoder *decoder;
	RECT *rectangle;
	u_char id;
	int rectangle_index;

	if (movie_stream_state.wide && StCdIntrFlag) {
		StCdInterrupt();
		StCdIntrFlag = 0;
	}
	decoder = &movie_stream_state;
	id = decoder->image_index;
	rectangle_index = decoder->rectangle_index;
	rectangle = &decoder->rectangles[rectangle_index];
	movie_slice_rectangle = decoder->slice;
	decoder->slice.y += 16;
	decoder->image_index = (id + 1) % movie_slice_count;
	if (decoder->slice.y >= rectangle->y + rectangle->h) {
		decoder->slice.y = rectangle->y;
		decoder->slice.x += decoder->slice.w;
	}
	if (decoder->slice.x < rectangle->x + rectangle->w) {
		DecDCTout((u_long *)(decoder->image_buffer + movie_slice_bytes * decoder->image_index),
			  (decoder->slice.w << 4) * ((decoder->slice.h - 1) / 16 + 1) / 2);
	} else {
		movie_decode_done = 1;
		decoder->is_done = 1;
		movie_flags |= 1;
		decoder->rectangle_index = rectangle_index ? 0 : 1;
		rectangle = &decoder->rectangles[decoder->rectangle_index];
		decoder->slice.x = rectangle->x;
		decoder->slice.y = rectangle->y;
		decoder->image_index = 0;
	}
	LoadImage(&movie_slice_rectangle, (u_long *)(decoder->image_buffer + movie_slice_bytes * id));
}

/* Takes the next frame from the ring and decodes its VLC data into the other buffer. */
void movie_frame_decode(MovieDecoder *decoder, u_char mode)
{
	u_long *frame = (u_long *)movie_next_sector(decoder, mode);

	if (!frame) {
		movie_frames_decoded++;
	} else {
		decoder->vlc_index = !decoder->vlc_index;
		DecDCTvlc2(frame, decoder->vlc_buffer[decoder->vlc_index], decoder->vlc_table);
		StFreeRing(frame);
	}
}

/* Waits for the next frame in the ring, sizes the decode rectangles from its header and calls the frame hook. */
u_long movie_next_sector(MovieDecoder *decoder, u_char mode)
{
	RECT rectangles[2];	/* nothing uses them */
	u_long *address;
	StHEADER *sector;
	int count = 8388608;
	u_short width, height;

	if (movie_flags & MOVIE_FIRST_FRAME)
		movie_read_position = 0;
	if (!(movie_flags & MOVIE_NEVER_WAITS)) {
		while (StGetNext(&address, (u_long **)&sector)) {
			if (--count == 0) {
				if (movie_read_position > movie_start_sector)
					movie_flags |= MOVIE_NO_MORE_FRAMES | MOVIE_ENDED;
				debug_hook();
				return 0;
			}
		}
	} else if (StGetNext(&address, (u_long **)&sector)) {
		movie_flags |= MOVIE_NO_MORE_FRAMES | MOVIE_ENDED;
		return 0;
	}
	movie_frames_ended--;
	width = sector->width;
	height = sector->height;
	if (movie_flags & MOVIE_FIRST_FRAME) {
		if ((movie_flags & MOVIE_CENTRED) && !movie_x_offset && !movie_y_offset) {
			movie_x_offset = (movie_screen_width - width) >> 1;
			movie_y_offset = (movie_screen_height - height) >> 1;
			if (movie_x_offset || movie_y_offset)
				movie_rectangles_place(decoder, movie_x_offset, movie_y_offset, mode);
		}
		movie_flags &= ~MOVIE_FIRST_FRAME;
	}
	if (sector->frameCount < movie_last_frame || sector->frameCount >= movie_frame_count)
		movie_flags |= MOVIE_NO_MORE_FRAMES | MOVIE_ENDED;
	movie_last_frame = sector->frameCount;
	if (mode)
		decoder->rectangles[1].w = width * 3 >> 1;
	else
		decoder->rectangles[1].w = width;
	decoder->rectangles[0].h = decoder->rectangles[1].h = height;
	decoder->slice.h = 16;
	decoder->rectangles[0].w = decoder->rectangles[1].w = decoder->rectangles[1].w;
	if (movie_frame_hook && movie_hook_frame == sector->frameCount)
		movie_frame_hook(movie_hook_frame);
	return (u_long)address;
}

/* Waits until the frame being decoded is finished, flipping buffers if it takes too long. */
void movie_flag_wait(MovieDecoder *decoder)
{
	int count = 8388608;

	while (!decoder->is_done) {
		if (--count == 0) {
			decoder->rectangle_index = !decoder->rectangle_index;
			decoder->slice.x = decoder->rectangles[decoder->rectangle_index].x;
			decoder->slice.y = decoder->rectangles[decoder->rectangle_index].y;
		}
		cd_queue_service();
	}
	decoder->is_done = 0;
}

/* Waits for the seek, then starts streaming reads; 0 when the CD refuses. */
u_char movie_stream_kick(void)
{
	int result = 1;
	if (!movie_stream_ready) {
		do {
		} while (!movie_stream_ready);
	}
	if (CdRead2(CdlModeStream | CdlModeSpeed | CdlModeRT) == 0)
		result = 0;
	return result;
}

/* Clears both movie rectangles to the background colour. */
void movie_screen_clear(void)
{
	RECT rectangle;

	rectangle = movie_stream_state.rectangles[0];
	ClearImage(&rectangle, movie_clear_red, movie_clear_green, movie_clear_blue);
	DrawSync(0);
	rectangle = movie_stream_state.rectangles[1];
	ClearImage(&rectangle, movie_clear_red, movie_clear_green, movie_clear_blue);
	DrawSync(0);
}

/* Seeks the CD to the movie's first sector, retrying until the seek is accepted. */
int movie_stream_seek(int sector)
{
	short retry = 1;

	movie_stream_ready = 0;
	do {
		switch (movie_seek_callback(sector, movie_seek_sync_callback)) {
		case -5:
			break;
		case -2:
			CdSyncCallback(0);
			break;
		case 2:
			retry = 0;
			break;
		}
	} while (retry);
	return 1;
}
