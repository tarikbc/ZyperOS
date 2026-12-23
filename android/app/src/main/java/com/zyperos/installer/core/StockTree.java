package com.zyperos.installer.core;

import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.security.MessageDigest;
import java.security.NoSuchAlgorithmException;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.Collections;
import java.util.HashMap;
import java.util.List;
import java.util.Locale;
import java.util.Map;
import java.util.function.Predicate;

/**
 * The R36S's board, read from the card it came with: the desktop installer's stocktree.rs, which
 * says how and why. A stock card's boot partition holds the device tree its own system runs on, and
 * a tree that says all that one of the boards' lines says (installer-data.json's r36s.stock, made
 * from ZyperOS's own overlays by tools/stock_boards.py) is that board, or one of the few that share
 * the line; any other is none this knows, never the nearest. The file is a player's card's, so every
 * offset and size in it is held to the file. The same test trees hold both readers. Plain Java, no
 * Android: the unit tests hold it.
 */
public final class StockTree {
    /** The most a tree is read of. The stock trees are 60 to 130 KB */
    public static final int MAX_TREE = 1 << 20;

    /** The deepest a tree's nodes go, as the kernel reads one (FDT_MAX_DEPTH) */
    private static final int MAX_DEPTH = 64;

    /** The file a stock card's boot loader runs, whose "load ... NAME.dtb" line names the tree in use */
    private static final String BOOT_INI = "boot.ini";

    /** A stock card's boot partition is no larger than this: the games' are not looked through */
    private static final long MAX_BOOT = 2L << 30;

    /** What the tree of one board, or of the few that share it, says; null is not compared */
    public static final class Row {
        public final List<String> boards;
        final String init, volume, reset, power, enable, sticks, sound, mode, jack;
        final boolean nativeMode;

        Row(Map<String, Object> o) {
            boards = Collections.unmodifiableList(Json.strings(o, "boards"));
            init = Json.str(o, "init");
            volume = Json.str(o, "volume");
            reset = Json.str(o, "reset");
            power = Json.strOrNull(o, "power");
            enable = Json.str(o, "enable");
            sticks = Json.str(o, "sticks");
            sound = Json.strOrNull(o, "sound");
            mode = Json.strOrNull(o, "mode");
            nativeMode = Json.bool(o, "native");
            jack = Json.strOrNull(o, "jack");
        }
    }

    /** What reading a stock card came to */
    public enum Kind {
        /** A tree was read: its boards, or none for one this doesn't know */
        READ,
        /** No card with a stock tree on it */
        NO_CARD,
        /** Several trees, and nothing that says which one is in use */
        UNCLEAR,
        /** The tree's file can't be read */
        UNREADABLE,
    }

    public static final class Found {
        public final Kind kind;
        /** The boards the tree is the tree of, by their ids */
        public final List<String> boards;
        /** The tree's file, by its name */
        public final String file;

        public Found(Kind kind, List<String> boards, String file) {
            this.kind = kind;
            this.boards = boards;
            this.file = file;
        }
    }

    private StockTree() {
    }

    // ---- the flattened tree ---------------------------------------------------------------

    /** Not a whole tree, or one with none of what a stock tree has */
    private static final class NoTree extends Exception {
        NoTree() {
            super(null, null, false, false);
        }
    }

    private static final class Node {
        final String name;
        final Node parent;
        final List<Node> kids = new ArrayList<>();
        final Map<String, byte[]> props = new HashMap<>();

        Node(String name, Node parent) {
            this.name = name;
            this.parent = parent;
        }

        Long number(String prop) {
            byte[] v = props.get(prop);
            return v == null || v.length < 4 ? null : be32(v, 0);
        }

        boolean is(String... any) {
            byte[] v = props.get("compatible");
            if (v == null) return false;
            for (String c : latin(v, 0, v.length).split("\0")) if (Arrays.asList(any).contains(c)) return true;
            return false;
        }

        /** Whether the kernel runs it: neither it nor a node it is in is off */
        boolean on() {
            for (Node n = this; n != null; n = n.parent) {
                byte[] s = n.props.get("status");
                if (s != null && !Arrays.asList("okay\0", "ok\0").contains(latin(s, 0, s.length))) return false;
            }
            return true;
        }
    }

    /** One char a byte, so any name is a string and no two names are the same one */
    private static String latin(byte[] b, int at, int len) {
        return new String(b, at, len, StandardCharsets.ISO_8859_1);
    }

    private static long be32(byte[] b, int o) {
        return (b[o] & 0xFFL) << 24 | (b[o + 1] & 0xFFL) << 16 | (b[o + 2] & 0xFFL) << 8 | (b[o + 3] & 0xFFL);
    }

    private static final class Tree {
        final byte[] b;
        final int end;
        final List<Node> nodes = new ArrayList<>();
        final Map<Long, Node> byPhandle = new HashMap<>();

