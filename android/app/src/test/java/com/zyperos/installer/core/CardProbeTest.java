package com.zyperos.installer.core;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertNull;
import static org.junit.Assert.assertTrue;

import java.nio.charset.StandardCharsets;
import java.util.List;
import org.junit.Test;

/** What a card has, from its own bytes: its system, whether it has started, its name */
public class CardProbeTest {
    private static final int SECTOR = 512;

    private static CardProbe.Disk disk(byte[] b) {
        return new CardProbe.Disk() {
            @Override
            public byte[] read(long offset, int length) {
                return java.util.Arrays.copyOfRange(b, (int) offset, (int) offset + length);
            }

            @Override
            public long size() {
                return b.length;
            }
        };
    }

    /** An exFAT volume's first sector and its root directory's first cluster, with a label entry */
    private static void exfat(byte[] card, int at, String label) {
        card[at] = (byte) 0xEB;
        card[at + 1] = 0x76;
        card[at + 2] = (byte) 0x90;
        System.arraycopy("EXFAT   ".getBytes(StandardCharsets.US_ASCII), 0, card, at + 3, 8);
        UpdatePlannerTest.le(card, at + 88, 8, 4);   // cluster heap at sector 8
        UpdatePlannerTest.le(card, at + 96, 4, 4);   // root directory: cluster 4
        card[at + 108] = 9;                          // 512-byte sectors
        card[at + 109] = 0;                          // one sector a cluster
        card[at + 510] = 0x55;
        card[at + 511] = (byte) 0xAA;
        int root = at + (8 + 2) * SECTOR;
        card[root] = (byte) 0x81;                    // the allocation bitmap's entry first
        int e = root + 32;
        card[e] = (byte) 0x83;
        card[e + 1] = (byte) label.length();
        byte[] name = label.getBytes(StandardCharsets.UTF_16LE);
        System.arraycopy(name, 0, card, e + 2, name.length);
    }

    /** A Pixel 2 card: its boot partition, its root, and the games partition its first start makes */
    private static byte[] card(boolean started, String bootLabel) {
        int boot = 2048, bootSectors = 32768, rootAt = boot + bootSectors, rootSectors = 4096;
        int games = rootAt + rootSectors, gamesSectors = 64;
        byte[] c = new byte[(games + gamesSectors) * SECTOR];
        long[][] parts = started
                ? new long[][]{{0x0C, boot, bootSectors}, {0x83, rootAt, rootSectors}, {0x07, games, gamesSectors}}
                : new long[][]{{0x0C, boot, bootSectors}, {0x83, rootAt, rootSectors}};
        UpdatePlannerTest.mbr(c, parts);
        byte[] fat = BootFatTest.fat16(bootSectors, bootLabel);
        System.arraycopy(fat, 0, c, boot * SECTOR, SECTOR);
        if (started) exfat(c, games * SECTOR, "ZYPEROS");
        return c;
    }

    /** After the stock card was read in its reader, only the card chosen before is written */
    @Test
    public void onlyTheChosenCardIsWritten() throws Exception {
        byte[] mine = card(true, "PX2BOOT");
        long id = CardProbe.idOf(disk(mine));
        long size = mine.length;
        byte[] head = java.util.Arrays.copyOf(card(false, "PX2BOOT"), UpdatePlanner.HEAD);
        assertTrue(WriteGuard.allows(disk(mine), id, size, false, null));
        // Used on another device meanwhile: the same card
        byte[] used = mine.clone();
        used[(2048 + 32768 + 4096) * SECTOR + 112] = 40;
        assertTrue(WriteGuard.allows(disk(used), id, size, false, null));
        // The same image on a card of the same size, whose first start made a games partition of its own
        byte[] twin = mine.clone();
        twin[(2048 + 32768 + 4096) * SECTOR + 100] = 7;
        assertFalse(WriteGuard.allows(disk(twin), id, size, false, null));
        // A stock card of the same size, a blank one, and one that isn't known
        byte[] stock = new byte[mine.length];
        UpdatePlannerTest.mbr(stock, new long[][]{{0x0C, 32768, 2048}});
        assertFalse(WriteGuard.allows(disk(stock), id, size, false, null));
        assertFalse(WriteGuard.allows(disk(new byte[mine.length]), id, size, false, null));
        assertFalse(WriteGuard.allows(disk(mine), null, size, false, null));
        assertFalse(WriteGuard.allows(disk(mine), id, size + SECTOR, false, null));
        // An install going on after the reader dropped: the image's table is on the card by then
        byte[] begun = card(false, "PX2BOOT");
        byte[] sized = java.util.Arrays.copyOf(begun, mine.length);
        assertTrue(WriteGuard.allows(disk(sized), id, size, true, head));
        assertFalse(WriteGuard.allows(disk(sized), id, size, false, head));
        assertFalse(WriteGuard.allows(disk(stock), id, size, true, head));
    }

    /** A card formatted whole, which Android may mount between two looks, stays itself */
    @Test
    public void aCardWithNoTableIsKnownByItsSerial() throws Exception {
        byte[] whole = new byte[64 * SECTOR];
        exfat(whole, 0, "GAMES");
        byte[] used = whole.clone();
        used[106] = 2;
        used[112] = 40;
        byte[] other = whole.clone();
        other[100] = 7;
        long id = CardProbe.idOf(disk(whole));
        assertEquals(id, CardProbe.idOf(disk(used)));
        assertTrue(id != CardProbe.idOf(disk(other)));
        assertTrue(id != CardProbe.idOf(disk(new byte[64 * SECTOR])));
    }

    @Test
    public void aStartedZyperosCard() throws Exception {
        CardProbe.Card c = CardProbe.read(disk(card(true, "PX2BOOT")), List.of("PX2BOOT", "R36SBOOT"));
        assertEquals("PX2BOOT", c.system);
        assertTrue(c.started);
        assertEquals("ZYPEROS", c.label);
    }

    @Test
    public void aNewCardHasNoGamesPartitionYet() throws Exception {
        CardProbe.Card c = CardProbe.read(disk(card(false, "R36SBOOT")), List.of("PX2BOOT", "R36SBOOT"));
        assertEquals("R36SBOOT", c.system);
        assertFalse(c.started);
        assertNull(c.label);
    }

    @Test
    public void aCardWithNoZyperosIsNamedByItsLargestVolume() throws Exception {
        CardProbe.Card c = CardProbe.read(disk(card(true, "NOTOURS")), List.of("PX2BOOT"));
        assertNull(c.system);
        assertTrue(c.started);
        // The boot-sized FAT is the largest here
        assertEquals("NOTOURS", c.label);
        // No table at all: the card is one exFAT volume
        byte[] whole = new byte[16 * SECTOR];
        exfat(whole, 0, "GAMES");
        c = CardProbe.read(disk(whole), List.of("PX2BOOT"));
        assertNull(c.system);
        assertEquals("GAMES", c.label);
    }

    @Test
    public void anEmptyCardHasNothingToSay() throws Exception {
        CardProbe.Card c = CardProbe.read(disk(new byte[64 * SECTOR]), List.of("PX2BOOT"));
        assertNull(c.system);
        assertNull(c.label);
    }
}
