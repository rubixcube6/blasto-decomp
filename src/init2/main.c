/* main.c, INIT2.EXE: a development memory-card manager and dongle tool that
 * nothing on the retail disc launches.  This file holds the main loop, the
 * menu states (their primitives, text and pad input) and the dongle editor.
 * The program's other files: card.c (the memory card), window.c (the
 * display and the window records), dongle.c (the dongle file), dongread.c
 * (DONGLE.NFO), asc2sjis.c (Shift-JIS), loader.c (the program loader) and
 * datafile.asm (the background image). */
#include <sys/types.h>	/* u_char, u_short, u_int, u_long */
#include <kernel.h>		/* struct DIRENTRY */
#include <convert.h>		/* atoi */
#include <libetc.h>		/* PadInit, PadRead, PAD*, ResetCallback */
#include <libgte.h>		/* SVECTOR & co. — libgpu.h needs them */
#include <libgpu.h>		/* primitive macros and calls, fonts, kanji */
#include <stdio.h>		/* printf, sprintf */
#include <string.h>		/* strcpy (via strings.h) */
#include "card.h"		/* the memory card */
#include "dongle.h"		/* the dongle file */
#include "window.h"		/* the display and windows */
#include "dongread.h"		/* the records of DONGLE.NFO */

/* GetInput's value when no button is newly pressed */
#define no_command 99
/* columns of each editor field: title, company, person, date, key */
const int DONGLE_WIDTH[5] = {20, 20, 20, 8, 1};

/* forward declarations (defined below; the other files' come from their headers) */
void FillOrderTable(void);
void DrawMainWindow(void);
void DrawInsertCardWindow(void);
void DrawMainMenuWindow(void);
void DrawCreateDongleWindow(void);
void DrawCheckDongleWindow(void);
void DrawMemoryCardOptionsWindow(void);
void DrawFileContentsWindow(void);
void DisplayFileContents(int offset);
void DisplayFileList(void);
void DrawFileSelectionBar(void);
void DisplayCreateDongleList(void);
void DisplayCheckDongleList(void);
void DrawCharSelectionBar(void);
void InitializeOptionsGraphics(void);
void InitializeWindows(void);
void SetShadedOption(POLY_FT4 *primitive);
void ResetShadedOption(POLY_FT4 *primitive);
int GetInput(void);
int ProcessInput(int command);
void ProcessErrorInCardInput(int command);
void ProcessMainMenuInput(int command);
void ProcessCreateDongleInput(int command);
void ProcessCheckDongleInput(int command);
void ProcessMemoryCardOptionsInput(int command);
void ProcessViewFileContentsInput(int command);
int DecreaseCharacter(u_char *character);
int IncreaseCharacter(u_char *character);
void DecreaseNumber(u_char *character);
void IncreaseNumber(u_char *character);


/* the 22 background quads: one screen rectangle and one texture rectangle
   each (x, y, w, h); InitializeWindows also reads texture rectangles
   2, 5 and 9 */
static RECT otXY[22] = {190, 21, 255, 28, 0, 0, 32, 32, 0, 0, 32, 32, 0, 0, 32, 32, 0, 0, 32, 32, 0, 0, 50, 20, 0, 0, 50, 20, 0, 0, 50, 20, 190, 135, 255, 15, 190, 135, 213, 15, 230, 100, 195, 14, 215, 130, 230, 14, 205, 160, 251, 14, 170, 82, 110, 14, 170, 102, 116, 14, 170, 122, 114, 14, 170, 142, 36, 14, 170, 162, 26, 14, 220, 190, 200, 32, 60, 205, 108, 16, 190, 205, 174, 16, 230, 130, 180, 14};
static RECT otUV[22] = {0, 0, 255, 28, 1, 238, 17, 17, 16, 238, 17, 17, 32, 238, 17, 17, 48, 238, 17, 17, 0, 236, 60, 19, 58, 236, 70, 19, 124, 236, 64, 19, 0, 27, 255, 15, 0, 41, 213, 15, 0, 56, 195, 14, 0, 70, 230, 14, 0, 84, 251, 14, 119, 116, 110, 14, 1, 101, 116, 14, 1, 116, 114, 14, 127, 101, 36, 14, 182, 101, 26, 14, 0, 152, 200, 32, 0, 221, 108, 16, 0, 204, 174, 16, 0, 132, 180, 14};
DONGLE_INFO dongleInfo = {"TITLE NAME          ", "COMPANY NAME        ",
                                 "PERSONS NAME        ", "10/10/96"};

