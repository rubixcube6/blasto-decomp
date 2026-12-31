/* xa.c: XA audio streaming from the CD: a queue of clips, played one after another by the CD ready callback. */
#include <sys/types.h>	/* u_char & co. */
#include <libcd.h>	/* CdControlF, CdControlB, CdGetSector, CdReadyCallback, the Cdl command and mode names */
#include <libsnd.h>	/* SsSetSerialVol */
#include "engine.h"	/* the types and declarations all the programs share */

/* A clip that waits in the queue; the slot is free when `sector` is 0. */
typedef struct {
    u_long sector;
    u_long channel;
    u_long callback;
} XaRequest;

void xa_queue_init(void);
void xa_ready_callback(int status, u_char *result);
void xa_read_at_sector(int command, int sector);

int xa_play_position = 0;	/* how many sectors of the clip have been played */
int xa_stream_open = 0;		/* 1 while XA streaming is on */
int xa_playing = 0;		/* 1 while a clip plays */
int xa_paused = 0;
int xa_lengths_read = 0;	/* not 0: the clip's length is known */
short xa_error_count = 0;	/* disc errors since the clip began */
CdlCB previous_ready_callback = 0;	/* the ready callback XA streaming replaced */
static XaRequest *xa_queue_next;	/* the clip to play after this one */
static XaRequest *xa_queue_end;		/* where the next one is queued */
static int xa_clip_sector;		/* where the clip that plays starts, */
static u_long xa_clip_length;		/* how many sectors it has */
static int xa_clip_channel;		/* and its channel */
static XaRequest xa_queue[8];
static short xa_channel_lengths[32];	/* the start of a clip's first sector: the length of each channel's clip */

/* Starts XA streaming: installs the ready callback (keeping the one it replaces), sets the CD to double-speed XA. */
void xa_stream_init(void)
{
    if (xa_stream_open == 0) {
        /* the callback takes the status as an int, where CdlCB has a u_char */
        CdlCB previous = CdReadyCallback((CdlCB)xa_ready_callback);
        u_char mode;
        if (previous != (CdlCB)xa_ready_callback)
            previous_ready_callback = previous;
        mode = CdlModeSpeed | CdlModeRT | CdlModeSF;
        CdControlB(CdlSetmode, &mode, 0);
        xa_queue_init();
        xa_playing = 0;
        xa_paused = 0;
        xa_stream_open = 1;
    }
}

/* Ends XA streaming: stops a clip, gives back the old ready callback and the plain double-speed mode. */
void xa_stream_stop(void)
{
    u_char param[16];
    if (!xa_stream_open)
        return;
    if (xa_playing)
        xa_stop();
    CdReadyCallback(previous_ready_callback);
    param[0] = CdlModeSpeed;
    CdControlF(CdlSetmode, param);
    xa_stream_open = 0;
}

/* Plays the XA clip at `sector`, channel `channel`, or queues it behind the one playing when `queue_only` is set. */
void xa_enqueue(u_long sector, u_long channel, int queue_only, u_long callback)
{
    u_char filter[8];

    if ((xa_playing != 0 || xa_paused != 0) && queue_only == 0) {
        return;
    }
    if (xa_playing == 0 && xa_paused == 0) {
        xa_clip_length = 64;
        filter[0] = 1;
        xa_clip_sector = sector;
        xa_play_position = 0;
        xa_clip_channel = filter[1] = channel;
        xa_lengths_read = 0;
        CdControlF(CdlSetfilter, filter);
        xa_read_at_sector(CdlReadN, xa_clip_sector);
    } else {
        xa_queue_end->sector = sector;
        xa_queue_end->channel = channel;
        xa_queue_end->callback = callback;
        xa_queue_end++;
        if (xa_queue_end > &xa_queue[7]) {
            xa_queue_end = xa_queue;
        }
    }
}

/* Pauses the clip playing, to be resumed by xa_resume. */
void xa_pause(void)
{
    u_char param[8];	/* nothing uses it */
    if (xa_playing) {
        CdControlF(CdlPause, 0);
        xa_paused = 1;
        xa_playing = 0;
    }
}

