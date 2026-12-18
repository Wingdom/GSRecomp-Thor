package io.github.shmargus.gsrecomp;

import android.app.Activity;
import android.app.Application;
import android.app.Presentation;
import android.content.Context;
import android.graphics.Bitmap;
import android.graphics.Color;
import android.graphics.Matrix;
import android.graphics.Point;
import android.graphics.drawable.BitmapDrawable;
import android.graphics.drawable.ColorDrawable;
import android.hardware.display.DisplayManager;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.util.Log;
import android.view.Display;
import android.view.Gravity;
import android.view.MotionEvent;
import android.view.View;
import android.view.Window;
import android.view.WindowManager;
import android.widget.FrameLayout;
import android.widget.ImageView;
import android.widget.TextView;

/**
 * The AYN Thor's bottom screen.
 *
 * An Application subclass is instantiated in every process of the app, so
 * the panel comes up in the launcher, the session and the game alike. A
 * multiprocess ContentProvider does NOT do this: it is only created in a
 * process that touches it, and nothing in the game process ever did.
 *
 * Display targeting is by SIZE, not uniqueId: Display.getUniqueId() is hidden
 * API and reflection is blocked on Android 14+. Measured on this device the
 * bottom panel is 1240x1080 and the top screen 1920x1080.
 */