static int options = 0;		/* unreferenced */
/* 0 no card, 1 new or unreadable card, 2 main menu, 3 directory, 4 hex
   viewer, 5 dongle editor, 6 dongle check */
static int status = 0;
static int shade = 0;		/* unreferenced */
static int shadeV = 2;		/* unreferenced */
static int choice = 0;
static int fileChoice = 0;
static int dongleInputChoiceLine = 0;
static int dongleInputChoiceChar = 0;
static int dongleFound = 0;
long fileOffset = 0;
int overRide = 0;
char keyStr[4] = "1";
int key = 0;
int currentDongleInfo = 0;
int dongleFileInfoCount = 0;
/* the font stream numbers */
static long fileList;
static long fileInfo;
static long fileKanji;
static long fileContents;

/* the background quads (0 the frame, 8 the title, 9 the card bar, 10-12 the
   menu items, 13-18 the editor's, 19-20 the directory's, 21 "no dongle"),
   the directory and editor cursors, and the window boxes and tabs */
static POLY_FT4 optionsPoly[22];
static POLY_F4 fileSelectionBar;
static POLY_F4 dongleCharSelectionBar;
static FRAMEWINDOW mainWindow[2];
static FRAMEWINDOW insertCardWindow;
static FRAMEWINDOW mainMenuWindow;
static FRAMEWINDOW fileListWindow;
static FRAMEWINDOW fileInfoWindow;
static FRAMEWINDOW fileKanjiWindow;
static STDWINDOW createDongleWindow;
static STDWINDOW checkDongleWindow;
static STDWINDOW memoryCardOptionsWindow;
static STDWINDOW fileContentsWindow;
static OKWINDOW okWindow;

/* a common: 128 KB, of which the first 16 KB are read */
char cardBuffer[131072];

/* set up the card, the display and the primitives, then each frame: poll
   the card (which picks the menu state), draw the state, and hand the pad's
   command to it */
void main(void)
{
    int first;
    RECT rect, rect2;	/* unused, as in the DONGLE sample; retail's frame holds them */

    ResetCallback();
    first = 1;
    PadInit(0);
    InitializeCardAndEvents();
    InitializeGraphics();
    InitializeOptionsGraphics();
    InitializeWindows();
    for (;;) {
        DrawSync(0);
        switch (GetCardStatus(0)) {
        case 3:
            status = 0;
            overRide = 0;
            first = 1;
            break;
        case 1:
        case 2:
            if (!overRide) {
                status = 1;
                break;
            }
            /* fall through */
        case 0:
            if (first == 1) {
                status = 2;
                dongleFound = 0;
                cardDataLoaded = 0;
                UpdateFileInfo();
                if (ReadDongleInfoFromFile("DONGLE.NFO")) {
                    printf("Dongle File Read OK\n");
                    dongleFileInfoCount = GetDongleFileInfoCount();
                } else {
                    printf("Error Reading Dongle File\n");
                }
                fileChoice = 0;
            }
            first = 0;
            break;
        }
        ClearOrderTable();
        FillOrderTable();
        DrawOrderTable();
        switch (status) {
        case 3:
            DisplayFileList();
            break;
        case 5:
            DisplayCreateDongleList();
            break;
        case 6:
            DisplayCheckDongleList();
            break;
        case 4:
            DisplayFileContents(fileOffset);
            break;
        }
        ProcessInput(GetInput());
        SwapBuffers();
    }
}

/* add the frame and the current state's boxes and quads to the page */
void FillOrderTable(void)
{
    static int count = 0;	/* unreferenced */

    DrawMainWindow();
    switch (status) {
    case 0:
        DrawInsertCardWindow();
        break;
    case 1:
        DrawOKMessageWindow(&okWindow, 10);
        AddPrim(&cdb->orderTable[5], &optionsPoly[9]);
        break;
    case 2:
        DrawMainMenuWindow();
        break;
    case 5:
        DrawCreateDongleWindow();
        break;
    case 6:
        DrawCheckDongleWindow();
        break;
    case 3:
        DrawMemoryCardOptionsWindow();
        break;
    case 4:
        DrawFileContentsWindow();
        break;
    }
}