        long word(long at) throws NoTree {
            if (at < 0 || at + 4 > end) throw new NoTree();
            return be32(b, (int) at);
        }

        /** The string at {@code at}, up to its nul, which must be there */
        String string(long at) throws NoTree {
            if (at < 0 || at >= end) throw new NoTree();
            for (int i = (int) at; i < end; i++) if (b[i] == 0) return latin(b, (int) at, i - (int) at);
            throw new NoTree();
        }

        /** The flattened tree's own format: a head, its structure's tokens and its names */
        Tree(byte[] file) throws NoTree {
            b = file;
            if (file.length > MAX_TREE || file.length < 40 || be32(file, 0) != 0xd00dfeedL || be32(file, 4) > file.length) throw new NoTree();
            end = (int) be32(file, 4);
            long at = word(8), names = word(12), version = word(20);
            if (version < 16 || version > 17 || at < 40 || at % 4 != 0 || names > end) throw new NoTree();
            Node open = null;
            int depth = 0;
            while (true) {
                long token = word(at);
                at += 4;
                if (token == 1) {
                    if (depth == MAX_DEPTH || (open == null && !nodes.isEmpty())) throw new NoTree();
                    String name = string(at);
                    at = at + name.length() + 1 + 3 & ~3L;
                    Node n = new Node(name, open);
                    if (open != null) open.kids.add(n);
                    nodes.add(n);
                    open = n;
                    depth++;
                } else if (token == 2) {
                    if (open == null) throw new NoTree();
                    open = open.parent;
                    depth--;
                } else if (token == 3) {
                    long size = word(at), name = word(at + 4);
                    at += 8;
                    if (open == null || at + size > end) throw new NoTree();
                    byte[] value = Arrays.copyOfRange(b, (int) at, (int) (at + size));
                    String key = string(names + name);
                    open.props.put(key, value);
                    if (key.equals("phandle")) {
                        if (value.length < 4) throw new NoTree();
                        byPhandle.put(be32(value, 0), open);
                    }
                    at = at + size + 3 & ~3L;
                } else if (token == 9 && open == null && !nodes.isEmpty()) {
                    return;
                } else if (token != 4) {
                    throw new NoTree();
                }
            }
        }

        /** The nodes in use that {@code test} takes */
        List<Node> all(Predicate<Node> test) {
            List<Node> out = new ArrayList<>();
            for (Node n : nodes) if (test.test(n) && n.on()) out.add(n);
            return out;
        }

        Node one(Predicate<Node> test) throws NoTree {
            List<Node> found = all(test);
            if (found.size() != 1) throw new NoTree();
            return found.get(0);
        }

        Node first(Predicate<Node> test) {
            List<Node> found = all(test);
            return found.isEmpty() ? null : found.get(0);
        }

        /** A property's one GPIO as a row writes it, "gpio3 PC0 low", or null */
        String line(Node n, String prop) {
            byte[] v = n == null ? null : n.props.get(prop);
            if (v == null || v.length != 12) return null;
            Node bank = byPhandle.get(be32(v, 0));
            if (bank == null || !bank.props.containsKey("gpio-controller")) return null;
            int number = Arrays.asList("ff040000", "ff250000", "ff260000", "ff270000")
                    .indexOf(bank.name.substring(bank.name.lastIndexOf('@') + 1));
            long pin = be32(v, 4);
            if (number < 0 || pin > 31) return null;
            return "gpio" + number + " P" + "ABCD".charAt((int) pin / 8) + pin % 8 + ((be32(v, 8) & 1) == 1 ? " low" : " high");
        }
    }

    // ---- what a stock tree says -------------------------------------------------------------

    private static final class Facts {
        final String init, volume, reset, power, enable, sticks, sound, near60, nativeMode, jack;

