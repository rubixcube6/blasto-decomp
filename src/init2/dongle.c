/* dongle.c: INIT2's dongle file, a save file on the memory card holding a
   title, company, person and date record */
#include <sys/types.h>	/* u_char */
#include <kernel.h>		/* struct DIRENTRY */
#include <stdio.h>		/* printf, sprintf */
#include <string.h>		/* strcmp, strcpy, strncmp, strncpy (via strings.h) */
#include "card.h"		/* the card's files and directory */
#include "dongle.h"		/* this file's declarations */
#include "asc2sjis.h"		/* asc2kanji */

DONGLE_INFO dongleFileInfo = {"                    ", "                    ",
                                 "                    ", "  /  /  "};

int dongleFound = 0;
char dongleFileBuffer[8192];

/* forward declarations (defined below) */
void EncryptDongleInfo(DONGLE_INFO *information, char *image, int code);
int DecryptDongleInfo(DONGLE_INFO *information, char *image, int code);

/* wipe the 8 KB dongle image, build the "SC\0\1" save header, the title
   and the information record, and write it to the card as a one-block
   file; 0 on success, 1 with no free block, 2 when the write fails */
int CreateDongle(int channel, DONGLE_INFO *information, int code)
{
    char name[24];
    FILE_HEADER *header;
    int index;

    if (!CheckBlockSpacesAvailable())
        return 1;
    for (index = 0; index < 8192; index++)
        dongleFileBuffer[index] = 0xFF;
    sprintf(name, "BESCES-00000DONGLE");
    if (FileExistsOnCard(channel, name))
        DeleteFileFromCard(channel, name);
    header = (FILE_HEADER *)dongleFileBuffer;
    header->magic[0] = 'S';
    header->magic[1] = 'C';
    header->type = 0;
    header->blockEntry = 1;
    asc2kanji((u_char *)"DONGLE FILE TITLE", (u_char *)header->title);
    EncryptDongleInfo(information, dongleFileBuffer, code);
    if (!WriteFileBlocking(channel, name, 1, dongleFileBuffer))
        return 2;
    UpdateFileInfo();
    return 0;
}




/* check the dongle image read from the card into information; 0 when it
   holds a record */
int CheckForDongle(int channel, DONGLE_INFO *information, int code)
{
    printf("CFD Before DecryptDongleInfo\n");
    if (dongleFound != 0) {
        if (DecryptDongleInfo(information, dongleFileBuffer, code) == 0) {
            printf("CFD Dongle Found\n");
            return 0;
        }
    }
    printf("CFD Dongle Not Found\n");
    return 1;
}




/* look for the dongle file in the card's directory; when found, read it
   into the dongle image and return 0 */
int GetDongleFileInfoFromCard(int channel)
{
    int index;

    dongleFound = 0;
    printf("File Count: %d\n", fileCount);
    for (index = 0; index < fileCount; index++) {
        if (strncmp(dirEntries[index].name, "BESCES-00000DONGLE", 11) == 0) {
            dongleFound = 1;
            ReadFileBlocking(channel, dirEntries[index].name, 1, dongleFileBuffer);
            return 0;
        }
    }
    return 1;
}




/* the information record goes into the image: the key at 100, the four
   fields at 200, 300, 400 and 500.  code is passed and not used, here as in
   CheckForDongle and DecryptDongleInfo. */
void EncryptDongleInfo(DONGLE_INFO *information, char *image, int code)
{
    strcpy(image + 100, "DONGLE");
    strcpy(image + 200, information->titleName);
    strcpy(image + 300, information->companyName);
    strcpy(image + 400, information->personName);
    strcpy(image + 500, information->date);
}




/* read the record back from an image; 1 when it holds no key */
int DecryptDongleInfo(DONGLE_INFO *information, char *image, int code)
{
    char key[8];

    strcpy(key, image + 100);
    if (strcmp(key, "DONGLE"))
        return 1;
    strncpy(information->titleName, image + 200, 20);
    strncpy(information->companyName, image + 300, 20);
    strncpy(information->personName, image + 400, 20);
    strncpy(information->date, image + 500, 8);
    return 0;
}
