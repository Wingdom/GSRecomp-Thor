package io.github.shmargus.gsrecomp;

import android.app.Activity;
import android.os.Build;
import android.os.Bundle;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.View;
import android.view.WindowInsets;
import android.view.WindowInsetsController;
import android.view.WindowManager;

/**
 * The bottom panel on a second screen that takes no Presentation (ThorPanel
 * picks this only then; the Thor, stock or LineageOS, uses a Presentation).
 * Runs in the game's process, started by ThorPanel with the screen as its
 * launch display, and finished with the game.
 *
 * An activity, unlike a Presentation, can be focused: a touch here moves key
 * focus to this screen, and the controller's buttons would come here instead
 * of to the game. So every key and controller motion is handed to the game
 * activity, exactly as if it had arrived there. Being focusable is also what
 * lets it hide this screen's system bars.
 */
public final class PanelActivity extends Activity {
    private ThorPanel.PanelView content;

    @Override protected void onCreate(Bundle saved) {
        super.onCreate(saved);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        content = new ThorPanel.PanelView(this);
        setContentView(content.root);
        hideBars();
        final ThorPanel app = ThorPanel.get();
        if (app != null) app.panelActivityUp(this);
    }

    private void hideBars() {
        if (Build.VERSION.SDK_INT >= 30) {
            getWindow().setDecorFitsSystemWindows(false);
            final WindowInsetsController c = getWindow().getInsetsController();
            if (c != null) {
                c.hide(WindowInsets.Type.systemBars());
                c.setSystemBarsBehavior(WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE);
            }
        } else {
            getWindow().getDecorView().setSystemUiVisibility(
                View.SYSTEM_UI_FLAG_FULLSCREEN | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION
              | View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY | View.SYSTEM_UI_FLAG_LAYOUT_STABLE
              | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION);
        }
    }

    @Override protected void onStart() {
        super.onStart();
        content.start();
    }

    @Override protected void onStop() {
        content.stop();
        super.onStop();
    }

    @Override protected void onDestroy() {
        final ThorPanel app = ThorPanel.get();
        if (app != null) app.panelActivityGone(this);
        super.onDestroy();
    }

    @Override public void onWindowFocusChanged(boolean hasFocus) {
        super.onWindowFocusChanged(hasFocus);
        if (hasFocus) hideBars();
    }

    private Activity game() {
        final ThorPanel app = ThorPanel.get();
        return app == null ? null : app.game();
    }

    // The controller belongs to the game, whichever screen has focus.
    @Override public boolean dispatchKeyEvent(KeyEvent event) {
        final Activity game = game();
        if (game != null && !game.isFinishing()) return game.dispatchKeyEvent(event);
        return super.dispatchKeyEvent(event);
    }

    @Override public boolean dispatchGenericMotionEvent(MotionEvent event) {
        final Activity game = game();
        if (game != null && !game.isFinishing()) return game.dispatchGenericMotionEvent(event);
        return super.dispatchGenericMotionEvent(event);
    }

    // Back (the screen's own gesture or button) is the game's too, as a key;
    // this screen never closes on its own.
    @Override public void onBackPressed() { }
}