        Facts(Tree t) throws NoTree {
            // One panel in use, on four lanes: every board of the list has it so
            Node panel = t.one(n -> n.props.containsKey("panel-init-sequence"));
            Long lanes = panel.number("dsi,lanes");
            if (lanes == null || lanes != 4) throw new NoTree();
            init = initSum(panel.props.get("panel-init-sequence"));
            reset = need(t.line(panel, "reset-gpios"));
            String on = panel.props.containsKey("enable-gpios") ? need(t.line(panel, "enable-gpios")) : "none";
            // Its power: a rail of the RK817's, by its name there, or a switch on a GPIO that is on
            // while high, which some trees name as the panel's own enable line in place of a supply
            Long psu = panel.number("power-supply");
            if (psu != null) {
                Node supply = t.byPhandle.get(psu);
                if (supply == null) throw new NoTree();
                if (supply.is("regulator-fixed")) {
                    if (!supply.props.containsKey("enable-active-high")) throw new NoTree();
                    power = need(t.line(supply, "gpio"));
                } else {
                    power = supply.name;
                }
            } else if (on.endsWith(" high")) {
                power = on;
                on = "none";
            } else {
                power = "none";
            }
            enable = on;

            // The modes: the one nearest 60 Hz, the first of two as near, and the tree's native one
            Node timings = null;
            for (Node n : panel.kids) if (timings == null && n.name.equals("display-timings")) timings = n;
            if (timings == null || timings.kids.isEmpty()) throw new NoTree();
            String near = null, own = null;
            double best = 0;
            Long handle = timings.number("native-mode");
            for (Node m : timings.kids) {
                long clock = number(m, "clock-frequency") / 1000;
                long[] h = numbers(m, "hactive", "hfront-porch", "hsync-len", "hback-porch");
                long[] v = numbers(m, "vactive", "vfront-porch", "vsync-len", "vback-porch");
                String text = clock + " " + write(h) + " " + write(v);
                double size = (double) Arrays.stream(h).sum() * Arrays.stream(v).sum();
                if (size > 0) {
                    double off = Math.abs(clock * 1000.0 / size - 60);
                    if (near == null || off < best) {
                        near = text;
                        best = off;
                    }
                }
                if (own == null && handle != null && handle.equals(m.number("phandle"))) own = text;
            }
            near60 = near;
            nativeMode = own;

            // The volume keys: up and down on GPIOs, or both on the ADC
            String up = null, down = null;
            for (Node keys : t.all(n -> n.is("gpio-keys"))) {
                for (Node k : keys.kids) {
                    Long code = k.number("linux,code");
                    if (code == null) continue;
                    if (code == 115 && up == null) up = t.line(k, "gpios");
                    if (code == 114 && down == null) down = t.line(k, "gpios");
                }
            }
            boolean adc = t.first(n -> n.is("adc-keys", "rockchip,key")) != null;
            if (up != null && down != null && !adc) volume = up + ", " + down;
            else if (up == null && down == null && adc) volume = "ADC";
            else throw new NoTree();

            // The joypad, by the names the trees for ArkOS give it and by the vendors' own, whose
            // rocker0 is the sticks' enable line
            Node pad = t.one(n -> n.is("odroidgo3-joypad", "rocknix-singleadc-joypad", "play_joystick", "micro,gamepad"));
            String amux = t.line(pad, "amux-en-gpios");
            sticks = need(amux != null ? amux : t.line(pad, "rocker0-gpios"));

            // The speaker: its amplifier's line, on the sound card or the codec, and whether it is
            // fed from the headphone output
            Node codec = t.first(n -> n.is("rockchip,rk817-codec"));
            Node card = t.first(n -> n.name.equals("rk817-sound"));
            String amp = t.line(card, "spk-con-gpio");
            if (amp == null) amp = t.line(codec, "spk-ctl-gpios");
            sound = (amp == null ? "none" : amp)
                    + (codec != null && codec.props.containsKey("use-ext-amplifier") ? ", headphone output" : "");
            String plug = t.line(card, "simple-audio-card,hp-det-gpio");
            jack = plug != null ? plug : t.line(t.first(n -> n.is("rockchip_headset")), "headset_gpio");
        }

        private static String need(String line) throws NoTree {
            if (line == null) throw new NoTree();
            return line;
        }

        private static long number(Node n, String prop) {
            Long v = n.number(prop);
            return v == null ? 0 : v;
        }

        private static long[] numbers(Node n, String... props) {
            return Arrays.stream(props).mapToLong(p -> number(n, p)).toArray();
        }

        private static String write(long[] v) {
            return v[0] + "," + v[1] + "," + v[2] + "," + v[3];
        }

        /** The panel's commands: a SHA-256 of each one's length and bytes, the waits left out */
        private static String initSum(byte[] seq) throws NoTree {
            MessageDigest sum;
            try {
                sum = MessageDigest.getInstance("SHA-256");
            } catch (NoSuchAlgorithmException e) {
                throw new IllegalStateException(e);
            }
            int at = 0;
            while (at < seq.length) {
                if (at + 3 > seq.length || !Arrays.asList(0x03, 0x05, 0x13, 0x15, 0x23, 0x29, 0x39).contains(seq[at] & 0xFF)) throw new NoTree();
                int len = seq[at + 2] & 0xFF;
                if (at + 3 + len > seq.length) throw new NoTree();
                sum.update(seq, at + 2, 1 + len);
                at += 3 + len;
            }
            if (at == 0) throw new NoTree();
            StringBuilder hex = new StringBuilder();
            for (byte b : sum.digest()) hex.append(String.format("%02x", b));
            return hex.toString();
        }

        /** The row's board has this panel on these lines */
        boolean fits(Row r) {
            return init.equals(r.init) && volume.equals(r.volume) && reset.equals(r.reset)
                    && (r.power == null || r.power.equals(power)) && enable.equals(r.enable)
                    && sticks.equals(r.sticks) && (r.sound == null || r.sound.equals(sound));
        }
    }

