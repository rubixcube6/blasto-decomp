/* card.c: the memory-card layer of INIT2: the card events, card state,
   raw sectors and the files on the card ("bu" is the kernel's memory-card
   device, "backup unit", followed by the hex port number) */
#include <sys/types.h>	/* u_char, u_short, u_long */
#include <sys/file.h>		/* O_RDONLY, O_WRONLY, O_CREAT */
#include <kernel.h>		/* struct DIRENTRY, SwCARD, HwCARD, EvSp*, EvMdNOINTR */
#include <libapi.h>		/* events, InitCARD, card file calls, critical sections */
#include <libgte.h>		/* SVECTOR & co.; libgpu.h needs them */
#include <libgpu.h>		/* FntPrint */
#include <memory.h>		/* bzero */
#include <stdio.h>		/* printf, sprintf */
#include "card.h"		/* this file's declarations, the messages and events */

/* own forward declarations (defined below; the rest come from card.h) */
int GetCardEventSw(void);
void ClearCardEventsSw(void);
int GetCardEventHw(void);
void ClearCardEventsHw(void);
void DisplayFileHeader(FILE_HEADER *header);
int ReadBlockFromCard(int channel, int sector, u_char *data);

/* commons: the card's directory, each file's save header and one whole file */
struct DIRENTRY dirEntries[15];
int fileCount;
FILE_HEADER fileHeader[15];
char fileBuffer[8192];
int cardDataLoaded;

/* open and enable the card events (software and hardware) and start the card */
void InitializeCardAndEvents(void)
{
    ev0 = OpenEvent(SwCARD, EvSpIOE, EvMdNOINTR, 0);
    ev1 = OpenEvent(SwCARD, EvSpERROR, EvMdNOINTR, 0);
    ev2 = OpenEvent(SwCARD, EvSpTIMOUT, EvMdNOINTR, 0);
    ev3 = OpenEvent(SwCARD, EvSpNEW, EvMdNOINTR, 0);
    ev10 = OpenEvent(HwCARD, EvSpIOE, EvMdNOINTR, 0);
    ev11 = OpenEvent(HwCARD, EvSpERROR, EvMdNOINTR, 0);
    ev12 = OpenEvent(HwCARD, EvSpTIMOUT, EvMdNOINTR, 0);
    ev13 = OpenEvent(HwCARD, EvSpNEW, EvMdNOINTR, 0);
    EnterCriticalSection();
    InitCARD(1);
    StartCARD();
    _bu_init();
    ExitCriticalSection();
    EnableEvent(ev0);
    EnableEvent(ev1);
    EnableEvent(ev2);
    EnableEvent(ev3);
    EnableEvent(ev10);
    EnableEvent(ev11);
    EnableEvent(ev12);
    EnableEvent(ev13);
}



/* stop the card and close the events; nothing calls it */
void DeInitializeCardAndEvents(void)
{
    StopCARD();
    DisableEvent(ev0);
    DisableEvent(ev1);
    DisableEvent(ev2);
    DisableEvent(ev3);
    DisableEvent(ev10);
    DisableEvent(ev11);
    DisableEvent(ev12);
    DisableEvent(ev13);
    CloseEvent(ev0);
    CloseEvent(ev1);
    CloseEvent(ev2);
    CloseEvent(ev3);
    CloseEvent(ev10);
    CloseEvent(ev11);
    CloseEvent(ev12);
    CloseEvent(ev13);
}



/* the card's state: 0 ready, 1 new (not formatted or changed), 2 error,
   3 no card, -1 otherwise */
int GetCardStatus(int channel)
{
    char buffer[128];		/* unused, as in the DONGLE sample; retail's frame holds it */
    int event;

    ClearCardEventsSw();
    _card_info(channel);
    event = GetCardEventSw();
    switch (event) {
    case 1:
        return 2;
    case 0:
        return 0;
    case 2:
        return 3;
    default:
        break;
    }
    ClearCardEventsHw();
    _card_clear(channel);
    GetCardEventHw();
    ClearCardEventsSw();
    _card_load(channel);
    event = GetCardEventSw();
    switch (event) {
    case 1:
        return 2;
    case 0:
        return 0;
    case 2:
        return 3;
    case 3:
        return 1;
    default:
        return -1;
    }
}




