package io.github.shmargus.gsrecomp;

import android.app.Activity;
import android.app.AlertDialog;
import android.content.Context;
import android.content.res.ColorStateList;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.drawable.GradientDrawable;
import android.graphics.drawable.RippleDrawable;
import android.graphics.drawable.StateListDrawable;
import android.os.Build;
import android.os.Handler;
import android.os.Looper;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;
import android.widget.CheckBox;
import android.widget.Button;
import android.widget.FrameLayout;
import android.widget.GridLayout;
import android.widget.LinearLayout;

/**
 * The game window's Android controls: the menu and fast-forward buttons in
 * the black bars beside the picture, and the menu's home grid, the quit
 * question and the controller question as Android dialogs.
 *
 * The engine keeps the logic (touch_controls.cpp, host_config_ui.cpp): this
 * asks it what to show every 50 ms and hands back taps and choices. Until the
 * engine has registered these methods every call throws and nothing shows;
 * the engine then draws its own buttons and menu, as it does if this stops.
 */
final class GameOverlay {
    private static final long POLL_MS = 50;
    private static final int MENU = 0, SPEED = 1;
    private static final int VIEW_MENU = 1, VIEW_SPEED = 2, VIEW_SPEED_ON = 4;
    private static final int DIALOG_LIST = 1, DIALOG_CONFIRM = 2;

    private static native int nativeButtons(float[] out);
    private static native void nativeButtonTap(int which);
    private static native String[] nativeDialog();
    private static native void nativeDialogChoice(int serial, int choice);

    private final Activity activity;
    private final Handler handler = new Handler(Looper.getMainLooper());
    private final FrameLayout root;
    private final IconButton menu, speed;
    private final float[] state = new float[6];
    private boolean running;
    private AlertDialog dialog;
    private int dialogSerial;   // the serial of `dialog`, or of the last one answered

