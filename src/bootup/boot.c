/* boot.c — BOOTUP.EXE own code: the warm-boot trampoline.
 *
 * The previous EXE (FRONTEND, or BLASTO/BABES on the way back) writes
 * the next program's name into the inter-program mailbox and Execs
 * BOOTUP.EXE; this file's main() loads the named EXE off the CD and
 * jumps to it.  The named Exec path (exec_program(name)) is dead code
 * in this binary — BOOTUP always runs exec_program(0).
 *
 * This file is BOOTUP's whole source: everything else in the image is
 * PsyQ library code and data linked from the .LIBs (plus SNMAIN's crt0).
 * Own code spans 0x80014AAC-0x80014F3F. */
#include <sys/types.h>	/* u_char, u_long */
#include <kernel.h>		/* struct EXEC, struct XF_HDR */
#include <libgte.h>		/* SVECTOR & co. — libgpu.h needs them */
#include <libgpu.h>		/* ResetGraph, SetGraphDebug, DrawSyncCallback */
#include <libetc.h>		/* ResetCallback, StopCallback, VSync, VSyncCallback */
#include <libapi.h>		/* InitPAD, StopPAD, Exec, FlushCache, EnterCriticalSection */
#include <libcd.h>		/* CdlFILE/CdlLOC, CdInit, CdSearchFile, CdControl… */
#include <stdio.h>		/* sprintf */
#include <string.h>		/* strcpy (via strings.h) */
#include <stdlib.h>		/* exit */
int exec_stage_file(char *name);
int cd_read_sectors(int size, u_long *destination, int mode, CdlLOC *position);

/* inter-EXE mailbox — the previous program writes the next
 * program's name here before Exec'ing BOOTUP */
#define next_program ((char *)0x8001000C)
/* defined at the bottom — incomplete at its use, so cc1 addresses it
 * with absolute lui/addiu (as retail does) although it lands in .sdata */
extern char bootup_name[];
/* InitPAD's two 1-byte DMA buffers: this object's .sbss (0x8001F1C0,
 * ahead of SNMAIN's .sbss word, so a local, not a common) */
static char pad_dma_buffers[2];

/* this object's whole .data (0x8001D9C0, ahead of every library
 * member's .data); unreferenced here (SCUS's copy of this module
 * copies it into the mailbox) */
unsigned char mailbox_table[12] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11};

/* ---- debug_nop ---- */
/* empty debug/trace hook — polled around every CD step; compiled
 * to nothing in this build. */
void debug_nop(void) {}

/* ---- exec_program ---- */
/* exec_program(name): copy name into the mailbox then stage
 * "\BOOTUP.EXE;1" — the warm trampoline re-reads the mailbox.
 * exec_program(0): stage "\%s.EXE;1" straight from the mailbox —
 * the path BOOTUP itself takes. */
/* the staged header's address — a small .sbss common at 0x10($gp)
 * (0x8001F1C8), allocated after SNMAIN's .sbss word */
struct XF_HDR *exe_header;

int exec_program(char *name)
{
    char exe_path[32];

    if (name) {
        strcpy(next_program, name);
        name = bootup_name;
    } else {
        name = next_program;
    }
    sprintf(exe_path, "\\%s.EXE;1", name);
    debug_nop();
    CdInit();
    debug_nop();
    exec_stage_file(exe_path);
    CdReadyCallback(0);
    CdReadCallback(0);
    CdSyncCallback(0);
    VSyncCallback(0);
    DrawSyncCallback(0);
    ResetGraph(3);
    CdFlush();
    StopPAD();
    StopCallback();
    exe_header->exec.s_addr = 0x801FFFF0;
    exe_header->exec.s_size = 0;
    FlushCache();
    EnterCriticalSection();
    return Exec(&exe_header->exec, 1, 0);
}

/* ---- exec_stage_file ---- */
/* exec_stage_file(name): CdSearchFile + cd_read_sectors retry loop —
 * up to 100 attempts, CdInit every 16 fails; stages the file's PS-X
 * header at header_buffer, seeks past it and reads the image via cd_read_sectors. */