/* wait for a software card event: 0 done, 1 error, 2 timeout, 3 new card */
int GetCardEventSw(void)
{
    do {
        if (TestEvent(ev0) == 1)
            return 0;
        if (TestEvent(ev1) == 1)
            return 1;
        if (TestEvent(ev2) == 1)
            return 2;
    } while (TestEvent(ev3) != 1);
    return 3;
}




/* clear the software card events */
void ClearCardEventsSw(void)
{
    TestEvent(ev0);
    TestEvent(ev1);
    TestEvent(ev2);
    TestEvent(ev3);
}




/* the same wait on the hardware card events */
int GetCardEventHw(void)
{
    do {
        if (TestEvent(ev10) == 1)
            return 0;
        if (TestEvent(ev11) == 1)
            return 1;
        if (TestEvent(ev12) == 1)
            return 2;
    } while (TestEvent(ev13) != 1);
    return 3;
}




/* clear the hardware card events */
void ClearCardEventsHw(void)
{
    TestEvent(ev10);
    TestEvent(ev11);
    TestEvent(ev12);
    TestEvent(ev13);
}




/* true when sector 0 reads back with the "MC" magic; nothing calls it */
int CheckIfCardFormatted(int channel)
{
    char block[128];

    bzero(block, 128);
    ClearCardEventsHw();
    _new_card();
    _card_read(channel, 0, block);
    if (GetCardEventHw() != 0)
        return 0;
    if (block[0] == 'M' && block[1] == 'C')
        return 1;
    return 0;
}



/* format the card in channel; nothing calls it */
void FormatCard(int channel)
{
    char device[16];

    sprintf(device, "bu%.2x:", channel);
    format(device);
}




/* write all-ones into every sector of the card; nothing calls it */
int UnFormatCard(int channel)
{
    u_char block[128];
    int sector;
    u_char fill = 0xFF;

    for (sector = 127; sector >= 0; sector--)
        block[sector] = fill;
    for (sector = 0; sector < 1024; sector++) {
        ClearCardEventsHw();
        _new_card();
        _card_write(channel, sector, block);
        if (GetCardEventHw())
            return 0;
    }
    return 1;
}




/* write sector 0 with 0xFF 0xFF in place of the magic; nothing calls it */
int QuickUnFormatCard(int channel)
{
    u_char block[128];

    block[1] = 0xFF;
    block[0] = 0xFF;
    ClearCardEventsHw();
    _new_card();
    _card_write(channel, 0, block);
    return GetCardEventHw() == 0;
}




/* list the card's files into directory (10 at most); returns the number */
int GetFileDirectoryFromCard(int channel, struct DIRENTRY *directory)
{
    char path[128];
    struct DIRENTRY *entry = directory;

    sprintf(path, "bu%.2x:*", channel);
    fileCount = 0;
    if (firstfile(path, entry) == entry) {
        do {
            entry++;
            fileCount++;
        } while (nextfile(entry) == entry && fileCount < 10);
        entry--;
    }
    return fileCount;
}




/* print each file's entry and save header; nothing calls it */
void DisplayFileDirectory(struct DIRENTRY *directory, int count)
{
    FILE_HEADER header;
    int index;

    FntPrint("There are %d files on the memory card\n");
    for (index = 0; index < count; directory++, index++) {
        FntPrint("%s  %d  %d\n", directory->name, directory->size, directory->head);
        GetFileHeaderFromCard(0, directory->name, &header);
        DisplayFileHeader(&header);
    }
}



/* read a save file's 512-byte header; 1 when read */
int GetFileHeaderFromCard(int channel, char *name, FILE_HEADER *header)
{
    char path[64];
    int descriptor;
    int bytes;

    sprintf(path, "bu%.2x:%s", channel, name);
    descriptor = open(path, O_RDONLY);
    if (descriptor < 0) {
        printf("ERROR: The file could not be opened\n");
        return 0;
    }
    bytes = read(descriptor, header, 512);
    if (bytes != 512) {
        printf("ERROR: During reading   Read: [%d]\n", bytes);
        close(descriptor);
        return 0;
    }
    close(descriptor);
    return 1;
}



