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
    private static boolean complained;   // "engine not loaded yet", once per process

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

    // The composed map at an integer scale and nothing else; the panel scales
    // it to the screen. The two games' maps are not the same size -- The Lost
    // Age's is 512x384 at 2x, The Broken Seal's 240x160 at 5x -- so the size
    // comes from the engine rather than being a constant here. nativeFetch
    // refuses an array that is too small, so a mismatch leaves the panel
    // waiting rather than showing a torn picture.
    //
    // Once a real size has arrived it is asked again on every call: the
    // engine is loaded by then, so the ask is cheap and cannot throw, and the
    // size changes while a screen with the touch Back below its frame is up
    // (map_panel.h back_canvas_height: TLA 1024x891, TBS 1200x1045). It used
    // to be cached for good, which froze the panel on its last picture the
    // first time the snapshot grew. An engine that has not composed its first
    // frame yet answers 0, and the last size stands.
    private static int cached;   // (width << 16) | height, 0 until known
    private static long askedAgainAt;

    /**
     * (width &lt;&lt; 16) | height of the composed panel, or the fallback while
     * the engine has not answered. Call this ONCE per tick and split it: in a
     * process with no engine every ask is a thrown UnsatisfiedLinkError.
     */
    static int size() {
        if (cached != 0) {
            try {
                final int packed = nativeSize();
                if (packed > 0) cached = packed;
            } catch (UnsatisfiedLinkError gone) {
                // keep the last size
            }
            return cached;
        }
        // Never latched, for the same reason fetch() does not latch: the panel
        // polls before the engine library is loaded, so the first calls throw
        // by design. Latching would pin the fallback size and The Broken
        // Seal's 1200x800 panel would never be read at all.
        //
        // But it is not asked ten times a second either. The launcher and
        // session processes never load an engine, and the panel polls in all
        // of them for as long as the app is up; unthrottled, that was ~20
        // thrown link errors a second and a wall of "No implementation found"
        // in logcat. Once a second still picks the size up promptly.
        final long now = android.os.SystemClock.uptimeMillis();
        if (now - askedAgainAt < RETRY_MS) return FALLBACK;
        askedAgainAt = now;
        try {
            final int packed = nativeSize();
            if (packed > 0) cached = packed;
            return packed > 0 ? packed : FALLBACK;
        } catch (UnsatisfiedLinkError notLoadedYet) {
            return FALLBACK;
        }
    }

    // What to ask for while the engine has not answered: The Lost Age's
    // 1024x768. fetch() refuses a short array, so guessing wrong costs a tick
    // of the waiting state, not a torn picture.
    private static final int FALLBACK = (1024 << 16) | 768;
    private static final long RETRY_MS = 1000L;

    /** Generation of the snapshot copied into `out`, or 0 when there is none. */
    static int fetch(int[] out) {
        try {
            return nativeFetch(out);
        } catch (UnsatisfiedLinkError notLoadedYet) {
            // Once per process: the launcher's and :session's processes
            // never load an engine, and a line every 5 s for a whole game
            // said nothing new.
            if (!complained) {
                complained = true;
                android.util.Log.i("GSR_THOR_PANEL", "engine not loaded yet in this process");
            }
            return 0;
        }
    }

    /**
     * The current snapshot's generation, or 0 when there is none or the
     * engine is not loaded yet. Cheap: the panel asks this every display
     * frame and copies the pixels only when it moved.
     */
    static int generation() {
        // The launcher and session processes never load an engine, and a
        // thrown UnsatisfiedLinkError sixty times a second is not free: after
        // one, stop asking for a second (the same rule as size()).
        final long now = android.os.SystemClock.uptimeMillis();
        if (now - generationFailedAt < RETRY_MS) return 0;
        try {
            return nativeGeneration();
        } catch (UnsatisfiedLinkError notLoadedOrOlder) {
            generationFailedAt = now;
            return 0;
        }
    }
    private static long generationFailedAt = -RETRY_MS;

    /**
     * A touch on the bottom screen: MotionEvent's masked action (0 down, 1 up,
     * 2 move, 3 cancel) and the point in PANEL pixels -- the snapshot's own
     * coordinates -- or (-1, -1) off the picture. The engine only queues it;
     * shared_game/panel_touch.h decides what it means. Dropped silently before
     * the engine is loaded or by an engine without the call.
     */
    static void touch(int action, int x, int y) {
        final long now = android.os.SystemClock.uptimeMillis();
        if (now - touchFailedAt < RETRY_MS) return;
        try {
            nativeTouch(action, x, y);
        } catch (UnsatisfiedLinkError notLoadedOrOlder) {
            touchFailedAt = now;
        }
    }
    private static long touchFailedAt = -RETRY_MS;

    /**
     * The size of the view the panel is shown in, in screen pixels. The
     * engine shapes the touch Back's taller canvas to it (map_panel.h
     * back_canvas_height). Sent again until the engine takes it; true once it
     * has, so the caller stops asking.
     */
    static boolean screen(int w, int h) {
        final long now = android.os.SystemClock.uptimeMillis();
        if (now - screenFailedAt < RETRY_MS) return false;
        try {
            nativeScreen(w, h);
            return true;
        } catch (UnsatisfiedLinkError notLoadedOrOlder) {
            screenFailedAt = now;
            return false;
        }
    }
    private static long screenFailedAt = -RETRY_MS;

    private static native void nativeScreen(int w, int h);

    private static native int nativeFetch(int[] out);

    private static native void nativeTouch(int action, int x, int y);

    /** Generation of the current snapshot, 0 before the first. */
    private static native int nativeGeneration();

    /** (width << 16) | height of the composed panel, or 0 before the first. */
    private static native int nativeSize();
}
