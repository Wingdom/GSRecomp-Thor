package dev.gsdual.paneltest;

import android.app.Activity;
import android.app.Presentation;
import android.content.Context;
import android.graphics.Color;
import android.graphics.Point;
import android.hardware.display.DisplayManager;
import android.os.Bundle;
import android.util.Log;
import android.view.Display;
import android.view.Gravity;
import android.view.View;
import android.view.Window;
import android.view.WindowManager;
import android.widget.LinearLayout;
import android.widget.TextView;

/**
 * Minimal proof that a Presentation can own the AYN Thor's bottom panel while
 * another app runs on the top screen. Draws an unmistakable panel so a
 * screencap of display 1 is unambiguous.
 */
public class MainActivity extends Activity {
    private static final String TAG = "GSPANEL";
    // The Thor's bottom panel, from dumpsys display.
    private static final String BOTTOM_UNIQUE_ID = "local:4630946482288158084";
    private static final int BOTTOM_W = 1240, BOTTOM_H = 1080;

    private Presentation panel;
    private TextView status;

    @Override protected void onCreate(Bundle b) {
        super.onCreate(b);
        status = new TextView(this);
        status.setTextSize(20);
        status.setPadding(48, 48, 48, 48);
        setContentView(status);
    }

    @Override protected void onResume() { super.onResume(); show(); }
    // Deliberately NOT dismissing on pause: the panel must outlive our
    // activity losing the foreground, or it cannot coexist with the game.
    @Override protected void onPause() { super.onPause(); }
    @Override protected void onDestroy() { super.onDestroy(); dismiss(); }

    private String uniqueIdOf(Display d) {
        try { // Display.getUniqueId() is not public API; reflection with a fallback.
            return (String) Display.class.getMethod("getUniqueId").invoke(d);
        } catch (Throwable ignored) { return null; }
    }

    private Display findBottom(StringBuilder how) {
        DisplayManager dm = (DisplayManager) getSystemService(Context.DISPLAY_SERVICE);
        if (dm == null) { how.append("no DisplayManager"); return null; }
        final int own = getWindowManager().getDefaultDisplay().getDisplayId();
        Display byId = null, bySize = null, any = null;
        for (Display d : dm.getDisplays()) {
            if (d.getDisplayId() == own) continue;
            if (d.getState() == Display.STATE_OFF) continue;
            any = d;
            if (BOTTOM_UNIQUE_ID.equals(uniqueIdOf(d))) byId = d;
            Point p = new Point();
            d.getRealSize(p);
            if (Math.min(p.x, p.y) == Math.min(BOTTOM_W, BOTTOM_H)
                && Math.max(p.x, p.y) == Math.max(BOTTOM_W, BOTTOM_H)) bySize = d;
        }
        if (byId != null)  { how.append("matched uniqueId"); return byId; }
        if (bySize != null) { how.append("matched 1240x1080"); return bySize; }
        if (any != null)   { how.append("fell back to first non-own display"); return any; }
        how.append("no secondary display found");
        return null;
    }

    private void show() {
        StringBuilder how = new StringBuilder();
        Display target = findBottom(how);
        int own = getWindowManager().getDefaultDisplay().getDisplayId();
        if (target == null) {
            status.setText("own display " + own + "\nNO PANEL: " + how);
            Log.w(TAG, "no target: " + how);
            return;
        }
        if (panel != null && panel.isShowing()) return;
        try {
            panel = new PanelPresentation(this, target, how.toString());
            panel.show();
            status.setText("own display " + own
                + "\npanel on display " + target.getDisplayId()
                + "\n(" + how + ")");
            Log.i(TAG, "panel shown on display " + target.getDisplayId() + " (" + how + ")");
        } catch (RuntimeException e) {
            status.setText("own display " + own + "\nPANEL FAILED: " + e);
            Log.e(TAG, "panel failed", e);
        }
    }

    private void dismiss() {
        if (panel != null) { try { panel.dismiss(); } catch (RuntimeException ignored) {} panel = null; }
    }

    private static final class PanelPresentation extends Presentation {
        private final String how;
        PanelPresentation(Context c, Display d, String how) { super(c, d); this.how = how; }

        @Override protected void onCreate(Bundle b) {
            super.onCreate(b);
            Window w = getWindow();
            if (w != null) {
                w.addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON
                         | WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE);
                w.setLayout(WindowManager.LayoutParams.MATCH_PARENT,
                            WindowManager.LayoutParams.MATCH_PARENT);
                w.getDecorView().setSystemUiVisibility(
                    View.SYSTEM_UI_FLAG_FULLSCREEN | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION
                  | View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY);
            }
            LinearLayout root = new LinearLayout(getContext());
            root.setOrientation(LinearLayout.VERTICAL);
            root.setGravity(Gravity.CENTER);
            root.setBackgroundColor(Color.rgb(12, 28, 64));
            TextView big = new TextView(getContext());
            big.setText("GS DUAL  —  BOTTOM PANEL");
            big.setTextColor(Color.rgb(255, 214, 102));
            big.setTextSize(56);
            big.setGravity(Gravity.CENTER);
            TextView detail = new TextView(getContext());
            Point p = new Point();
            getDisplay().getRealSize(p);
            detail.setText("display " + getDisplay().getDisplayId()
                + "   " + p.x + "x" + p.y + "\n" + how
                + "\n" + new java.text.SimpleDateFormat("HH:mm:ss").format(new java.util.Date()));
            detail.setTextColor(Color.rgb(170, 200, 255));
            detail.setTextSize(26);
            detail.setGravity(Gravity.CENTER);
            detail.setPadding(0, 48, 0, 0);
            root.addView(big);
            root.addView(detail);
            setContentView(root);
        }
    }
}