/* the screen frame: the two outer boxes and background quad 0 */
void DrawMainWindow(void)
{
    DrawFrameWindow(&mainWindow[0], 130);
    DrawFrameWindow(&mainWindow[1], 100);
    AddPrim(&cdb->orderTable[80], &optionsPoly[0]);
}




/* state 0, no card: the title box and its pulsing quad */
void DrawInsertCardWindow(void)
{
    POLY_FT4 *quad = &optionsPoly[8];

    DrawFrameWindow(&insertCardWindow, 50);
    SetShadedOption(quad);
    AddPrim(&cdb->orderTable[40], quad);
}




/* state 2, the main menu: three quads, the chosen one pulsing */
void DrawMainMenuWindow(void)
{
    DrawFrameWindow(&mainMenuWindow, 50);
    switch (choice) {
    case 0:
        SetShadedOption(&optionsPoly[10]);
        break;
    case 1:
        SetShadedOption(&optionsPoly[11]);
        break;
    case 2:
        SetShadedOption(&optionsPoly[12]);
        break;
    }
    AddPrim(&cdb->orderTable[40], &optionsPoly[10]);
    AddPrim(&cdb->orderTable[30], &optionsPoly[11]);
    AddPrim(&cdb->orderTable[20], &optionsPoly[12]);
}




/* state 5, the dongle editor: its tab and six quads */
void DrawCreateDongleWindow(void)
{
    POLY_FT4 *quads = &optionsPoly[13];

    DrawStdWindow(&createDongleWindow, 50);
    AddPrim(&cdb->orderTable[40], &quads[0]);
    AddPrim(&cdb->orderTable[35], &quads[1]);
    AddPrim(&cdb->orderTable[30], &quads[2]);
    AddPrim(&cdb->orderTable[20], &quads[3]);
    AddPrim(&cdb->orderTable[15], &quads[4]);
    AddPrim(&cdb->orderTable[10], &quads[5]);
}




/* state 6, the dongle check: its tab */
void DrawCheckDongleWindow(void)
{
    DrawStdWindow(&checkDongleWindow, 50);
}




/* state 3, the card directory: its tab and two quads */
void DrawMemoryCardOptionsWindow(void)
{
    POLY_FT4 *quads = &optionsPoly[19];

    DrawStdWindow(&memoryCardOptionsWindow, 50);
    AddPrim(&cdb->orderTable[40], &quads[0]);
    AddPrim(&cdb->orderTable[30], &quads[1]);
}




/* state 4, the hex viewer: its tab */
void DrawFileContentsWindow(void)
{
    DrawStdWindow(&fileContentsWindow, 50);
}



/* the hex viewer: 13 lines of 16 bytes of the save buffer from offset,
   each with its characters (values under 20 shown as blanks) */
void DisplayFileContents(int offset)
{
    char hex[8];
    u_char row[17];
    int line;
    int column;

    row[16] = 0;
    FntLoad(640, 0);
    fileContents = FntOpen(57, 80, 525, 112, 2, 1024);
    FntPrint(fileContents, "~c555Offset ~c777%d~c555/~c777%d\n", offset, 8192);
    for (line = 0; line < 13; line++) {
        FntPrint(fileContents, "~c006");
        for (column = 0; column < 16; column++) {
            sprintf(hex, "%.2x", fileBuffer[offset]);
            FntPrint(fileContents, "%s ", hex);
            row[column] = fileBuffer[offset];
            if (row[column] < 20)
                row[column] = ' ';
            offset++;
        }
        FntPrint(fileContents, " ~c060%s\n", row);
    }
    FntFlush(fileContents);
}




/* the directory screen: the file names, the chosen file's entry and save
   header (the title also in kanji when it is Shift-JIS), and the bar */
