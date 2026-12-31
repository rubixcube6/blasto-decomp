; scratchpad.asm -- the addresses that the C files reach by a name.  They have no storage, so this file adds no bytes to the program.
;
; scratchpad: the PlayStation's scratchpad, 1 KB of fast memory.
; vertex_depths, vertex_fog: the depth and the fog of the corners of the model at work, 240 words each.  They are the last 1,920 bytes
; of the second primitive buffer, which ends where the program begins, at $80034800 (PRIMITIVE_AREA, engine.h).  The primitives stay
; clear of them because DrawBLF draws no more cells when 15,000 bytes of a buffer are left.
                section .rdata
scratchpad      equ     $1F800000
                xdef    scratchpad
vertex_depths   equ     $80034080
                xdef    vertex_depths
vertex_fog      equ     $80034440
                xdef    vertex_fog
