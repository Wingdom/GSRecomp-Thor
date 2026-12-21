package io.github.shmargus.gsrecomp;

import android.app.Activity;
import android.app.ActivityManager;
import android.app.ActivityOptions;
import android.app.Application;
import android.app.Presentation;
import android.content.Context;
import android.content.Intent;
import android.graphics.Bitmap;
import android.graphics.Color;
import android.graphics.Insets;
import android.graphics.Matrix;
import android.graphics.Point;
import android.graphics.drawable.BitmapDrawable;
import android.graphics.drawable.ColorDrawable;
import android.hardware.display.DisplayManager;
import android.os.Build;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.os.SystemClock;
import android.util.DisplayMetrics;
import android.util.Log;
import android.view.Display;
import android.view.Gravity;
import android.view.MotionEvent;
import android.view.View;
import android.view.Window;
import android.view.WindowInsets;
import android.view.WindowManager;
import android.widget.FrameLayout;
import android.widget.ImageView;
import android.widget.TextView;

/**
 * The bottom screen of a dual-screen handheld (the AYN Thor first).
 *
 * An Application subclass is instantiated in every process of the app, so
 * the panel comes up in the launcher, the session and the game alike. A
 * multiprocess ContentProvider does NOT do this: it is only created in a
 * process that touches it, and nothing in the game process ever did.
 *
 * Which screen: a display in DISPLAY_CATEGORY_PRESENTATION (never the
 * default display, by definition) gets a Presentation. Stock AYN firmware
 * and LineageOS since 20261102 both mark the Thor's bottom panel so
 * (thor/notes/2026-12-21-other-roms.md). A device whose second screen is not
 * presentation-capable gets PanelActivity there instead, from the game
 * process only, which forwards the controller to the game. Never the
 * activity's own display and never the default one: a panel over the game is
 * worse than no panel. No size is assumed; the panel scales to the screen.
 */
