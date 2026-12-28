* road_at: screen position (1/8 px) of the centre line at distance d0.w (1/256 m)
* clobbers d0-d4/a0
    .text
    .align 2
    .globl road_at_asm
road_at_asm:
    moveq   #0,%d4
    move.w  %d0,%d4
    lsr.w   #3,%d4
    moveq   #0,%d3
    move.w  %d4,%d3
    add.l   %d3,%d3
    lea     recip,%a0
    move.w  (%a0,%d3.l),%d3         /* scale = 256 / z, 8.8 */
    move.w  %d3,at_sc
    and.w   #255,%d4                /* position between two grid points */
    rol.w   #6,%d0
    and.w   #62,%d0                 /* (z >> 11) * 2 */
    lea     gx,%a0
    add.w   %d0,%a0
    move.w  (%a0)+,%d1
    move.w  (%a0),%d2
    sub.w   %d1,%d2
    beq.s   1f
    muls.w  %d4,%d2
    asr.l   #8,%d2
    add.w   %d2,%d1
1:  lea     gy,%a0
    add.w   %d0,%a0
    move.w  (%a0)+,%d0
    move.w  (%a0),%d2
    sub.w   %d0,%d2
    beq.s   2f
    muls.w  %d4,%d2
    asr.l   #8,%d2
    add.w   %d2,%d0
2:  lsl.w   #3,%d0
    move.w  #589,%d2                /* CAM_H */
    sub.w   %d0,%d2
    muls.w  %d3,%d2
    lsl.l   #3,%d2
    swap    %d2                     /* Y */
    move.w  %d2,at_up
    muls.w  %d3,%d1
    cmp.l   #8192000,%d1            /* clamp X to +-8000 */
    ble.s   3f
    move.l  #8192000,%d1
3:  cmp.l   #-8192000,%d1
    bge.s   4f
    move.l  #-8192000,%d1
4:  lsl.l   #6,%d1
    swap    %d1
5:  muls.w  at_camx,%d3
    lsl.l   #3,%d3
    swap    %d3
    sub.w   %d3,%d1                 /* X */
    move.w  r_sin,%d3
    move.w  %d2,%d0
    muls.w  %d3,%d0
    lsl.l   #2,%d0
    swap    %d0
    add.w   %d1,%d0
    add.w   pivot_x,%d0
    move.w  %d0,at_x
    muls.w  %d3,%d1
    lsl.l   #2,%d1
    swap    %d1
    sub.w   %d1,%d2
    add.w   at_hy,%d2
    move.w  %d2,at_y
    rts
