/* dongle.h: the dongle file (dongle.c) */
#ifndef DONGLE_H
#define DONGLE_H

#include <sys/types.h>	/* u_char, u_short, u_long */

/* a dongle record: 72 bytes */
typedef struct {
    char titleName[21];
    char companyName[21];
    char personName[21];
    char date[9];
} DONGLE_INFO;

int CreateDongle(int channel, DONGLE_INFO *information, int code);
int CheckForDongle(int channel, DONGLE_INFO *information, int code);
int GetDongleFileInfoFromCard(int channel);
extern DONGLE_INFO dongleFileInfo;
extern char dongleFileBuffer[8192];	/* the 8 KB dongle file */

/* main.c: rereads the card directory after the dongle file is written */
void UpdateFileInfo(void);

#endif /* DONGLE_H */
