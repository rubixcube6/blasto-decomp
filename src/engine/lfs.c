/* lfs.c: the catalogue of BLASTO.DAT: opening the game's files, finding a file by its
   "DIR\...\FILE" path, and the lines of a text block. */
#include <sys/types.h>	/* u_char, u_long */
#include <string.h>	/* strcpy, strcmp, strncmp, strchr, strlen, strcat */
#include <ctype.h>	/* toupper */
#include "engine.h"	/* the types and declarations all the programs share */

LfsEntry *datFileEntries;	/* the table of files at the start of BLASTO.DAT */
int lfs_unused_directory_end = 0;
OpenFile *DatFile;

static u_char lfs_sibling_path[64];
static u_char lfs_base_name[64];

/* Loads BLASTO.LFS and opens BLASTO.DAT. */
void game_files_open(void)
{
    datFileEntries = (LfsEntry *)file_load("BLASTO.LFS");
    DatFile = cd_file_open("BLASTO.DAT", 0, 0, 1);
}

/* The LFS catalogue entry named `name` inside directory `entry`, or 0. */
LfsEntry *lfs_find_in_directory(LfsEntry *entry, char *name)
{
    for (; entry->start != 0 || entry->size != 0; entry++)
        if (strcmp(name, entry->name) == 0)
            return entry;
    return 0;
}

/* Turns a string to capitals in place. */
void string_upper_in_place(u_char *text)
{
    if (text == 0)
        return;
    for (; *text != 0; text++)
        *text = toupper(*text);
}

/* Like lfs_dat_offset, but returns the leaf's directory entry and remembers where it ends in the data file
 * (offset plus size). */
LfsEntry *lfs_resolve_path(char *path)
{
    char scratch[64]; /* room for a copy of the path; nothing uses it */
    LfsEntry *dir;
    char *name;
    char *separator;

    dir = datFileEntries;
    string_upper_in_place(path);
    name = path;
    while ((separator = strchr(name, '\\')) != 0) {
        *separator = 0;
        if (name != separator) {
            dir = lfs_find_in_directory(dir, name);
            if (dir == 0) {
                *separator = '\\';
                debug_hook();
            } else if (dir->start >= 0) {
                debug_hook();
            } else {
                dir = datFileEntries - dir->start;
            }
        }
        *separator = '\\';
        name = separator + 1;
    }
    dir = lfs_find_in_directory(dir, name);
    lfs_unused_directory_end = dir->start + dir->size;
    return dir;
}

/* Walks a path ("DIR\...\FILE") through the LFS catalogue one component at a time, entering a directory at each entry
 * with a negative start, and returns the file's start in BLASTO.DAT; a missing component, or a file before the last
 * component, calls debug_hook. */
int lfs_dat_offset(char *path)
{
    char scratch[64]; /* room for a copy of the path; nothing uses it, the path itself is changed */
    char *name = path;
    LfsEntry *dir = datFileEntries;
    char *separator;
    char backslash;

    string_upper_in_place(path);
    backslash = '\\';
    while ((separator = strchr(name, '\\')) != 0) {
        *separator = 0;
        if (name != separator) {
            dir = lfs_find_in_directory(dir, name);
            if (dir == 0) {
                *separator = backslash;
                debug_hook();
            } else if (dir->start >= 0) {
                debug_hook();
            } else {
                dir = datFileEntries - dir->start;
            }
        }
        *separator = backslash;
        name = separator + 1;
    }
    return lfs_find_in_directory(dir, name)->start;
}

/* As lfs_dat_offset, but returns the file's size, and 0 when the file is missing. */
int lfs_file_size(char *path)
{
    char scratch[64]; /* room for a copy of the path; nothing uses it */
    char *name = path;
    LfsEntry *dir = datFileEntries;
    char *separator;
    char backslash;

    string_upper_in_place(path);
    backslash = '\\';
    while ((separator = strchr(name, '\\')) != 0) {
        *separator = 0;
        if (name != separator) {
            dir = lfs_find_in_directory(dir, name);
            if (dir == 0) {
                *separator = backslash;
                debug_hook();
            } else if (dir->start >= 0) {
                debug_hook();
            } else {
                dir = datFileEntries - dir->start;
            }
        }
        *separator = backslash;
        name = separator + 1;
    }
    dir = lfs_find_in_directory(dir, name);
    if (dir == 0)
        return 0;
    return dir->size;
}

/* Path of the next directory entry after `path` in the LFS table (directory prefix kept), in a static buffer; 0 at the end of a directory. */
char *lfs_next_sibling(char *path)
{
    LfsEntry *record = lfs_resolve_path(path);
    LfsEntry *next = record + 1;
    int index;

    if (next->size == 1 && next->start == 24)
        return 0;
    strcpy(lfs_sibling_path, path);
    for (index = strlen(lfs_sibling_path) - 1; index != 0; index--) {
        if (lfs_sibling_path[index] == '\\' || index == 0) {
            lfs_sibling_path[index + 1] = 0;
            break;
        }
    }
    if (index >= 0)
        strcat(lfs_sibling_path, next->name);
    return lfs_sibling_path;
}

/* The extension of a file name: the text after its last dot, or 0 when it has no dot. */
char *lfs_extension(char *path)
{
    int index;

    for (index = strlen(path) - 1; index >= 0; index--) {
        if (path[index] == '.')
            return path + index + 1;
    }
    return 0;
}

/* The file-name part of `path` without its extension, in a static buffer. */
char *lfs_file_base_name(char *path)
{
    char *name;
    int index;

    for (index = strlen(path) - 1; index >= 0; index--) {
        if (path[index] == '\\' || index == 0) {
            if (strlen(path) - index >= 61)
                debug_hook();
            strcpy(lfs_base_name, path + index + 1);
            break;
        }
    }
    name = lfs_base_name;
    for (index = strlen(name) - 1; index >= 0; index--) {
        if (name[index] == '.') {
            name[index] = 0;
            break;
        }
    }
    return lfs_base_name;
}

/* The next line of a text block (after the end of this one), or 0 at the end of the block. */
char *text_block_next_line(char *text)
{
    for (;; text++) {
        if (text[0] == 0 && text[1] == 0) {
            if (strncmp(text + 2, "END", 3) == 0)
                return 0;
            return text + 2;
        }
    }
}

/* Ends each line of a text block with a zero in place of its carriage return and line feed. */
void text_block_lines_terminate(char *text)
{
    for (; strncmp(text, "END", 3) != 0; text++) {
        if (*text == '\r' || *text == '\n')
            *text = 0;
        if ((unsigned)(*text - 'a') < 26)
            *text -= 32;
    }
}
