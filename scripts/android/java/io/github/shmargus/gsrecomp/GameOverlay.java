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
    private static final int DIALOG_LIST = 1, DIALOG_CONFIRM = 2, DIALOG_SLOTS = 3;
    // The bottom screen's own page (ours, not the engine's): opened from the
    // grid's empty cell in its last row, only where the grid is on the panel.
    private static final int DIALOG_LOOK = 100;
    private static final String LOOK_TITLE = "Bottom screen";
    // A settings page on the bottom screen (BottomPage, bottom_pages.cpp).
    private static final int DIALOG_PAGE = 101;

    private static native int nativeButtons(float[] out);
    private static native void nativeButtonTap(int which);
    private static native String[] nativeDialog();
    private static native void nativeDialogChoice(int serial, int choice);
    private static native String nativePage();
    private static native void nativePageAction(String action);
    private static native void nativePagesReady(boolean ready);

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
        // files/top-pages: the settings pages stay on top (upstream's), to
        // compare the two; checked as the game comes to the front.
        pagesOnTop = new java.io.File(activity.getFilesDir(), "top-pages").exists();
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
                // The pages come below where the grid does.
                nativePagesReady(!pagesOnTop && bottomHost(gridCount, COLUMNS) != null);
                pageWanted = nativePage();
            } catch (Throwable notYet) {
                // The engine has not registered these yet (or never will).
                flags = 0;
                wanted = null;
                pageWanted = null;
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

    // In the middle of its bar, two thirds of the engine's button (14% of the
    // short side, times its size setting) and inside the bar, so it never
    // covers the picture; its touch target 48 dp at least. The engine draws
    // the same while placing (touch_controls.cpp view_circle).
    private static final float VIEW_SCALE = 2f / 3f;

    private static void place(IconButton b, boolean shown, boolean rightSide, float bar,
                              float yShare, float size, int w, int h, float density) {
        b.setVisibility(shown ? View.VISIBLE : View.GONE);
        if (!shown) return;
        float margin = 8 * density;
        float full = Math.max(Math.min(0.14f * Math.min(w, h) * size, bar - 2 * margin), 48 * density);
        float d = full * VIEW_SCALE;              // drawn
        float t = Math.max(d, 48 * density);      // touched
        int px = Math.round(t);
        float cx = rightSide ? w - bar / 2 : bar / 2;
        if (bar < t) cx = rightSide ? w - t / 2 : t / 2;  // no bar: at the edge
        float cy = Math.max(t / 2, Math.min(h - t / 2, yShare * h));
        FrameLayout.LayoutParams lp = (FrameLayout.LayoutParams) b.getLayoutParams();
        if (lp.width != px || lp.height != px) {
            lp.width = px;
            lp.height = px;
            b.setLayoutParams(lp);
        }
        b.setDrawn(Math.round(d));
        b.setX(cx - t / 2);
        b.setY(cy - t / 2);
    }

    // A Material filled tonal icon button: a round, quiet container with a
    // ripple, the icon drawn from Material's 24 dp "menu" and "fast_forward".
    private static final class IconButton extends View {
        private final int icon;
        private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Path path = new Path();
        private final GradientDrawable container = new GradientDrawable();
        private final int iconColor, iconOnColor, containerColor, containerOnColor;
        private RippleDrawable ripple;
        private boolean on;
        private int drawn;  // the circle's diameter; the view may be larger to touch

        IconButton(Context context, int icon) {
            super(context);
            this.icon = icon;
            containerColor = withAlpha(themed(context, android.R.color.system_neutral2_800, 0xFF2B2930), 0.85f);
            iconColor = themed(context, android.R.color.system_neutral2_100, 0xFFE6E1E5);
            containerOnColor = themed(context, android.R.color.system_accent1_200, 0xFFD0BCFF);
            iconOnColor = themed(context, android.R.color.system_accent1_800, 0xFF381E72);
            container.setShape(GradientDrawable.OVAL);
            container.setColor(containerColor);
            GradientDrawable mask = new GradientDrawable();
            mask.setShape(GradientDrawable.OVAL);
            mask.setColor(Color.WHITE);
            // Drawn by hand: the circle may be smaller than the view.
            ripple = new RippleDrawable(ColorStateList.valueOf(0x33FFFFFF), container, mask);
            ripple.setCallback(this);
            setWillNotDraw(false);
            // Never take focus: the controller's keys belong to the game.
            setFocusable(false);
            setClickable(true);
            setSoundEffectsEnabled(false);
            paint.setStyle(Paint.Style.FILL);
        }

        private static int withAlpha(int c, float a) {
            return (Math.round(a * 255) << 24) | (c & 0xFFFFFF);
        }

        void setDrawn(int diameter) {
            if (drawn == diameter) return;
            drawn = diameter;
            invalidate();
        }

        @Override protected boolean verifyDrawable(android.graphics.drawable.Drawable who) {
            return who == ripple || super.verifyDrawable(who);
        }

        @Override protected void drawableStateChanged() {
            super.drawableStateChanged();
            if (ripple.setState(getDrawableState())) invalidate();
        }

        @Override public void drawableHotspotChanged(float x, float y) {
            super.drawableHotspotChanged(x, y);
            ripple.setHotspot(x, y);
        }

        @Override public void jumpDrawablesToCurrentState() {
            super.jumpDrawablesToCurrentState();
            ripple.jumpToCurrentState();
        }

        void setOn(boolean value) {
            if (on == value) return;
            on = value;
            container.setColor(on ? containerOnColor : containerColor);
            invalidate();
        }

        @Override protected void onDraw(Canvas canvas) {
            super.onDraw(canvas);
            // The circle, centred, `drawn` across.
            int d = drawn > 0 ? Math.min(drawn, Math.min(getWidth(), getHeight()))
                              : Math.min(getWidth(), getHeight());
            int left = (getWidth() - d) / 2, top = (getHeight() - d) / 2;
            ripple.setBounds(left, top, left + d, top + d);
            ripple.draw(canvas);
            float s = d * 0.5f / 24f;  // icon: half the circle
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
        lastWanted = wanted;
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
        // The grid and the questions (quit, controller): on the Thor's bottom
        // screen, if they fit there; otherwise dialogs on top, the grid on
        // the menu's home only.
        // Save state's slots (DIALOG_SLOTS) are a list: three larger tiles a row.
        boolean list = kind == DIALOG_LIST || kind == DIALOG_SLOTS;
        int columns = kind == DIALOG_SLOTS ? SLOT_COLUMNS : COLUMNS;
        FrameLayout host = list ? bottomHost(items.length, columns)
                         : kind == DIALOG_CONFIRM && items.length >= 2 ? bottomHost(COLUMNS, COLUMNS) : null;
        lookTile = host != null && kind == DIALOG_LIST ? lookBlank(items) : -1;
        if (lookTile < 0) lookOpen = false;
        if (kind == DIALOG_LIST) gridCount = items.length;
        // A page open: the page instead of the grid, once the engine has
        // described it (a frame or two after the tap; the grid until then).
        boolean pageShown = host != null && kind == DIALOG_LIST && selected >= 0 && !lookOpen
                && (pageWanted != null || bottomKind == DIALOG_PAGE);
        if (pageShown && pageWanted != null) showPage(host, serial, pageWanted);
        else if (pageShown) { }  // between descriptions: as it is
        else if (host != null && lookOpen) showLook(host, serial);
        else if (host != null && list) showBottom(host, serial, kind, title, message, withLookTile(items), selected);
        else if (host != null) showQuestion(host, serial, title, message, items);
        else hideBottom();
        boolean topWanted = serial != 0 && host == null && !(list && selected >= 0);
        if (dialog != null && (serial != dialogSerial || !topWanted)) {
            dialog.dismiss();  // the engine moved on (no listener runs)
            dialog = null;
        }
        if (!topWanted || serial == dialogSerial) return;
        dialogSerial = serial;
        final int shown = serial;
        AlertDialog.Builder b = new AlertDialog.Builder(activity,
                android.R.style.Theme_DeviceDefault_Dialog_Alert).setTitle(title);
        if (list) {
            b.setView(tileGrid(b.getContext(), items, null, columns, kind == DIALOG_SLOTS ? 14 : 18,
                    tileDp(columns), which -> {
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
        if (list && dialog.getWindow() != null) {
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
    private static final int SLOT_TILE_DP = 112, SLOT_COLUMNS = 3;
    private static int tileDp(int columns) { return columns == SLOT_COLUMNS ? SLOT_TILE_DP : TILE_DP; }
    private int gridColumns = COLUMNS;
    private FrameLayout gridHost;   // the panel root the grid or question is in, or null
    private View gridView;
    private int bottomKind;         // DIALOG_LIST, DIALOG_CONFIRM, or 0 for none
    private String questionKey;     // what the question on show says
    private CheckBox questionTick;  // its "Don't ask again", or null
    private Button[] questionButtons;
    private int questionCursor = -1;  // controller: 0 the tick, 1 the first button, 2 the second
    private Button[] gridTiles;
    private String[] gridItems;
    private String gridTitle;       // its heading: a failed save state retitles the slots
    private int gridSerial, gridSelected = -1, cursor = -1;
    private String[] lastWanted;    // the engine's last ask, to redraw at once
    private int lookTile = -1;      // the grid's cell that opens the bottom screen's page
    private boolean lookOpen;       // that page is showing instead of the grid

    // The bottom panel, if the grid fits there comfortably: four tiles a row
    // at least MIN_TILE_W_DP wide, the rows TILE_DP tall, with the title and
    // Resume. The Thor's 1240x1080 panel at 320 dpi is 620x540 dp: tiles of
    // about 134x84 dp, about 440 dp of height. Other screens: whatever is
    // inside the host's padding (system bars), else the top-screen dialog.
    private static FrameLayout bottomHost(int count, int columns) {
        FrameLayout host = ThorPanel.overlayHost();
        if (host == null || !host.isAttachedToWindow() || host.getWidth() <= 0) return null;
        float d = host.getResources().getDisplayMetrics().density;
        float w = (host.getWidth() - host.getPaddingLeft() - host.getPaddingRight()) / d;
        float h = (host.getHeight() - host.getPaddingTop() - host.getPaddingBottom()) / d;
        int rows = (count + columns - 1) / columns;
        float tileW = (w - 2 * 24 - (columns - 1) * 12) / columns;
        float height = 2 * 24 + 48 + rows * tileDp(columns) + (rows - 1) * 12 + 64;
        return tileW >= MIN_TILE_W_DP && height <= h ? host : null;
    }

    private void showBottom(FrameLayout host, int serial, int kind, String title, String resume,
                            String[] items, int selected) {
        if (bottomKind != kind || host != gridHost || !java.util.Arrays.equals(items, gridItems)
                || !title.equals(gridTitle)) {
            hideBottom();
            bottomKind = kind;
            gridHost = host;
            gridItems = items;
            gridTitle = title;
            gridColumns = kind == DIALOG_SLOTS ? SLOT_COLUMNS : COLUMNS;
            gridView = bottomGrid(host.getContext(), title, resume, items, gridColumns);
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
        page = null;
        gridHost = null;
        gridView = null;
        gridTiles = null;
        gridItems = null;
        gridTitle = null;
        gridSelected = -1;
        cursor = -1;
        bottomKind = 0;
        questionKey = null;
        questionTick = null;
        questionButtons = null;
        questionCursor = -1;
    }

    // A question in the grid's style: title, message, an optional tick
    // (items[2]), and its two answers (items[0] no, items[1] yes) as tiles.
    private void showQuestion(FrameLayout host, int serial, String title, String message,
                              String[] items) {
        String key = title + "\n" + message + "\n" + String.join("\n", items);
        if (bottomKind != DIALOG_CONFIRM || host != gridHost || !key.equals(questionKey)) {
            hideBottom();
            bottomKind = DIALOG_CONFIRM;
            gridHost = host;
            questionKey = key;
            gridView = questionView(host.getContext(), title, message, items);
            host.addView(gridView, new FrameLayout.LayoutParams(
                    ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));
        }
        gridSerial = serial;
        if (questionTick != null) questionTick.setSelected(questionCursor == 0);
        for (int i = 0; i < questionButtons.length; i++)
            questionButtons[i].setSelected(questionCursor == i + 1);
    }

    private void answerQuestion(int button) {
        questionCursor = -1;
        choose(gridSerial, button == 0 ? 0 : questionTick != null && questionTick.isChecked() ? 2 : 1);
    }

    // A Material 3 system colour (Android 12+), or its baseline value before.
    private static int themed(Context context, int id, int fallback) {
        return Build.VERSION.SDK_INT >= 31 ? context.getResources().getColor(id, null) : fallback;
    }

    // The bottom screen's surface: a padded column on the panel, with a title.
    private static LinearLayout headedColumn(Context context, String title) {
        float density = context.getResources().getDisplayMetrics().density;
        int pad = Math.round(24 * density);
        LinearLayout column = new LinearLayout(context);
        column.setOrientation(LinearLayout.VERTICAL);
        column.setGravity(Gravity.CENTER_VERTICAL);
        column.setBackgroundColor(themed(context, android.R.color.system_neutral1_900, 0xFF1C1B1F));
        column.setPadding(pad, pad, pad, pad);
        column.setClickable(true);  // the panel underneath takes no touches
        android.widget.TextView heading = new android.widget.TextView(context);
        heading.setText(title);
        heading.setTextColor(themed(context, android.R.color.system_neutral1_100, 0xFFE6E1E5));
        heading.setTextSize(TypedValue.COMPLEX_UNIT_SP, 24);
        heading.setPadding(Math.round(6 * density), 0, 0, Math.round(12 * density));
        column.addView(heading);
        return column;
    }

    private View questionView(Context context, String title, String message, String[] items) {
        float density = context.getResources().getDisplayMetrics().density;
        int onSurface = themed(context, android.R.color.system_neutral1_100, 0xFFE6E1E5);
        int variant = themed(context, android.R.color.system_neutral2_200, 0xFFCAC4D0);
        int accent = themed(context, android.R.color.system_accent1_200, 0xFFD0BCFF);
        LinearLayout column = headedColumn(context, title);
        android.widget.TextView body = new android.widget.TextView(context);
        body.setText(message);
        body.setTextColor(variant);
        body.setTextSize(TypedValue.COMPLEX_UNIT_SP, 18);
        body.setPadding(Math.round(6 * density), 0, Math.round(6 * density), Math.round(16 * density));
        column.addView(body);
        if (items.length >= 3) {
            CheckBox tick = new CheckBox(context);
            tick.setText(items[2]);
            tick.setTextColor(onSurface);
            tick.setTextSize(TypedValue.COMPLEX_UNIT_SP, 16);
            tick.setButtonTintList(ColorStateList.valueOf(accent));
            tick.setMinHeight(Math.round(48 * density));
            tick.setPadding(Math.round(8 * density), 0, Math.round(12 * density), 0);
            StateListDrawable outline = new StateListDrawable();
            outline.addState(new int[] { android.R.attr.state_selected },
                    rounded(12 * density, 0, Math.round(3 * density), accent));
            outline.addState(new int[0], rounded(12 * density, 0, 0, 0));
            tick.setBackground(outline);
            LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(
                    ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT);
            lp.bottomMargin = Math.round(12 * density);
            column.addView(tick, lp);
            questionTick = tick;
        }
        Button[] buttons = new Button[2];
        column.addView(tileGrid(context, new String[] { items[0], items[1] }, buttons, 2, 16, TILE_DP,
                this::answerQuestion));
        questionButtons = buttons;
        return column;
    }

    private View bottomGrid(Context context, String title, String resume, String[] items, int columns) {
        float density = context.getResources().getDisplayMetrics().density;
        int accent = themed(context, android.R.color.system_accent1_200, 0xFFD0BCFF);
        LinearLayout column = headedColumn(context, title);
        Button[] tiles = new Button[items.length];
        column.addView(tileGrid(context, items, tiles, columns, columns == COLUMNS ? 16 : 14,
                tileDp(columns), this::pickTile));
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
        if (bottomKind == DIALOG_PAGE && page != null) return page.onKey(e);
        if (bottomKind == DIALOG_CONFIRM && questionButtons != null) return onQuestionKey(e);
        if (gridTiles == null || gridSelected >= 0) return false;
        int key = e.getKeyCode();
        boolean down = e.getAction() == android.view.KeyEvent.ACTION_DOWN;
        int move = 0;
        switch (key) {
            case android.view.KeyEvent.KEYCODE_DPAD_LEFT: move = -1; break;
            case android.view.KeyEvent.KEYCODE_DPAD_RIGHT: move = 1; break;
            case android.view.KeyEvent.KEYCODE_DPAD_UP: move = -gridColumns; break;
            case android.view.KeyEvent.KEYCODE_DPAD_DOWN: move = gridColumns; break;
            case android.view.KeyEvent.KEYCODE_BUTTON_A:
            case android.view.KeyEvent.KEYCODE_DPAD_CENTER:
            case android.view.KeyEvent.KEYCODE_ENTER:
            case android.view.KeyEvent.KEYCODE_NUMPAD_ENTER:
                if (down && e.getRepeatCount() == 0 && cursor >= 0) {
                    if (bottomKind == DIALOG_LOOK) { lookPick(cursor); return true; }
                    pickTile(cursor);
                    return true;
                } else if (down && cursor < 0) {
                    cursor = 0;
                }
                break;
            case android.view.KeyEvent.KEYCODE_BUTTON_B:
            case android.view.KeyEvent.KEYCODE_BACK:
            case android.view.KeyEvent.KEYCODE_ESCAPE:
                if (down && e.getRepeatCount() == 0) {
                    if (bottomKind == DIALOG_LOOK) closeLook();
                    else choose(gridSerial, -1);
                    return true;
                }
                break;
            default:
                return false;
        }
        if (move != 0 && down) {
            int n = gridTiles.length;
            if (cursor < 0) cursor = 0;
            else {
                int next = cursor + move;  // past blank cells
                while (next >= 0 && next < n && gridTiles[next].getVisibility() != View.VISIBLE)
                    next += move;
                if (next >= 0 && next < n) cursor = next;
            }
        }
        for (int i = 0; i < gridTiles.length; i++) gridTiles[i].setSelected(i == cursor);
        return true;
    }

    // The question: D-pad between the tick (above) and the two answers, A
    // picks or ticks, B answers no. The first press lands on the first
    // answer (no), as the engine's own question put its focus there.
    private boolean onQuestionKey(android.view.KeyEvent e) {
        int key = e.getKeyCode();
        boolean down = e.getAction() == android.view.KeyEvent.ACTION_DOWN;
        boolean first = down && questionCursor < 0;
        switch (key) {
            case android.view.KeyEvent.KEYCODE_DPAD_LEFT:
                if (down) questionCursor = first || questionCursor == 2 ? 1 : questionCursor;
                break;
            case android.view.KeyEvent.KEYCODE_DPAD_RIGHT:
                if (down) questionCursor = first ? 1 : questionCursor == 1 ? 2 : questionCursor;
                break;
            case android.view.KeyEvent.KEYCODE_DPAD_UP:
                if (down) questionCursor = first ? 1 : questionTick != null ? 0 : questionCursor;
                break;
            case android.view.KeyEvent.KEYCODE_DPAD_DOWN:
                if (down) questionCursor = first || questionCursor == 0 ? 1 : questionCursor;
                break;
            case android.view.KeyEvent.KEYCODE_BUTTON_A:
            case android.view.KeyEvent.KEYCODE_DPAD_CENTER:
            case android.view.KeyEvent.KEYCODE_ENTER:
            case android.view.KeyEvent.KEYCODE_NUMPAD_ENTER:
                if (!down || e.getRepeatCount() != 0) break;
                if (questionCursor < 0) questionCursor = 1;
                else if (questionCursor == 0) questionTick.toggle();
                else { answerQuestion(questionCursor - 1); return true; }
                break;
            case android.view.KeyEvent.KEYCODE_BUTTON_B:
            case android.view.KeyEvent.KEYCODE_BACK:
            case android.view.KeyEvent.KEYCODE_ESCAPE:
                if (down && e.getRepeatCount() == 0) { answerQuestion(0); return true; }
                break;
            default:
                return false;
        }
        if (questionTick != null) questionTick.setSelected(questionCursor == 0);
        for (int i = 0; i < questionButtons.length; i++)
            questionButtons[i].setSelected(questionCursor == i + 1);
        return true;
    }

    // A grid tile picked by touch or controller: the engine's, or our page's.
    private void pickTile(int which) {
        cursor = -1;
        if (which == lookTile) {
            lookOpen = true;
            showDialog(lastWanted);
            return;
        }
        choose(gridSerial, which);
    }

    // ---- a settings page on the bottom screen --------------------------------
    // The engine records the page it would draw on top (bottom_pages.cpp) and
    // describes it; BottomPage draws it and sends taps back to its widgets.

    private String pageWanted;      // the engine's description, or null
    private boolean pagesOnTop;     // files/top-pages
    private int gridCount = 4 * COLUMNS;  // the grid's tiles, for bottomHost
    private BottomPage page;

    private void showPage(FrameLayout host, int serial, String description) {
        if (bottomKind != DIALOG_PAGE || host != gridHost || page == null) {
            hideBottom();
            bottomKind = DIALOG_PAGE;
            gridHost = host;
            page = new BottomPage(host.getContext(), new BottomPage.Host() {
                @Override public void act(String action) {
                    try { nativePageAction(action); } catch (Throwable notYet) { }
                }
                @Override public void resume() { choose(gridSerial, -1); }
            });
            gridView = page.view();
            host.addView(gridView, new FrameLayout.LayoutParams(
                    ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));
        }
        gridSerial = serial;
        gridSelected = -1;
        page.update(description);
    }

    // ---- the bottom screen's page: brightness, black when idle ------------
    // (ThorPanel keeps the setting and draws it.)

    // The engine's last row is Save state | Load state | blank | Quit Game,
    // and a blank always ends the row above it: that cell is ours.
    private static int lookBlank(String[] items) {
        int n = items.length, cell = n - COLUMNS - 1;
        return n > COLUMNS && n % COLUMNS == 0 && items[cell].isEmpty() ? cell : -1;
    }

    private String[] withLookTile(String[] items) {
        if (lookTile < 0) return items;
        String[] out = items.clone();
        out[lookTile] = LOOK_TITLE;
        return out;
    }

    private void showLook(FrameLayout host, int serial) {
        if (bottomKind != DIALOG_LOOK || host != gridHost) {
            hideBottom();
            bottomKind = DIALOG_LOOK;
            gridHost = host;
            gridColumns = COLUMNS;
            gridView = lookView(host.getContext());
            host.addView(gridView, new FrameLayout.LayoutParams(
                    ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));
        }
        gridSerial = serial;
        gridSelected = -1;
        markLook();
    }

    private void closeLook() {
        lookOpen = false;
        showDialog(lastWanted);
    }

    // Tiles 0-3 brightness, 4-7 idle minutes; the current two lit.
    private void lookPick(int which) {
        int b = ThorPanel.brightness(), idle = ThorPanel.idleMinutes();
        if (which < ThorPanel.BRIGHTNESS.length) b = ThorPanel.BRIGHTNESS[which];
        else idle = ThorPanel.IDLE_MINUTES[which - ThorPanel.BRIGHTNESS.length];
        ThorPanel.setLook(activity, b, idle);
        markLook();
    }

    private void markLook() {
        if (gridTiles == null) return;
        int n = ThorPanel.BRIGHTNESS.length;
        for (int i = 0; i < gridTiles.length; i++) {
            gridTiles[i].setActivated(i < n ? ThorPanel.BRIGHTNESS[i] == ThorPanel.brightness()
                    : ThorPanel.IDLE_MINUTES[i - n] == ThorPanel.idleMinutes());
            gridTiles[i].setSelected(i == cursor);
        }
    }

    private View lookView(Context context) {
        float density = context.getResources().getDisplayMetrics().density;
        int variant = themed(context, android.R.color.system_neutral2_200, 0xFFCAC4D0);
        int accent = themed(context, android.R.color.system_accent1_200, 0xFFD0BCFF);
        LinearLayout column = headedColumn(context, LOOK_TITLE);
        String[] bright = new String[ThorPanel.BRIGHTNESS.length];
        for (int i = 0; i < bright.length; i++) bright[i] = ThorPanel.BRIGHTNESS[i] + " %";
        String[] idle = new String[ThorPanel.IDLE_MINUTES.length];
        for (int i = 0; i < idle.length; i++)
            idle[i] = ThorPanel.IDLE_MINUTES[i] == 0 ? "Never" : ThorPanel.IDLE_MINUTES[i] + " min";
        Button[] tiles = new Button[bright.length + idle.length];
        Button[] row = new Button[bright.length];
        String[] labels = { "Brightness", "Black when idle" };
        for (int part = 0; part < 2; part++) {
            android.widget.TextView label = new android.widget.TextView(context);
            label.setText(labels[part]);
            label.setTextColor(variant);
            label.setTextSize(TypedValue.COMPLEX_UNIT_SP, 16);
            label.setPadding(Math.round(6 * density), Math.round((part == 0 ? 0 : 8) * density), 0, 0);
            column.addView(label);
            final int first = part == 0 ? 0 : bright.length;
            column.addView(tileGrid(context, part == 0 ? bright : idle, row, COLUMNS, 16, TILE_DP,
                    which -> { cursor = -1; lookPick(first + which); }));
            System.arraycopy(row, 0, tiles, first, row.length);
        }
        Button back = new Button(context);
        back.setText("Back");
        back.setAllCaps(false);
        back.setTextColor(accent);
        back.setTextSize(TypedValue.COMPLEX_UNIT_SP, 16);
        back.setStateListAnimator(null);
        back.setBackground(new RippleDrawable(ColorStateList.valueOf(0x33FFFFFF), null,
                rounded(20 * density, Color.WHITE, 0, 0)));
        back.setOnClickListener(v -> closeLook());
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.WRAP_CONTENT, Math.round(48 * density));
        lp.gravity = Gravity.END;
        lp.topMargin = Math.round(8 * density);
        column.addView(back, lp);
        gridTiles = tiles;
        return column;
    }

    // Pages as a grid of Material filled tonal buttons, four to a row, in the
    // engine's order: large rounded tiles with a ripple, an outline under the
    // controller (focused or selected), the accent colour for the page open
    // on top (activated). `out` receives the tiles, if not null.
    private static View tileGrid(Context context, String[] items, Button[] out, int columns,
                                 int textSp, int tileDp, java.util.function.IntConsumer onPick) {
        float density = context.getResources().getDisplayMetrics().density;
        int fill = themed(context, android.R.color.system_accent2_700, 0xFF4A4458);
        int text = themed(context, android.R.color.system_accent2_100, 0xFFE8DEF8);
        int focus = themed(context, android.R.color.system_accent1_200, 0xFFD0BCFF);
        int onFocus = themed(context, android.R.color.system_accent1_800, 0xFF381E72);
        float radius = 20 * density;
        int stroke = Math.round(3 * density);
        int gap = Math.round(6 * density);
        GridLayout grid = new GridLayout(context);
        grid.setColumnCount(columns);
        for (int i = 0; i < items.length; i++) {
            final int index = i;
            Button tile = new Button(context);
            int firstBreak = items[i].indexOf('\n');
            if (firstBreak > 0) {
                // A tile with detail lines (a slot): its name bold, the rest
                // as small as it takes to fit.
                android.text.SpannableString label = new android.text.SpannableString(items[i]);
                label.setSpan(new android.text.style.StyleSpan(android.graphics.Typeface.BOLD), 0,
                        firstBreak, android.text.Spanned.SPAN_EXCLUSIVE_EXCLUSIVE);
                tile.setText(label);
                tile.setAutoSizeTextTypeUniformWithConfiguration(9, textSp, 1, TypedValue.COMPLEX_UNIT_SP);
            } else {
                tile.setText(items[i]);
            }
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
            if (firstBreak > 0) {
                tile.setPadding(Math.round(8 * density), Math.round(4 * density),
                        Math.round(8 * density), Math.round(4 * density));
            }
            tile.setOnClickListener(v -> onPick.accept(index));
            GridLayout.LayoutParams lp = new GridLayout.LayoutParams(
                    GridLayout.spec(GridLayout.UNDEFINED, GridLayout.TOP),  // not baselines
                    GridLayout.spec(GridLayout.UNDEFINED, 1f));
            lp.width = 0;
            lp.height = Math.round(tileDp * density);
            lp.setMargins(gap, gap, gap, gap);
            if (items[i].isEmpty()) {
                // A blank cell (engine's kPageBlank): keeps its place, takes nothing.
                tile.setVisibility(View.INVISIBLE);
                tile.setClickable(false);
                tile.setFocusable(false);
            }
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
