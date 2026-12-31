/* window.c: INIT2's display (two 640x240 double-buffered render pages) and
   the window boxes and tabs the menu screens are drawn with */
#include <sys/types.h>	/* u_char, u_short, u_long */
#include <libgte.h>		/* SVECTOR & co. — libgpu.h needs them */
#include <libgpu.h>		/* drawing environments, primitives, ordering tables */
#include <libetc.h>		/* VSync */
#include "window.h"		/* the window records and this file's declarations */


/* the window boxes' backdrop texture window, and the one that turns it off */
RECT tWinRectOn = {224, 192, 32, 32};
RECT tWinRectOff = {0, 0, 0, 0};

/* commons: the two display buffers, the one being built and the background
   image's texture page; the two DR_TWIN are referenced nowhere */
DB db[2];
DB *cdb;
u_short frameTPage;
DR_TWIN frameTWinOn, frameTWinOff;

/* reset the GPU, set up the two pages (shown 16 lines down, cleared to two
   greys) and take the texture page of the background image */
void InitializeGraphics(void)
{
    RECT rect = {0, 0, 1024, 512};	/* the whole VRAM; initialised, never used, as in the sample */

    ResetGraph(0);
    SetDefDrawEnv(&db[0].drawenv, 0, 0, 640, 240);
    SetDefDispEnv(&db[0].dispenv, 0, 240, 640, 240);
    SetDefDrawEnv(&db[1].drawenv, 0, 240, 640, 240);
    SetDefDispEnv(&db[1].dispenv, 0, 0, 640, 240);
    db[0].dispenv.screen.y = 16;
    db[1].dispenv.screen.y = 16;
    db[0].dispenv.screen.x = 0;
    db[1].dispenv.screen.x = 0;
    db[0].dispenv.screen.h = 240;
    db[1].dispenv.screen.h = 240;
    db[0].dispenv.screen.w = 0;
    db[1].dispenv.screen.w = 0;
    cdb = &db[0];
    SetDispMask(1);
    db[0].drawenv.isbg = 1;
    db[1].drawenv.isbg = 1;
    setRGB0(&db[0].drawenv, 16, 16, 16);
    setRGB0(&db[1].drawenv, 32, 32, 32);
    frameTPage = GetTPage(2, 0, 640, 256);
}




/* empty; nothing calls it */
void DeinitializeGraphics(void)
{
}




/* build a window box over rectangle: a shaded textured face and four edge
   quads inset wide, raised (flag 0) or sunken, linked in its ordering table */
