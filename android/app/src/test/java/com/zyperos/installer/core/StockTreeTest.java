package com.zyperos.installer.core;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertTrue;

import java.io.File;
import java.io.RandomAccessFile;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;
import org.junit.Test;

/** The R36S's board from a stock card's device tree, on the test trees the desktop's reader has */
public class StockTreeTest {
    private static final class Vector {
        List<String> boards;
        byte[] tree;
    }

    private final List<StockTree.Row> rows;
    private final Map<String, Vector> vectors = new LinkedHashMap<>();

    public StockTreeTest() throws Exception {
        rows = Repo.data().r36s.stock;
        Map<String, Object> file = Json.obj(Json.parse(Repo.text("installer/src-tauri/testdata/stock-trees.json")), "the trees");
        for (Object o : Json.list(file.get("trees"), "trees")) {
            Map<String, Object> t = Json.obj(o, "a tree");
            Vector v = new Vector();
            v.boards = Json.strings(t, "boards");
            String hex = Json.str(t, "tree");
            v.tree = new byte[hex.length() / 2];
            for (int i = 0; i < v.tree.length; i++) v.tree[i] = (byte) Integer.parseInt(hex.substring(2 * i, 2 * i + 2), 16);
            vectors.put(Json.str(t, "name"), v);
        }
    }

    @Test
    public void eachTreeIsItsBoards() {
        assertTrue(vectors.size() > rows.size());
        for (Map.Entry<String, Vector> v : vectors.entrySet()) {
            assertEquals(v.getKey(), v.getValue().boards, StockTree.boardsOf(v.getValue().tree, rows));
        }
    }

    @Test
    public void everyBoardButNotSureHasItsFacts() throws Exception {
        List<String> want = new ArrayList<>(), have = new ArrayList<>();
        for (InstallerData.Board b : Repo.data().r36s.boards) if (!b.id.equals("not-sure")) want.add(b.id);
        for (StockTree.Row r : rows) have.addAll(r.boards);
        want.sort(null);
        have.sort(null);
        assertEquals(want, have);
    }

    /** A good tree cut at every length, and with every byte of it changed: something or nothing, never a failure */
    @Test
    public void takesAnyFile() {
        byte[] good = vectors.get("ssp2").tree;
        for (int n = 0; n < good.length; n++) assertTrue(StockTree.boardsOf(Arrays.copyOf(good, n), rows).isEmpty());
        for (int at = 0; at < good.length; at++) {
            for (int v : new int[]{0x00, 0x01, 0x7F, 0x80, 0xFF}) {
                byte[] b = good.clone();
                b[at] = (byte) v;
                StockTree.boardsOf(b, rows);
            }
        }
        assertTrue(StockTree.boardsOf(new byte[StockTree.MAX_TREE + 1], rows).isEmpty());
    }

    /** A stock card: its boot partition with these files (a name, then its bytes), and a Linux system after it */
    private static CardProbe.Disk card(Object... files) throws Exception {
        File f = BootFatTest.imageHead(BootFatTest.fat16(32768, "BOOT"));
        try (RandomAccessFile raf = new RandomAccessFile(f, "rw")) {
            BootFat fat = BootFat.open(raf, BootFatTest.PART_AT);
            for (int i = 0; i < files.length; i += 2) fat.put("", (String) files[i], (byte[]) files[i + 1]);
            fat.flush();
        }
        byte[] b = Files.readAllBytes(f.toPath());
        assertTrue(f.delete());
        int end = b.length / 512;
        byte[] whole = Arrays.copyOf(b, b.length + 64 * 512);
        UpdatePlannerTest.mbr(whole, new long[][]{{0x0C, BootFatTest.PART_AT / 512, end - BootFatTest.PART_AT / 512}, {0x83, end, 64}});
        return new CardProbe.Disk() {
            @Override
            public byte[] read(long offset, int length) {
                return Arrays.copyOfRange(whole, (int) offset, (int) offset + length);
            }

            @Override
            public long size() {
                return whole.length;
            }
        };
    }

    private void reads(StockTree.Kind kind, List<String> boards, String file, Object... files) throws Exception {
        StockTree.Found f = StockTree.onCard(card(files), rows);
        assertEquals(kind, f.kind);
        assertEquals(boards, f.boards);
        assertEquals(file, f.file);
    }

    private static byte[] text(String s) {
        return s.getBytes(StandardCharsets.UTF_8);
    }

    /** The tree boot.ini loads is the one read, whatever else is on the card */
    @Test
    public void readsTheTreeTheCardStarts() throws Exception {
        byte[] panel2 = vectors.get("panel-2").tree, k36 = vectors.get("eep4").tree;
        byte[] ini = text("odroidgoa-uboot-config\n\n# load mmc 1:1 ${dtb_loadaddr} old.dtb\nload mmc 1:1 ${loadaddr} Image\n"
                + "  load mmc 1:1 ${dtb_loadaddr} rk3326-R36S-linux.dtb\r\nbooti\n");
        List<String> none = List.of();
        reads(StockTree.Kind.READ, List.of("panel-2"), "rk3326-r36s-linux.dtb", "boot.ini", ini, "rk3326-r36s-linux.dtb", panel2,
                "other.dtb", k36, "._other.dtb", text("x"), "old.dtb", k36);
        reads(StockTree.Kind.NO_CARD, none, "", "game.gba", text("x"));
        // One tree and nothing that names it; several, and nothing does
        reads(StockTree.Kind.READ, List.of("eep4", "k36p4"), "a.dtb", "a.dtb", k36);
        reads(StockTree.Kind.UNCLEAR, none, "", "a.dtb", k36, "b.dtb", panel2);
        // It names two, one that isn't there, or one by a path
        reads(StockTree.Kind.UNCLEAR, none, "", "boot.ini", text("load mmc 1:1 0x1 a.dtb\nload mmc 1:1 0x1 b.dtb\n"), "a.dtb", k36, "b.dtb", panel2);
        reads(StockTree.Kind.UNCLEAR, none, "", "boot.ini", text("load mmc 1:1 0x1 c.dtb"), "a.dtb", k36);
        reads(StockTree.Kind.UNCLEAR, none, "", "boot.ini", text("load mmc 1:1 0x1 ../a.dtb"), "a.dtb", k36);
        // A tree of no board's, and one far too large
        reads(StockTree.Kind.READ, none, "a.dtb", "a.dtb", text("no tree"));
        reads(StockTree.Kind.UNREADABLE, none, "a.dtb", "a.dtb", new byte[StockTree.MAX_TREE + 1]);
    }
}