    /**
     * The boards a stock tree is the tree of: one, the few that share all it says, or none for one
     * this doesn't know and for a file that is no tree
     */
    public static List<String> boardsOf(byte[] tree, List<Row> rows) {
        Facts facts;
        try {
            facts = new Facts(new Tree(tree));
        } catch (NoTree e) {
            return Collections.emptyList();
        }
        List<Row> fit = new ArrayList<>();
        for (Row r : rows) if (facts.fits(r)) fit.add(r);
        // Boards alike in all of that differ in the panel's mode or in the headphone jack's level:
        // the ones the tree agrees with, where it agrees with any
        fit = narrow(fit, r -> r.mode != null && r.mode.equals(r.nativeMode ? facts.nativeMode : facts.near60));
        fit = narrow(fit, r -> r.jack != null && r.jack.equals(facts.jack));
        List<String> out = new ArrayList<>();
        for (Row r : fit) out.addAll(r.boards);
        return out;
    }

    private static List<Row> narrow(List<Row> rows, Predicate<Row> same) {
        List<Row> some = new ArrayList<>();
        for (Row r : rows) if (same.test(r)) some.add(r);
        return some.isEmpty() ? rows : some;
    }

    // ---- the card -----------------------------------------------------------------------------

    private static boolean isTree(String name) {
        return name.length() > 4 && name.toLowerCase(Locale.ROOT).endsWith(".dtb");
    }

    /** The trees boot.ini loads ("load mmc 1:1 ${dtb_loadaddr} rk3326-r36s-linux.dtb"), each once */
    static List<String> loaded(String bootIni) {
        List<String> out = new ArrayList<>();
        for (String line : bootIni.split("\n")) {
            String[] words = line.trim().split("\\s+");
            String name = words[words.length - 1];
            if (words.length < 2 || !(words[0].equals("load") || words[0].equals("fatload")) || !isTree(name)) continue;
            if (out.stream().noneMatch(name::equalsIgnoreCase)) out.add(name);
        }
        return out;
    }

    /** The tree a file of {@code name} holds */
    public static Found inFile(byte[] tree, String name, List<Row> rows) {
        if (tree.length > MAX_TREE) return new Found(Kind.UNREADABLE, Collections.emptyList(), name);
        return new Found(Kind.READ, boardsOf(tree, rows), name);
    }

    /** The stock card {@code d}, read: the tree its boot partition starts */
    public static Found onCard(CardProbe.Disk d, List<Row> rows) throws IOException {
        List<UpdatePlanner.Partition> table = UpdatePlanner.table(d.read(0, (int) Math.min(UpdatePlanner.HEAD, d.size())));
        Found found = null;
        if (table != null) {
            for (UpdatePlanner.Partition p : table) {
                if (p == null || p.sectors > MAX_BOOT / UpdatePlanner.SECTOR) continue;
                Found f = inPartition(d, p.start * UpdatePlanner.SECTOR, rows);
                if (f == null) continue;
                // Two partitions with trees: nothing says which one the card starts
                if (found != null) return new Found(Kind.UNCLEAR, Collections.emptyList(), "");
                found = f;
            }
        }
        return found != null ? found : new Found(Kind.NO_CARD, Collections.emptyList(), "");
    }

    /** The tree in use in the partition at {@code start}, or null for one with none at its top */
    private static Found inPartition(CardProbe.Disk d, long start, List<Row> rows) {
        BootFat fat;
        List<String> trees = new ArrayList<>();
        try {
            fat = BootFat.open(d, start);
            for (String n : fat.files()) if (isTree(n) && !n.startsWith(".")) trees.add(n);
        } catch (IOException | RuntimeException e) {
            // Not a FAT this reads: the card's Linux system, its games
            return null;
        }
        if (trees.isEmpty()) return null;
        Found unclear = new Found(Kind.UNCLEAR, Collections.emptyList(), "");
        List<String> named;
        try {
            byte[] ini = fat.read(BOOT_INI, CardProbe.MAX_BOOT_TXT);
            named = ini == null ? Collections.emptyList() : loaded(new String(ini, StandardCharsets.UTF_8));
        } catch (IOException | RuntimeException e) {
            return unclear;
        }
        String use = null;
        if (named.isEmpty() && trees.size() == 1) use = trees.get(0);
        if (named.size() == 1) for (String t : trees) if (t.equalsIgnoreCase(named.get(0))) use = t;
        if (use == null) return unclear;
        try {
            return inFile(fat.read(use, MAX_TREE), use, rows);
        } catch (IOException | RuntimeException e) {
            return new Found(Kind.UNREADABLE, Collections.emptyList(), use);
        }
    }
}
