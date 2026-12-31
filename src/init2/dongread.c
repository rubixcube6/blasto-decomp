/* dongread.c: the records of DONGLE.NFO, a text file read from the development
   PC into a buffer */

/* The PC file calls (PCinit, PCopen, PCread, PCclose, LIBSN) are left
   undeclared, as in the DONGLE sample: it calls PCopen with two arguments,
   which <libsn.h>'s three-argument prototype does not accept. */

#include <sys/types.h>	/* u_char */
#include <stdio.h>		/* printf, sprintf */
#include <string.h>		/* strcpy, strlen, strncmp, strncpy (via strings.h) */
#include <convert.h>		/* atoi */
#include "dongread.h"		/* this file's declarations */

char dongleBuffer[64000];

/* forward declarations (defined below) */
int GetDongleInfoFromStringArray(DONGLE_FILE_INFO *entry, char *source, int record);
int GetLineFromStringArray(char *source, char *destination, int line);


/* read a file from the development PC into dongleBuffer */
int ReadDongleInfoFromFile(char *path)
{
    char line[80];		/* unused, as in the DONGLE sample; retail's frame holds it */
    int descriptor;

    PCinit();
    descriptor = PCopen(path, 0);
    if (descriptor == -1)
        return 0;
    PCread(descriptor, dongleBuffer, 64000);
    PCclose(descriptor);
    return 1;
}




/* the number of records in the nfo text */
int GetDongleFileInfoCount(void)
{
    DONGLE_INFO information;
    int code;
    int count = 1;

    while (GetDongleInfo(&information, &code, count))
        count++;
    return count - 1;
}




/* record number `number` of the nfo text: its four fields and its key */
int GetDongleInfo(DONGLE_INFO *information, int *code, int number)
{
    DONGLE_FILE_INFO entry;

    if (GetDongleInfoFromStringArray(&entry, dongleBuffer, number)) {
        strcpy(information->titleName, entry.titleName);
        strcpy(information->personName, entry.personName);
        strcpy(information->companyName, entry.companyName);
        strcpy(information->date, entry.date);
        *code = atoi(entry.key);
        return 1;
    }
    return 0;
}




/* the record-th "[DONGLE]" entry of the nfo text into entry: title,
   person, company (21 bytes each), date (8) and key (2); 0 when there is none */
int GetDongleInfoFromStringArray(DONGLE_FILE_INFO *entry, char *source, int record)
{
    char line[80];
    int line_number = 1;
    int tags = 0;

    memcpy(entry->titleName, "                    ", 21);
    memcpy(entry->personName, "                    ", 21);
    memcpy(entry->companyName, "                    ", 21);
    for (; GetLineFromStringArray(source, line, line_number); line_number++) {
        if (strncmp(line, "[DONGLE]", 8) == 0)
            tags++;
        if (tags == record) {
            GetLineFromStringArray(source, line, line_number + 1);
            strncpy(entry->titleName, line, strlen(line));
            entry->titleName[strlen(line)] = ' ';
            GetLineFromStringArray(source, line, line_number + 2);
            strncpy(entry->personName, line, strlen(line));
            entry->personName[strlen(line)] = ' ';
            GetLineFromStringArray(source, line, line_number + 3);
            strncpy(entry->companyName, line, strlen(line));
            entry->companyName[strlen(line)] = ' ';
            GetLineFromStringArray(source, line, line_number + 4);
            strncpy(entry->date, line, 8);
            GetLineFromStringArray(source, line, line_number + 5);
            strncpy(entry->key, line, 2);
            return 1;
        }
    }
    return 0;
}


/* copy line n of source into destination, folding ascii lowercase into the
   shifted-upper range; lines are '\n' separated, NUL-terminated */
int GetLineFromStringArray(char *source, char *destination, int line)
{
    int current;
    u_char character;

    for (current = 1; current <= line; current++) {
        if (current == line) {
            character = *source;
            while (character != '\n' && character != 0) {
                *destination = character;
                if (character >= 'a' && character <= 'z')
                    *destination = character - 'a' + 'A';
                character = *++source;
                destination++;
            }
            destination[-1] = 0;
            return 1;
        }
        while (*source != '\n' && *source != 0)
            source++;
        if (*source == 0)
            return 0;
        source++;
    }
    return 0;
}