void DisplayFileList(void)
{
    char line[80];
    int index;

    FntLoad(640, 0);
    fileList = FntOpen(52, 72, 196, 126, 2, 500);
    fileInfo = FntOpen(262, 72, 304, 86, 2, 256);
    DrawFrameWindow(&fileListWindow, 30);
    DrawFrameWindow(&fileInfoWindow, 30);
    DrawFrameWindow(&fileKanjiWindow, 30);
    for (index = 0; index < fileCount; index++) {
        sprintf(line, "~c080 %s\n", dirEntries[index].name);
        FntPrint(fileList, line);
    }
    if (fileCount > 0) {
        FntPrint(fileInfo, "~c555Size         ~c080%d bytes\n", dirEntries[fileChoice].size);
        FntPrint(fileInfo, "~c555Head         ~c080%d\n", dirEntries[fileChoice].head);
        FntPrint(fileInfo, "~c555Attr (HEX)   ~c080%x\n\n", dirEntries[fileChoice].attr);
        FntPrint(fileInfo, "~c555Magic        ~c080%c%c\n", fileHeader[fileChoice].magic[0], fileHeader[fileChoice].magic[1]);
        FntPrint(fileInfo, "~c555Type (HEX)   ~c080%x\n", fileHeader[fileChoice].type);
        FntPrint(fileInfo, "~c555Block Entry  ~c080%d\n", fileHeader[fileChoice].blockEntry);
        FntPrint(fileInfo, "~c555Title (ASCII)\n~c080%s\n", fileHeader[fileChoice].title);
        if (fileHeader[fileChoice].title[0] == 0x82)	/* Shift-JIS title */
            KanjiFntPrint(fileKanji, "%s\n", fileHeader[fileChoice].title);
        else
            KanjiFntPrint(fileKanji, "~pInvalid Kanji Text!!!\n");
    }
    KanjiFntFlush(fileKanji);
    FntFlush(fileList);
    FntFlush(fileInfo);
    DrawFileSelectionBar();
}




/* the selection bar of the directory list: one 8-pixel row, 2 inside the box */
void DrawFileSelectionBar(void)
{
    RECT cursor;

    setRECT(&cursor, fileListWindow.main.x0 + 2, fileListWindow.main.y0 + 2 + fileChoice * 8,
            fileListWindow.main.x3 - fileListWindow.main.x0 - 4, 8);
    setXYWH(&fileSelectionBar, cursor.x, cursor.y, cursor.w, cursor.h);
    DrawPrim(&fileSelectionBar);
}




/* list the card's files, read each file's save header, and look for the
   dongle file */
void UpdateFileInfo(void)
{
    int index;

    GetFileDirectoryFromCard(0, dirEntries);
    for (index = 0; index < fileCount; index++)
        GetFileHeaderFromCard(0, dirEntries[index].name, &fileHeader[index]);
    GetDongleFileInfoFromCard(0);
}




/* the dongle editor's text: the four fields, the key, and the record number
   out of the number of records */
void DisplayCreateDongleList(void)
{
    int window0, window1, window2, window3, window4, window5;

    FntLoad(640, 0);
    window0 = FntOpen(320, 85, 160, 8, 2, 30);
    window1 = FntOpen(320, 105, 160, 8, 2, 30);
    window2 = FntOpen(320, 125, 160, 8, 2, 30);
    window3 = FntOpen(320, 145, 64, 8, 2, 40);
    window4 = FntOpen(320, 165, 8, 8, 2, 5);
    FntPrint(window0, "~c080%s", dongleInfo.titleName);
    FntPrint(window1, "~c080%s", dongleInfo.companyName);
    FntPrint(window2, "~c080%s", dongleInfo.personName);
    FntPrint(window3, "~c080%c%c~c444/~c080%c%c~c444/~c080%c%c", dongleInfo.date[0], dongleInfo.date[1],
             dongleInfo.date[3], dongleInfo.date[4], dongleInfo.date[6], dongleInfo.date[7]);
    FntPrint(window4, "~c080%s", keyStr);
    FntFlush(window0);
    FntFlush(window1);
    FntFlush(window2);
    FntFlush(window3);
    FntFlush(window4);
    window5 = FntOpen(270, 65, 90, 8, 2, 30);
    FntPrint(window5, "~c444Dongle ~c880%d~c444/~c660%d", currentDongleInfo, dongleFileInfoCount);
    FntFlush(window5);
    DrawCharSelectionBar();
}



