package com.zyperos.installer.core;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertNull;

import java.util.ArrayList;
import java.util.Arrays;
import java.util.List;
import org.junit.Test;

/** The desktop installer's r36s.rs tests of the board line, on the card's own r36s-boot.txt */
public class R36sBootTest {
    private static List<String> lines(String text) {
        List<String> out = new ArrayList<>(Arrays.asList(text.split("\n", -1)));
        if (!out.isEmpty() && out.get(out.size() - 1).isEmpty()) out.remove(out.size() - 1);
        for (int i = 0; i < out.size(); i++) {
            String l = out.get(i);
            if (l.endsWith("\r")) out.set(i, l.substring(0, l.length() - 1));
        }
        return out;
    }

    private static int count(String text, String part) {
        int n = 0;
        for (int at = text.indexOf(part); at >= 0; at = text.indexOf(part, at + 1)) n++;
        return n;
    }

    @Test
    public void writesThePanelWhereTheHelpSays() throws Exception {
        InstallerData.R36s r = Repo.data().r36s;
        String cards = Repo.text("plastron/buildroot/board/r36s/" + r.bootTxt);
        assertNull("the card as built picks none", R36sBoot.panelIn(cards));
        String text = R36sBoot.withBoard(r, cards, "4v22");
        assertEquals("4v22", R36sBoot.panelIn(text));
        // One line more, right under the example, and nothing else changed
        List<String> l = lines(text);
        int at = l.indexOf("#zy_panel=0");
        assertEquals("zy_panel=4v22", l.get(at + 1));
        List<String> without = new ArrayList<>(l);
        without.remove(at + 1);
        assertEquals(lines(cards), without);
        // Picked again: the line replaced, never two
        String again = R36sBoot.withBoard(r, text, "0");
        assertEquals("0", R36sBoot.panelIn(again));
        assertEquals(1, count(again, "\nzy_panel="));
        assertEquals(R36sBoot.withBoard(r, cards, "0"), again);
    }

    @Test
    public void writesACloneBoardWhereTheHelpSays() throws Exception {
        InstallerData.R36s r = Repo.data().r36s;
        String cards = Repo.text("plastron/buildroot/board/r36s/" + r.bootTxt);
        assertNull(R36sBoot.cloneIn(cards));
        String text = R36sBoot.withBoard(r, cards, "v3pa");
        assertEquals("v3pa", R36sBoot.cloneIn(text));
        assertNull(R36sBoot.panelIn(text));
        List<String> l = lines(text);
        int at = -1;
        for (int i = 0; i < l.size() && at < 0; i++) if (l.get(i).startsWith("#zy_clone=")) at = i;
        assertEquals("zy_clone=v3pa", l.get(at + 1));
        List<String> without = new ArrayList<>(l);
        without.remove(at + 1);
        assertEquals(lines(cards), without);
        // A board is a panel or a clone: picking one takes the other out
        String panel = R36sBoot.withBoard(r, text, "4");
        assertNull(R36sBoot.cloneIn(panel));
        assertEquals("4", R36sBoot.panelIn(panel));
        assertEquals(R36sBoot.withBoard(r, cards, "4"), panel);
        String back = R36sBoot.withBoard(r, panel, "g80p9");
        assertEquals("g80p9", R36sBoot.cloneIn(back));
        assertNull(R36sBoot.panelIn(back));
        assertEquals(R36sBoot.withBoard(r, cards, "g80p9"), back);
        // Not fooled by a longer key, nor by a comment
        assertNull(R36sBoot.cloneIn("zy_clones=v2p1\n#zy_clone=v2p1\n"));
        assertEquals("zy_clone=v2p1\n", R36sBoot.withBoard(r, "zy_clone=v1p3a\nzy_panel=0\n", "v2p1"));
        assertEquals("overlays/clone-v2p1.dtbo", R36sBoot.overlayOf(r, "v2p1"));
        assertEquals("overlays/panel-4v22.dtbo", R36sBoot.overlayOf(r, "4v22"));
    }

