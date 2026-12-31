/* exec.c: the program loader of BOOTUP's boot.c (exec_program, exec_stage_file, cd_read_sectors, boot_init), as in
   INIT2.  The front end and the game start each other through exec_program; nothing calls boot_init. */
#include <sys/types.h>	/* u_char, u_short, u_long */
#include <libgte.h>		/* SVECTOR & co.; libgpu.h needs them */
#include <libapi.h>		/* InitPAD, StopPAD, Exec, FlushCache, EnterCriticalSection */
#include <kernel.h>		/* struct EXEC, struct XF_HDR */
#include <libcd.h>		/* CdlFILE, CdlLOC, CdInit, CdSearchFile, CdControl */
#include <libgpu.h>		/* ResetGraph, SetGraphDebug, DrawSyncCallback */
#include <libetc.h>		/* ResetCallback, StopCallback, VSync, VSyncCallback */
#include <stdio.h>		/* sprintf */
#include <string.h>		/* strcpy (via strings.h) */
#include <stdlib.h>		/* exit */

struct XF_HDR *headerOfExe;	/* the head of the program that is loaded */

/* forward declarations (defined below) */
int exec_stage_file(char *name);
int cd_read_sectors(int size, u_long *destination, int mode, CdlLOC *position);

/* the mailbox between the programs: the name of the next one, which BOOTUP starts */
#define next_program ((char *)0x8001000C)

/* empty debug hook, called around every loader step */
void debug_nop(void)
{
}

/* exec_program(name): copy name into the mailbox, then stage and run
   "\BOOTUP.EXE;1"; exec_program(0) runs the program the mailbox names */
int exec_program(char *name)
{
    char exe_path[32];

    if (name) {
        strcpy(next_program, name);
        name = "BOOTUP";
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
    headerOfExe->exec.s_addr = 0x801FFFF0;
    headerOfExe->exec.s_size = 0;
    FlushCache();
    EnterCriticalSection();
    return Exec(&headerOfExe->exec, 1, 0);
}

/* CdSearchFile + cd_read_sectors, up to 100 tries (CdInit every 16th):
   read the file's PS-X header, then its image to the header's address */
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
        headerOfExe = (struct XF_HDR *)header_buffer;
        CdIntToPos(CdPosToInt(&file.pos) + 1, &file.pos);
        if (!cd_read_sectors(headerOfExe->exec.t_size,
                             (u_long *)headerOfExe->exec.t_addr, read_mode,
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

/* read size bytes from position with CdlReadN, checking after the first
   sector that the drive is where it was told (as in BOOTUP's boot.c) */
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

/* InitPAD's two 1-byte DMA buffers */
static char pad_dma_buffers[2];

/* the kernel and device setup of BOOTUP's loader; nothing calls it here */
void boot_init(void)
{
    ResetCallback();
    CdInit();
    ResetGraph(3);
    CdSetDebug(0);
    SetGraphDebug(0);
    InitPAD(pad_dma_buffers, 1, pad_dma_buffers + 1, 1);
}