/* the dongle check screen: check the key typed and show the record found */
void DisplayCheckDongleList(void)
{
    /* unused, as in the DONGLE sample; retail's frame holds it */
    char buffer[8192];
    int window;
    DONGLE_INFO *information;
    FntLoad(640, 0);
    information = &dongleFileInfo;
    key = keyStr[0] - '0';
    if (!CheckForDongle(0, information, key)) {
        printf("Dongle Found\n");
        window = FntOpen(155, 110, 330, 56, 2, 255);
        FntPrint(window, "~c666Key [%c]\n\n", keyStr[0]);
        FntPrint(window, " ~c555Name of Title     ~c080%s\n", information->titleName);
        FntPrint(window, " ~c555Company Name      ~c080%s\n", information->companyName);
        FntPrint(window, " ~c555Name of Person    ~c080%s\n", information->personName);
        FntPrint(window, " ~c555Date              ~c080%s\n", information->date);
        FntFlush(window);
    } else {
        printf("Dongle Not Found\n");
        DrawPrim(&optionsPoly[21]);
    }
}



/* the editor's cursor: an 8x8 square after the column on the field's line,
   bright for the second half of every 25 frames */
void DrawCharSelectionBar(void)
{
    static int delay = 0;
    RECT cursor;

    cursor.w = 8;
    cursor.h = 8;
    cursor.x = dongleInputChoiceChar * 8 + 320;
    switch (dongleInputChoiceLine) {
    case 0: cursor.y = 85; break;
    case 1: cursor.y = 105; break;
    case 2: cursor.y = 125; break;
    case 3: cursor.y = 145; break;
    case 4: cursor.y = 165; break;
    }
    delay++;
    setXYWH(&dongleCharSelectionBar, cursor.x, cursor.y, cursor.w, cursor.h);
    if (delay % 25 * 2 >= 25) {
        setRGB0(&dongleCharSelectionBar, 144, 144, 144);
    } else {
        setRGB0(&dongleCharSelectionBar, 64, 64, 64);
    }
    DrawPrim(&dongleCharSelectionBar);
}



/* upload the background image to VRAM and build the 22 textured quads */
void InitializeOptionsGraphics(void)
{
    RECT rectangle;
    int index;
    u_short tpage;

    setRECT(&rectangle, 640, 256, 256, 256);
    LoadImage(&rectangle, dongleTim + 5);
    tpage = GetTPage(2, 0, 640, 256);
    for (index = 0; index < 22; index++) {
        SetPolyFT4(&optionsPoly[index]);
        setRGB0(&optionsPoly[index], 128, 128, 128);
        setXYWH(&optionsPoly[index], otXY[index].x, otXY[index].y,
                otXY[index].w, otXY[index].h);
        setUVWH(&optionsPoly[index], otUV[index].x, otUV[index].y,
                otUV[index].w, otUV[index].h);
        optionsPoly[index].tpage = tpage;
        SetSemiTrans(&optionsPoly[index], 0);
        SetShadeTex(&optionsPoly[index], 0);
    }
}




/* build every window box and tab, the kanji font window, the two cursor
   polygons, and place the card bar quad (9) in the last tab */
void InitializeWindows(void)
{
    RECT rectangle;
    POLY_F4 *cursor;
    int x, y;

    setRECT(&rectangle, 0, 0, 640, 480);
    SetFrameWindow(&mainWindow[0], &rectangle, 4, 0);
    setRECT(&rectangle, 40, 20, 560, 30);
    SetFrameWindow(&mainWindow[1], &rectangle, 1, 1);
    setRECT(&rectangle, 150, 100, 340, 90);
    SetFrameWindow(&insertCardWindow, &rectangle, 1, 0);
    setRECT(&rectangle, 130, 80, 380, 130);
    SetOKWindow(&okWindow, &rectangle, 1, 0, &otUV[5]);
    setRECT(&rectangle, 110, 60, 400, 150);
    SetFrameWindow(&mainMenuWindow, &rectangle, 1, 0);
    setRECT(&rectangle, 80, 60, 480, 170);
    SetStdWindow(&createDongleWindow, &rectangle, 1, 0, &otUV[2]);
    setRECT(&rectangle, 100, 100, 440, 75);
    SetStdWindow(&checkDongleWindow, &rectangle, 1, 0, &otUV[2]);
    setRECT(&rectangle, 30, 60, 580, 170);
    SetStdWindow(&memoryCardOptionsWindow, &rectangle, 1, 0, &otUV[2]);
    setRECT(&rectangle, 50, 70, 200, 130);
    SetFrameWindow(&fileListWindow, &rectangle, 2, 1);
    setRECT(&rectangle, 260, 70, 310, 90);
    SetFrameWindow(&fileInfoWindow, &rectangle, 2, 1);
    setRECT(&rectangle, 260, 165, 310, 35);
    SetFrameWindow(&fileKanjiWindow, &rectangle, 2, 1);
    fileKanji = KanjiFntOpen(262, 167, 304, 31, 768, 0, 640, 190, 2, 100);
    setRECT(&rectangle, 50, 60, 540, 136);
    SetStdWindow(&fileContentsWindow, &rectangle, 1, 0, &otUV[2]);

    cursor = &fileSelectionBar;
    SetPolyF4(cursor);
    setRGB0(cursor, 128, 128, 128);
    setSemiTrans(cursor, 1);
    setXYWH(cursor, 52, 92, 8, 126);
    cursor = &dongleCharSelectionBar;
    SetPolyF4(cursor);
    setRGB0(cursor, 128, 128, 128);
    setSemiTrans(cursor, 1);
    setXYWH(cursor, 40, 40, 8, 8);

    /* the card bar texture, centred across and a third of the way down the dump tab */
    x = rectangle.x + (rectangle.w - otUV[9].w) / 2;
    y = rectangle.y + (rectangle.h - otUV[9].h) / 3;
    setXYWH(&optionsPoly[9], x, y, otUV[9].w, otUV[9].h);
}




