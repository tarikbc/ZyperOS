package com.zyperos.installer.core;

import java.io.IOException;
import java.util.Arrays;

/**
 * Whether the card in the reader is the one the player chose, asked by the writer with the reader
 * open and nothing written yet: a reader stays the same while its card is changed, so its place says
 * nothing. The stock card, put in to be read, is refused here whatever the screens before thought.
 */
public final class WriteGuard {
    private WriteGuard() {
    }

    /**
     * @param chosen     the chosen card's id (CardProbe.idOf), null when it isn't known
     * @param chosenSize its size in bytes
     * @param resumed    an install going on after the reader dropped: the card has the image's table
     *                   by then instead of its own. Not for an update, which never touches the table
     * @param imageHead  the image's first {@link UpdatePlanner#HEAD} bytes, read only for that
     */
    public static boolean allows(CardProbe.Disk d, Long chosen, long chosenSize, boolean resumed, byte[] imageHead)
            throws IOException {
        if (chosen == null || d.size() != chosenSize) return false;
        if (CardProbe.idOf(d) == chosen) return true;
        return resumed && imageHead != null && imageHead.length == UpdatePlanner.HEAD
                && Arrays.equals(d.read(0, UpdatePlanner.HEAD), imageHead);
    }
}