/* Resumes a paused clip; nothing calls it.  It gives how far the clip has played where a sector of the disc is asked for. */
void xa_resume(void)
{
    if (xa_paused)
        xa_read_at_sector(CdlReadN, xa_play_position);
}

/* Stops the clip playing, mutes the CD audio and empties the queue. */
void xa_stop(void)
{
    u_char param[8];	/* nothing uses it */
    xa_paused = 0;
    xa_playing = 0;
    CdControlF(CdlPause, 0);
    SsSetSerialVol(0, 0, 0);
    xa_queue_init();
}

/* Non-zero while a clip plays. */
int cd_busy_get(void) { return xa_playing; }

/* Non-zero while XA streaming is on. */
int xa_streaming_get(void) { return xa_stream_open; }

/* Sectors played of the current clip. */
int xa_status_get(void) { return xa_play_position; }

/* The sector number of a BCD minute/second/frame position. */
int bcd_position_to_sector(u_char *position)
{
    int minutes = (position[0] >> 4) * 10 + (position[0] & 0xF);
    int seconds = minutes * 60 + ((position[1] >> 4) * 10 + (position[1] & 0xF));
    int frames = seconds * 75 + ((position[2] >> 4) * 10 + (position[2] & 0xF));
    return frames - 150;
}

/* Writes the BCD minute/second/frame position of sector `sector` to `position`. */
u_char *sector_to_bcd_position(int sector, u_char *position)
{
	u_long frames = sector + 150;
	u_long seconds = frames / 75;
	u_long minutes = seconds / 60;
	u_long frame = frames - seconds * 75;
	seconds -= minutes * 60;
	position[2] = frame / 10 * 16 + frame % 10;
	position[1] = seconds / 10 * 16 + seconds % 10;
	position[0] = minutes / 10 * 16 + minutes % 10;
	return position;
}

/* Empties the clip queue. */
void xa_queue_init(void)
{
    int slot;
    for (slot = 0; slot < 8; slot++)
        xa_queue[slot].sector = 0;
    xa_queue_next = xa_queue;
    xa_queue_end = xa_queue;
}

/* The CD ready callback while XA plays: ends a clip after its length and starts the next queued one, reads the
   length from the first sector, and stops after six disc errors. */
void xa_ready_callback(int status, u_char *result)
{
    u_char filter[2];
    XaRequest *entry;

    if (status == CdlDataReady) {
        if (xa_playing == 0) {
            CdControlF(CdlPause, 0);
            return;
        }
        xa_play_position += 32;
        if (xa_clip_length < xa_play_position) {
            entry = xa_queue_next;
            if (entry->sector != 0) {
                if (cd_queue_empty(entry->sector, entry->channel, entry->callback) == 0) {
                    CdControlF(CdlPause, 0);
                    xa_playing = 0;
                    xa_queue_init();
                } else {
                    xa_clip_length = 64;
                    xa_play_position = 0;
                    xa_lengths_read = 0;
                    xa_clip_sector = xa_queue_next->sector;
                    filter[0] = 1;
                    xa_clip_channel = filter[1] = (u_char)xa_queue_next->channel;
                    CdControlF(CdlSetfilter, filter);
                    xa_read_at_sector(CdlReadN, xa_clip_sector);
                    xa_queue_next->sector = 0;
                    xa_queue_next++;
                    if (xa_queue_next > &xa_queue[7]) {
                        xa_queue_next = xa_queue;
                    }
                }
            } else {
                CdControlF(CdlPause, 0);
                xa_playing = 0;
            }
        } else if (xa_lengths_read == 0) {
            xa_lengths_read = status;
            CdGetSector(xa_channel_lengths, 16);
            xa_clip_length = xa_channel_lengths[xa_clip_channel];
        }
    } else if (status == CdlDiskError) {
        if (++xa_error_count >= 6) {
            CdControlF(CdlPause, 0);
            xa_playing = 0;
            xa_queue_init();
            xa_error_count = 0;
        }
    }
}

/* Starts CD command `command` (a read) at sector `sector` and marks a clip playing. */
void xa_read_at_sector(int command, int sector)
{
    u_char position[4];

    sector_to_bcd_position(sector, position);
    xa_play_position = 0;
    xa_error_count = 0;
    CdControlF(command & 0xFF, position);
    xa_paused = 0;
    xa_playing = 1;
}