void SetFrameWindow(FRAMEWINDOW *box, RECT *rectangle, int inset, int flag)
{
    int index;

    SetPolyGT4(&box->main);
    box->main.x0 = rectangle->x;
    box->main.y0 = rectangle->y;
    box->main.x1 = rectangle->x + rectangle->w;
    box->main.y1 = rectangle->y;
    box->main.x2 = rectangle->x;
    box->main.y2 = rectangle->y + rectangle->h;
    box->main.x3 = rectangle->x + rectangle->w;
    box->main.y3 = rectangle->y + rectangle->h;
    setRGB0(&box->main, 16, 16, 16);
    setRGB1(&box->main, 144, 144, 144);
    setRGB2(&box->main, 80, 80, 80);
    setRGB3(&box->main, 16, 16, 16);
    box->main.tpage = frameTPage;
    box->main.u0 = 0;
    box->main.v0 = 0;
    box->main.u1 = rectangle->w;
    box->main.v1 = 0;
    box->main.u2 = 0;
    box->main.v2 = rectangle->h;
    box->main.u3 = rectangle->w;
    box->main.v3 = rectangle->h;
    SetTexWindow(&box->tWinOn, &tWinRectOn);
    SetTexWindow(&box->tWinOff, &tWinRectOff);
    for (index = 0; index < 4; index++) {
        SetPolyF4(&box->border[index]);
        SetSemiTrans(&box->border[index], 1);
    }
    /* top */
    box->border[0].x0 = rectangle->x;
    box->border[0].y0 = rectangle->y;
    box->border[0].x1 = rectangle->x + rectangle->w;
    box->border[0].y1 = rectangle->y;
    box->border[0].x2 = rectangle->x + inset;
    box->border[0].y2 = rectangle->y + inset;
    box->border[0].x3 = rectangle->x + rectangle->w - inset;
    box->border[0].y3 = rectangle->y + inset;
    /* right */
    box->border[1].x0 = rectangle->x + rectangle->w;
    box->border[1].y0 = rectangle->y;
    box->border[1].x1 = rectangle->x + rectangle->w;
    box->border[1].y1 = rectangle->y + rectangle->h;
    box->border[1].x2 = rectangle->x + rectangle->w - inset;
    box->border[1].y2 = rectangle->y + inset;
    box->border[1].x3 = rectangle->x + rectangle->w - inset;
    box->border[1].y3 = rectangle->y + rectangle->h - inset;
    /* left */
    box->border[2].x0 = rectangle->x;
    box->border[2].y0 = rectangle->y;
    box->border[2].x1 = rectangle->x + inset;
    box->border[2].y1 = rectangle->y + inset;
    box->border[2].x2 = rectangle->x;
    box->border[2].y2 = rectangle->y + rectangle->h;
    box->border[2].x3 = rectangle->x + inset;
    box->border[2].y3 = rectangle->y + rectangle->h - inset;
    /* bottom */
    box->border[3].x0 = rectangle->x;
    box->border[3].y0 = rectangle->y + rectangle->h;
    box->border[3].x1 = rectangle->x + rectangle->w;
    box->border[3].y1 = rectangle->y + rectangle->h;
    box->border[3].x2 = rectangle->x + inset;
    box->border[3].y2 = rectangle->y + rectangle->h - inset;
    box->border[3].x3 = rectangle->x + rectangle->w - inset;
    box->border[3].y3 = rectangle->y + rectangle->h - inset;
    if (flag == 0) {	/* raised: lit top/left, dark right/bottom */
        setRGB0(&box->border[0], 64, 64, 64);
        setRGB0(&box->border[1], 0, 0, 0);
        setRGB0(&box->border[2], 64, 64, 64);
        setRGB0(&box->border[3], 0, 0, 0);
    } else {		/* sunken */
        setRGB0(&box->border[0], 0, 0, 0);
        setRGB0(&box->border[1], 64, 64, 64);
        setRGB0(&box->border[2], 0, 0, 0);
        setRGB0(&box->border[3], 64, 64, 64);
    }
    ClearOTag(box->orderTable, 8);
    AddPrim(&box->orderTable[0], &box->tWinOn);
    AddPrim(&box->orderTable[1], &box->main);
    AddPrim(&box->orderTable[2], &box->tWinOff);
    for (index = 0; index < 4; index++)
        AddPrim(&box->orderTable[3 + index], &box->border[index]);
}




/* the same frame around a picture taken from texture */
void SetIconWindow(ICONWINDOW *window, RECT *rectangle, int inset, int flag, RECT *texture)
{
    int index;

    SetPolyFT4(&window->main);
    window->main.x0 = rectangle->x;
    window->main.y0 = rectangle->y;
    window->main.x1 = rectangle->x + rectangle->w;
    window->main.y1 = rectangle->y;
    window->main.x2 = rectangle->x;
    window->main.y2 = rectangle->y + rectangle->h;
    window->main.x3 = rectangle->x + rectangle->w;
    window->main.y3 = rectangle->y + rectangle->h;
    setRGB0(&window->main, 128, 128, 128);
    window->main.u0 = texture->x;
    window->main.v0 = texture->y;
    window->main.u1 = texture->x + texture->w;
    window->main.v1 = texture->y;
    window->main.u2 = texture->x;
    window->main.v2 = texture->y + texture->h;
    window->main.u3 = texture->x + texture->w;
    window->main.v3 = texture->y + texture->h;
    window->main.tpage = GetTPage(2, 0, 640, 256);
    for (index = 0; index < 4; index++) {
        SetPolyF4(&window->border[index]);
        SetSemiTrans(&window->border[index], 1);
    }
    /* top */
    window->border[0].x0 = rectangle->x;
    window->border[0].y0 = rectangle->y;
    window->border[0].x1 = rectangle->x + rectangle->w;
    window->border[0].y1 = rectangle->y;
    window->border[0].x2 = rectangle->x + inset;
    window->border[0].y2 = rectangle->y + inset;
    window->border[0].x3 = rectangle->x + rectangle->w - inset;
    window->border[0].y3 = rectangle->y + inset;
    /* right */
    window->border[1].x0 = rectangle->x + rectangle->w;
    window->border[1].y0 = rectangle->y;
    window->border[1].x1 = rectangle->x + rectangle->w;
    window->border[1].y1 = rectangle->y + rectangle->h;
    window->border[1].x2 = rectangle->x + rectangle->w - inset;
    window->border[1].y2 = rectangle->y + inset;
    window->border[1].x3 = rectangle->x + rectangle->w - inset;
    window->border[1].y3 = rectangle->y + rectangle->h - inset;
    /* left */
    window->border[2].x0 = rectangle->x;
    window->border[2].y0 = rectangle->y;
    window->border[2].x1 = rectangle->x + inset;
    window->border[2].y1 = rectangle->y + inset;
    window->border[2].x2 = rectangle->x;
    window->border[2].y2 = rectangle->y + rectangle->h;
    window->border[2].x3 = rectangle->x + inset;
    window->border[2].y3 = rectangle->y + rectangle->h - inset;
    /* bottom */
    window->border[3].x0 = rectangle->x;
    window->border[3].y0 = rectangle->y + rectangle->h;
    window->border[3].x1 = rectangle->x + rectangle->w;
    window->border[3].y1 = rectangle->y + rectangle->h;
    window->border[3].x2 = rectangle->x + inset;
    window->border[3].y2 = rectangle->y + rectangle->h - inset;
    window->border[3].x3 = rectangle->x + rectangle->w - inset;
    window->border[3].y3 = rectangle->y + rectangle->h - inset;
    if (flag == 0) {	/* raised: lit top/left, dark right/bottom */
        setRGB0(&window->border[0], 128, 128, 128);
        setRGB0(&window->border[1], 0, 0, 0);
        setRGB0(&window->border[2], 128, 128, 128);
        setRGB0(&window->border[3], 0, 0, 0);
    } else {		/* sunken */
        setRGB0(&window->border[0], 0, 0, 0);
        setRGB0(&window->border[1], 128, 128, 128);
        setRGB0(&window->border[2], 0, 0, 0);
        setRGB0(&window->border[3], 128, 128, 128);
    }
    ClearOTag(window->orderTable, 6);
    AddPrim(&window->orderTable[0], &window->main);
    for (index = 0; index < 4; index++)
        AddPrim(&window->orderTable[1 + index], &window->border[index]);
}