    GameOverlay(Activity activity, ViewGroup parent) {
        this.activity = activity;
        root = new FrameLayout(activity);
        menu = new IconButton(activity, MENU);
        speed = new IconButton(activity, SPEED);
        menu.setContentDescription("Menu");
        speed.setContentDescription("Fast forward");
        menu.setOnClickListener(v -> tap(MENU));
        speed.setOnClickListener(v -> tap(SPEED));
        root.addView(menu, new FrameLayout.LayoutParams(0, 0));
        root.addView(speed, new FrameLayout.LayoutParams(0, 0));
        parent.addView(root, new ViewGroup.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));
    }

    void start() {
        if (running) return;
        running = true;
        handler.post(poll);
    }

    void stop() {
        running = false;
        handler.removeCallbacks(poll);
    }

    void destroy() {
        stop();
        if (dialog != null) dialog.dismiss();
        dialog = null;
        hideBottom();
    }

    private static void tap(int which) {
        try { nativeButtonTap(which); } catch (Throwable notYet) { }
    }

    private final Runnable poll = new Runnable() {
        @Override public void run() {
            if (!running) return;
            int flags;
            String[] wanted;
            try {
                flags = nativeButtons(state);
                wanted = nativeDialog();
            } catch (Throwable notYet) {
                // The engine has not registered these yet (or never will).
                flags = 0;
                wanted = null;
            }
            layoutButtons(flags);
            showDialog(wanted);
            handler.postDelayed(this, POLL_MS);
        }
    };

    // ---- the side buttons ---------------------------------------------------

    private void layoutButtons(int flags) {
        int w = root.getWidth(), h = root.getHeight();
        if (w <= 0 || h <= 0) return;
        float density = activity.getResources().getDisplayMetrics().density;
        float left = state[0] * w;                    // the bar left of the picture
        float right = w - (state[0] + state[1]) * w;  // and right of it
        place(menu, (flags & VIEW_MENU) != 0, true, right, state[2], state[3], w, h, density);
        place(speed, (flags & VIEW_SPEED) != 0, false, left, state[4], state[5], w, h, density);
        speed.setOn((flags & VIEW_SPEED_ON) != 0);
    }

    // In the middle of its bar, as large as the engine's button (14% of the
    // short side, times its size setting) but inside the bar, so it never
    // covers the picture; 48 dp at least.
    private static void place(IconButton b, boolean shown, boolean rightSide, float bar,
                              float yShare, float size, int w, int h, float density) {
        b.setVisibility(shown ? View.VISIBLE : View.GONE);
        if (!shown) return;
        float margin = 8 * density;
        float d = Math.min(0.14f * Math.min(w, h) * size, bar - 2 * margin);
        d = Math.max(d, 48 * density);
        int px = Math.round(d);
        float cx = rightSide ? w - bar / 2 : bar / 2;
        if (bar < d) cx = rightSide ? w - d / 2 : d / 2;  // no bar: at the edge
        float cy = Math.max(d / 2, Math.min(h - d / 2, yShare * h));
        FrameLayout.LayoutParams lp = (FrameLayout.LayoutParams) b.getLayoutParams();
        if (lp.width != px || lp.height != px) {
            lp.width = px;
            lp.height = px;
            b.setLayoutParams(lp);
        }
        b.setX(cx - d / 2);
        b.setY(cy - d / 2);
    }

    // A Material filled tonal icon button: a round, quiet container with a
    // ripple, the icon drawn from Material's 24 dp "menu" and "fast_forward".
    private static final class IconButton extends View {
        private final int icon;
        private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Path path = new Path();
        private final GradientDrawable container = new GradientDrawable();
        private final int iconColor, iconOnColor, containerColor, containerOnColor;
        private boolean on;

        IconButton(Context context, int icon) {
            super(context);
            this.icon = icon;
            boolean dynamic = Build.VERSION.SDK_INT >= 31;
            containerColor = dynamic ? withAlpha(color(context, android.R.color.system_neutral2_800), 0.85f)
                                     : 0xD92B2930;
            iconColor = dynamic ? color(context, android.R.color.system_neutral2_100) : 0xFFE6E1E5;
            containerOnColor = dynamic ? color(context, android.R.color.system_accent1_200) : 0xFFD0BCFF;
            iconOnColor = dynamic ? color(context, android.R.color.system_accent1_800) : 0xFF381E72;
            container.setShape(GradientDrawable.OVAL);
            container.setColor(containerColor);
            GradientDrawable mask = new GradientDrawable();
            mask.setShape(GradientDrawable.OVAL);
            mask.setColor(Color.WHITE);
            setBackground(new RippleDrawable(ColorStateList.valueOf(0x33FFFFFF), container, mask));
            // Never take focus: the controller's keys belong to the game.
            setFocusable(false);
            setClickable(true);
            setSoundEffectsEnabled(false);
            paint.setStyle(Paint.Style.FILL);
        }

        private static int color(Context c, int id) { return c.getResources().getColor(id, null); }

        private static int withAlpha(int c, float a) {
            return (Math.round(a * 255) << 24) | (c & 0xFFFFFF);
        }

        void setOn(boolean value) {
            if (on == value) return;
            on = value;
            container.setColor(on ? containerOnColor : containerColor);
            invalidate();
        }

        @Override protected void onDraw(Canvas canvas) {
            super.onDraw(canvas);
            float s = Math.min(getWidth(), getHeight()) * 0.5f / 24f;  // icon: half the button
            float ox = (getWidth() - 24 * s) / 2, oy = (getHeight() - 24 * s) / 2;
            paint.setColor(on ? iconOnColor : iconColor);
            path.reset();
            if (icon == MENU) {
                for (int y : new int[] { 6, 11, 16 }) path.addRect(3, y, 21, y + 2, Path.Direction.CW);
            } else {
                path.moveTo(4, 18); path.lineTo(12.5f, 12); path.lineTo(4, 6); path.close();
                path.moveTo(13, 6); path.lineTo(13, 18); path.lineTo(21.5f, 12); path.close();
            }
            canvas.save();
            canvas.translate(ox, oy);
            canvas.scale(s, s);
            canvas.drawPath(path, paint);
            canvas.restore();
        }
    }

    // ---- the dialogs and the settings grid --------------------------------

    // wanted: {serial, kind, title, message, selected, items...} or null.
    private void showDialog(String[] wanted) {
        int serial = 0, kind = 0, selected = -1;
        String title = "", message = "";
        String[] items = new String[0];
        if (wanted != null && wanted.length >= 5) {
            serial = Integer.parseInt(wanted[0]);
            kind = Integer.parseInt(wanted[1]);
            title = wanted[2];
            message = wanted[3];
            selected = Integer.parseInt(wanted[4]);
            items = new String[wanted.length - 5];
            System.arraycopy(wanted, 5, items, 0, items.length);
        }
        // The grid: on the Thor's bottom screen while the menu is open, if
        // it fits there; otherwise a dialog on top, on the menu's home only.
        FrameLayout host = kind == DIALOG_LIST ? bottomHost(items.length) : null;
        if (host != null) showBottom(host, serial, title, message, items, selected);
        else if (kind != DIALOG_CONFIRM) hideBottom();  // kept under the quit question
        boolean topWanted = serial != 0 && !(kind == DIALOG_LIST && (host != null || selected >= 0));
        if (dialog != null && (serial != dialogSerial || !topWanted)) {
            dialog.dismiss();  // the engine moved on (no listener runs)
            dialog = null;
        }
        if (!topWanted || serial == dialogSerial) return;
        dialogSerial = serial;
        final int shown = serial;
        AlertDialog.Builder b = new AlertDialog.Builder(activity,
                android.R.style.Theme_DeviceDefault_Dialog_Alert).setTitle(title);
        if (kind == DIALOG_LIST) {
            b.setView(tileGrid(b.getContext(), items, null, 18, which -> {
                AlertDialog open = dialog;
                answer(shown, which);
                if (open != null) open.dismiss();
            }));
            b.setNegativeButton(message, (d, which) -> answer(shown, -1));
            b.setOnCancelListener(d -> answer(shown, -1));
        } else if (kind == DIALOG_CONFIRM && items.length >= 2) {
            b.setMessage(message);
            CheckBox tick = null;
            if (items.length >= 3) {
                tick = new CheckBox(b.getContext());
                tick.setText(items[2]);
                LinearLayout box = new LinearLayout(b.getContext());
                int pad = Math.round(TypedValue.applyDimension(TypedValue.COMPLEX_UNIT_DIP, 20,
                        activity.getResources().getDisplayMetrics()));
                box.setPadding(pad, pad / 2, pad, 0);
                box.addView(tick);
                b.setView(box);
            }
            final CheckBox ticked = tick;
            b.setNegativeButton(items[0], (d, which) -> answer(shown, 0));
            b.setPositiveButton(items[1], (d, which) ->
                    answer(shown, ticked != null && ticked.isChecked() ? 2 : 1));
            b.setOnCancelListener(d -> answer(shown, 0));
        } else {
            return;
        }
        dialog = b.create();
        dialog.setCanceledOnTouchOutside(true);
        dialog.show();
        if (kind == DIALOG_LIST && dialog.getWindow() != null) {
            // Most of the screen, as the engine's own grid was.
            android.util.DisplayMetrics m = activity.getResources().getDisplayMetrics();
            dialog.getWindow().setLayout(Math.round(m.widthPixels * 0.88f),
                    ViewGroup.LayoutParams.WRAP_CONTENT);
        }
    }

    private void answer(int serial, int choice) {
        dialog = null;
        choose(serial, choice);
    }

    private static void choose(int serial, int choice) {
        try { nativeDialogChoice(serial, choice); } catch (Throwable notYet) { }
    }

    // ---- the grid on the bottom screen ---------------------------------------

    private static final int TILE_DP = 84, MIN_TILE_W_DP = 100, COLUMNS = 4;
    private FrameLayout gridHost;   // the panel root the grid is in, or null
    private View gridView;
    private Button[] gridTiles;
    private String[] gridItems;
    private int gridSerial, gridSelected = -1, cursor = -1;

    // The bottom panel, if the grid fits there comfortably: four tiles a row
    // at least MIN_TILE_W_DP wide, the rows TILE_DP tall, with the title and
    // Resume. The Thor's 1240x1080 panel at 320 dpi is 620x540 dp: tiles of
    // about 134x84 dp, about 440 dp of height.
    private static FrameLayout bottomHost(int count) {
        FrameLayout host = ThorPanel.overlayHost();
        if (host == null || !host.isAttachedToWindow() || host.getWidth() <= 0) return null;
        float d = host.getResources().getDisplayMetrics().density;
        float w = host.getWidth() / d, h = host.getHeight() / d;
        int rows = (count + COLUMNS - 1) / COLUMNS;
        float tileW = (w - 2 * 24 - (COLUMNS - 1) * 12) / COLUMNS;
        float height = 2 * 24 + 48 + rows * TILE_DP + (rows - 1) * 12 + 64;
        return tileW >= MIN_TILE_W_DP && height <= h ? host : null;
    }

    private void showBottom(FrameLayout host, int serial, String title, String resume,
                            String[] items, int selected) {
        if (host != gridHost || !java.util.Arrays.equals(items, gridItems)) {
            hideBottom();
            gridHost = host;
            gridItems = items;
            gridView = bottomGrid(host.getContext(), title, resume, items);
            host.addView(gridView, new FrameLayout.LayoutParams(
                    ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));
        }
        gridSerial = serial;
        gridSelected = selected;
        if (selected >= 0) cursor = -1;  // a page is open: the controller is on it
        for (int i = 0; i < gridTiles.length; i++) {
            gridTiles[i].setActivated(i == selected);
            gridTiles[i].setSelected(i == cursor);
        }
    }

    private void hideBottom() {
        if (gridHost != null && gridView != null) gridHost.removeView(gridView);
        gridHost = null;
        gridView = null;
        gridTiles = null;
        gridItems = null;
        gridSelected = -1;
        cursor = -1;
    }

    private View bottomGrid(Context context, String title, String resume, String[] items) {
        float density = context.getResources().getDisplayMetrics().density;
        boolean dynamic = Build.VERSION.SDK_INT >= 31;
        int surface = dynamic ? context.getResources().getColor(android.R.color.system_neutral1_900, null)
                              : 0xFF1C1B1F;
        int onSurface = dynamic ? context.getResources().getColor(android.R.color.system_neutral1_100, null)
                                : 0xFFE6E1E5;
        int accent = dynamic ? context.getResources().getColor(android.R.color.system_accent1_200, null)
                             : 0xFFD0BCFF;
        int pad = Math.round(24 * density);
        LinearLayout column = new LinearLayout(context);
        column.setOrientation(LinearLayout.VERTICAL);
        column.setGravity(Gravity.CENTER_VERTICAL);
        column.setBackgroundColor(surface);
        column.setPadding(pad, pad, pad, pad);
        column.setClickable(true);  // the panel underneath takes no touches
        android.widget.TextView heading = new android.widget.TextView(context);
        heading.setText(title);
        heading.setTextColor(onSurface);
        heading.setTextSize(TypedValue.COMPLEX_UNIT_SP, 24);
        heading.setPadding(Math.round(6 * density), 0, 0, Math.round(12 * density));
        column.addView(heading);
        Button[] tiles = new Button[items.length];
        column.addView(tileGrid(context, items, tiles, 16, which -> {
            cursor = -1;
            choose(gridSerial, which);
        }));
        Button resumeButton = new Button(context);
        resumeButton.setText(resume);
        resumeButton.setAllCaps(false);
        resumeButton.setTextColor(accent);
        resumeButton.setTextSize(TypedValue.COMPLEX_UNIT_SP, 16);
        resumeButton.setStateListAnimator(null);
        GradientDrawable mask = new GradientDrawable();
        mask.setCornerRadius(20 * density);
        mask.setColor(Color.WHITE);
        resumeButton.setBackground(new RippleDrawable(ColorStateList.valueOf(0x33FFFFFF), null, mask));
        resumeButton.setOnClickListener(v -> choose(gridSerial, -1));
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.WRAP_CONTENT, Math.round(48 * density));
        lp.gravity = Gravity.END;
        lp.topMargin = Math.round(8 * density);
        column.addView(resumeButton, lp);
        gridTiles = tiles;
        return column;
    }

    // The controller on the bottom grid, while no page is open on top (the
    // panel's window takes no keys): the D-pad moves an outline, A picks,
    // B resumes. Called from GameActivity before the game sees the key.
    boolean onKey(android.view.KeyEvent e) {
        if (gridTiles == null || gridSelected >= 0) return false;
        int key = e.getKeyCode();
        boolean down = e.getAction() == android.view.KeyEvent.ACTION_DOWN;
        int move = 0;
        switch (key) {
            case android.view.KeyEvent.KEYCODE_DPAD_LEFT: move = -1; break;
            case android.view.KeyEvent.KEYCODE_DPAD_RIGHT: move = 1; break;
            case android.view.KeyEvent.KEYCODE_DPAD_UP: move = -COLUMNS; break;
            case android.view.KeyEvent.KEYCODE_DPAD_DOWN: move = COLUMNS; break;
            case android.view.KeyEvent.KEYCODE_BUTTON_A:
            case android.view.KeyEvent.KEYCODE_DPAD_CENTER:
            case android.view.KeyEvent.KEYCODE_ENTER:
            case android.view.KeyEvent.KEYCODE_NUMPAD_ENTER:
                if (down && e.getRepeatCount() == 0 && cursor >= 0) {
                    int pick = cursor;
                    cursor = -1;
                    choose(gridSerial, pick);
                } else if (down && cursor < 0) {
                    cursor = 0;
                }
                break;
            case android.view.KeyEvent.KEYCODE_BUTTON_B:
            case android.view.KeyEvent.KEYCODE_BACK:
            case android.view.KeyEvent.KEYCODE_ESCAPE:
                if (down && e.getRepeatCount() == 0) choose(gridSerial, -1);
                break;
            default:
                return false;
        }
        if (move != 0 && down) {
            int n = gridTiles.length;
            if (cursor < 0) cursor = 0;
            else if (cursor + move >= 0 && cursor + move < n) cursor += move;
        }
        for (int i = 0; i < gridTiles.length; i++) gridTiles[i].setSelected(i == cursor);
        return true;
    }

    // Pages as a grid of Material filled tonal buttons, four to a row, in the
    // engine's order: large rounded tiles with a ripple, an outline under the
    // controller (focused or selected), the accent colour for the page open
    // on top (activated). `out` receives the tiles, if not null.
    private static View tileGrid(Context context, String[] items, Button[] out, int textSp,
                                 java.util.function.IntConsumer onPick) {
        float density = context.getResources().getDisplayMetrics().density;
        boolean dynamic = Build.VERSION.SDK_INT >= 31;
        int fill = dynamic ? context.getResources().getColor(android.R.color.system_accent2_700, null)
                           : 0xFF4A4458;
        int text = dynamic ? context.getResources().getColor(android.R.color.system_accent2_100, null)
                           : 0xFFE8DEF8;
        int focus = dynamic ? context.getResources().getColor(android.R.color.system_accent1_200, null)
                            : 0xFFD0BCFF;
        int onFocus = dynamic ? context.getResources().getColor(android.R.color.system_accent1_800, null)
                              : 0xFF381E72;
        float radius = 20 * density;
        int stroke = Math.round(3 * density);
        int gap = Math.round(6 * density);
        GridLayout grid = new GridLayout(context);
        grid.setColumnCount(COLUMNS);
        for (int i = 0; i < items.length; i++) {
            final int index = i;
            Button tile = new Button(context);
            tile.setText(items[i]);
            tile.setAllCaps(false);
            tile.setTextColor(new ColorStateList(
                    new int[][] { { android.R.attr.state_activated }, {} },
                    new int[] { onFocus, text }));
            tile.setTextSize(TypedValue.COMPLEX_UNIT_SP, textSp);
            tile.setGravity(Gravity.CENTER);
            tile.setStateListAnimator(null);
            StateListDrawable states = new StateListDrawable();
            states.addState(new int[] { android.R.attr.state_activated, android.R.attr.state_selected },
                    rounded(radius, focus, stroke, text));
            states.addState(new int[] { android.R.attr.state_activated }, rounded(radius, focus, 0, 0));
            states.addState(new int[] { android.R.attr.state_focused }, rounded(radius, fill, stroke, focus));
            states.addState(new int[] { android.R.attr.state_selected }, rounded(radius, fill, stroke, focus));
            states.addState(new int[0], rounded(radius, fill, 0, 0));
            tile.setBackground(new RippleDrawable(ColorStateList.valueOf(0x33FFFFFF), states,
                    rounded(radius, Color.WHITE, 0, 0)));
            tile.setOnClickListener(v -> onPick.accept(index));
            GridLayout.LayoutParams lp = new GridLayout.LayoutParams(
                    GridLayout.spec(GridLayout.UNDEFINED),
                    GridLayout.spec(GridLayout.UNDEFINED, 1f));
            lp.width = 0;
            lp.height = Math.round(TILE_DP * density);
            lp.setMargins(gap, gap, gap, gap);
            grid.addView(tile, lp);
            if (out != null) out[i] = tile;
            else if (i == 0) tile.post(tile::requestFocus);
        }
        return grid;
    }

    private static GradientDrawable rounded(float radius, int color, int stroke, int strokeColor) {
        GradientDrawable g = new GradientDrawable();
        g.setCornerRadius(radius);
        g.setColor(color);
        if (stroke > 0) g.setStroke(stroke, strokeColor);
        return g;
    }
}
