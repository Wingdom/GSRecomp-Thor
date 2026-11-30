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
    // Never latch failure off. The panel starts polling before the game's
    // engine library is loaded, so the first calls throw by design; giving
    // up on the first one means never seeing the map at all.
    private static long complained;

    static {
        // Java binds native methods only against libraries IT loaded. The
        // game dlopen()s the engine as a plug-in, which Java cannot see, so
        // load it here by soname: the dynamic linker returns the same object
        // the game already has rather than a second copy.
        for (String lib : new String[] { "tla_engine", "gs_engine" }) {
            try { System.loadLibrary(lib); }
            catch (Throwable notThisGame) { /* the other title */ }
        }
    }

    private ThorPanelBridge() { }

    // The composed map, 512x384 at integer 2x and nothing else; the panel
    // scales it to the screen. Must match kPanelW/kPanelH in
    // tla_map_panel.h -- nativeFetch refuses an array that is too small, so a
    // mismatch leaves the panel waiting rather than showing a torn picture.
    static int width()  { return 1024; }
    static int height() { return 768; }

    /** Generation of the snapshot copied into `out`, or 0 when there is none. */
    static int fetch(int[] out) {
        try {
            return nativeFetch(out);
        } catch (UnsatisfiedLinkError notLoadedYet) {
            final long now = android.os.SystemClock.uptimeMillis();
            if (now - complained > 5000L) {
                complained = now;
                android.util.Log.i("GSR_THOR_PANEL", "engine not loaded yet");
            }
            return 0;
        }
    }

    private static native int nativeFetch(int[] out);
}
