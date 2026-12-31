/* card.h: the memory-card layer (card.c), and the data every file that includes this header
   gets its own copy of */
#ifndef CARD_H
#define CARD_H

#include <sys/types.h>	/* u_char, u_short, u_long */
#include <kernel.h>		/* struct DIRENTRY */

/* the first 512 bytes of a save file on the memory card */
typedef struct {
    char magic[2];		/* "SC" */
    char type;
    char blockEntry;		/* 8 KB blocks the file takes */
    char title[64];		/* Shift-JIS */
    char reserved[28];
    char clut[32];
    char icons[3][128];
} FILE_HEADER;

/* the card state messages, unread.  Static in this header: main.c, card.c and
   dongle.c each hold a copy (three equal tables in retail's .data) */
static char *cardMsg[] = {"CARD FORMATTED", "CARD UNFORMATTED", "BAD CARD", "NO CARD FOUND"};

/* the eight card events (software, then hardware), also static here: card.c
   uses its eight words of .sbss; main.c's and dongle.c's 32 bytes are never
   referenced */
static u_long ev0, ev1, ev2, ev3;
static u_long ev10, ev11, ev12, ev13;

void InitializeCardAndEvents(void);
int GetCardStatus(int channel);
void GetCardData(int channel, u_char *destination);
int GetFileDirectoryFromCard(int channel, struct DIRENTRY *directory);
int GetFileHeaderFromCard(int channel, char *name, FILE_HEADER *header);
int FileExistsOnCard(int channel, char *name);
void DeleteFileFromCard(int channel, char *name);
int WriteFileBlocking(int channel, char *name, int blocks, void *data);
int ReadFileBlocking(int channel, char *name, int blocks, void *destination);
int CheckBlockSpacesAvailable(void);
extern struct DIRENTRY dirEntries[15];	/* the card's files */
extern int fileCount;		/* files listed by GetFileDirectoryFromCard */
extern FILE_HEADER fileHeader[15];	/* the save header of each file */
extern char fileBuffer[8192];	/* one file, as the hex viewer shows it */
extern int cardDataLoaded;	/* cleared on card-menu entry, never read */

#endif /* CARD_H */
