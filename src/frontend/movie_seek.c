/* movie_seek.c: the movie player's CD seek and its sync callback. */
#include <sys/types.h>	/* u_char */
#include <libcd.h>	/* CdlLOC, CdlComplete, CdIntToPos, CdControl, CdSyncCallback */

signed char movie_stream_ready;

/* Seek to a sector at double speed; the result tells the movie player whether the seek could start. */
int movie_seek_callback(int sector, void *callback)
{
    CdlLOC position;
    u_char mode;

    CdIntToPos(sector, &position);
    mode = CdlModeSpeed;
    if (CdControl(CdlSetmode, &mode, 0) == 0) {
        return -5;
    }
    CdSyncCallback(callback);
    if (CdControl(CdlSeekL, (u_char *)&position, 0) == 0) {
        return -2;
    }
    return 2;
}

/* The movie seek's CD sync callback: when the command completes it removes itself and marks the seek done (1);
   any other result marks it failed (-2). */
void movie_seek_sync_callback(int status)
{
    if ((status & 0xFF) == CdlComplete) {
        CdSyncCallback(0);
        movie_stream_ready = 1;
    } else {
        movie_stream_ready = -2;
    }
}