    /** The R36H's boards name it, a line under its own example; another board takes it out */
    @Test
    public void namesTheR36hOnItsBoardsAndOnNoOther() throws Exception {
        InstallerData.R36s r = Repo.data().r36s;
        String cards = Repo.text("plastron/buildroot/board/r36s/" + r.bootTxt);
        assertNull("the card as built names none", R36sBoot.handheldIn(cards));
        String text = R36sBoot.forBoard(r, cards, r.board("hl-r36h-v21"));
        assertEquals("4v22", R36sBoot.panelIn(text));
        assertEquals("r36h", R36sBoot.handheldIn(text));
        List<String> l = lines(text);
        int at = l.indexOf("#zy_handheld=r36h");
        assertEquals("zy_handheld=r36h", l.get(at + 1));
        List<String> without = new ArrayList<>(l);
        without.remove(at + 1);
        assertEquals(lines(R36sBoot.withBoard(r, cards, "4v22")), without);
        // A card made again for another board names no handheld: an R36S, a clone, a panel, the Plus
        for (String other : new String[]{"v21", "v2p1", "panel-4", "plus-v20"}) {
            String again = R36sBoot.forBoard(r, text, r.board(other));
            assertNull(other, R36sBoot.handheldIn(again));
        }
        // And for the R36H again: one line, never two
        String twice = R36sBoot.forBoard(r, text, r.board("hl-r36h-v20"));
        assertEquals(1, count(twice, "\nzy_handheld="));
        assertEquals("4", R36sBoot.panelIn(twice));
        assertEquals("zy_panel=4\nzy_handheld=r36h\n", R36sBoot.withHandheld("zy_panel=4\n", "r36h"));
        assertEquals("zy_panel=4\n", R36sBoot.withHandheld("zy_handheld=r36h\nzy_panel=4\n", null));
    }

    /** The R46H's boards: their panel, the handheld and their own parts; another board takes them out */
    @Test
    public void writesTheR46hsPartsAndTakesThemOut() throws Exception {
        InstallerData.R36s r = Repo.data().r36s;
        String cards = Repo.text("plastron/buildroot/board/r36s/" + r.bootTxt);
        assertNull("the card as built names none", R36sBoot.partsIn(cards));
        String text = R36sBoot.forBoard(r, cards, r.board("hl-r46h-v20"));
        assertEquals("r46h", R36sBoot.panelIn(text));
        assertEquals("r46h", R36sBoot.handheldIn(text));
        assertEquals("r46h", R36sBoot.partsIn(text));
        List<String> l = lines(text);
        assertEquals("zy_board=r46h", l.get(l.indexOf("#zy_board=r46h") + 1));
        String v22 = R36sBoot.forBoard(r, text, r.board("hl-r46h-v22"));
        assertEquals("r46hv22", R36sBoot.panelIn(v22));
        assertEquals("r46hv22", R36sBoot.partsIn(v22));
        assertEquals(1, count(v22, "\nzy_board="));
        for (String other : new String[]{"v21", "hl-r36h-v21", "v2p1", "panel-r46h"}) {
            assertNull(other, R36sBoot.partsIn(R36sBoot.forBoard(r, text, r.board(other))));
        }
        assertEquals("zy_panel=r46h\nzy_board=r46h\n", R36sBoot.withParts("zy_panel=r46h\n", "r46h"));
        assertEquals("zy_panel=4\n", R36sBoot.withParts("zy_board=r46h\nzy_panel=4\n", null));
    }

    @Test
    public void writesThePanelInAnyFile() throws Exception {
        InstallerData.R36s r = Repo.data().r36s;
        assertEquals("zy_panel=2\n", R36sBoot.withBoard(r, "", "2"));
        assertEquals("zy_dtb=x.dtb\nzy_panel=2\n", R36sBoot.withBoard(r, "zy_dtb=x.dtb", "2"));
        assertEquals("zy_audio=SPK\nzy_panel=3\n", R36sBoot.withBoard(r, "zy_panel=1\nzy_audio=SPK\n", "3"));
        assertEquals("# a\r\n#zy_panel=0\r\nzy_panel=4\r\n", R36sBoot.withBoard(r, "# a\r\n#zy_panel=0\r\nzy_panel=1\r\n", "4"));
        assertEquals("#zy_panel=0\nzy_panel=4\n", R36sBoot.withBoard(r, "#zy_panel=0", "4"));
        assertEquals("the last one, as env import", "4v22", R36sBoot.panelIn("zy_panel=1\n  zy_panel=4v22 \n#zy_panel=0\n"));
        assertNull(R36sBoot.panelIn("#zy_panel=1\n # zy_panel=2\n"));
    }
}
