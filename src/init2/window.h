/* window.h: the display and the window records (window.c) */
#ifndef WINDOW_H
#define WINDOW_H

#include <sys/types.h>	/* u_char, u_short, u_long */
#include <libgte.h>		/* SVECTOR & co.; libgpu.h needs them */
#include <libgpu.h>		/* RECT, primitives, DRAWENV, DISPENV */

/* a window box: the shaded backdrop, its four bevel edges, a texture
   window set/reset pair around the backdrop, and an eight-entry
   ordering table (0xCC bytes) */
typedef struct {
    POLY_GT4 main;
    POLY_F4 border[4];
    DR_TWIN tWinOn;
    DR_TWIN tWinOff;
    u_long orderTable[8];
} FRAMEWINDOW;

/* a textured window pane: the picture, its four bevel edges, and a
   six-entry ordering table that links them (0xA0 bytes) */
typedef struct {
    POLY_FT4 main;
    POLY_F4 border[4];
    u_long orderTable[6];
} ICONWINDOW;

/* a window box with a texture pane (a tab or an icon) and the three-entry
   ordering table that links the two (0x178 bytes) */
typedef struct {
    FRAMEWINDOW frame;
    ICONWINDOW icon;
    u_long orderTable[3];
} STDWINDOW;

/* the same layout for a message window with an OK icon */
typedef struct {
    FRAMEWINDOW frame;
    ICONWINDOW okIcon;
    u_long orderTable[3];
} OKWINDOW;

/* a display buffer: its drawing and display environments and its
   1024-entry ordering table (0x1070 bytes) */
typedef struct {
    DRAWENV drawenv;
    DISPENV dispenv;
    u_long orderTable[1024];
} DB;

void InitializeGraphics(void);
void SwapBuffers(void);
void ClearOrderTable(void);
void DrawOrderTable(void);
void DrawFrameWindow(FRAMEWINDOW *box, int depth);
void DrawStdWindow(STDWINDOW *tab, int depth);
void DrawOKMessageWindow(OKWINDOW *tab, int depth);
void SetFrameWindow(FRAMEWINDOW *box, RECT *rectangle, int inset, int flag);
void SetStdWindow(STDWINDOW *tab, RECT *rectangle, int inset, int flag, RECT *texture);
void SetOKWindow(OKWINDOW *window, RECT *rectangle, int inset, int flag, RECT *texture);
extern u_long dongleTim[];	/* datafile.asm: the TIM, 16-bpp pixels after its 20-byte header */
extern DB db[2];		/* the two display buffers */
extern DR_TWIN frameTWinOn, frameTWinOff;
extern DB *cdb;			/* the one being built */

#endif /* WINDOW_H */