/* step the pulse brightness (turning round at 50 and 200) onto a quad */
void SetShadedOption(POLY_FT4 *primitive)
{
    static int shade = 128;
    static int shadeV = 8;

    if (shade + shadeV < 50 || shade + shadeV > 200)
        shadeV = -shadeV;
    shade += shadeV;
    setRGB0(primitive, shade, shade, shade);
}




/* back to the plain brightness */
void ResetShadedOption(POLY_FT4 *primitive)
{
    setRGB0(primitive, 128, 128, 128);
}



/* the pad as one command, 1-14 (see ProcessCreateDongleInput); no_command for none, and
   for four frames after a command */
int GetInput(void)
{
    static int delay = 0;
    int pad, menu, command;

    if (delay > 0) {
        delay += 1;
        if (delay >= 5)
            delay = 0;
        return no_command;
    }
    pad = PadRead(1);
    menu = pad & PADselect;
    command = menu ? 0 : no_command;
    if (pad & PADLup)    command = 1;
    if (pad & PADLdown)  command = 2;
    if (pad & PADLleft)  command = 3;
    if (pad & PADLright) command = 4;
    if (pad & PADRup)    command = 5;
    if (pad & PADRleft)  command = 6;
    if (pad & PADRdown)  command = 7;
    if (pad & PADRright) command = 8;
    if (menu)            command = 9;
    if (pad & PADstart)  command = 10;
    if (pad & PADL1)     command = 11;
    if (pad & PADL2)     command = 12;
    if (pad & PADR1)     command = 13;
    if (pad & PADR2)     command = 14;
    if (command != no_command)
        delay = 1;
    return command;
}



/* hand the command to the current state, then tint the menu quad that was
   pulsing last frame */
int ProcessInput(int command)
{
    static int lastChoice = 0;

    if (command == no_command)
        return 0;
    switch (status) {
    case 1: ProcessErrorInCardInput(command); break;
    case 2: ProcessMainMenuInput(command); break;
    case 3: ProcessMemoryCardOptionsInput(command); break;
    case 5: ProcessCreateDongleInput(command); break;
    case 6: ProcessCheckDongleInput(command); break;
    case 4: ProcessViewFileContentsInput(command); break;
    }
    ResetShadedOption(&optionsPoly[10 + lastChoice]);
    lastChoice = choice;
    return 0;
}


/* state 1, a new or unreadable card: Rright (8) goes on */
void ProcessErrorInCardInput(int command)
{
    if (command == 8) {
        overRide = 1;
    }
}


/* state 2, the main menu: up (1) and down (2) choose, Rdown (7) opens the
   editor, the check or the directory */
void ProcessMainMenuInput(int command)
{
    switch (command) {
    case 1:
        if (choice > 0)
            choice--;
        break;
    case 2:
        if (choice < 2)
            choice++;
        break;
    case 7:
        if (choice == 0)
            status = 5;
        if (choice == 1)
            status = 6;
        if (choice == 2)
            status = 3;
        break;
    }
}




