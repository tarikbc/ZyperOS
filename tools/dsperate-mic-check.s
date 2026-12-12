@ The ARM7 program of tools/dsperate-mic-check.c: the DS's microphone read
@ as a game reads it, through the touchscreen controller's AUX channel (6),
@ 12 bits a sample, over and over: each sample into a ring of 4096
@ halfwords at 0x02100004, and the count of samples read at 0x02100000. The
@ words in that file are this, assembled: llvm-mc --triple=armv5te
@ -filetype=obj, then the .text.
.syntax unified
.arm
.text
start:
    ldr   r0, =0x02100000       @ the count, the ring after it
    mov   r1, #0
    str   r1, [r0]
    ldr   r2, =0x040001C0       @ SPICNT, SPIDATA at +2
    ldr   r3, =0x8A00           @ on, chip select held, the touchscreen, 4 MHz
    ldr   r4, =0x8200           @ the same, let go after the byte
    ldr   r8, =0x0FFF           @ the ring's index mask
loop:
    strh  r3, [r2]
    mov   r5, #0xE4             @ start, channel 6 (AUX), 12-bit, single-ended
    strb  r5, [r2, #2]
1:  ldrh  r5, [r2]              @ busy while bit 7 of SPICNT is set
    tst   r5, #0x80
    bne   1b
    mov   r5, #0
    strb  r5, [r2, #2]
2:  ldrh  r5, [r2]
    tst   r5, #0x80
    bne   2b
    ldrb  r6, [r2, #2]          @ bits 11-5
    strh  r4, [r2]
    mov   r5, #0
    strb  r5, [r2, #2]
3:  ldrh  r5, [r2]
    tst   r5, #0x80
    bne   3b
    ldrb  r7, [r2, #2]          @ bits 4-0, then three zeros
    lsl   r6, r6, #5
    orr   r6, r6, r7, lsr #3
    ldr   r1, [r0]
    and   r9, r1, r8
    add   r10, r0, #4
    add   r10, r10, r9, lsl #1
    strh  r6, [r10]
    add   r1, r1, #1
    str   r1, [r0]
    b     loop
    .ltorg
