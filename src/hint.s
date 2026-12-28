* Raster code: one H-int per two scanlines feeds plane A's vertical scroll, i.e. picks which
* row of the road wedge is shown on that line.  See src/raster.c for the RAM routine.

    .text
    .align 2

* line 27: from the next reload on, interrupt on every 2nd line
    .globl hint_stage0
hint_stage0:
    btst    #3,0xC00005             /* a request left pending from line 224 lands here in vblank: drop it */
    bne.s   1f
    move.w  #0x8A01,0xC00004
    move.l  #hint_stage1,hintCaller+2
1:  rte

* line 55: open VSRAM word 0 for writing (auto-increment is 0) then hand over to RAM code
    .globl hint_stage1
hint_stage1:
    move.w  #0x8F00,0xC00004
    move.l  #0x40000010,0xC00004
    move.l  vs_shown,hint_ram+2     /* reset here, not in the V-int: line 224's request may still be in flight then */
    move.l  #hint_ram,hintCaller+2
    jmp     hint_ram
