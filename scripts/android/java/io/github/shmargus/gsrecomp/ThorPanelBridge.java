package io.github.shmargus.gsrecomp;

/**
 * The native side of the bottom panel. The engine composes the panel into a
 * published snapshot at the guest frame boundary; this hands it to Java.
 *
 * Deliberately tolerant: when the engine library is not loaded yet, or this
 * build has no panel support, every call is a no-op rather than a crash, so
 * the panel degrades to its waiting state instead of taking the game down.
 */
final class ThorPanelBridge {
    private static boolean available = true;

    private ThorPanelBridge() { }

    static int width()  { return 1240; }
    static int height() { return 1080; }

    /** Generation of the snapshot copied into `out`, or 0 when there is none. */
    static int fetch(int[] out) {
        if (!available) return 0;
        try {
            return nativeFetch(out);
        } catch (UnsatisfiedLinkError absent) {
            available = false;   // no panel in this build; stop trying
            return 0;
        }
    }

    private static native int nativeFetch(int[] out);
}
