/* dongread.h: the records of DONGLE.NFO, read from the development PC (dongread.c) */
#ifndef DONGREAD_H
#define DONGREAD_H

#include "dongle.h"		/* DONGLE_INFO */

/* one entry of DONGLE.NFO as read: 75 bytes */
typedef struct {
    char titleName[21];
    char personName[21];
    char companyName[21];
    char date[9];
    char key[3];
} DONGLE_FILE_INFO;

extern char dongleBuffer[64000];	/* the text of DONGLE.NFO */

int ReadDongleInfoFromFile(char *path);
int GetDongleFileInfoCount(void);
int GetDongleInfo(DONGLE_INFO *information, int *code, int number);

#endif /* DONGREAD_H */