/* the dongle editor.  GetInput's commands: 1-4 move the cursor (up, down,
   left, right; the date's slashes are skipped), 5 leaves, 6 / 8 step the
   character under it back / on, 11 / 13 step it several times, 12 / 14 show
   the previous / next record, 10 writes the dongle file to the card. */
void ProcessCreateDongleInput(int command)
{
    int step;

    switch (command) {
    case 1:
        if (dongleInputChoiceLine > 0) {
            dongleInputChoiceLine--;
            if (dongleInputChoiceChar > DONGLE_WIDTH[dongleInputChoiceLine] - 1)
                dongleInputChoiceChar = DONGLE_WIDTH[dongleInputChoiceLine] - 1;
        }
        break;
    case 2:
        if (dongleInputChoiceLine < 4) {
            dongleInputChoiceLine++;
            if (dongleInputChoiceChar > DONGLE_WIDTH[dongleInputChoiceLine] - 1)
                dongleInputChoiceChar = DONGLE_WIDTH[dongleInputChoiceLine] - 1;
            if (dongleInputChoiceLine == 3 && dongleInfo.date[dongleInputChoiceChar] == '/')
                dongleInputChoiceChar--;
        }
        break;
    case 3:
        if (dongleInputChoiceChar > 0)
            dongleInputChoiceChar--;
        if (dongleInputChoiceLine == 3 && dongleInfo.date[dongleInputChoiceChar] == '/')
            dongleInputChoiceChar--;
        break;
    case 4:
        if (dongleInputChoiceChar < DONGLE_WIDTH[dongleInputChoiceLine] - 1)
            dongleInputChoiceChar++;
        if (dongleInputChoiceLine == 3 && dongleInfo.date[dongleInputChoiceChar] == '/')
            dongleInputChoiceChar++;
        break;
    case 6:
        switch (dongleInputChoiceLine) {
        case 0: DecreaseCharacter(dongleInfo.titleName + dongleInputChoiceChar); break;
        case 1: DecreaseCharacter(dongleInfo.companyName + dongleInputChoiceChar); break;
        case 2: DecreaseCharacter(dongleInfo.personName + dongleInputChoiceChar); break;
        case 3: DecreaseNumber(dongleInfo.date + dongleInputChoiceChar); break;
        case 4: DecreaseNumber(keyStr + dongleInputChoiceChar); break;
        }
        break;
    case 8:
        switch (dongleInputChoiceLine) {
        case 0: IncreaseCharacter(dongleInfo.titleName + dongleInputChoiceChar); break;
        case 1: IncreaseCharacter(dongleInfo.companyName + dongleInputChoiceChar); break;
        case 2: IncreaseCharacter(dongleInfo.personName + dongleInputChoiceChar); break;
        case 3: IncreaseNumber(dongleInfo.date + dongleInputChoiceChar); break;
        case 4: IncreaseNumber(keyStr + dongleInputChoiceChar); break;
        }
        break;
    case 11:
        switch (dongleInputChoiceLine) {
        case 0:
            for (step = 0; step < 6; step++)
                DecreaseCharacter(dongleInfo.titleName + dongleInputChoiceChar);
            break;
        case 1:
            for (step = 0; step < 6; step++)
                DecreaseCharacter(dongleInfo.companyName + dongleInputChoiceChar);
            break;
        case 2:
            for (step = 0; step < 6; step++)
                DecreaseCharacter(dongleInfo.personName + dongleInputChoiceChar);
            break;
        case 3:
            for (step = 0; step < 4; step++)
                DecreaseNumber(dongleInfo.date + dongleInputChoiceChar);
            break;
        case 4:
            for (step = 0; step < 4; step++)
                DecreaseNumber(keyStr + dongleInputChoiceChar);
            break;
        }
        break;
    case 13:
        switch (dongleInputChoiceLine) {
        case 0:
            for (step = 0; step < 6; step++)
                IncreaseCharacter(dongleInfo.titleName + dongleInputChoiceChar);
            break;
        case 1:
            for (step = 0; step < 6; step++)
                IncreaseCharacter(dongleInfo.companyName + dongleInputChoiceChar);
            break;
        case 2:
            for (step = 0; step < 6; step++)
                IncreaseCharacter(dongleInfo.personName + dongleInputChoiceChar);
            break;
        case 3:
            for (step = 0; step < 4; step++)
                IncreaseNumber(dongleInfo.date + dongleInputChoiceChar);
            break;
        case 4:
            for (step = 0; step < 4; step++)
                IncreaseNumber(keyStr + dongleInputChoiceChar);
            break;
        }
        break;
    case 12:
        currentDongleInfo--;
        if (currentDongleInfo > 0) {
            GetDongleInfo(&dongleInfo, &key, currentDongleInfo);
            sprintf(keyStr, "%d", key);
        } else {
            strcpy(dongleInfo.titleName, "                    ");
            strcpy(dongleInfo.personName, "                    ");
            strcpy(dongleInfo.companyName, "                    ");
            strcpy(dongleInfo.date, "15/10/96");
            currentDongleInfo = 0;
            key = 0;
            sprintf(keyStr, "%d", 0);
        }
        break;
    case 14:
        currentDongleInfo++;
        if (GetDongleInfo(&dongleInfo, &key, currentDongleInfo))
            sprintf(keyStr, "%d", key);
        else
            currentDongleInfo--;
        break;
    case 10:
        key = atoi(keyStr);
        CreateDongle(0, &dongleInfo, key);
        GetCardData(0, cardBuffer);
        status = 2;
        break;
    case 5:
        status = 2;
        break;
    }
}