public final class ThorPanel extends Application
        implements Application.ActivityLifecycleCallbacks, DisplayManager.DisplayListener {

    private static final String TAG = "GSR_THOR_PANEL";
    private static final int PANEL_W = 1240, PANEL_H = 1080;

    private final Handler main = new Handler(Looper.getMainLooper());

    // The showing panel's root view, for GameOverlay's settings grid; null
    // while there is no panel in this process. UI thread only.
    private static FrameLayout overlayHost;
    static FrameLayout overlayHost() { return overlayHost; }
    private DisplayManager displays;
    private Activity foreground;
    private PanelPresentation panel;

    // Long enough for the next process to put its own panel up, short enough
    // that nothing lingers over an unrelated app.
    private static final long HANDOFF_GRACE_MS = 2500L;

    private int started;   // activities of THIS process that are started

    // show() is retried on every resume, every start and every display
    // change, so anything that stops the panel coming up stops it over and
    // over. The commonest one is not a fault at all: two processes of this
    // app -- the launcher's and the game's -- both try to put a Presentation
    // on the bottom panel, only one can own the display, and the loser's
    // show() throws until the owner hands over (HANDOFF_GRACE_MS). Printing a
    // stack trace for that several times a second buries everything else.
    //
    // So a condition is reported once and then counted. Counted, not dropped:
    // a DIFFERENT condition reports at once with its stack trace, the next
    // success says how many attempts it took, and one that never clears is
    // escalated once -- at which point it is not contention.
    private String reported;   // the condition last reported, null if none
    private int repeats;       // attempts since, including the reported one

    // Enough retries that no hand-off explains it. ~5s of resumes/display
    // callbacks in the worst case seen, and it fires exactly once.
    private static final int NOT_CLEARING = 50;

    @Override public void onCreate() {
        super.onCreate();
        final Context app = getApplicationContext();
        displays = (DisplayManager) app.getSystemService(Context.DISPLAY_SERVICE);
        if (displays != null) displays.registerDisplayListener(this, main);
        registerActivityLifecycleCallbacks(this);
        Log.i(TAG, "bottom-screen panel registered in " + processName());
    }

    private String processName() {
        try { return Application.getProcessName(); }
        catch (Throwable ignored) { return "?"; }
    }

    /**
     * Report a recurring condition the first time this process sees it, then
     * stay quiet about it. {@code key} is what identifies the condition, so a
     * new one is never hidden behind an old one; {@code cause} may be null.
     */
    private void sayOnce(String key, String message, Throwable cause) {
        sayOnce(key, message, cause, true);
    }

    /** {@code escalate} false: a condition that is allowed to last (contention). */
    private void sayOnce(String key, String message, Throwable cause, boolean escalate) {
        if (key.equals(reported)) {
            if (++repeats == NOT_CLEARING && escalate) {
                Log.e(TAG, "the bottom panel has failed " + repeats
                           + " times running and is not clearing, so this is"
                           + " not another process handing over: " + reported);
            }
            return;
        }
        reported = key;
        repeats = 1;
        if (cause != null) Log.w(TAG, message, cause);
        else Log.w(TAG, message);
    }

    /** What the silence cost, for the line that says the panel finally came up. */
    private String attemptsNote() {
        if (reported == null) return "";
        final String note = " (after " + repeats + " refused: " + reported + ")";
        reported = null;
        repeats = 0;
        return note;
    }

    private Display bottom(Activity activity) {
        final DisplayManager dm =
            (DisplayManager) activity.getSystemService(Context.DISPLAY_SERVICE);
        if (dm == null) return null;
        final int own = activity.getWindowManager().getDefaultDisplay().getDisplayId();
        // Match the bottom panel by its size and nothing else. There used to
        // be a "any other display" fallback here, and when the activity
        // itself landed on the bottom panel that fallback put the panel on
        // the 1920x1080 TOP screen -- over the game. A wrong screen is worse
        // than no screen.
        for (Display d : dm.getDisplays()) {
            if (d.getState() == Display.STATE_OFF) continue;
            final Point size = new Point();
            d.getRealSize(size);
            if (Math.min(size.x, size.y) != Math.min(PANEL_W, PANEL_H)) continue;
            if (Math.max(size.x, size.y) != Math.max(PANEL_W, PANEL_H)) continue;
            if (d.getDisplayId() == own) {
                sayOnce("activity-on-panel-" + own,
                        "this activity is ON the bottom panel (display " + own
                        + "); not drawing over itself", null);
                return null;
            }
            return d;
        }
        sayOnce("no-panel-display",
                "no " + PANEL_W + "x" + PANEL_H + " panel found; own display "
                + own, null);
        return null;
    }

    private void show() {
        final Activity activity = foreground;
        if (activity == null || activity.isFinishing() || activity.isDestroyed()) return;
        final Display target = bottom(activity);
        if (target == null) { dismiss(); return; }
        if (panel != null && panel.isShowing()) return;
        dismiss();
        try {
            panel = new PanelPresentation(activity, target);
            panel.show();
            Log.i(TAG, "panel on display " + target.getDisplayId()
                       + " (activity on " + activity.getWindowManager()
                           .getDefaultDisplay().getDisplayId() + ")"
                       + attemptsNote());
        } catch (RuntimeException problem) {
            panel = null;
            // Usually another process of this app still owns the display, and
            // it will hand over; see sayOnce. The exception's class and
            // message are the key, so a different refusal is reported at once
            // rather than counted as more of the same.
            // The message names a new window object every attempt
            // (ViewRootImpl$W@3cb7fe8), so the ids come out of the key or each
            // retry would count as a new condition and be printed.
            final String key = problem.getClass().getName() + ": "
                + String.valueOf(problem.getMessage()).replaceAll("@[0-9a-fA-F]+", "");
            // InvalidDisplayException is the owner case: the display is
            // OWN_CONTENT_ONLY and another process of this app holds it --
            // for the whole game, from :session while :game plays. One line,
            // no stack trace, never escalated. Anything else keeps the trace.
            final boolean contention =
                problem instanceof android.view.WindowManager.InvalidDisplayException;
            sayOnce(key,
                    "the bottom panel did not come up in " + processName()
                    + ": display " + target.getDisplayId()
                    + " refused a Presentation" + (contention
                        ? " (another process of this app owns it); retrying quietly"
                        : ""),
                    contention ? null : problem, !contention);
        }
    }

    private void dismiss() {
        if (panel != null) {
            try { panel.dismiss(); } catch (RuntimeException ignored) { }
            panel = null;
        }
    }

    // The panel follows the game: up while a game activity is resumed, gone
    // when the app leaves the foreground, so it never sits over another app.
    @Override public void onActivityResumed(Activity a) { foreground = a; main.post(this::show); }
    @Override public void onActivityPaused(Activity a) { }
    @Override public void onActivityDestroyed(Activity a) { if (foreground == a) foreground = null; }
    @Override public void onActivityCreated(Activity a, Bundle b) { }
    @Override public void onActivityStarted(Activity a) {
        ++started;
        foreground = a;
        main.removeCallbacks(release);   // cancel a pending hand-off teardown
        main.post(this::show);
    }
    @Override public void onActivityStopped(Activity a) {
        if (--started > 0) return;
        started = 0;
        main.postDelayed(release, HANDOFF_GRACE_MS);
    }

    /** Tear down only if nothing in this process came back meanwhile. */
    private final Runnable release = new Runnable() {
        @Override public void run() { if (started <= 0) dismiss(); }
    };
    @Override public void onActivitySaveInstanceState(Activity a, Bundle b) { }

    @Override public void onDisplayAdded(int id) { main.post(this::show); }
    @Override public void onDisplayChanged(int id) { main.post(this::show); }
    @Override public void onDisplayRemoved(int id) { main.post(this::show); }

    /** The panel window itself. Stage 1 draws status; stage 2 draws the map. */
    private static final class PanelPresentation extends Presentation {
        private ImageView view;
        private TextView status;
        private Bitmap frame;
        private final Handler tick = new Handler(Looper.getMainLooper());

        PanelPresentation(Context c, Display d) {
            super(c, d);
            setCancelable(false);
            setCanceledOnTouchOutside(false);
        }

        @Override protected void onCreate(Bundle saved) {
            super.onCreate(saved);
            final Window w = getWindow();
            if (w != null) {
                w.setBackgroundDrawable(new ColorDrawable(Color.rgb(8, 14, 32)));
                w.addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON
                         | WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE);
                w.setLayout(WindowManager.LayoutParams.MATCH_PARENT,
                            WindowManager.LayoutParams.MATCH_PARENT);
                w.getDecorView().setSystemUiVisibility(
                    View.SYSTEM_UI_FLAG_FULLSCREEN | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION
                  | View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY);
            }
            // The map gets the whole screen. It used to share a vertical
            // LinearLayout with a permanent "map — frame N" caption, which
            // both stole height and, because the image box was then shorter
            // than the screen, made FIT_CENTER letterbox the picture a second
            // time inside its own black border.
            //
            // Now: the image fills the panel, and the caption is only the
            // waiting message, hidden the moment a map arrives.
            final FrameLayout root = new FrameLayout(getContext());
            root.setBackgroundColor(Color.rgb(8, 14, 32));
            view = new ImageView(getContext());
            // The map is 4:3 and this screen is 1240x1080, so FIT_CENTER
            // fills the width and leaves ~75 px of background top and bottom.
            // CENTER_CROP would fill it completely by cutting the map's edges
            // off, which is the one thing a whole-world map must not do.
            view.setScaleType(ImageView.ScaleType.FIT_CENTER);
            root.addView(view, new FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.MATCH_PARENT,
                FrameLayout.LayoutParams.MATCH_PARENT));
            // Touch on the bottom screen, to the engine in PANEL pixels: the
            // composed snapshot's own coordinates, mapped back through the
            // ImageView's FIT_CENTER scaling, so the engine hit-tests against
            // exactly what it drew. The engine decides what a touch means
            // (shared_game/panel_touch.h); here it is only translated.
            // The primary pointer only, for now.
            view.setOnTouchListener((v, e) -> {
                final int action = e.getActionMasked();
                if (action != MotionEvent.ACTION_DOWN && action != MotionEvent.ACTION_UP
                        && action != MotionEvent.ACTION_MOVE
                        && action != MotionEvent.ACTION_CANCEL) return true;
                int px = -1, py = -1;
                if (frame != null) {
                    final Matrix inverse = new Matrix();
                    if (view.getImageMatrix().invert(inverse)) {
                        final float[] p = { e.getX(0), e.getY(0) };
                        inverse.mapPoints(p);
                        if (p[0] >= 0 && p[1] >= 0 && p[0] < frame.getWidth()
                                && p[1] < frame.getHeight()) {
                            px = (int) p[0];
                            py = (int) p[1];
                        }
                    }
                }
                ThorPanelBridge.touch(action, px, py);
                return true;
            });
            status = new TextView(getContext());
            status.setTextColor(Color.rgb(170, 200, 255));
            status.setTextSize(22);
            status.setGravity(Gravity.CENTER);
            status.setText("Golden Sun — waiting for the map");
            root.addView(status, new FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.MATCH_PARENT,
                FrameLayout.LayoutParams.WRAP_CONTENT, Gravity.CENTER));
            setContentView(root);
            overlayHost = root;
            tick.post(poll);
        }

        private final Runnable poll = new Runnable() {
            @Override public void run() {
                // One ask per tick, split here. width() and height() would
                // ask twice, and in the launcher and session processes --
                // which never load an engine -- every ask throws.
                // Every display frame, but the pixels are copied only when
                // the engine composed something new. The pre-game screens
                // mirror the game's menu cursor and PRESS START's fade, and
                // a 10 Hz tick visibly lagged both; the map and the party
                // panel change a few times a second, so they cost no more.
                final int seen = ThorPanelBridge.generation();
                if (seen > 0 && seen == lastGeneration) {
                    tick.postDelayed(this, FRAME_MS);
                    return;
                }
                if (seen <= 0 && ++idleTicks < IDLE_EVERY) {
                    // No generation yet (engine not loaded, or an older one
                    // without the call): the old 10 Hz fetch, not 60 Hz.
                    tick.postDelayed(this, FRAME_MS);
                    return;
                }
                idleTicks = 0;
                final int size = ThorPanelBridge.size();
                final int w = size >>> 16, h = size & 0xFFFF;
                if (pixels == null || pixels.length != w * h) pixels = new int[w * h];
                final int generation = ThorPanelBridge.fetch(pixels);
                // The size can change between the ask and the copy (the
                // touch Back's taller canvas comes and goes): then the pixels
                // are not w x h, and the next tick takes them.
                if (generation > 0 && ThorPanelBridge.size() == size) {
                    lastGeneration = generation;
                    // Re-made if the size changes: the engine reports it (the
                    // two games' panels differ), and the first answer can
                    // arrive after the first bitmap.
                    if (frame != null && (frame.getWidth() != w || frame.getHeight() != h)) {
                        frame = null;
                    }
                    if (frame == null) {
                        frame = Bitmap.createBitmap(w, h, Bitmap.Config.ARGB_8888);
                        // Wrapped once, so the nearest-neighbour setting
                        // survives: setImageBitmap would hand the view a
                        // fresh drawable each tick and the map would be
                        // smoothed on its way up to the screen. This is
                        // pixel art; it should stay blocky.
                        final BitmapDrawable d =
                            new BitmapDrawable(getContext().getResources(), frame);
                        d.setFilterBitmap(false);
                        d.setAntiAlias(false);
                        view.setImageDrawable(d);
                        status.setVisibility(View.GONE);
                    }
                    frame.setPixels(pixels, 0, w, 0, 0, w, h);
                    view.invalidate();
                }
                tick.postDelayed(this, FRAME_MS);
            }
        };
        private static final long FRAME_MS = 16;
        private static final int IDLE_EVERY = 6;   // about 10 Hz without a generation
        private int lastGeneration;
        private int idleTicks;
        private int[] pixels;

        @Override public void onStop() {
            tick.removeCallbacksAndMessages(null);
            if (overlayHost != null && overlayHost.getRootView() == getWindow().getDecorView())
                overlayHost = null;
            super.onStop();
        }
    }
}
