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

    // ---- the dialogs --------------------------------------------------------

    // wanted: {serial, kind, title, message, items...} or null for none.
    private void showDialog(String[] wanted) {
        int serial = wanted == null || wanted.length < 4 ? 0 : Integer.parseInt(wanted[0]);
        if (dialog != null && serial != dialogSerial) {
            dialog.dismiss();  // the engine moved on (no listener runs)
            dialog = null;
        }
        if (wanted == null || serial == 0 || serial == dialogSerial) return;
        dialogSerial = serial;
        int kind = Integer.parseInt(wanted[1]);
        String title = wanted[2], message = wanted[3];
        String[] items = new String[wanted.length - 4];
        System.arraycopy(wanted, 4, items, 0, items.length);
        AlertDialog.Builder b = new AlertDialog.Builder(activity,
                android.R.style.Theme_DeviceDefault_Dialog_Alert).setTitle(title);
        if (kind == DIALOG_LIST) {
            b.setView(tileGrid(b.getContext(), items, serial));
            b.setNegativeButton(message, (d, which) -> answer(serial, -1));
            b.setOnCancelListener(d -> answer(serial, -1));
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
            b.setNegativeButton(items[0], (d, which) -> answer(serial, 0));
            b.setPositiveButton(items[1], (d, which) ->
                    answer(serial, ticked != null && ticked.isChecked() ? 2 : 1));
            b.setOnCancelListener(d -> answer(serial, 0));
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

    // The menu's home: its pages as a grid of Material filled tonal buttons,
    // four to a row, in the engine's order. Each is a large rounded tile
    // with a ripple, and an outline while it has the controller's focus.
    private View tileGrid(Context context, String[] items, int serial) {
        float density = context.getResources().getDisplayMetrics().density;
        boolean dynamic = Build.VERSION.SDK_INT >= 31;
        int fill = dynamic ? context.getResources().getColor(android.R.color.system_accent2_700, null)
                           : 0xFF4A4458;
        int text = dynamic ? context.getResources().getColor(android.R.color.system_accent2_100, null)
                           : 0xFFE8DEF8;
        int focus = dynamic ? context.getResources().getColor(android.R.color.system_accent1_200, null)
                            : 0xFFD0BCFF;
        float radius = 20 * density;
        int gap = Math.round(6 * density);
        GridLayout grid = new GridLayout(context);
        grid.setColumnCount(4);
        grid.setPadding(Math.round(18 * density), Math.round(8 * density),
                        Math.round(18 * density), 0);
        for (int i = 0; i < items.length; i++) {
            final int index = i;
            Button tile = new Button(context);
            tile.setText(items[i]);
            tile.setAllCaps(false);
            tile.setTextColor(text);
            tile.setTextSize(TypedValue.COMPLEX_UNIT_SP, 18);
            tile.setGravity(Gravity.CENTER);
            tile.setStateListAnimator(null);
            GradientDrawable plain = new GradientDrawable();
            plain.setCornerRadius(radius);
            plain.setColor(fill);
            GradientDrawable focused = new GradientDrawable();
            focused.setCornerRadius(radius);
            focused.setColor(fill);
            focused.setStroke(Math.round(3 * density), focus);
            StateListDrawable states = new StateListDrawable();
            states.addState(new int[] { android.R.attr.state_focused }, focused);
            states.addState(new int[0], plain);
            GradientDrawable mask = new GradientDrawable();
            mask.setCornerRadius(radius);
            mask.setColor(Color.WHITE);
            tile.setBackground(new RippleDrawable(ColorStateList.valueOf(0x33FFFFFF), states, mask));
            tile.setOnClickListener(v -> {
                AlertDialog shown = dialog;
                answer(serial, index);
                if (shown != null) shown.dismiss();
            });
            GridLayout.LayoutParams lp = new GridLayout.LayoutParams(
                    GridLayout.spec(GridLayout.UNDEFINED),
                    GridLayout.spec(GridLayout.UNDEFINED, 1f));
            lp.width = 0;
            lp.height = Math.round(84 * density);
            lp.setMargins(gap, gap, gap, gap);
            grid.addView(tile, lp);
            if (i == 0) tile.post(tile::requestFocus);
        }
        return grid;
    }

    private void answer(int serial, int choice) {
        dialog = null;
        try { nativeDialogChoice(serial, choice); } catch (Throwable notYet) { }
    }
}
