package com.zyperos.installer.core;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertNull;
import static org.junit.Assert.assertThrows;

import java.io.File;
import java.io.RandomAccessFile;
import java.nio.charset.StandardCharsets;
import org.junit.Test;

/** The board's lines and the carried handheld's line, into a boot partition and read back, as r36s.rs and carried.rs */
public class BootLinesTest {
    private static String read(BootFat fat, String path) throws Exception {
        byte[] b = fat.read(path);
        return b == null ? null : new String(b, StandardCharsets.UTF_8);
    }

    /** An R36S's boot partition: its r36s-boot.txt and the overlays it has */
    private static File r36s(String... overlays) throws Exception {
        File img = BootFatTest.imageHead(BootFatTest.fat16(32768, "R36SBOOT"));
        try (RandomAccessFile f = new RandomAccessFile(img, "rw")) {
            BootFat fat = BootFat.open(f, BootFatTest.PART_AT);
            fat.put("", "r36s-boot.txt", Repo.bytes("plastron/buildroot/board/r36s/r36s-boot.txt"));
            for (String o : overlays) fat.put("overlays", o, new byte[]{1});
            fat.flush();
        }
        return img;
    }

    @Test
    public void writesTheR36hsBoardAndReadsItBack() throws Exception {
        InstallerData.R36s r = Repo.data().r36s;
        File img = r36s("panel-4.dtbo", "panel-4v22.dtbo");
        try (RandomAccessFile f = new RandomAccessFile(img, "rw")) {
            BootFat fat = BootFat.open(f, BootFatTest.PART_AT);
            BootLines.board(fat, r, r.board("hl-r36h-v21"));
            fat.flush();
            BootLines.checkBoard(fat, r, r.board("hl-r36h-v21"));
            assertEquals("r36h", R36sBoot.handheldIn(read(fat, "r36s-boot.txt")));
            // Another board over it: the handheld's line goes
            BootLines.board(fat, r, r.board("v21"));
            fat.flush();
            BootLines.checkBoard(fat, r, r.board("v21"));
            assertNull(R36sBoot.handheldIn(read(fat, "r36s-boot.txt")));
            // The R36H's board doesn't read back as the R36S's
            assertThrows(CoreException.class, () -> BootLines.checkBoard(fat, r, r.board("hl-r36h-v21")));
        }
    }

    @Test
    public void writesTheR46hsBoardWithItsPartsAndReadsItBack() throws Exception {
        InstallerData.R36s r = Repo.data().r36s;
        File img = r36s("panel-r46h.dtbo", "board-r46h.dtbo", "panel-4v22.dtbo");
        try (RandomAccessFile f = new RandomAccessFile(img, "rw")) {
            BootFat fat = BootFat.open(f, BootFatTest.PART_AT);
            BootLines.board(fat, r, r.board("hl-r46h-v20"));
            fat.flush();
            BootLines.checkBoard(fat, r, r.board("hl-r46h-v20"));
            assertEquals("r46h", R36sBoot.partsIn(read(fat, "r36s-boot.txt")));
            // Another board over it: the parts' line goes
            BootLines.board(fat, r, r.board("v21"));
            fat.flush();
            BootLines.checkBoard(fat, r, r.board("v21"));
            assertNull(R36sBoot.partsIn(read(fat, "r36s-boot.txt")));
            // An image with the V22's panel and no overlay for its parts
            CoreException e = assertThrows(CoreException.class, () -> BootLines.board(fat, r, r.board("hl-r46h-v22")));
            assertEquals(CoreException.Kind.NO_OVERLAY, e.kind);
        }
    }

    @Test
    public void refusesABoardTheImageHasNothingFor() throws Exception {
        InstallerData.R36s r = Repo.data().r36s;
        File img = r36s("panel-4.dtbo");
        try (RandomAccessFile f = new RandomAccessFile(img, "rw")) {
            BootFat fat = BootFat.open(f, BootFatTest.PART_AT);
            CoreException e = assertThrows(CoreException.class, () -> BootLines.board(fat, r, r.board("plus-v20")));
            assertEquals(CoreException.Kind.NO_OVERLAY, e.kind);
            assertEquals("overlays/panel-plus.dtbo", e.detail);
            e = assertThrows(CoreException.class, () -> BootLines.board(fat, r, r.board("not-sure")));
            assertEquals(CoreException.Kind.NO_OVERLAY, e.kind);
        }
    }

    @Test
    public void namesTheBrickProOnTheBricksImage() throws Exception {
        InstallerData d = Repo.data();
        for (boolean pro : new boolean[]{true, false}) {
            File img = BootFatTest.imageHead(BootFatTest.fat16(32768, "BRICKBOOT"));
            try (RandomAccessFile f = new RandomAccessFile(img, "rw")) {
                BootFat fat = BootFat.open(f, BootFatTest.PART_AT);
                fat.put("a", "brick.dtb", new byte[]{1});
                if (pro) fat.put("a", "brickpro.dtb", new byte[]{2});
                if (pro) {
                    BootLines.carried(fat, d.carried, "brickpro");
                    fat.flush();
                    BootLines.checkCarried(fat, d.carried, "brickpro");
                    assertEquals("zy_handheld=brickpro\n", read(fat, "brick-boot.txt"));
                } else {
                    // An image from before the Brick Pro: nothing for it, nothing written
                    CoreException e = assertThrows(CoreException.class, () -> BootLines.carried(fat, d.carried, "brickpro"));
                    assertEquals(CoreException.Kind.OLDER, e.kind);
                    assertNull(read(fat, "brick-boot.txt"));
                }
            }
        }
    }
}