/* write 512 bytes over a file's header; nothing calls it */
int SetFileHeaderInCard(int channel, char *name, FILE_HEADER *header)
{
    char path[64];
    int descriptor;
    int bytes;

    sprintf(path, "bu%.2x:%s", channel, name);
    descriptor = open(path, O_WRONLY);
    if (descriptor < 0) {
        FntPrint("ERROR: Could not open file\n");
        return 0;
    }
    bytes = write(descriptor, header, sizeof(FILE_HEADER));
    if (bytes < 512) {
        FntPrint("ERROR: during writing\n");
        close(descriptor);
        return 0;
    }
    close(descriptor);
    return 1;
}




/* read the first 128 sectors of 128 bytes (16 KB, two blocks) */
void GetCardData(int channel, u_char *destination)
{
    int sector;

    for (sector = 0; sector < 128; sector++)
        ReadBlockFromCard(channel, sector, destination + sector * 128);
}




/* print a save header's magic and type */
void DisplayFileHeader(FILE_HEADER *header)
{
    FntPrint("Magic: [%c%c]   Type: [%d]\n", header->magic[0], header->magic[1], header->type);
}




/* 1 when the file can be opened */
int FileExistsOnCard(int channel, char *name)
{
    char path[64];
    int descriptor;

    sprintf(path, "bu%.2x:%s", channel, name);
    descriptor = open(path, O_WRONLY);
    if (descriptor >= 0) {
        close(descriptor);
        return 1;
    } else {
        close(descriptor);
        return 0;
    }
}




/* delete a file */
void DeleteFileFromCard(int channel, char *name)
{
    char path[64];

    sprintf(path, "bu%.2x:%s", channel, name);
    erase(path);
}




/* create the file and write blocks 8 KB blocks of data into it; returns
   the bytes written, or 0 when the file exists or any step fails */
int WriteFileBlocking(int channel, char *name, int blocks, void *data)
{
    char path[64];
    int descriptor;
    int written;
    int size;

    sprintf(path, "bu%.2x:%s", channel, name);
    descriptor = open(path, O_WRONLY);
    if (descriptor >= 0) {
        FntPrint("ERROR: The file already exists!\n");
        close(descriptor);
    } else {
        descriptor = open(path, blocks << 16 | O_CREAT);
        if (descriptor == -1) {
            FntPrint("ERROR: Could not create file.\n");
        } else {
            close(descriptor);
            descriptor = open(path, O_WRONLY);
            if (descriptor >= 0) {
                printf("before write\n");
                size = blocks << 13;
                written = write(descriptor, data, size);
                printf("after write\n");
                if (written != size) {
                    FntPrint("ERROR: Failed when writing data!\n");
                    close(descriptor);
                } else {
                    close(descriptor);
                    return written;
                }
            } else {
                FntPrint("ERROR: Could not open file\n");
            }
        }
    }
    return 0;
}



/* read blocks 8 KB blocks of a file; returns the bytes read, or 0 (retail
   closes the file twice on success) */
int ReadFileBlocking(int channel, char *name, int blocks, void *destination)
{
    char path[64];
    int descriptor;
    int bytes;
    int size;

    sprintf(path, "bu%.2x:%s", channel, name);
    descriptor = open(path, O_RDONLY);
    if (descriptor >= 0) {
        size = blocks << 13;
        bytes = read(descriptor, destination, size);
        if (bytes != size) {
            printf("ERROR: Failed when reading data!\n");
            close(descriptor);
            return 0;
        } else {
            close(descriptor);
        }
    } else {
        printf("ERROR: Could not open file\n");
        close(descriptor);
        return 0;
    }
    close(descriptor);
    printf("File Read OK\n");
    return bytes;
}




/* the card's free blocks, of 15, from the headers of the listed files */
int CheckBlockSpacesAvailable(void)
{
    int used = 0;
    int index;

    for (index = 0; index < fileCount; index++)
        used += fileHeader[index].blockEntry;
    return 15 - used;
}




/* read or write one 128-byte sector; true on an event other than done */
int ReadBlockFromCard(int channel, int sector, u_char *data)
{
    ClearCardEventsHw();
    _card_read(channel, sector, data);
    return GetCardEventHw() != 0;
}

/* the same for writing; nothing calls it */
int WriteBlockToCard(int channel, int sector, u_char *data)
{
    ClearCardEventsHw();
    _card_write(channel, sector, data);
    return GetCardEventHw() != 0;
}
