* a0 = Frame { l p, w first, w count, w n, w r, w up, w dn }   d0 = x  d1 = y  d2 = attribute (tile included)
* Piece { w dy, w size << 8, w tile, w dx, w dx when flipped }       clobbers d3-d5/a0-a1
    .text
    .align 2
    .globl spr_put
spr_put:
    move.w  10(%a0),%d3
    move.w  %d0,%d4
    add.w   %d3,%d4
    ble     9f
    move.w  %d0,%d4
    sub.w   %d3,%d4
    cmp.w   #320,%d4
    bge     9f
    move.w  %d1,%d4
    add.w   12(%a0),%d4
    cmp.w   #208,%d4
    bge     9f
    move.w  %d1,%d4
    add.w   14(%a0),%d4
    cmp.w   #16,%d4
    ble     9f
    move.w  spr_count,%d3
    cmp.w   spr_max,%d3
    bcc     9f
    move.l  spr_ptr,%a1
    move.w  8(%a0),%d5
    subq.w  #1,%d5
    move.l  (%a0),%a0
    add.w   #128,%d0
    add.w   #128,%d1
    btst    #11,%d2
    bne.s   5f
1:  move.w  (%a0)+,%d4
    add.w   %d1,%d4
    move.w  %d4,(%a1)+
    addq.w  #1,%d3
    move.w  (%a0)+,%d4
    move.b  %d3,%d4
    move.w  %d4,(%a1)+
    move.w  (%a0)+,%d4
    add.w   %d2,%d4
    cmpi.w  #152,-4(%a1)            /* all of it above the road: let the text through */
    bgt.s   3f
    and.w   #0x7FFF,%d4
3:  move.w  %d4,(%a1)+
    move.w  (%a0)+,%d4
    addq.l  #2,%a0
    add.w   %d0,%d4
    bgt.s   2f
    moveq   #1,%d4                  /* x = 0 would mask the line */
2:  move.w  %d4,(%a1)+
    cmp.w   #448,%d4               /* beside the screen: no place in the table for it */
    bge.s   4f
    cmp.w   #97,%d4
    bcs.s   4f
    dbra    %d5,1b
    bra     8f
4:  subq.w  #8,%a1
    subq.w  #1,%d3
    dbra    %d5,1b
8:  move.w  %d3,spr_count
    move.l  %a1,spr_ptr
9:  rts

5:  move.w  (%a0)+,%d4
    add.w   %d1,%d4
    move.w  %d4,(%a1)+
    addq.w  #1,%d3
    move.w  (%a0)+,%d4
    move.b  %d3,%d4
    move.w  %d4,(%a1)+
    move.w  (%a0)+,%d4
    add.w   %d2,%d4
    cmpi.w  #152,-4(%a1)
    bgt.s   7f
    and.w   #0x7FFF,%d4
7:  move.w  %d4,(%a1)+
    addq.l  #2,%a0
    move.w  (%a0)+,%d4
    add.w   %d0,%d4
    bgt.s   6f
    moveq   #1,%d4
6:  move.w  %d4,(%a1)+
    cmp.w   #448,%d4               /* beside the screen: no place in the table for it */
    bge.s   4f
    cmp.w   #97,%d4
    bcs.s   4f
    dbra    %d5,5b
    bra     8b
4:  subq.w  #8,%a1
    subq.w  #1,%d3
    dbra    %d5,5b
    bra     8b