/* a window box with a 32x16 picture at its top right */
void SetStdWindow(STDWINDOW *tab, RECT *rectangle, int inset, int flag, RECT *texture)
{
    RECT inner;

    SetFrameWindow(&tab->frame, rectangle, inset, flag);
    inner.x = rectangle->x + rectangle->w - inset - 32;
    inner.y = rectangle->y + inset;
    inner.w = 32;
    inner.h = 16;
    SetIconWindow(&tab->icon, &inner, inset, flag, texture);
    ClearOTag(tab->orderTable, 3);
    AddPrims(&tab->orderTable[0], &tab->frame.orderTable[0], &tab->frame.orderTable[7]);
    AddPrims(&tab->orderTable[1], &tab->icon.orderTable[0], &tab->icon.orderTable[5]);
}




/* the icon window: a box with the icon pane centred across and two thirds
   of the way down */
void SetOKWindow(OKWINDOW *window, RECT *rectangle, int inset, int flag, RECT *texture)
{
    RECT inner;

    inner.w = texture->w;
    inner.h = texture->h;
    inner.x = rectangle->x + (rectangle->w - inner.w) / 2;
    inner.y = rectangle->y + (rectangle->h - inner.h) / 3 * 2;
    SetFrameWindow(&window->frame, rectangle, inset, flag);
    SetIconWindow(&window->okIcon, &inner, 3, 0, texture);
    ClearOTag(window->orderTable, 3);
    AddPrims(&window->orderTable[0], &window->frame.orderTable[0], &window->frame.orderTable[7]);
    AddPrims(&window->orderTable[1], &window->okIcon.orderTable[0], &window->okIcon.orderTable[5]);
}




/* link a box into the page's ordering table after depth */
void DrawFrameWindow(FRAMEWINDOW *box, int depth)
{
    AddPrims(cdb->orderTable + depth + 1, &box->orderTable[0], &box->orderTable[7]);
}




/* link a tab into the page's ordering table at depth */
void DrawStdWindow(STDWINDOW *tab, int depth)
{
    AddPrims(&cdb->orderTable[depth], &tab->orderTable[0], &tab->orderTable[2]);
}




/* the same as DrawStdWindow (a second copy of it), used for the card
   icon window */
void DrawOKMessageWindow(OKWINDOW *tab, int depth)
{
    AddPrims(&cdb->orderTable[depth], &tab->orderTable[0], &tab->orderTable[2]);
}




/* wait for the drawing and the vertical sync, then switch pages */
void SwapBuffers(void)
{
    DB *next;

    DrawSync(0);
    VSync(0);
    next = &db[0];
    if (cdb == next)
        next++;
    cdb = next;
    PutDispEnv(&next->dispenv);
    PutDrawEnv(&cdb->drawenv);
}




/* clear the page's ordering table, back to front */
void ClearOrderTable(void)
{
    ClearOTagR(cdb->orderTable, 1024);
}




/* draw the page's ordering table */
void DrawOrderTable(void)
{
    DrawOTag(&cdb->orderTable[1023]);
}
