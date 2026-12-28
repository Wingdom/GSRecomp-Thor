package io.github.shmargus.gsrecomp;

import android.app.Activity;
import android.app.ActivityManager;
import android.app.ActivityOptions;
import android.app.Application;
import android.app.Presentation;
import android.content.Context;
import android.content.Intent;
import android.content.res.ColorStateList;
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
import android.widget.LinearLayout;
import android.widget.ProgressBar;
import android.widget.TextView;

/**
 * The bottom screen of a dual-screen handheld (the AYN Thor first).
 *
 * An Application subclass is instantiated in every process of the app, so
 * the panel comes up in the launcher, the session and the game alike. A
 * multiprocess ContentProvider does NOT do this: it is only created in a
 * process that touches it, and nothing in the game process ever did.
 *
 * Which screen: Picker ranks them -- a built-in second screen before a TV or
 * monitor, nothing under 240x160, an override file for devices Android
 * cannot tell apart; idea from GBA-DS's display chooser (issues #87, #124).
 * One in DISPLAY_CATEGORY_PRESENTATION gets a Presentation. Stock AYN
 * firmware and LineageOS since 20261102 both mark the Thor's bottom panel so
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

    // Only while handing over to a child of ours (handingOver): long enough
    // for the next process to put its own panel up. Any other stop (Home,
    // another app, quitting back to a frontend) takes the panel down at once,
    // so Cocoon's own bottom screen comes back with its top one.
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
    // A file named second-display in the same folder, holding a display's id
    // or part of its name, puts the panel there whenever that display is fit
    // (Picker): for a device whose screens Android cannot tell apart.
    private String override;
    // Test switch: a file named upstream-second-screen in the same folder
    // stands this panel down in every process of the app, so upstream's own
    // second screen (GameActivity.updateCompanion) gets the display. Read
    // once per process. Without it upstream's never starts while this panel
    // has a screen to go to (claims): one window on that display, ever.
    private boolean standDown;

    @Override public void onCreate() {
        super.onCreate();
        instance = this;
        final Context app = getApplicationContext();
        displays = (DisplayManager) app.getSystemService(Context.DISPLAY_SERVICE);
        if (displays != null) displays.registerDisplayListener(this, main);
        registerActivityLifecycleCallbacks(this);
        forceActivity = new java.io.File(getFilesDir(), "panel-activity").exists();
        standDown = new java.io.File(getFilesDir(), "upstream-second-screen").exists();
        override = readOverride(new java.io.File(getFilesDir(), "second-display"));
        loadLook(this);
        Log.i(TAG, "bottom-screen panel registered in " + processName()
                   + (forceActivity ? " (test: panel as an activity)" : "")
                   + (standDown ? " (test: stood down for upstream's second screen)" : "")
                   + (override != null ? " (second-display: \"" + override + "\")" : ""));
    }

    private static String readOverride(java.io.File file) {
        if (!file.isFile() || file.length() > 256) return null;
        try (java.io.FileInputStream in = new java.io.FileInputStream(file)) {
            final byte[] bytes = new byte[(int) file.length()];
            int at = 0, n;
            while (at < bytes.length && (n = in.read(bytes, at, bytes.length - at)) > 0) at += n;
            final String text = new String(bytes, 0, at, java.nio.charset.StandardCharsets.UTF_8).trim();
            return text.isEmpty() ? null : text;
        } catch (java.io.IOException unreadable) {
            return null;
        }
    }

    static ThorPanel get() { return instance; }

    // ---- before the engine draws: the launcher, a build, a game starting --
    //
    // Until a game's engine composes its first panel, the bottom screen wears
    // the engine's own pre-game frame (PanelView.idleFrame) and one line:
    // the launcher's invitation, a build's step and percentage, or that a
    // game is starting. Set from GsrActivity on any thread; PanelView reads
    // them on its tick.
    private static volatile boolean building;
    private static volatile String buildStep = "";
    private static volatile int buildDone, buildTotal;
    // When this process's last build stopped (uptime ms), 0 if none. Its line
    // stays up a little after: Build both stops between its two games, and
    // the launcher works ~3 s after a build before it starts the game.
    private static volatile long buildStopped;
    private static final long BUILD_LINE_GRACE_MS = 4000L;
    // A game is on its way in this process: the launcher started its session
    // (GsrActivity.startChild), or this is the session or game process, which
    // exist only to start one. Cleared when the child comes back.
    private static volatile boolean starting = startsGames();

    private static String process() {
        try { return Application.getProcessName(); }
        catch (Throwable ignored) { return ""; }
    }
    private static boolean startsGames() {
        final String p = process();
        return p.endsWith(":session") || p.endsWith(":game");
    }

    static void building(boolean on) {
        if (on) { buildStep = ""; buildDone = buildTotal = 0; }
        else buildStopped = SystemClock.uptimeMillis();
        building = on;
    }

    static void buildProgress(String step, int done, int total) {
        buildStep = step == null ? "" : step;
        buildDone = done;
        buildTotal = total;
    }

    // A child of ours (the session or the game, in another process) was
    // started moments ago and has not come back: this process's stop is the
    // hand-off, and its panel stays HANDOFF_GRACE_MS so the bottom screen is
    // never left bare (the child's panel cannot go up while ours is there).
    // The launcher stops ~0.5 s after starting the session, the session ~3.5 s
    // after starting the game; a stop later than HANDOFF_WINDOW_MS is not one.
    private static volatile long handOverUntil;   // uptime ms, 0 if none
    private static final long HANDOFF_WINDOW_MS = 10000L;
    // When a child of ours last came back (uptime ms). The session then ends
    // within ~0.1 s, the collection within ~0.2 s when it was started from a
    // frontend; so the panel waits RETURN_HOLD_MS instead of flashing up and
    // down on the way out. A process that stays puts it up after the wait.
    private static volatile long childReturned;
    private static final long RETURN_HOLD_MS = 500L;

    // GsrActivity.startChild (on) and its child's return (off).
    static void starting(boolean on) {
        starting = on;
        final long now = SystemClock.uptimeMillis();
        if (on) handOverUntil = now + HANDOFF_WINDOW_MS;
        else { handOverUntil = 0; childReturned = now; }
    }

    private static boolean handingOver() {
        return SystemClock.uptimeMillis() < handOverUntil;
    }

    // A build's line is shown now: one runs, or one stopped moments ago and
    // no game is starting yet.
    private static boolean buildLine() {
        return building || (!starting && buildStopped != 0
                            && SystemClock.uptimeMillis() - buildStopped < BUILD_LINE_GRACE_MS);
    }

    // The line when nothing is building: a game starting, the launcher's
    // invitation, or none (the session on the way back from a game).
    private static String idleLine;
    private static String idleLine() {
        if (starting) return "Starting\u2026";
        if (idleLine == null)
            idleLine = startsGames() ? "" : "Choose your adventure on the top screen";
        return idleLine;
    }

    // ---- the panel's look: brightness and black when idle -----------------
    //
    // A black layer over our own window, never the system's brightness: on
    // the Thor's OLED bottom screen a darker picture is less light, and
    // black is off. Chosen in the settings grid's "Bottom screen" page
    // (GameOverlay), kept for the whole app in files/panel-look as
    // "<brightness %> <idle minutes>". Default 100 and 0: no layer at all.
    // Idea from GBA-DS's per-screen brightness and OLED-black idle (#56).
    static final int[] BRIGHTNESS = { 100, 75, 50, 25 };
    static final int[] IDLE_MINUTES = { 0, 1, 5, 10 };
    private static volatile int brightness = 100, idleMinutes = 0;
    private static volatile long lastInput = SystemClock.uptimeMillis();

    static int brightness() { return brightness; }
    static int idleMinutes() { return idleMinutes; }

    /** Any key, stick, or touch on either screen: the panel stays awake. */
    static void noteInput() { lastInput = SystemClock.uptimeMillis(); }

    private static java.io.File lookFile(Context c) {
        return new java.io.File(c.getFilesDir(), "panel-look");
    }

    private static void loadLook(Context c) {
        final String text = readOverride(lookFile(c));
        if (text == null) return;
        final String[] parts = text.split("\\s+");
        try {
            final int b = Integer.parseInt(parts[0]);
            final int idle = parts.length > 1 ? Integer.parseInt(parts[1]) : 0;
            if (b >= 10 && b <= 100) brightness = b;
            if (idle >= 0 && idle <= 60) idleMinutes = idle;
        } catch (NumberFormatException ignored) { }
    }

    static void setLook(Context c, int newBrightness, int newIdleMinutes) {
        brightness = newBrightness;
        idleMinutes = newIdleMinutes;
        noteInput();
        final java.io.File file = lookFile(c);
        if (newBrightness == 100 && newIdleMinutes == 0) { file.delete(); return; }
        try (java.io.FileOutputStream out = new java.io.FileOutputStream(file)) {
            out.write((newBrightness + " " + newIdleMinutes + "\n")
                      .getBytes(java.nio.charset.StandardCharsets.UTF_8));
        } catch (java.io.IOException unwritable) {
            Log.w(TAG, "could not keep the bottom screen's look", unwritable);
        }
    }

    /**
     * The black layer's alpha now: 255 asleep, else from the brightness; 0
     * for none. Asleep only in the game's process, where input is counted.
     */
    static int shade() {
        final ThorPanel app = instance;
        final int idle = idleMinutes;
        if (idle > 0 && app != null && app.foreground instanceof GameActivity
                && SystemClock.uptimeMillis() - lastInput > idle * 60000L) return 255;
        return (100 - brightness) * 255 / 100;
    }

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

    /**
     * Which screen gets the panel, decided from plain facts about each
     * display, with no Android call, so the rule can be checked off the
     * device against display lists from real ones.
     *
     * A screen is fit when it is not the game's or the main one, is on, is
     * at least the console's 240x160 (a cover display is not a panel), and,
     * for an activity, is not private. Among fit ones: the override file's
     * screen if it is fit; else a built-in second screen before a TV or
     * monitor (external or wireless), which gets the panel only when it is
     * the only other screen; then one that takes a Presentation; then list
     * order. Android cannot tell a built-in screen with no panel behind it
     * (the Odin 2 with a dual-screen add-on lists one, GBA-DS #124) from the
     * Thor's own bottom screen: there the override file is the way.
     */
    static final class Picker {
        // Display.getType()'s values (a hidden API, read by reflection).
        static final int KIND_UNKNOWN = 0, KIND_INTERNAL = 1, KIND_EXTERNAL = 2,
                         KIND_WIFI = 3, KIND_OVERLAY = 4, KIND_VIRTUAL = 5;
        static final int MIN_W = 240, MIN_H = 160;

        static final class Screen {
            final int id, width, height, kind;
            final String name;
            final boolean presentation, on, isPrivate;
            Screen(int id, String name, int width, int height, int kind,
                   boolean presentation, boolean on, boolean isPrivate) {
                this.id = id; this.name = name == null ? "" : name;
                this.width = width; this.height = height; this.kind = kind;
                this.presentation = presentation; this.on = on; this.isPrivate = isPrivate;
            }
            boolean external() { return kind == KIND_EXTERNAL || kind == KIND_WIFI; }
        }

        static String kindName(int kind) {
            switch (kind) {
                case KIND_INTERNAL: return "built-in";
                case KIND_EXTERNAL: return "external";
                case KIND_WIFI: return "wireless";
                case KIND_OVERLAY: return "overlay";
                case KIND_VIRTUAL: return "virtual";
                default: return "unknown kind";
            }
        }

        /** Why {@code s} cannot hold the panel, or null when it can. */
        static String unfit(Screen s, int own, boolean activityOnly) {
            if (s.id == own) return "the game's";
            if (s.id == 0) return "the main screen";
            if (!s.on) return "off";
            if (Math.max(s.width, s.height) < MIN_W || Math.min(s.width, s.height) < MIN_H)
                return "under 240x160";
            if ((activityOnly || !s.presentation) && s.isPrivate) return "private";
            return null;
        }

        static boolean named(Screen s, String override) {
            if (override == null || override.isEmpty()) return false;
            return String.valueOf(s.id).equals(override)
                || s.name.toLowerCase(java.util.Locale.ROOT)
                         .contains(override.toLowerCase(java.util.Locale.ROOT));
        }

        /** Index of the panel's screen in {@code screens}, or -1 for none. */
        static int choose(Screen[] screens, int own, String override, boolean activityOnly) {
            int best = -1, bestScore = -1;
            for (int i = 0; i < screens.length; i++) {
                final Screen s = screens[i];
                if (unfit(s, own, activityOnly) != null) continue;
                if (named(s, override)) return i;
                final int score = (s.external() ? 0 : 2)
                                + (s.presentation && !activityOnly ? 1 : 0);
                if (score > bestScore) { best = i; bestScore = score; }
            }
            return best;
        }

        /** One line on every display and why it was or was not taken. */
        static String report(Screen[] screens, int pick, int own, String override,
                             boolean activityOnly) {
            final StringBuilder out = new StringBuilder();
            for (int i = 0; i < screens.length; i++) {
                final Screen s = screens[i];
                if (out.length() > 0) out.append("; ");
                out.append(s.id).append(' ').append(s.width).append('x').append(s.height)
                   .append(' ').append(kindName(s.kind))
                   .append(s.presentation ? " presentation" : "")
                   .append(" \"").append(s.name).append("\" ");
                final String why = unfit(s, own, activityOnly);
                if (i == pick) out.append(named(s, override) ? "CHOSEN (override)" : "CHOSEN");
                else if (why != null) out.append("(").append(why).append(")");
                else if (pick >= 0 && named(screens[pick], override)) out.append("(override)");
                else if (pick >= 0 && s.external() && !screens[pick].external())
                    out.append("(built-in first)");
                else out.append("(ranked lower)");
            }
            return out.toString();
        }
    }

    // Display.getType() is hidden; looked up once, dropped if refused.
    private static java.lang.reflect.Method displayType;
    private static boolean displayTypeTried;

    private static int kindOf(Display d) {
        try {
            if (!displayTypeTried) {
                displayTypeTried = true;
                displayType = Display.class.getMethod("getType");
            }
            if (displayType != null) {
                final Object t = displayType.invoke(d);
                if (t instanceof Integer) return (Integer) t;
            }
        } catch (Throwable refused) {
            displayType = null;
        }
        // Without it: a screen that names its maker (EDID) is plugged in; a
        // built-in panel names none.
        if (Build.VERSION.SDK_INT >= 31 && d.getDeviceProductInfo() != null)
            return Picker.KIND_EXTERNAL;
        return Picker.KIND_UNKNOWN;
    }

    private static Picker.Screen screenOf(Display d, boolean presentation) {
        final Point size = new Point();
        d.getRealSize(size);
        return new Picker.Screen(d.getDisplayId(), d.getName(), size.x, size.y, kindOf(d),
            presentation, d.isValid() && d.getState() != Display.STATE_OFF,
            (d.getFlags() & Display.FLAG_PRIVATE) != 0);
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
        final java.util.HashSet<Integer> presentation = new java.util.HashSet<>();
        for (Display d : displays.getDisplays(DisplayManager.DISPLAY_CATEGORY_PRESENTATION))
            presentation.add(d.getDisplayId());
        final Display[] all = displays.getDisplays();
        final Picker.Screen[] screens = new Picker.Screen[all.length];
        for (int i = 0; i < all.length; i++)
            screens[i] = screenOf(all[i], presentation.contains(all[i].getDisplayId()));
        final int k = Picker.choose(screens, own, override, forceActivity);
        final String report = Picker.report(screens, k, own, override, forceActivity);
        if (k < 0) {
            sayOnce("no-second-display:" + report, "no second screen; single-screen ("
                    + report + ")", null);
            return null;
        }
        asPresentation[0] = screens[k].presentation && !forceActivity;
        final DisplayMetrics m = new DisplayMetrics();
        all[k].getRealMetrics(m);
        final String choice = "display " + all[k].getDisplayId() + " " + m.densityDpi
            + "dpi flags=0x" + Integer.toHexString(all[k].getFlags())
            + (asPresentation[0] ? " presentation" : " activity") + " | " + report;
        if (!choice.equals(picked)) {
            picked = choice;
            Log.i(TAG, "second screen: " + choice + " (game on display " + own + ")");
        }
        return all[k];
    }

    private void show() {
        final Activity activity = foreground;
        if (activity == null || activity.isFinishing() || activity.isDestroyed()) return;
        // Nothing of ours is on screen (Home, another app): a display change
        // from the release itself must not bring the panel back.
        if (started <= 0) return;
        if (standDown) { dismiss(); return; }
        final long hold = childReturned + RETURN_HOLD_MS - SystemClock.uptimeMillis();
        if (childReturned != 0 && hold > 0) {
            main.removeCallbacks(retry);
            main.postDelayed(retry, hold);
            return;
        }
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

    /**
     * Whether this panel has a second screen to go to for {@code a}: then
     * upstream's second screen (GameActivity.updateCompanion) stands down,
     * even while this one waits for the display during a hand-off.
     */
    static boolean claims(Activity a) {
        final ThorPanel p = instance;
        return p != null && !p.standDown && p.bottom(a, new boolean[] { true }) != null;
    }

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
    // started, gone as soon as the last one stops or closes, so it never sits
    // over another app; only a hand-off to a child of ours keeps it
    // HANDOFF_GRACE_MS longer. PanelActivity is the panel itself and counts
    // for nothing here.
    @Override public void onActivityResumed(Activity a) {
        if (a instanceof PanelActivity) return;
        foreground = a;
        main.post(this::show);
    }
    @Override public void onActivityPaused(Activity a) {
        if (a instanceof PanelActivity) return;
        // The last activity of this process is closing and no child of ours
        // takes over: the process ends at its destroy, which Android delays
        // until the next app is idle (~0.6 s); the panel goes now. A pause
        // alone is no reason: a dialog of another app pauses us too.
        if (a.isFinishing() && started <= 1 && !handingOver()) {
            main.removeCallbacks(retry);
            dismiss();
            if (panelActivity != null) panelActivity.finish();
        }
    }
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
        main.removeCallbacks(release);
        if (handingOver()) main.postDelayed(release, HANDOFF_GRACE_MS);
        else release.run();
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

        // The engine's pre-game frame colours (map_panel.h compose_pregame_frame).
        static final int GOLD = Color.rgb(255, 214, 102), DEEP = Color.rgb(150, 116, 52);
        private static final int PRE_GROUND = Color.rgb(16, 16, 24);

        final FrameLayout root;
        private final ImageView view;
        private final LinearLayout status;   // the idle line and the build's bar
        private final TextView line;
        private final ProgressBar bar;
        private String shownLine;
        private int shownProgress = -2;      // -1 a moving bar, -2 none
        private Bitmap frame;
        private BitmapDrawable drawable;
        private final Handler tick = new Handler(Looper.getMainLooper());
        private int lastGeneration;
        private int[] pixels;
        private int screenW, screenH;   // view size the engine has taken, 0 if none
        private static final long FRAME_MS = 16;

        private int shade;          // the black layer's alpha now, 0 for none
        private boolean waking;     // a touch woke the panel: the gesture is not passed on

        PanelView(Context c) {
            root = new FrameLayout(c) {
                // Every touch keeps the panel awake; one that lands on a
                // black panel only wakes it, since nothing it hits can be seen.
                @Override public boolean dispatchTouchEvent(MotionEvent e) {
                    final int action = e.getActionMasked();
                    if (action == MotionEvent.ACTION_DOWN) waking = shade == 255;
                    noteInput();
                    if (waking) {
                        if (action == MotionEvent.ACTION_DOWN) applyShade();
                        if (action == MotionEvent.ACTION_UP || action == MotionEvent.ACTION_CANCEL)
                            waking = false;
                        return true;
                    }
                    return super.dispatchTouchEvent(e);
                }
            };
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
            // Until the engine draws: its pre-game frame, sampled as its
            // frames are, and one line over the middle (idleLine, a build).
            final BitmapDrawable idle = new BitmapDrawable(c.getResources(), idleFrame());
            idle.setAntiAlias(false);
            idle.setFilterBitmap(false);
            view.setImageDrawable(idle);
            final int sidePad = c.getResources().getDisplayMetrics().widthPixels / 10;
            status = new LinearLayout(c);
            status.setOrientation(LinearLayout.VERTICAL);
            status.setGravity(Gravity.CENTER);
            status.setPadding(sidePad, 0, sidePad, 0);
            line = new TextView(c);
            line.setTextColor(Color.rgb(236, 238, 245));   // the panel's text
            line.setTextSize(24);
            line.setGravity(Gravity.CENTER);
            status.addView(line, new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT));
            bar = new ProgressBar(c, null, android.R.attr.progressBarStyleHorizontal);
            bar.setProgressTintList(ColorStateList.valueOf(GOLD));
            bar.setIndeterminateTintList(ColorStateList.valueOf(GOLD));
            bar.setProgressBackgroundTintList(ColorStateList.valueOf(DEEP));
            bar.setMax(1000);
            bar.setVisibility(View.GONE);
            final LinearLayout.LayoutParams barAt = new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT);
            barAt.topMargin = sidePad / 4;
            status.addView(bar, barAt);
            showIdle();
            root.addView(status, new FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.MATCH_PARENT,
                FrameLayout.LayoutParams.WRAP_CONTENT, Gravity.CENTER));
            // A new size is told to the engine again (poll sends it).
            view.addOnLayoutChangeListener((v, l, t, r, b, ol, ot, or, ob) -> {
                if (r - l != or - ol || b - t != ob - ot) screenW = screenH = 0;
            });
        }

        /**
         * The engine's pre-game frame (map_panel.h compose_pregame_frame) at
         * The Broken Seal's panel size, 1200x800, drawn the same way: navy
         * ground, a gold outer rule, a deep-gold inner rule three units in,
         * gold brackets in the corners and diamonds on the inner rule. A game
         * then draws the same frame itself, so the hand-over does not show.
         */
        private static Bitmap idleBitmap;
        static synchronized Bitmap idleFrame() {
            if (idleBitmap != null) return idleBitmap;
            final int pw = 1200, ph = 800;
            final int[] px = new int[pw * ph];
            final class P {
                void fill(int x, int y, int w, int h, int c) {
                    for (int dy = 0; dy < h; ++dy) {
                        final int yy = y + dy;
                        if (yy < 0 || yy >= ph) continue;
                        for (int dx = 0; dx < w; ++dx) {
                            final int xx = x + dx;
                            if (xx >= 0 && xx < pw) px[yy * pw + xx] = c;
                        }
                    }
                }
                void frame(int x, int y, int w, int h, int t, int c) {
                    fill(x, y, w, t, c);
                    fill(x, y + h - t, w, t, c);
                    fill(x, y, t, h, c);
                    fill(x + w - t, y, t, h, c);
                }
                void diamond(int cx, int cy, int r) {
                    for (int dy = -r; dy <= r; ++dy) {
                        final int half = r - Math.abs(dy);
                        fill(cx - half, cy + dy, 2 * half + 1, 1, GOLD);
                    }
                    final int core = Math.max(1, r / 3);
                    for (int dy = -core; dy <= core; ++dy) {
                        final int half = core - Math.abs(dy);
                        fill(cx - half, cy + dy, 2 * half + 1, 1, DEEP);
                    }
                }
            }
            final P p = new P();
            final int unit = Math.max(1, pw / 256);
            p.fill(0, 0, pw, ph, PRE_GROUND);
            p.frame(0, 0, pw, ph, unit, GOLD);
            final int in = 3 * unit;
            final int thin = Math.max(1, unit / 2);
            p.frame(in, in, pw - 2 * in, ph - 2 * in, thin, DEEP);
            final int arm = 16 * unit, b = in + 2 * unit;
            final int[][] corners = { { b, b, 1, 1 }, { pw - 1 - b, b, -1, 1 },
                                      { b, ph - 1 - b, 1, -1 }, { pw - 1 - b, ph - 1 - b, -1, -1 } };
            for (int[] k : corners) {
                p.fill(k[2] > 0 ? k[0] : k[0] - arm + 1, k[1], arm, thin, GOLD);
                p.fill(k[0], k[3] > 0 ? k[1] : k[1] - arm + 1, thin, arm, GOLD);
            }
            final int r = 3 * unit;
            p.diamond(in, in, r);
            p.diamond(pw - 1 - in, in, r);
            p.diamond(in, ph - 1 - in, r);
            p.diamond(pw - 1 - in, ph - 1 - in, r);
            p.diamond(pw / 2, in, 2 * unit);
            p.diamond(pw / 2, ph - 1 - in, 2 * unit);
            p.diamond(in, ph / 2, 2 * unit);
            p.diamond(pw - 1 - in, ph / 2, 2 * unit);
            idleBitmap = Bitmap.createBitmap(px, pw, ph, Bitmap.Config.ARGB_8888);
            return idleBitmap;
        }

        /** The line (and bar) for now, while no engine frame has come. */
        private void showIdle() {
            final String text;
            final int progress;
            if (buildLine()) {
                text = buildStep.isEmpty() ? "Building the game…"
                     : buildTotal > 0 ? buildStep + "   " + (int) (100L * Math.min(buildDone, buildTotal) / buildTotal) + " %"
                     : buildStep;
                progress = buildTotal > 0 ? (int) (1000L * Math.min(buildDone, buildTotal) / buildTotal) : -1;
            } else {
                text = idleLine();
                progress = -2;
            }
            if (!text.equals(shownLine)) {
                shownLine = text;
                line.setText(text);
            }
            if (progress != shownProgress) {
                shownProgress = progress;
                bar.setVisibility(progress == -2 ? View.GONE : View.VISIBLE);
                bar.setIndeterminate(progress == -1);
                if (progress >= 0) bar.setProgress(progress);
            }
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
            loadLook(root.getContext());   // another process may have changed it
            applyShade();
            tick.post(poll);
        }

        /** The black layer over everything on this screen, settings grid included. */
        private void applyShade() {
            final int want = shade();
            if (want == shade) return;
            shade = want;
            root.setForeground(want == 0 ? null : new ColorDrawable(Color.argb(want, 0, 0, 0)));
        }

        void stop() {
            tick.removeCallbacksAndMessages(null);
            if (overlayHost == root) overlayHost = null;
        }

        private final Runnable poll = new Runnable() {
            @Override public void run() {
                applyShade();
                if (frame == null) showIdle();
                // Black: nothing to copy until something wakes it. Still
                // asked, since the ask is what tells the engine the panel is
                // up; menus must stay below while it sleeps.
                if (shade == 255) {
                    ThorPanelBridge.generation();
                    tick.postDelayed(this, FRAME_MS);
                    return;
                }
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