int exec_stage_file(char *name)
{
    CdlFILE file;
    char header_buffer[2048];
    int tries;
    int read_mode;

    read_mode = CdlModeSpeed;
    debug_nop();
    for (tries = 0; tries < 100; tries++) {
        if ((tries & 15) == 15)
            CdInit();
        if (!CdSearchFile(&file, name)) {
            debug_nop();
            CdControlB(CdlStop, 0, 0);
            CdReadyCallback(0);
            CdReadCallback(0);
            CdSyncCallback(0);
            VSync(0);
            continue;
        }
        if (!cd_read_sectors(2048, (u_long *)header_buffer, read_mode, &file.pos)) {
            debug_nop();
            continue;
        }
        exe_header = (struct XF_HDR *)header_buffer;
        CdIntToPos(CdPosToInt(&file.pos) + 1, &file.pos);
        if (!cd_read_sectors(exe_header->exec.t_size,
                             (u_long *)exe_header->exec.t_addr, read_mode,
                             &file.pos)) {
            debug_nop();
            CdControlB(CdlPause, 0, 0);
            VSync(0);
            continue;
        }
        return CdControlB(CdlPause, 0, 0);
    }
    debug_nop();
    exit(1);
}

/* ---- cd_read_sectors ---- */
/* cd_read_sectors(size, destination, mode, position): pause the
 * drive, set the read mode, CdlReadN from position, then pump
 * `size` bytes of sectors into destination with a timeout; the
 * first sector re-reads the drive position and verifies it landed
 * where it was told. */
int cd_read_sectors(int size, u_long *destination, int mode, CdlLOC *position)
{
    CdlLOC location;
    u_char param[4];
    u_char result[8];
    CdlLOC verify;
    int timeout = 8388608;	/* CdReady polls before giving up */
    int sectors;
    u_char checked;
    int where;

    debug_nop();
    CdControl(CdlNop, 0, result);
    checked = 0;
    if (result[0] & (CdlStatPlay | CdlStatSeek | CdlStatRead | CdlStatShellOpen)) {
        if (!CdControlB(CdlPause, 0, 0)) { debug_nop(); return 0; }
    }
    location = *position;	/* CdlLOC is byte-aligned: lwl/lwr + swl/swr */
    param[0] = mode;
    if (!CdControl(CdlSetmode, param, 0)) { debug_nop(); return 0; }
    if (!CdControl(CdlReadN, (u_char *)&location, 0)) { debug_nop(); return 0; }
    sectors = (size + 2047) / 2048;
    while (sectors--) {
        while (CdReady(1, 0) != CdlDataReady) {
            if (--timeout == 0) { debug_nop(); return 0; }
        }
        if (!checked) {
            checked = 1;
            CdControl(CdlGetlocL, 0, result);
            where = CdPosToInt(&location);
            verify.minute = result[0];
            verify.second = result[1];
            verify.sector = result[2];
            if (where != CdPosToInt(&verify)) { debug_nop(); return 0; }
        }
        CdGetSector(destination, 512);	/* one 2048-byte sector, in words */
        destination += 512;
        timeout = 8388608;
    }
    debug_nop();
    return 1;
}

/* ---- boot_init ---- */
/* kernel/device bring-up before the Exec: callbacks reset, CD
 * re-init, GPU env cleared, pad buffers armed. */
void boot_init(void)
{
    ResetCallback();
    CdInit();
    ResetGraph(3);
    CdSetDebug(0);
    SetGraphDebug(0);
    InitPAD(pad_dma_buffers, 1, pad_dma_buffers + 1, 1);
}

/* ---- main ---- */
/* cc1 inserts the __main() call (SNMAIN's ctor runner) itself */
void main(void)
{
    boot_init();
    exec_program(0);
}

char bootup_name[] = "BOOTUP";	/* .sdata — $gp points here */
