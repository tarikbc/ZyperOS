@ SPDX-License-Identifier: GPL-3.0-only
@ Original NDS radio test: the addresses of two DS, as a game sees them.
@ Each one reads its own from the firmware, and its save holds the address
@ of the DS that it was made on. A selects the wireless parent, which sends
@ a beacon until a child asks to join. The child takes the address in the
@ beacon and asks it, the parent answers to the address that asked, and then
@ sends one multiplayer command per frame. No address is known beforehand.
@ RAM from 0x02100004:
@   parent: commands answered, not answered. child: commands, ACKs
@   +0x10 this DS's own address, +0x18 the other one's
@   +0x20 parent: who replies to its commands. child: who the answer was for
@   +0x26 the save: 1 new, 2 made on this DS, 3 made on another one
.syntax unified
.arm
.text
start:
    ldr r0, =0x04000304       @ POWCNT2
    mov r1, #3
    strh r1, [r0]
    ldr r0, =0x04800000
    mov r1, #0
    strh r1, [r0,#0x36]       @ W_POWER_US on
    ldr r1, =0x4001
    strh r1, [r0,#4]          @ initialize RX FIFO 0x4000..47ff
    mov r1, #0x8000
    strh r1, [r0,#0x40]       @ radio power
    add r2, r0, #0x100
    mov r1, #0
    strh r1, [r2,#0x7e]       @ generated type 3 RF, channel 1
    mov r1, #5
    strh r1, [r2,#0x7c]
    mov r1, #3
    strh r1, [r0,#0xae]       @ enable LOC1 and CMD
    ldr r1, =0x0581
    strh r1, [r0,#0xd0]       @ any beacon, multiplayer ACKs and replies
    add r3, r0, #0x5000       @ TX header
    mov r5, #0x02100000
    add r6, r0, #0x4000       @ RX header
    add r4, r5, #0x10         @ own address
    mov r7, #0
    mov r8, #0
    bl next_frame             @ the ARM9 hands over the card
    bl next_frame
    @ The address in the firmware, at 0x36
    ldr r11, =0x040001c0
    ldr r12, =0x8900
    ldr r1, =0x00360003
    mov r10, r4
    bl read
    add r9, r0, #0x18         @ W_MACADDR
    mov r10, r4
    bl copy
    @ The address in the save, at 0
    ldr r11, =0x040001a0
    ldr r12, =0xa040
    mov r1, #3
    add r10, r5, #0x28
    bl read
    ldrh r1, [r5,#0x28]
    ldr lr, =0xffff
    cmp r1, lr
    bne old
    bic r12, r12, #0x40
    mov r1, #6                @ write enable
    bl byte
    orr r12, r12, #0x40
    mov r1, #2
    bl ask
    mov r9, #0
1:  cmp r9, #5
    biceq r12, r12, #0x40
    ldrb r1, [r4,r9]
    bl byte
    add r9, r9, #1
    cmp r9, #6
    bne 1b
    mov r1, #1
    b known
old:
    ldrh lr, [r4]
    cmp r1, lr
    ldrheq r1, [r5,#0x2a]
    ldrheq lr, [r4,#2]
    cmpeq r1, lr
    ldrheq r1, [r5,#0x2c]
    ldrheq lr, [r4,#4]
    cmpeq r1, lr
    moveq r1, #2
    movne r1, #3
known:
    strh r1, [r5,#0x26]
    bl listen
    ldr r1, =0x04000130
    ldrh r1, [r1]
    tst r1, #1
    bne client

    add r9, r0, #0x20         @ the parent's own address is W_BSSID
    mov r10, r4
    bl copy
    mov r1, #0x8000
    strh r1, [r0,#0x80]
    mov r1, #512
    strh r1, [r0,#0xc4]       @ W_CMDREPLYTIME
beacon:
    adr r10, everyone
    mov r11, r4
    mov r12, #0x80
    bl send
    bl next_frame
    bl heard
    b beacon
answer:                       @ to the address that asked: association ID 1
    add r9, r5, #0x18
    add r10, r6, #22
    bl copy
    bl listen
    add r10, r5, #0x18
    mov r11, r4
    mov r12, #0x10
    ldr r1, =0xc001
    strh r1, [r3,#40]
    bl send
    bl next_frame
    bl next_frame
command:
    adr r10, commanded
    mov r11, r4
    ldr r12, =0x0228
    bl fill
    mov r1, #512              @ for a reply, and the clients' mask
    strh r1, [r3,#36]
    mov r1, #2
    strh r1, [r3,#38]
    mov r1, #1
    strh r1, [r0,#0xee]       @ W_CMDCOUNTCNT
    ldr r1, =1500
    strh r1, [r2,#0x18]       @ W_CMDCOUNT 15000 us
    mov r1, #0x8800
    strh r1, [r0,#0x90]       @ W_TXSLOTCMD
    bl next_frame
    ldrh r1, [r3]
    cmp r1, #1
    addeq r7, r7, #1
    addne r8, r8, #1
    bl heard
    str r7, [r5,#4]
    str r8, [r5,#8]
    b command

everyone:
    .word 0xffffffff, 0xffff
commanded:                    @ 03:09:bf:00:00:00
    .word 0x00bf0903, 0

@ The parent after each frame: a child that asks, or a reply
heard:
    ldrh r1, [r0,#0x10]
    tst r1, #1
    bxeq lr
    ldrh r1, [r6,#12]
    cmp r1, #0
    beq answer
    push {lr}
    ldrh r1, [r6]
    and r1, r1, #15
    cmp r1, #15
    addeq r9, r5, #0x20
    addeq r10, r6, #22
    bleq copy
    bl listen
    pop {lr}
    bx lr

client:
    ldrh r1, [r0,#0x10]
    tst r1, #1
    beq client
    ldrh r1, [r6,#12]
    cmp r1, #0x80
    beq ask_parent
    cmp r1, #0x10
    beq joined
    ldrh r1, [r6]
    and r1, r1, #15
    cmp r1, #12
    addeq r7, r7, #1
    cmp r1, #13
    addeq r8, r8, #1
    str r7, [r5,#4]
    str r8, [r5,#8]
2:  bl listen
    b client
ask_parent:
    add r9, r5, #0x18
    add r10, r6, #28
    bl copy
    add r9, r0, #0x20
    add r10, r5, #0x18
    bl copy
    add r10, r5, #0x18
    mov r11, r10
    mov r12, #0
    bl send
    b 2b
joined:
    add r9, r5, #0x20
    add r10, r6, #16
    bl copy
    mov r1, #1
    strh r1, [r0,#0x28]       @ W_AIDLOW
    b 2b

@ A management frame at r3 and on LOC1: r12 type, r10 receiver, r11 BSSID
send:
    push {lr}
    bl fill
    mov r1, #0x8800
    strh r1, [r0,#0xa0]
    pop {lr}
    bx lr
fill:
    push {lr}
    mov r1, #0
    strh r1, [r3]
    strh r1, [r3,#4]
    mov r1, #0x14
    strh r1, [r3,#8]
    mov r1, #40
    strh r1, [r3,#10]
    strh r12, [r3,#12]
    add r9, r3, #16
    bl copy
    add r9, r3, #22
    mov r10, r4
    bl copy
    add r9, r3, #28
    mov r10, r11
    bl copy
    pop {lr}
    bx lr
copy:                         @ six bytes from r10 to r9, which may be Wi-Fi RAM
    ldrh r1, [r10]
    strh r1, [r9]
    ldrh r1, [r10,#2]
    strh r1, [r9,#2]
    ldrh r1, [r10,#4]
    strh r1, [r9,#4]
    bx lr
listen:                       @ the next frame goes to the start of the FIFO
    mov r1, #1
    strh r1, [r0,#0x10]
    orr r1, r1, #0x8000
    strh r1, [r0,#0x30]
    bx lr

@ Six bytes of a chip to r10. r11 its bus, r12 that bus's control with the
@ chip held, r1 the command and the address's last byte above it
read:
    push {lr}
    bl ask
    mov r9, #0
1:  cmp r9, #5
    biceq r12, r12, #0x840    @ let go with the last byte
    mov r1, #0
    bl byte
    strb r1, [r10,r9]
    add r9, r9, #1
    cmp r9, #6
    bne 1b
    pop {lr}
    bx lr
ask:
    push {r1,lr}
    and r1, r1, #0xff
    bl byte
    mov r1, #0
    bl byte
    ldr r1, =0x040001c0       @ the firmware has 24 address bits, the save 16
    cmp r11, r1
    moveq r1, #0
    bleq byte
    pop {r1,lr}
    push {lr}
    lsr r1, r1, #16
    bl byte
    pop {lr}
    bx lr
byte:
    strh r12, [r11]
    strh r1, [r11,#2]
1:  ldrh r1, [r11]
    tst r1, #0x80
    bne 1b
    ldrh r1, [r11,#2]
    and r1, r1, #0xff
    bx lr
next_frame:
    ldr r11, =0x04000006
1:  ldrh r1, [r11]
    cmp r1, #192
    bhs 1b
2:  ldrh r1, [r11]
    cmp r1, #192
    blo 2b
    bx lr
    .ltorg