public final class ThorPanel extends Application
        implements Application.ActivityLifecycleCallbacks, DisplayManager.DisplayListener {

    private static final String TAG = "GSR_THOR_PANEL";

    private final Handler main = new Handler(Looper.getMainLooper());

    // The showing panel's root view, for GameOverlay's settings grid; null
    // while there is no panel in this process. UI thread only.
    private static FrameLayout overlayHost;
    static FrameLayout overlayHost() { return overlayHost; }

    private static ThorPanel instance;
    private DisplayManager displays;
    private Activity foreground;   // never PanelActivity
    private PanelPresentation panel;
    private PanelActivity panelActivity;
    private long panelActivityAsked;   // uptime of the last launch, 0 if none pending

    // Long enough for the next process to put its own panel up, short enough
    // that nothing lingers over an unrelated app.
    private static final long HANDOFF_GRACE_MS = 2500L;
    // While the display is held by another process of this app (the
    // hand-off), ask again this often; nothing else may say it is free.
    private static final long RETRY_MS = 500L;

    private int started;   // activities of THIS process that are started

    // show() is retried on every resume, every start, every display change
    // and every RETRY_MS while refused, so anything that stops the panel
    // coming up stops it over and over. The commonest one is not a fault at
    // all: two processes of this app -- the launcher's and the game's -- both
    // try to put a Presentation on the bottom panel, only one can own the
    // display, and the loser's show() throws until the owner hands over
    // (HANDOFF_GRACE_MS).
    //
    // So a condition is reported once and then counted. Counted, not dropped:
    // a DIFFERENT condition reports at once with its stack trace, the next
    // success says how many attempts it took, and one that never clears is
    // escalated once -- at which point it is not contention.
    private String reported;   // the condition last reported, null if none
    private int repeats;       // attempts since, including the reported one
    private static final int NOT_CLEARING = 50;
    private String picked;     // the last display choice logged
    // Test switch: a file named panel-activity in the app's files folder
    // makes every second screen count as presentation-incapable, so the
    // PanelActivity path can be exercised on a Thor (whose bottom screen
    // takes a Presentation). Read once per process.
    private boolean forceActivity;

    @Override public void onCreate() {
        super.onCreate();
        instance = this;
        final Context app = getApplicationContext();
        displays = (DisplayManager) app.getSystemService(Context.DISPLAY_SERVICE);
        if (displays != null) displays.registerDisplayListener(this, main);
        registerActivityLifecycleCallbacks(this);
        forceActivity = new java.io.File(getFilesDir(), "panel-activity").exists();
        Log.i(TAG, "bottom-screen panel registered in " + processName()
                   + (forceActivity ? " (test: panel as an activity)" : ""));
    }

    static ThorPanel get() { return instance; }

    private String processName() {
        try { return Application.getProcessName(); }
        catch (Throwable ignored) { return "?"; }
    }

    private void sayOnce(String key, String message, Throwable cause) {
        sayOnce(key, message, cause, true);
    }

    /** {@code escalate} false: a condition that is allowed to last (contention). */
    private void sayOnce(String key, String message, Throwable cause, boolean escalate) {
        if (key.equals(reported)) {
            if (++repeats == NOT_CLEARING && escalate) {
                Log.e(TAG, "the bottom panel has failed " + repeats
                           + " times running and is not clearing: " + reported);
            }
            return;
        }
        reported = key;
        repeats = 1;
        if (cause != null) Log.w(TAG, message, cause);
        else Log.w(TAG, message);
    }

    private String attemptsNote() {
        if (reported == null) return "";
        final String note = " (after " + repeats + " refused: " + reported + ")";
        reported = null;
        repeats = 0;
        return note;
    }

    static int displayOf(Activity a) {
        if (Build.VERSION.SDK_INT >= 30) {
            final Display d = a.getDisplay();
            if (d != null) return d.getDisplayId();
        }
        return a.getWindowManager().getDefaultDisplay().getDisplayId();
    }

    private static boolean candidate(Display d, int own) {
        final int id = d.getDisplayId();
        return id != own && id != Display.DEFAULT_DISPLAY && d.isValid()
            && d.getState() != Display.STATE_OFF;
    }

    private static String describe(Display d) {
        final Point size = new Point();
        d.getRealSize(size);
        final DisplayMetrics m = new DisplayMetrics();
        d.getRealMetrics(m);
        return "display " + d.getDisplayId() + " " + size.x + "x" + size.y
            + " " + m.densityDpi + "dpi flags=0x" + Integer.toHexString(d.getFlags())
            + " \"" + d.getName() + "\"";
    }

    /**
     * The second screen for this activity, or null. {@code asPresentation[0]}
     * says whether it takes a Presentation; otherwise only PanelActivity can
     * go there.
     */
    private Display bottom(Activity activity, boolean[] asPresentation) {
        if (displays == null) return null;
        final int own = displayOf(activity);
        if (own != Display.DEFAULT_DISPLAY) {
            // The activity itself is on a secondary screen. Every other
            // screen is then the main one or some third one, and a panel
            // there would be over the game or nowhere useful.
            sayOnce("activity-on-" + own, "this activity is on display " + own
                    + ", not the main screen; no bottom panel", null);
            return null;
        }
        Display pick = null;
        if (!forceActivity) {
            for (Display d : displays.getDisplays(DisplayManager.DISPLAY_CATEGORY_PRESENTATION)) {
                if (candidate(d, own)) { pick = d; asPresentation[0] = true; break; }
            }
        }
        if (pick == null) {
            for (Display d : displays.getDisplays()) {
                if (!candidate(d, own)) continue;
                if ((d.getFlags() & Display.FLAG_PRIVATE) != 0) continue;
                pick = d;
                asPresentation[0] = false;
                break;
            }
        }
        if (pick == null) {
            sayOnce("no-second-display", "no second screen; single-screen ("
                    + displays.getDisplays().length + " display(s))", null);
            return null;
        }
        final String choice = describe(pick) + (asPresentation[0] ? " presentation" : " activity");
        if (!choice.equals(picked)) {
            picked = choice;
            Log.i(TAG, "second screen: " + choice + " (game on display " + own + ")");
        }
        return pick;
    }

    private void show() {
        final Activity activity = foreground;
        if (activity == null || activity.isFinishing() || activity.isDestroyed()) return;
        // Nothing of ours is on screen (Home, another app): a display change
        // from the release itself must not bring the panel back.
        if (started <= 0) return;
        final boolean[] asPresentation = { true };
        final Display target = bottom(activity, asPresentation);
        if (target == null) { dismiss(); return; }
        if (!asPresentation[0]) { showActivity(activity, target); return; }
        if (panelActivity != null) panelActivity.finish();
        if (panel != null && panel.isShowing()
                && panel.getDisplay().getDisplayId() == target.getDisplayId()) return;
        dismiss();
        try {
            panel = new PanelPresentation(activity, target);
            panel.show();
            main.removeCallbacks(retry);
            Log.i(TAG, "panel on display " + target.getDisplayId()
                       + " (activity on " + displayOf(activity) + ")" + attemptsNote());
        } catch (RuntimeException problem) {
            panel = null;
            // The display is presentation-capable, so a refusal means another
            // window owns it: usually another process of this app, handing
            // over (HANDOFF_GRACE_MS), possibly another app. Either way the
            // game runs single-screen meanwhile and this asks again.
            final String key = problem.getClass().getName() + ": "
                + String.valueOf(problem.getMessage()).replaceAll("@[0-9a-fA-F]+", "");
            final boolean contention =
                problem instanceof WindowManager.InvalidDisplayException;
            sayOnce(key,
                    "the bottom panel did not come up in " + processName()
                    + ": display " + target.getDisplayId()
                    + " refused a Presentation" + (contention
                        ? " (another window owns it); retrying quietly"
                        : ""),
                    contention ? null : problem, !contention);
            main.removeCallbacks(retry);
            if (started > 0) main.postDelayed(retry, RETRY_MS);
        }
    }

    private final Runnable retry = this::show;

    /** A screen that takes no Presentation: an activity there, game process only. */
    private void showActivity(Activity game, Display target) {
        if (panel != null) dismiss();
        if (!(game instanceof GameActivity)) return;   // nothing to show before the game
        if (panelActivity != null) {
            if (displayOf(panelActivity) == target.getDisplayId()) return;
            panelActivity.finish();
        }
        final long now = SystemClock.uptimeMillis();
        if (panelActivityAsked != 0 && now - panelActivityAsked < HANDOFF_GRACE_MS) return;
        final Intent intent = new Intent(game, PanelActivity.class)
            .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_MULTIPLE_TASK
                      | Intent.FLAG_ACTIVITY_NO_ANIMATION);
        final ActivityManager am = (ActivityManager) game.getSystemService(Context.ACTIVITY_SERVICE);
        if (am != null && !am.isActivityStartAllowedOnDisplay(game, target.getDisplayId(), intent)) {
            sayOnce("activity-refused-" + target.getDisplayId(), "display "
                    + target.getDisplayId() + " takes neither a Presentation nor an"
                    + " activity; single-screen", null);
            return;
        }
        try {
            panelActivityAsked = now;
            game.startActivity(intent, ActivityOptions.makeBasic()
                .setLaunchDisplayId(target.getDisplayId()).toBundle());
            Log.i(TAG, "panel activity asked for display " + target.getDisplayId());
        } catch (RuntimeException problem) {
            panelActivityAsked = 0;
            sayOnce("activity-start-" + problem.getClass().getName(),
                    "the panel activity did not start on display "
                    + target.getDisplayId(), problem);
        }
    }

    void panelActivityUp(PanelActivity a) {
        panelActivity = a;
        panelActivityAsked = 0;
        Log.i(TAG, "panel activity on display " + displayOf(a) + attemptsNote());
    }

    void panelActivityGone(PanelActivity a) {
        if (panelActivity == a) panelActivity = null;
    }

    /** The game, for PanelActivity to hand the controller to. */
    Activity game() { return foreground instanceof GameActivity ? foreground : null; }

    private void dismiss() {
        main.removeCallbacks(retry);
        if (panel != null) {
            try { panel.dismiss(); } catch (RuntimeException ignored) { }
            panel = null;
        }
    }

    // The panel follows the game: up while an activity of this process is
    // started, gone HANDOFF_GRACE_MS after the last one stops, so it never
    // sits over another app for long. PanelActivity is the panel itself and
    // counts for nothing here.
    @Override public void onActivityResumed(Activity a) {
        if (a instanceof PanelActivity) return;
        foreground = a;
        main.post(this::show);
    }
    @Override public void onActivityPaused(Activity a) { }
    @Override public void onActivityDestroyed(Activity a) {
        if (foreground == a) foreground = null;
    }
    @Override public void onActivityCreated(Activity a, Bundle b) { }
    @Override public void onActivityStarted(Activity a) {
        if (a instanceof PanelActivity) return;
        ++started;
        foreground = a;
        main.removeCallbacks(release);   // cancel a pending hand-off teardown
        main.post(this::show);
    }
    @Override public void onActivityStopped(Activity a) {
        if (a instanceof PanelActivity) return;
        if (--started > 0) return;
        started = 0;
        main.removeCallbacks(retry);
        main.postDelayed(release, HANDOFF_GRACE_MS);
    }

    /** Tear down only if nothing in this process came back meanwhile. */
    private final Runnable release = new Runnable() {
        @Override public void run() {
            if (started > 0) return;
            dismiss();
            if (panelActivity != null) panelActivity.finish();
        }
    };
    @Override public void onActivitySaveInstanceState(Activity a, Bundle b) { }

    @Override public void onDisplayAdded(int id) { main.post(this::show); }
    @Override public void onDisplayChanged(int id) { main.post(this::show); }
    @Override public void onDisplayRemoved(int id) { main.post(this::show); }

    /**
     * The launcher belongs on the main screen: a game started from it opens
     * in its task, so a launcher that came up on the bottom screen (it was
     * tapped there, or that screen had focus) would put the game there too,
     * with no room for the panel. Re-starting this singleTask activity with
     * the main display moves its whole task there (measured on the Thor).
     */
    static void moveToMainScreen(Activity a) {
        final int own = displayOf(a);
        if (own == Display.DEFAULT_DISPLAY) return;
        final DisplayManager dm = (DisplayManager) a.getSystemService(Context.DISPLAY_SERVICE);
        final Display main = dm == null ? null : dm.getDisplay(Display.DEFAULT_DISPLAY);
        if (main == null || main.getState() == Display.STATE_OFF) return;
        try {
            a.startActivity(new Intent(a, a.getClass()).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK),
                ActivityOptions.makeBasic().setLaunchDisplayId(Display.DEFAULT_DISPLAY).toBundle());
            Log.i(TAG, a.getClass().getSimpleName() + " opened on display " + own
                       + "; moved to the main screen");
        } catch (RuntimeException problem) {
            Log.w(TAG, "could not move " + a.getClass().getSimpleName()
                       + " to the main screen", problem);
        }
    }

    /** The panel window on a presentation-capable screen. */
    private static final class PanelPresentation extends Presentation {
        private PanelView content;

        PanelPresentation(Context c, Display d) {
            super(c, d);
            setCancelable(false);
            setCanceledOnTouchOutside(false);
        }

        @Override protected void onCreate(Bundle saved) {
            super.onCreate(saved);
            final Window w = getWindow();
            if (w != null) {
                w.setBackgroundDrawable(new ColorDrawable(PanelView.GROUND));
                w.addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON
                         | WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE);
                w.setLayout(WindowManager.LayoutParams.MATCH_PARENT,
                            WindowManager.LayoutParams.MATCH_PARENT);
                w.getDecorView().setSystemUiVisibility(
                    View.SYSTEM_UI_FLAG_FULLSCREEN | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION
                  | View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY);
            }
            content = new PanelView(getContext());
            // A Presentation is never focused, so it cannot hide the screen's
            // system bars; where they show (LineageOS with Launcher3's
            // second-screen home), keep the panel out from under them. Where
            // they are hidden (the Thor with Cocoon, stock with no bars on
            // that screen) the insets are zero and nothing moves.
            content.padForSystemBars();
            setContentView(content.root);
            content.start();
        }

        @Override public void onStop() {
            if (content != null) content.stop();
            super.onStop();
        }
    }

    /**
     * What the bottom screen shows, wherever it is hosted: the engine's
     * composed panel, scaled to the view, and touch mapped back into panel
     * pixels. The engine decides what a touch means
     * (shared_game/panel_touch.h); here it is only translated.
     */
    static final class PanelView {
        static final int GROUND = Color.rgb(8, 14, 32);

        final FrameLayout root;
        private final ImageView view;
        private final TextView status;
        private Bitmap frame;
        private BitmapDrawable drawable;
        private final Handler tick = new Handler(Looper.getMainLooper());
        private int lastGeneration;
        private int[] pixels;
        private int screenW, screenH;   // view size the engine has taken, 0 if none
        private static final long FRAME_MS = 16;

        PanelView(Context c) {
            root = new FrameLayout(c);
            root.setBackgroundColor(GROUND);
            view = new ImageView(c);
            // The panel's aspect is not the screen's, so FIT_CENTER fills one
            // axis and leaves ground on the other. CENTER_CROP would cut the
            // map's edges off, which a whole-world map must not do.
            view.setScaleType(ImageView.ScaleType.FIT_CENTER);
            root.addView(view, new FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.MATCH_PARENT,
                FrameLayout.LayoutParams.MATCH_PARENT));
            // Touch to the engine in PANEL pixels: mapped back through the
            // ImageView's own scaling, so the engine hit-tests against
            // exactly what it drew, whatever the screen's size. The primary
            // pointer only.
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
            status = new TextView(c);
            status.setTextColor(Color.rgb(170, 200, 255));
            status.setTextSize(22);
            status.setGravity(Gravity.CENTER);
            status.setText("Golden Sun — waiting for the map");
            root.addView(status, new FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.MATCH_PARENT,
                FrameLayout.LayoutParams.WRAP_CONTENT, Gravity.CENTER));
            // A new size is told to the engine again (poll sends it).
            view.addOnLayoutChangeListener((v, l, t, r, b, ol, ot, or, ob) -> {
                if (r - l != or - ol || b - t != ob - ot) screenW = screenH = 0;
            });
        }

        void padForSystemBars() {
            root.setOnApplyWindowInsetsListener((v, insets) -> {
                int left, top, right, bottom;
                if (Build.VERSION.SDK_INT >= 30) {
                    final Insets bars = insets.getInsets(WindowInsets.Type.systemBars());
                    left = bars.left; top = bars.top; right = bars.right; bottom = bars.bottom;
                } else {
                    left = insets.getSystemWindowInsetLeft();
                    top = insets.getSystemWindowInsetTop();
                    right = insets.getSystemWindowInsetRight();
                    bottom = insets.getSystemWindowInsetBottom();
                }
                v.setPadding(left, top, right, bottom);
                return insets;
            });
        }

        void start() {
            overlayHost = root;
            tick.post(poll);
        }

        void stop() {
            tick.removeCallbacksAndMessages(null);
            if (overlayHost == root) overlayHost = null;
        }

        private final Runnable poll = new Runnable() {
            @Override public void run() {
                // The engine shapes the touch Back's canvas to this view.
                final int vw = view.getWidth(), vh = view.getHeight();
                if (vw > 0 && vh > 0 && (vw != screenW || vh != screenH)
                        && ThorPanelBridge.screen(vw, vh)) {
                    screenW = vw;
                    screenH = vh;
                }
                // Every display frame, but the pixels are copied only when
                // the engine composed something new. No generation (no
                // engine in this process, or no frame composed yet): nothing
                // to copy.
                final int seen = ThorPanelBridge.generation();
                if (seen <= 0 || seen == lastGeneration) {
                    tick.postDelayed(this, FRAME_MS);
                    return;
                }
                // One size ask per tick, split here: in the launcher and
                // session processes, which never load an engine, every ask
                // throws.
                final int size = ThorPanelBridge.size();
                final int w = size >>> 16, h = size & 0xFFFF;
                if (pixels == null || pixels.length != w * h) pixels = new int[w * h];
                final int generation = ThorPanelBridge.fetch(pixels);
                // The size can change between the ask and the copy (the
                // touch Back's taller canvas comes and goes): then the pixels
                // are not w x h, and the next tick takes them.
                if (generation > 0 && ThorPanelBridge.size() == size) {
                    lastGeneration = generation;
                    if (frame != null && (frame.getWidth() != w || frame.getHeight() != h)) {
                        frame = null;
                    }
                    if (frame == null) {
                        frame = Bitmap.createBitmap(w, h, Bitmap.Config.ARGB_8888);
                        // Wrapped once, so the sampling setting survives:
                        // setImageBitmap would hand the view a fresh drawable
                        // each tick.
                        drawable = new BitmapDrawable(view.getContext().getResources(), frame);
                        drawable.setAntiAlias(false);
                        view.setImageDrawable(drawable);
                        status.setVisibility(View.GONE);
                    }
                    // Pixel art stays blocky going up. Going DOWN (a screen
                    // smaller than the panel) nearest sampling drops whole
                    // rows of text, so it is smoothed instead.
                    final boolean shrinking = vw > 0 && vh > 0
                        && Math.min((float) vw / w, (float) vh / h) < 1f;
                    drawable.setFilterBitmap(shrinking);
                    frame.setPixels(pixels, 0, w, 0, 0, w, h);
                    view.invalidate();
                }
                tick.postDelayed(this, FRAME_MS);
            }
        };
    }
}
