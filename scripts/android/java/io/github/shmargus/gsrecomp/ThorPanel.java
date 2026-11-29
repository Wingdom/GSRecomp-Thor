package io.github.shmargus.gsrecomp;

import android.app.Activity;
import android.app.Application;
import android.app.Presentation;
import android.content.ContentProvider;
import android.content.ContentValues;
import android.content.Context;
import android.database.Cursor;
import android.graphics.Bitmap;
import android.graphics.Color;
import android.graphics.Point;
import android.graphics.drawable.ColorDrawable;
import android.hardware.display.DisplayManager;
import android.net.Uri;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.util.Log;
import android.view.Display;
import android.view.Gravity;
import android.view.View;
import android.view.Window;
import android.view.WindowManager;
import android.widget.ImageView;
import android.widget.LinearLayout;
import android.widget.TextView;

/**
 * The AYN Thor's bottom screen.
 *
 * A ContentProvider is built before Application.onCreate, so this starts
 * itself without the game's activities knowing it exists. It runs in the
 * game's own process (android:process=":game" in the manifest), which is why
 * it can follow the game's foreground state directly.
 *
 * Display targeting is by SIZE, not uniqueId: Display.getUniqueId() is hidden
 * API and reflection is blocked on Android 14+. Measured on this device the
 * bottom panel is 1240x1080 and the top screen 1920x1080.
 */
public final class ThorPanel extends ContentProvider
        implements Application.ActivityLifecycleCallbacks, DisplayManager.DisplayListener {

    private static final String TAG = "GSR_THOR_PANEL";
    private static final int PANEL_W = 1240, PANEL_H = 1080;

    private final Handler main = new Handler(Looper.getMainLooper());
    private DisplayManager displays;
    private Activity foreground;
    private PanelPresentation panel;

    @Override public boolean onCreate() {
        final Context context = getContext();
        if (context == null) return true;
        final Context app = context.getApplicationContext();
        displays = (DisplayManager) app.getSystemService(Context.DISPLAY_SERVICE);
        if (displays != null) displays.registerDisplayListener(this, main);
        if (app instanceof Application) {
            ((Application) app).registerActivityLifecycleCallbacks(this);
        }
        Log.i(TAG, "bottom-screen panel registered");
        return true;
    }

    private Display bottom(Activity activity) {
        if (displays == null) return null;
        final int own = activity.getWindowManager().getDefaultDisplay().getDisplayId();
        Display best = null;
        for (Display d : displays.getDisplays()) {
            if (d.getDisplayId() == own || d.getState() == Display.STATE_OFF) continue;
            final Point size = new Point();
            d.getRealSize(size);
            final int shortSide = Math.min(size.x, size.y), longSide = Math.max(size.x, size.y);
            if (shortSide == Math.min(PANEL_W, PANEL_H) && longSide == Math.max(PANEL_W, PANEL_H)) {
                return d;   // the Thor's bottom panel
            }
            if (best == null) best = d;
        }
        return best;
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
            Log.i(TAG, "panel on display " + target.getDisplayId());
        } catch (RuntimeException problem) {
            Log.e(TAG, "panel failed", problem);
            panel = null;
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
    @Override public void onActivityPaused(Activity a) { if (foreground == a) { foreground = null; dismiss(); } }
    @Override public void onActivityDestroyed(Activity a) { if (foreground == a) { foreground = null; dismiss(); } }
    @Override public void onActivityCreated(Activity a, Bundle b) { }
    @Override public void onActivityStarted(Activity a) { }
    @Override public void onActivityStopped(Activity a) { }
    @Override public void onActivitySaveInstanceState(Activity a, Bundle b) { }

    @Override public void onDisplayAdded(int id) { main.post(this::show); }
    @Override public void onDisplayChanged(int id) { main.post(this::show); }
    @Override public void onDisplayRemoved(int id) { main.post(this::show); }

    @Override public Cursor query(Uri u, String[] p, String s, String[] a, String o) { return null; }
    @Override public String getType(Uri u) { return null; }
    @Override public Uri insert(Uri u, ContentValues v) { return null; }
    @Override public int delete(Uri u, String s, String[] a) { return 0; }
    @Override public int update(Uri u, ContentValues v, String s, String[] a) { return 0; }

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
            final LinearLayout root = new LinearLayout(getContext());
            root.setOrientation(LinearLayout.VERTICAL);
            root.setGravity(Gravity.CENTER);
            root.setBackgroundColor(Color.rgb(8, 14, 32));
            view = new ImageView(getContext());
            view.setScaleType(ImageView.ScaleType.FIT_CENTER);
            root.addView(view, new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, 0, 1f));
            status = new TextView(getContext());
            status.setTextColor(Color.rgb(170, 200, 255));
            status.setTextSize(22);
            status.setGravity(Gravity.CENTER);
            status.setPadding(0, 16, 0, 32);
            status.setText("Golden Sun — bottom panel ready");
            root.addView(status);
            setContentView(root);
            tick.post(poll);
        }

        private final Runnable poll = new Runnable() {
            @Override public void run() {
                final int[] pixels = new int[ThorPanelBridge.width() * ThorPanelBridge.height()];
                final int generation = ThorPanelBridge.fetch(pixels);
                if (generation > 0) {
                    if (frame == null) {
                        frame = Bitmap.createBitmap(ThorPanelBridge.width(),
                                                    ThorPanelBridge.height(),
                                                    Bitmap.Config.ARGB_8888);
                    }
                    frame.setPixels(pixels, 0, ThorPanelBridge.width(), 0, 0,
                                    ThorPanelBridge.width(), ThorPanelBridge.height());
                    view.setImageBitmap(frame);
                    status.setText("map — frame " + generation);
                } else {
                    status.setText("Golden Sun — waiting for the map screen");
                }
                tick.postDelayed(this, 100);   // 10 Hz; the map changes slowly
            }
        };

        @Override public void onStop() { tick.removeCallbacksAndMessages(null); super.onStop(); }
    }
}