/* state 6, the check: left (3) and right (4) step the key, 5 leaves */
void ProcessCheckDongleInput(int command)
{
    switch (command) {
    case 5:
        status = 2;
        break;
    case 3:
        DecreaseNumber(keyStr);
        break;
    case 4:
        IncreaseNumber(keyStr);
        break;
    }
}



/* state 3, the directory: 2 / 1 move, 6 deletes the file, 8 opens it in the
   hex viewer, 5 leaves */
void ProcessMemoryCardOptionsInput(int command)
{
    switch (command) {
    case 5:
        status = 2;
        break;
    case 2:
        if (fileChoice < fileCount - 1)
            fileChoice = fileChoice + 1;
        break;
    case 6:
        if (fileCount <= 0)
            break;
        DeleteFileFromCard(0, dirEntries[fileChoice].name);
        UpdateFileInfo();
        /* fall through */
    case 1:
        if (fileChoice > 0)
            fileChoice = fileChoice - 1;
        break;
    case 8:
        ReadFileBlocking(0, dirEntries[fileChoice].name, 1, fileBuffer);
        status = 4;
        break;
    }
}



/* state 4, the hex viewer: 1 / 2 page by 128 bytes, 3 / 4 by 1024, 5 leaves */
void ProcessViewFileContentsInput(int command)
{
    switch (command) {
    case 5:
        status = 3;
        break;
    case 1: {
        int page = fileOffset - 128;
        if (page >= 0)
            fileOffset = page;
        else
            fileOffset = 0;
        break;
    }
    case 2: {
        int page = fileOffset + 128;
        if (page < 8191)
            fileOffset = page;
        else
            fileOffset = 8063;
        break;
    }
    case 4: {
        int page = fileOffset + 1024;
        if (page < 8191)
            fileOffset = page;
        else
            fileOffset = 7167;
        break;
    }
    case 3: {
        int page = fileOffset - 1024;
        if (page >= 0)
            fileOffset = page;
        else
            fileOffset = 0;
        break;
    }
    }
}




/* step a character back through space, A-Z and 0-9 */
int DecreaseCharacter(u_char *character)
{
    u_char current = *character;

    if ((current >= 'B' && current <= 'Z') || (current >= '1' && current <= '9'))
        *character = current - 1;
    else if (current == 'A')
        *character = ' ';
    else if (current == '0')
        *character = 'Z';
    return 0;
}




/* step a character on through the same cycle */
int IncreaseCharacter(u_char *character)
{
    u_char current = *character;

    if ((current >= 'A' && current <= 'Y') || (current >= '0' && current <= '8'))
        *character = current + 1;
    else if (current == ' ')
        *character = 'A';
    else if (current == 'Z')
        *character = '0';
    return 0;
}




/* one digit down, stopping at 0 */
void DecreaseNumber(u_char *character)
{
    u_char current = *character;
    if (current > '0')
        *character = current - 1;
}




/* one digit up, stopping at 9 */
void IncreaseNumber(u_char *character)
{
    u_char current = *character;
    if (current < '9')
        *character = current + 1;
}
