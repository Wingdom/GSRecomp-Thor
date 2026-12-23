package io.github.shmargus.gsrecomp;

import android.content.Context;
import android.content.res.ColorStateList;
import android.graphics.Color;
import android.graphics.Rect;
import android.graphics.Typeface;
import android.graphics.drawable.Drawable;
import android.graphics.drawable.GradientDrawable;
import android.graphics.drawable.RippleDrawable;
import android.graphics.drawable.StateListDrawable;
import android.os.Build;
import android.text.TextUtils;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.KeyEvent;
import android.view.View;
import android.view.ViewGroup;
import android.widget.Button;
import android.widget.FrameLayout;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.SeekBar;
import android.widget.Switch;
import android.widget.TextView;

import java.util.ArrayList;
import java.util.HashMap;
import java.util.List;
import java.util.Locale;
import java.util.Map;

/**
 * A settings page on the bottom screen: upstream's ImGui page, as the engine
 * described it (bottom_pages.cpp), drawn in the settings grid's Material
 * style. Every tap goes back to the engine as an action on that page's own
 * widget, so the page's code saves the setting as it always did.
 *
 * Rows are 56 dp at least: a label (18 sp) with its help underneath (14 sp),
 * the controls on the right. A switch for a check box; a row of tiles for a
 * short choice, else the value on a tile that opens a list; a slider with
 * − and + and its value; tiles for buttons and bind boxes, ✕ to clear.
 * The page scrolls with its scroll bar always shown.
 *
 * The controller: up/down between rows, left/right between a row's controls
 * (or stepping its one slider, switch or tile choice), A presses, B goes back
 * to the grid, L/R switch tabs. While a bind box waits for a press, keys go
 * to the game, which takes the next one as the binding.
 */
final class BottomPage {
    interface Host {
        void act(String action);
        void resume();
    }

    // ---- the description (bottom_pages.cpp's describe()) ------------------

    static final class Option {
        String key = "", label = "";
        boolean selected;
    }

    static final class Control {
        char kind = 'b';
        String key = "", text = "";
        boolean enabled = true;
        int col = -1;
        String[] extra = new String[0];
        final List<Option> options = new ArrayList<>();

        String extra(int i) { return i < extra.length ? extra[i] : ""; }

        double num(int i, double fallback) {
            try { return Double.parseDouble(extra(i)); } catch (NumberFormatException e) { return fallback; }
        }

        boolean flag(int i) { return "1".equals(extra(i)); }

        String current() {
            for (Option o : options) if (o.selected) return o.label;
            return text;
        }
    }

    static final class Row {
        String type = "T", label = "", caption = "";
        int window;
        final List<Control> controls = new ArrayList<>();
        final List<String[]> headers = new ArrayList<>();
        String[] tabs;
        int tabSelected;
    }

    static final class Page {
        int serial = -1, id = -1;
        String title = "", modal = "";
        boolean armed;
        final List<Row> rows = new ArrayList<>();
    }

    static Page parse(String s) {
        Page page = new Page();
        Row row = null;
        Control control = null;
        for (String record : s.split("\u001e")) {
            if (record.isEmpty()) continue;
            String[] f = record.split("\u001f", -1);
            switch (f[0]) {
                case "P":
                    page.serial = parseInt(f, 1);
                    page.id = parseInt(f, 2);
                    page.title = at(f, 3);
                    page.armed = "1".equals(at(f, 4));
                    break;
                case "M":
                    page.modal = at(f, 1);
                    break;
                case "TABS": {
                    row = new Row();
                    row.type = "TABS";
                    row.tabSelected = parseInt(f, 1);
                    row.tabs = new String[Math.max(0, f.length - 2)];
                    System.arraycopy(f, 2, row.tabs, 0, row.tabs.length);
                    page.rows.add(row);
                    break;
                }
                case "H":
                case "T":
                    row = new Row();
                    row.type = f[0];
                    row.label = at(f, 1);
                    row.window = parseInt(f, 2);
                    page.rows.add(row);
                    break;
                case "HDR":
                    row = new Row();
                    row.type = "HDR";
                    row.window = parseInt(f, 1);
                    for (int i = 2; i + 1 < f.length; i += 2) row.headers.add(new String[] { f[i], f[i + 1] });
                    page.rows.add(row);
                    break;
                case "R":
                    row = new Row();
                    row.type = "R";
                    row.window = parseInt(f, 1);
                    row.label = at(f, 2);
                    row.caption = at(f, 3);
                    page.rows.add(row);
                    break;
                case "K":
                    if (row == null) break;
                    control = new Control();
                    control.kind = at(f, 1).isEmpty() ? 'b' : at(f, 1).charAt(0);
                    control.key = at(f, 2);
                    control.enabled = !"0".equals(at(f, 3));
                    control.text = at(f, 4);
                    control.col = parseInt(f, 5);
                    control.extra = new String[Math.max(0, f.length - 6)];
                    System.arraycopy(f, 6, control.extra, 0, control.extra.length);
                    row.controls.add(control);
                    break;
                case "O":
                    if (control == null) break;
                    Option o = new Option();
                    o.key = at(f, 1);
                    o.label = at(f, 2);
                    o.selected = "1".equals(at(f, 3));
                    control.options.add(o);
                    break;
                default:
                    break;
            }
        }
        return page;
    }

    private static String at(String[] f, int i) { return i < f.length ? f[i] : ""; }

    private static int parseInt(String[] f, int i) {
        try { return Integer.parseInt(at(f, i)); } catch (NumberFormatException e) { return -1; }
    }

    // What decides the views; values are refreshed in place.
    private static String structure(Page page) {
        StringBuilder b = new StringBuilder();
        b.append(page.id).append('|').append(page.modal).append('\n');
        for (Row r : page.rows) {
            b.append(r.type).append('|').append(r.window).append('|');
            if (!"R".equals(r.type)) b.append(r.label);
            if (r.tabs != null) b.append(String.join(",", r.tabs));
            for (String[] h : r.headers) b.append(h[0]).append(':').append(h[1]).append(',');
            for (Control c : r.controls) {
                b.append(c.kind).append(c.key).append(';');
                if (c.kind == 'b' && isSmall(c.text)) b.append(c.text);
                for (Option o : c.options) b.append(o.key).append('=').append(o.label).append(',');
            }
            b.append('\n');
        }
        return b.toString();
    }

    // ---- views ---------------------------------------------------------------

    private static final int ROW_DP = 56, TILE_DP = 48;

    private final Context context;
    private final Host host;
    private final float density;
    private final int surface, onSurface, variant, accent, onAccent, fill, onFill, outline;

    private final FrameLayout root;
    private final TextView title;
    private final LinearLayout tabsBar;
    private final ScrollView scroll;
    private final LinearLayout list;
    private final FrameLayout layer;   // the choice list and the question, over the page

    private Page page;
    private String shape;
    private final Map<String, Binder> binders = new HashMap<>();
    private final List<TextView> captions = new ArrayList<>();
    private final List<Target> targets = new ArrayList<>();
    private int cursor = -1;           // index in targets, -1 none
    private String cursorKey;          // kept across rebuilds
    private int swallow;               // a key that pressed something: its up is ours
    private Chooser chooser;           // the open choice list, or null
    private String waitingRaw;         // a game's list asked open, not yet listed

    BottomPage(Context context, Host host) {
        this.context = context;
        this.host = host;
        density = context.getResources().getDisplayMetrics().density;
        surface = themed(android.R.color.system_neutral1_900, 0xFF1C1B1F);
        onSurface = themed(android.R.color.system_neutral1_100, 0xFFE6E1E5);
        variant = themed(android.R.color.system_neutral2_200, 0xFFCAC4D0);
        accent = themed(android.R.color.system_accent1_200, 0xFFD0BCFF);
        onAccent = themed(android.R.color.system_accent1_800, 0xFF381E72);
        fill = themed(android.R.color.system_accent2_700, 0xFF4A4458);
        onFill = themed(android.R.color.system_accent2_100, 0xFFE8DEF8);
        outline = themed(android.R.color.system_neutral2_600, 0xFF79747E);

        root = new FrameLayout(context);
        root.setBackgroundColor(surface);
        root.setClickable(true);  // the panel underneath takes no touches
        LinearLayout column = new LinearLayout(context);
        column.setOrientation(LinearLayout.VERTICAL);
        int pad = dp(16);
        column.setPadding(pad, dp(8), dp(4), pad);
        root.addView(column, new FrameLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));

        // The bar: Back, the page's name, Resume.
        LinearLayout bar = new LinearLayout(context);
        bar.setOrientation(LinearLayout.HORIZONTAL);
        bar.setGravity(Gravity.CENTER_VERTICAL);
        bar.setPadding(0, 0, dp(12), 0);
        Button back = textButton("‹ Back");
        back.setOnClickListener(v -> host.act("back"));
        bar.addView(back, new LinearLayout.LayoutParams(ViewGroup.LayoutParams.WRAP_CONTENT, dp(48)));
        title = new TextView(context);
        title.setTextColor(onSurface);
        title.setTextSize(TypedValue.COMPLEX_UNIT_SP, 24);
        title.setSingleLine(true);
        title.setEllipsize(TextUtils.TruncateAt.END);
        title.setPadding(dp(8), 0, dp(8), 0);
        bar.addView(title, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f));
        Button resume = textButton("Resume");
        resume.setOnClickListener(v -> host.resume());
        bar.addView(resume, new LinearLayout.LayoutParams(ViewGroup.LayoutParams.WRAP_CONTENT, dp(48)));
        column.addView(bar, new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, dp(ROW_DP)));

        tabsBar = new LinearLayout(context);
        tabsBar.setOrientation(LinearLayout.HORIZONTAL);
        tabsBar.setPadding(0, 0, dp(12), dp(4));
        tabsBar.setVisibility(View.GONE);
        column.addView(tabsBar, new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, dp(TILE_DP + 4)));

        scroll = new ScrollView(context);
        scroll.setFillViewport(true);
        // The bar stays: a player sees that the page goes on.
        scroll.setVerticalScrollBarEnabled(true);
        scroll.setScrollbarFadingEnabled(false);
        scroll.setScrollBarStyle(View.SCROLLBARS_OUTSIDE_INSET);
        scroll.setScrollBarSize(dp(6));
        if (Build.VERSION.SDK_INT >= 29) {
            scroll.setVerticalScrollbarThumbDrawable(rounded(dp(3), accent, 0, 0));
            scroll.setVerticalScrollbarTrackDrawable(rounded(dp(3), withAlpha(outline, 0.35f), 0, 0));
        }
        scroll.setOverScrollMode(View.OVER_SCROLL_NEVER);
        list = new LinearLayout(context);
        list.setOrientation(LinearLayout.VERTICAL);
        list.setPadding(0, 0, dp(12), dp(8));
        scroll.addView(list, new ScrollView.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));
        column.addView(scroll, new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, 0, 1f));

        layer = new FrameLayout(context);
        root.addView(layer, new FrameLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));
    }

    View view() { return root; }

    int pageId() { return page == null ? -1 : page.id; }

    /** A bind box waits for its press: keys belong to the game now. */
    boolean armed() { return page != null && page.armed; }

    void update(String description) {
        Page next = parse(description);
        if (page != null && next.serial == page.serial) return;
        String nextShape = structure(next);
        boolean rebuild = !nextShape.equals(shape);
        int tab = selectedTab(next);
        if (page != null && tab != selectedTab(page)) scroll.scrollTo(0, 0);  // a new tab: its top
        page = next;
        if (rebuild) {
            shape = nextShape;
            build();
        } else {
            refresh();
        }
        // A game's list, opened by a tap, now lists its options.
        if (waitingRaw != null && chooser == null) {
            Control c = findControl(waitingRaw);
            if (c != null && c.flag(1) && !c.options.isEmpty()) {
                openChooser(c, labelOf(c));
                waitingRaw = null;
            }
        }
        if (chooser != null) chooser.refresh();
    }

    // ---- building -------------------------------------------------------------

    private interface Binder { void bind(Control c); }

    private static final class Target {
        final View view;
        final int row;
        final int kind;     // ONE: the row's one control steps with left/right
        final Control control;
        Target(View view, int row, int kind, Control control) {
            this.view = view; this.row = row; this.kind = kind; this.control = control;
        }
    }
    private static final int PRESS = 0, STEP_TOGGLE = 1, STEP_SLIDER = 2, STEP_CHOICE = 3, OPEN_LIST = 4;

    private void build() {
        int scrollY = scroll.getScrollY();
        String keepKey = cursor >= 0 && cursor < targets.size() ? targetKey(targets.get(cursor)) : cursorKey;
        list.removeAllViews();
        binders.clear();
        captions.clear();
        targets.clear();
        cursor = -1;
        layer.removeAllViews();
        chooser = null;
        title.setText(page.title);
        tabsBar.removeAllViews();
        tabsBar.setVisibility(View.GONE);

        List<Row> modal = new ArrayList<>();
        int rowIndex = 0;
        for (int i = 0; i < page.rows.size(); i++) {
            Row r = page.rows.get(i);
            if (r.window == 2) { modal.add(r); continue; }
            if ("TABS".equals(r.type)) {
                buildTabs(r);
                continue;
            }
            Row after = i + 1 < page.rows.size() ? page.rows.get(i + 1) : null;
            boolean names = "T".equals(r.type) && r.label.length() <= 40 && after != null
                    && "R".equals(after.type) && !after.label.isEmpty() && after.window == r.window;
            View v = names ? subheading(r.label) : buildRow(r, rowIndex);
            if (v != null) {
                list.addView(v);
                rowIndex++;
            }
        }
        if (!modal.isEmpty()) buildModal(modal);
        refresh();
        scroll.post(() -> scroll.scrollTo(0, scrollY));
        if (keepKey != null) {
            for (int i = 0; i < targets.size(); i++)
                if (keepKey.equals(targetKey(targets.get(i)))) cursor = i;
            cursorKey = cursor >= 0 ? keepKey : null;
            showCursor();
        }
    }

    private static int selectedTab(Page p) {
        for (Row r : p.rows) if ("TABS".equals(r.type)) return r.tabSelected;
        return -1;
    }

    private static String targetKey(Target t) {
        return t.control != null ? t.control.key : "row" + t.row;
    }

    private void buildTabs(Row r) {
        tabsBar.setVisibility(View.VISIBLE);
        for (int i = 0; i < r.tabs.length; i++) {
            final int index = i;
            Button tab = tile(r.tabs[i], 16);
            tab.setActivated(i == r.tabSelected);
            tab.setOnClickListener(v -> host.act("tab " + index));
            LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(0, dp(TILE_DP), 1f);
            lp.setMargins(dp(3), 0, dp(3), 0);
            tabsBar.addView(tab, lp);
        }
    }

    private View buildRow(Row r, int rowIndex) {
        switch (r.type) {
            case "H": {
                TextView h = new TextView(context);
                h.setText(r.label.toUpperCase(Locale.ROOT));
                h.setTextColor(accent);
                h.setTextSize(TypedValue.COMPLEX_UNIT_SP, 14);
                h.setTypeface(Typeface.DEFAULT_BOLD);
                h.setLetterSpacing(0.06f);
                h.setPadding(dp(4), dp(14), 0, dp(4));
                return h;
            }
            case "T": {
                TextView t = new TextView(context);
                t.setText(r.label);
                t.setTextColor(variant);
                t.setTextSize(TypedValue.COMPLEX_UNIT_SP, 15);
                t.setPadding(dp(4), dp(6), dp(4), dp(6));
                return t;
            }
            case "HDR": return buildHeader(r);
            case "R": return buildControls(r, rowIndex);
            default: return null;
        }
    }

    private View subheading(String text) {
        TextView t = new TextView(context);
        t.setText(text);
        t.setTextColor(onSurface);
        t.setTextSize(TypedValue.COMPLEX_UNIT_SP, 17);
        t.setTypeface(Typeface.DEFAULT_BOLD);
        t.setPadding(dp(4), dp(12), dp(4), dp(2));
        return t;
    }

    // Column titles over a table's rows (Controls, Hotkeys).
    private View buildHeader(Row r) {
        LinearLayout line = new LinearLayout(context);
        line.setOrientation(LinearLayout.HORIZONTAL);
        line.setGravity(Gravity.CENTER_VERTICAL);
        line.setPadding(dp(4), dp(10), 0, dp(2));
        TextView first = small("");
        line.addView(first, labelParams());
        LinearLayout columns = new LinearLayout(context);
        columns.setOrientation(LinearLayout.HORIZONTAL);
        for (String[] h : r.headers) {
            int col;
            try { col = Integer.parseInt(h[0]); } catch (NumberFormatException e) { col = -1; }
            if (col == 0) { first.setText(h[1]); continue; }
            TextView t = small(h[1]);
            t.setGravity(Gravity.CENTER);
            columns.addView(t, h[1].isEmpty() ? smallParams()
                    : new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f));
        }
        line.addView(columns, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1.6f));
        return line;
    }

    private TextView small(String text) {
        TextView t = new TextView(context);
        t.setText(text);
        t.setTextColor(variant);
        t.setTextSize(TypedValue.COMPLEX_UNIT_SP, 14);
        return t;
    }

    private LinearLayout.LayoutParams labelParams() {
        return new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 0.9f);
    }

    private LinearLayout.LayoutParams weightParams() {
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(0, dp(TILE_DP), 1f);
        lp.setMargins(dp(3), 0, dp(3), 0);
        return lp;
    }

    private LinearLayout.LayoutParams smallParams() {
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(dp(TILE_DP), dp(TILE_DP));
        lp.setMargins(dp(3), 0, dp(3), 0);
        return lp;
    }

    // "x" and "clear" (a bind's clear), "-" and "+" (a number's steps).
    private static boolean isSmall(String text) {
        return "x".equals(text) || "clear".equals(text) || "-".equals(text) || "+".equals(text);
    }

    private static String smallGlyph(String text) {
        switch (text) {
            case "-": return "−";
            case "+": return "+";
            default: return "✕";
        }
    }

    private View buildControls(Row r, int rowIndex) {
        LinearLayout line = new LinearLayout(context);
        line.setOrientation(LinearLayout.HORIZONTAL);
        line.setGravity(Gravity.CENTER_VERTICAL);
        line.setMinimumHeight(dp(ROW_DP));
        line.setPadding(dp(4), dp(4), 0, dp(4));
        line.setBackground(rowBackground());

        // The label and its help.
        LinearLayout text = new LinearLayout(context);
        text.setOrientation(LinearLayout.VERTICAL);
        TextView label = new TextView(context);
        label.setText(r.label);
        label.setTextColor(onSurface);
        label.setTextSize(TypedValue.COMPLEX_UNIT_SP, 18);
        text.addView(label);
        TextView help = new TextView(context);
        help.setTextColor(variant);
        help.setTextSize(TypedValue.COMPLEX_UNIT_SP, 14);
        help.setText(r.caption);
        help.setVisibility(r.caption.isEmpty() ? View.GONE : View.VISIBLE);
        text.addView(help);
        captions.add(help);
        help.setTag(rowIndex);

        List<Control> cs = r.controls;
        Control only = cs.size() == 1 ? cs.get(0) : null;
        // A check box's own label, where no text beside it named the row.
        if (only != null && only.kind == 't' && r.label.isEmpty()) label.setText(only.text);
        boolean hasLabel = !r.label.isEmpty();

        if (only != null && only.kind == 't') {
            // A switch at the end; the whole row toggles it.
            line.addView(text, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f));
            Switch sw = toggle(only);
            line.addView(sw, new LinearLayout.LayoutParams(ViewGroup.LayoutParams.WRAP_CONTENT, dp(TILE_DP)));
            line.setOnClickListener(v -> press(only));
            targets.add(new Target(line, rowIndex, STEP_TOGGLE, only));
            return line;
        }
        if (only != null && only.kind == 's') {
            line.addView(text, labelParams());
            View slider = slider(only);
            line.addView(slider, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1.6f));
            targets.add(new Target(line, rowIndex, STEP_SLIDER, only));
            return line;
        }
        if (only != null && only.kind == 'c' && segmented(only)) {
            line.addView(text, labelParams());
            LinearLayout tiles = new LinearLayout(context);
            tiles.setOrientation(LinearLayout.HORIZONTAL);
            List<Button> buttons = new ArrayList<>();
            for (Option o : only.options) {
                Button b = tile(o.label, 15);
                b.setAutoSizeTextTypeUniformWithConfiguration(10, 15, 1, TypedValue.COMPLEX_UNIT_SP);
                b.setMaxLines(2);
                b.setOnClickListener(v -> pick(only, o.key));
                tiles.addView(b, weightParams());
                buttons.add(b);
            }
            line.addView(tiles, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1.6f));
            binders.put(only.key, c -> {
                for (int i = 0; i < buttons.size() && i < c.options.size(); i++) {
                    buttons.get(i).setActivated(c.options.get(i).selected);
                    buttons.get(i).setEnabled(c.enabled);
                    buttons.get(i).setAlpha(c.enabled ? 1f : 0.38f);
                }
            });
            targets.add(new Target(line, rowIndex, STEP_CHOICE, only));
            return line;
        }
        if (only != null && !hasLabel && (only.kind == 'b' || only.kind == 'n') && !isSmall(only.text)) {
            // A lone button: the row's width.
            Button b = tile(only.kind == 'n' ? treeText(only) : only.text, 16);
            b.setOnClickListener(v -> press(only));
            line.addView(b, new LinearLayout.LayoutParams(0, dp(ROW_DP - 8), 1f));
            bindButton(only, b);
            targets.add(new Target(b, rowIndex, PRESS, only));
            line.setBackground(null);
            return line;
        }

        // The general row: label, then each control in its column.
        if (hasLabel) line.addView(text, labelParams());
        else text.setVisibility(View.GONE);
        LinearLayout controls = new LinearLayout(context);
        controls.setOrientation(LinearLayout.HORIZONTAL);
        controls.setGravity(Gravity.CENTER_VERTICAL);
        // A table's cells (Controls, Hotkeys) each take one column's width,
        // under its title (buildHeader); a bind box and its clear share one.
        boolean table = false;
        for (Control c : cs) table |= c.col > 0;
        LinearLayout cell = null;
        int cellCol = Integer.MIN_VALUE;
        for (Control c : cs) {
            LinearLayout parent = controls;
            if (table) {
                if (cell == null || c.col != cellCol) {
                    cell = new LinearLayout(context);
                    cell.setOrientation(LinearLayout.HORIZONTAL);
                    cell.setGravity(Gravity.CENTER_VERTICAL);
                    controls.addView(cell, smallColumn(cs, c.col)
                            ? new LinearLayout.LayoutParams(ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT)
                            : new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT,
                                    c.kind == 'c' ? 2f : 1f));
                    cellCol = c.col;
                }
                parent = cell;
            }
            View v;
            int kind = PRESS;
            LinearLayout.LayoutParams lp;
            switch (c.kind) {
                case 't': {
                    v = toggle(c);
                    lp = new LinearLayout.LayoutParams(ViewGroup.LayoutParams.WRAP_CONTENT, dp(TILE_DP));
                    break;  // A toggles; left/right move along the row
                }
                case 's': {
                    v = slider(c);
                    lp = new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 2f);
                    kind = STEP_SLIDER;
                    break;
                }
                case 'c': {
                    Button b = tile(c.current() + "  \u203a", 15);
                    b.setAutoSizeTextTypeUniformWithConfiguration(10, 15, 1, TypedValue.COMPLEX_UNIT_SP);
                    b.setMaxLines(1);
                    b.setOnClickListener(x -> openList(c));
                    binders.put(c.key, n -> {
                        b.setText(n.current() + "  \u203a");
                        b.setEnabled(n.enabled);
                        b.setAlpha(n.enabled ? 1f : 0.38f);
                    });
                    v = b;
                    lp = weightParams();
                    if (cs.size() > 1) lp.weight = 2f;  // a list's value is longer than a button's word
                    kind = OPEN_LIST;
                    break;
                }
                case 'i': {
                    TextView box = new TextView(context);
                    box.setTextColor(onSurface);
                    box.setTextSize(TypedValue.COMPLEX_UNIT_SP, 16);
                    box.setGravity(Gravity.CENTER);
                    box.setBackground(rounded(dp(12), 0, dp(1), outline));
                    binders.put(c.key, n -> box.setText(n.text));
                    v = box;
                    lp = weightParams();
                    break;
                }
                default: {
                    boolean small = isSmall(c.text);
                    Button b = tile(c.kind == 'n' ? treeText(c) : small ? smallGlyph(c.text) : c.text, small ? 18 : 15);
                    if (!small) {
                        b.setAutoSizeTextTypeUniformWithConfiguration(10, 15, 1, TypedValue.COMPLEX_UNIT_SP);
                        b.setMaxLines(2);
                    }
                    b.setOnClickListener(x -> press(c));
                    bindButton(c, b);
                    v = b;
                    lp = small ? smallParams() : weightParams();
                    break;
                }
            }
            parent.addView(v, lp);
            if (c.kind != 'i') targets.add(new Target(v, rowIndex, kind, c));
        }
        line.addView(controls, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT,
                hasLabel ? 1.6f : 2.5f));
        return line;
    }

    // A column holding only small buttons: a bind's clear.
    private static boolean smallColumn(List<Control> cs, int col) {
        boolean any = false;
        for (Control c : cs) {
            if (c.col != col) continue;
            if (!(c.kind == 'b' && isSmall(c.text))) return false;
            any = true;
        }
        return any;
    }

    private String treeText(Control c) {
        return (c.flag(0) ? "▾  " : "▸  ") + c.text;
    }

    // A short choice (up to four options, about 30 letters) as tiles.
    private static boolean segmented(Control c) {
        if (c.options.isEmpty() || c.options.size() > 4 || c.flag(0)) return false;
        int letters = 0;
        for (Option o : c.options) letters += o.label.length();
        return letters <= 32;
    }

    private void bindButton(Control c, Button b) {
        binders.put(c.key, n -> {
            boolean armed = n.text.startsWith("press a");
            String shown = n.kind == 'n' ? treeText(n) : isSmall(n.text) ? smallGlyph(n.text)
                    : armed ? (n.text.contains("key") ? "Press a key…" : "Press a button…")
                    : n.text;
            b.setText(shown);
            b.setActivated(armed);
            b.setEnabled(n.enabled);
            b.setAlpha(n.enabled ? 1f : 0.38f);
        });
    }

    private Switch toggle(Control c) {
        Switch sw = new Switch(context);
        sw.setFocusable(false);
        sw.setClickable(false);  // its row (or the switch's tap) sends the press
        sw.setOnTouchListener((v, e) -> {
            if (e.getAction() == android.view.MotionEvent.ACTION_UP) press(c);
            return true;
        });
        sw.setThumbTintList(new ColorStateList(new int[][] { { android.R.attr.state_checked }, {} },
                new int[] { onAccent, variant }));
        sw.setTrackTintList(new ColorStateList(new int[][] { { android.R.attr.state_checked }, {} },
                new int[] { accent, withAlpha(outline, 0.6f) }));
        sw.setMinHeight(dp(TILE_DP));
        sw.setPadding(dp(8), 0, dp(12), 0);
        binders.put(c.key, n -> {
            sw.setChecked(n.flag(0));
            sw.setEnabled(n.enabled);
            sw.setAlpha(n.enabled ? 1f : 0.38f);
        });
        return sw;
    }

    // − slider + and the value. The slider sends its value when let go.
    private View slider(Control c) {
        LinearLayout box = new LinearLayout(context);
        box.setOrientation(LinearLayout.HORIZONTAL);
        box.setGravity(Gravity.CENTER_VERTICAL);
        Button minus = tile("−", 18);
        Button plus = tile("+", 18);
        SeekBar bar = new SeekBar(context);
        bar.setFocusable(false);
        bar.setProgressTintList(ColorStateList.valueOf(accent));
        bar.setThumbTintList(ColorStateList.valueOf(accent));
        bar.setProgressBackgroundTintList(ColorStateList.valueOf(withAlpha(outline, 0.6f)));
        TextView value = new TextView(context);
        value.setTextColor(onSurface);
        value.setTextSize(TypedValue.COMPLEX_UNIT_SP, 16);
        value.setGravity(Gravity.CENTER_VERTICAL | Gravity.END);
        value.setMinWidth(dp(56));
        box.addView(minus, smallParams());
        box.addView(bar, new LinearLayout.LayoutParams(0, dp(TILE_DP), 1f));
        box.addView(plus, smallParams());
        box.addView(value, new LinearLayout.LayoutParams(ViewGroup.LayoutParams.WRAP_CONTENT, dp(TILE_DP)));
        final Control[] now = { c };
        final boolean[] dragging = { false };
        minus.setOnClickListener(v -> step(now[0], -1));
        plus.setOnClickListener(v -> step(now[0], 1));
        bar.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
            @Override public void onProgressChanged(SeekBar s, int progress, boolean fromUser) {
                if (fromUser) value.setText(format(now[0], valueAt(now[0], progress)));
            }
            @Override public void onStartTrackingTouch(SeekBar s) { dragging[0] = true; }
            @Override public void onStopTrackingTouch(SeekBar s) {
                dragging[0] = false;
                slide(now[0], valueAt(now[0], s.getProgress()));
            }
        });
        binders.put(c.key, n -> {
            now[0] = n;
            double lo = n.num(1, 0), hi = n.num(2, 1), st = Math.max(1e-9, n.num(3, 1));
            int steps = (int) Math.round((hi - lo) / st);
            bar.setMax(Math.max(1, steps));
            if (!dragging[0]) {
                bar.setProgress((int) Math.round((n.num(0, lo) - lo) / st));
                value.setText(n.text);
            }
            boolean on = n.enabled;
            for (View v : new View[] { minus, plus, bar }) {
                v.setEnabled(on);
                v.setAlpha(on ? 1f : 0.38f);
            }
        });
        return box;
    }

    private static double valueAt(Control c, int progress) {
        return c.num(1, 0) + progress * Math.max(1e-9, c.num(3, 1));
    }

    // The engine's own text ("75%", "2.0x", "-30") with a new number in it.
    private static String format(Control c, double v) {
        String shown = c.text;
        java.util.regex.Matcher m = java.util.regex.Pattern.compile("-?\\d+(\\.(\\d+))?").matcher(shown);
        if (!m.find()) return String.valueOf(v);
        int decimals = m.group(2) == null ? 0 : m.group(2).length();
        String number = String.format(Locale.ROOT, "%." + decimals + "f", v);
        return shown.substring(0, m.start()) + number + shown.substring(m.end());
    }

    private void step(Control c, int direction) {
        if (!c.enabled) return;
        double lo = c.num(1, 0), hi = c.num(2, 1), st = c.num(3, 1);
        double v = Math.max(lo, Math.min(hi, c.num(0, lo) + direction * st));
        // Whole steps from the bottom, as the slider's own D-pad does.
        v = lo + Math.round((v - lo) / st) * st;
        slide(c, v);
    }

    private void slide(Control c, double v) {
        host.act("slide " + c.key + " " + String.format(Locale.ROOT, "%.6f", v));
    }

    private void press(Control c) {
        if (!c.enabled) return;
        host.act("press " + c.key);
    }

    private void pick(Control c, String optionKey) {
        if (!c.enabled) return;
        host.act("press " + optionKey);
    }

    private void openList(Control c) {
        if (!c.enabled) return;
        if (c.flag(0)) {
            // A game's own list: the engine opens it, then lists it.
            waitingRaw = c.key;
            host.act("press " + c.key);
            return;
        }
        openChooser(c, labelOf(c));
    }

    private String labelOf(Control c) {
        for (Row r : page.rows)
            for (Control x : r.controls)
                if (x.key.equals(c.key)) return r.label;
        return "";
    }

    private Control findControl(String key) {
        if (page == null) return null;
        for (Row r : page.rows)
            for (Control c : r.controls)
                if (c.key.equals(key)) return c;
        return null;
    }

    private void refresh() {
        if (page == null) return;
        title.setText(page.title);
        int rowIndex = 0;
        for (Row r : page.rows) {
            if (r.window == 2 || "TABS".equals(r.type)) {
                if ("TABS".equals(r.type))
                    for (int i = 0; i < tabsBar.getChildCount(); i++)
                        tabsBar.getChildAt(i).setActivated(i == r.tabSelected);
                if (r.window == 2) for (Control c : r.controls) {
                    Binder b = binders.get(c.key);
                    if (b != null) b.bind(c);
                }
                continue;
            }
            if ("H".equals(r.type) || "T".equals(r.type) || "HDR".equals(r.type)) { rowIndex++; continue; }
            for (TextView help : captions) {
                if (Integer.valueOf(rowIndex).equals(help.getTag())) {
                    help.setText(r.caption);
                    help.setVisibility(r.caption.isEmpty() ? View.GONE : View.VISIBLE);
                }
            }
            for (Control c : r.controls) {
                Binder b = binders.get(c.key);
                if (b != null) b.bind(c);
            }
            rowIndex++;
        }
    }

    // ---- the question (a modal: "Already in use") ------------------------------

    private final List<Target> modalTargets = new ArrayList<>();
    private int modalCursor = -1;

    private void buildModal(List<Row> rows) {
        modalTargets.clear();
        modalCursor = -1;
        FrameLayout scrim = new FrameLayout(context);
        scrim.setBackgroundColor(0x99000000);
        scrim.setClickable(true);
        LinearLayout card = new LinearLayout(context);
        card.setOrientation(LinearLayout.VERTICAL);
        card.setBackground(rounded(dp(28), themed(android.R.color.system_neutral1_800, 0xFF2B2930), 0, 0));
        card.setPadding(dp(24), dp(20), dp(24), dp(16));
        TextView heading = new TextView(context);
        heading.setText(page.modal);
        heading.setTextColor(onSurface);
        heading.setTextSize(TypedValue.COMPLEX_UNIT_SP, 22);
        heading.setPadding(0, 0, 0, dp(8));
        card.addView(heading);
        for (Row r : rows) {
            if ("R".equals(r.type)) {
                LinearLayout buttons = new LinearLayout(context);
                buttons.setOrientation(LinearLayout.HORIZONTAL);
                for (Control c : r.controls) {
                    Button b = tile(c.text, 16);
                    b.setOnClickListener(v -> press(c));
                    bindButton(c, b);
                    buttons.addView(b, new LinearLayout.LayoutParams(0, dp(ROW_DP), 1f) {{ setMargins(dp(4), dp(8), dp(4), 0); }});
                    modalTargets.add(new Target(b, 0, PRESS, c));
                }
                card.addView(buttons);
            } else if (!r.label.isEmpty()) {
                TextView t = new TextView(context);
                t.setText("T".equals(r.type) && !r.label.endsWith(":") ? "•  " + r.label : r.label);
                t.setTextColor(variant);
                t.setTextSize(TypedValue.COMPLEX_UNIT_SP, 16);
                t.setPadding(0, dp(2), 0, dp(2));
                card.addView(t);
            }
        }
        FrameLayout.LayoutParams lp = new FrameLayout.LayoutParams(
                Math.round(root.getWidth() > 0 ? root.getWidth() * 0.86f : dp(520)),
                ViewGroup.LayoutParams.WRAP_CONTENT, Gravity.CENTER);
        scrim.addView(card, lp);
        layer.addView(scrim, new FrameLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));
    }

    private boolean modalOpen() { return !modalTargets.isEmpty(); }

    // ---- the choice list --------------------------------------------------------

    private final class Chooser {
        final Control control;
        final View view;
        final List<Button> rows = new ArrayList<>();
        int cursor = -1;

        Chooser(Control control, String heading) {
            this.control = control;
            FrameLayout scrim = new FrameLayout(context);
            scrim.setBackgroundColor(0x99000000);
            scrim.setClickable(true);
            scrim.setOnClickListener(v -> cancel());
            LinearLayout card = new LinearLayout(context);
            card.setOrientation(LinearLayout.VERTICAL);
            card.setClickable(true);
            card.setBackground(rounded(dp(28), themed(android.R.color.system_neutral1_800, 0xFF2B2930), 0, 0));
            card.setPadding(dp(16), dp(16), dp(12), dp(8));
            TextView t = new TextView(context);
            t.setText(heading.isEmpty() ? page.title : heading);
            t.setTextColor(onSurface);
            t.setTextSize(TypedValue.COMPLEX_UNIT_SP, 22);
            t.setPadding(dp(8), 0, 0, dp(8));
            card.addView(t);
            ScrollView sv = new ScrollView(context);
            sv.setScrollbarFadingEnabled(false);
            sv.setScrollBarStyle(View.SCROLLBARS_OUTSIDE_INSET);
            sv.setScrollBarSize(dp(6));
            if (Build.VERSION.SDK_INT >= 29) {
                sv.setVerticalScrollbarThumbDrawable(rounded(dp(3), accent, 0, 0));
                sv.setVerticalScrollbarTrackDrawable(rounded(dp(3), withAlpha(outline, 0.35f), 0, 0));
            }
            LinearLayout options = new LinearLayout(context);
            options.setOrientation(LinearLayout.VERTICAL);
            options.setPadding(0, 0, dp(10), 0);
            for (Option o : control.options) {
                Button b = tile(o.label, 16);
                b.setGravity(Gravity.CENTER_VERTICAL | Gravity.START);
                b.setPadding(dp(16), 0, dp(16), 0);
                b.setOnClickListener(v -> choose(o));
                LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(
                        ViewGroup.LayoutParams.MATCH_PARENT, dp(ROW_DP - 4));
                lp.setMargins(0, dp(3), 0, dp(3));
                options.addView(b, lp);
                rows.add(b);
            }
            sv.addView(options);
            card.addView(sv, new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, 0, 1f));
            Button cancel = textButton("Cancel");
            cancel.setOnClickListener(v -> cancel());
            LinearLayout.LayoutParams clp = new LinearLayout.LayoutParams(
                    ViewGroup.LayoutParams.WRAP_CONTENT, dp(48));
            clp.gravity = Gravity.END;
            card.addView(cancel, clp);
            int h = root.getHeight() > 0 ? root.getHeight() : dp(540);
            int want = dp(16 + 40 + 56) + control.options.size() * dp(ROW_DP + 2);
            FrameLayout.LayoutParams lp = new FrameLayout.LayoutParams(
                    Math.round(root.getWidth() > 0 ? root.getWidth() * 0.7f : dp(440)),
                    Math.min(want, Math.round(h * 0.92f)), Gravity.CENTER);
            scrim.addView(card, lp);
            view = scrim;
            refresh();
            for (int i = 0; i < control.options.size(); i++)
                if (control.options.get(i).selected) cursor = i;
            mark();
            if (cursor >= 0) {
                final int at = cursor;
                sv.post(() -> sv.scrollTo(0, Math.max(0, rows.get(at).getTop() - dp(ROW_DP))));
            }
        }

        void refresh() {
            Control now = findControl(control.key);
            List<Option> source = now != null && !now.options.isEmpty() ? now.options : control.options;
            for (int i = 0; i < rows.size() && i < source.size(); i++) {
                Option o = source.get(i);
                rows.get(i).setText((o.selected ? "✓  " : "     ") + o.label);
                rows.get(i).setActivated(o.selected);
            }
        }

        void mark() {
            for (int i = 0; i < rows.size(); i++) rows.get(i).setSelected(i == cursor);
            if (cursor >= 0 && cursor < rows.size()) rows.get(cursor).requestRectangleOnScreen(
                    new Rect(0, 0, rows.get(cursor).getWidth(), rows.get(cursor).getHeight()), false);
        }

        void choose(Option o) {
            host.act("press " + o.key);
            close();
        }

        void cancel() {
            if (control.flag(0)) host.act("close");  // a game's list: close it there too
            close();
        }

        void close() {
            layer.removeView(view);
            chooser = null;
        }

        boolean onKey(KeyEvent e) {
            boolean down = e.getAction() == KeyEvent.ACTION_DOWN;
            switch (e.getKeyCode()) {
                case KeyEvent.KEYCODE_DPAD_UP:
                    if (down) { cursor = cursor < 0 ? 0 : Math.max(0, cursor - 1); mark(); }
                    return true;
                case KeyEvent.KEYCODE_DPAD_DOWN:
                    if (down) { cursor = cursor < 0 ? 0 : Math.min(rows.size() - 1, cursor + 1); mark(); }
                    return true;
                case KeyEvent.KEYCODE_BUTTON_A:
                case KeyEvent.KEYCODE_DPAD_CENTER:
                case KeyEvent.KEYCODE_ENTER:
                case KeyEvent.KEYCODE_NUMPAD_ENTER:
                    if (down && e.getRepeatCount() == 0) {
                        if (cursor < 0) { cursor = 0; mark(); }
                        else {
                            Control now = findControl(control.key);
                            List<Option> source = now != null && !now.options.isEmpty() ? now.options : control.options;
                            if (cursor < source.size()) choose(source.get(cursor));
                        }
                    }
                    return true;
                case KeyEvent.KEYCODE_BUTTON_B:
                case KeyEvent.KEYCODE_BACK:
                case KeyEvent.KEYCODE_ESCAPE:
                    if (down && e.getRepeatCount() == 0) cancel();
                    return true;
                case KeyEvent.KEYCODE_DPAD_LEFT:
                case KeyEvent.KEYCODE_DPAD_RIGHT:
                    return true;
                default:
                    return false;
            }
        }
    }

    private void openChooser(Control c, String heading) {
        if (chooser != null) chooser.close();
        chooser = new Chooser(c, heading);
        layer.addView(chooser.view, new FrameLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));
    }

    // ---- the controller ---------------------------------------------------------

    boolean onKey(KeyEvent e) {
        if (page == null) return false;
        int key = e.getKeyCode();
        boolean down = e.getAction() == KeyEvent.ACTION_DOWN;
        // The press that armed a bind box is not its binding.
        if (swallow != 0 && key == swallow) {
            if (!down) swallow = 0;
            return true;
        }
        if (page.armed) return false;  // the next press binds: the game's
        if (chooser != null) return chooser.onKey(e);
        if (modalOpen()) return onModalKey(e);
        switch (key) {
            case KeyEvent.KEYCODE_DPAD_UP:
                if (down) moveRow(-1);
                return true;
            case KeyEvent.KEYCODE_DPAD_DOWN:
                if (down) moveRow(1);
                return true;
            case KeyEvent.KEYCODE_DPAD_LEFT:
                if (down) sideways(-1);
                return true;
            case KeyEvent.KEYCODE_DPAD_RIGHT:
                if (down) sideways(1);
                return true;
            case KeyEvent.KEYCODE_BUTTON_A:
            case KeyEvent.KEYCODE_DPAD_CENTER:
            case KeyEvent.KEYCODE_ENTER:
            case KeyEvent.KEYCODE_NUMPAD_ENTER:
                if (down && e.getRepeatCount() == 0) {
                    if (cursor < 0) { first(); }
                    else { activate(targets.get(cursor)); swallow = key; }
                }
                return true;
            case KeyEvent.KEYCODE_BUTTON_B:
            case KeyEvent.KEYCODE_BACK:
            case KeyEvent.KEYCODE_ESCAPE:
                if (down && e.getRepeatCount() == 0) host.act("back");
                return true;
            case KeyEvent.KEYCODE_BUTTON_L1:
            case KeyEvent.KEYCODE_BUTTON_R1:
                if (down && e.getRepeatCount() == 0) switchTab(key == KeyEvent.KEYCODE_BUTTON_R1 ? 1 : -1);
                return true;
            default:
                return false;
        }
    }

    private boolean onModalKey(KeyEvent e) {
        boolean down = e.getAction() == KeyEvent.ACTION_DOWN;
        switch (e.getKeyCode()) {
            case KeyEvent.KEYCODE_DPAD_LEFT:
            case KeyEvent.KEYCODE_DPAD_UP:
                if (down) modalCursor = modalCursor <= 0 ? 0 : modalCursor - 1;
                break;
            case KeyEvent.KEYCODE_DPAD_RIGHT:
            case KeyEvent.KEYCODE_DPAD_DOWN:
                if (down) modalCursor = modalCursor < 0 ? 0 : Math.min(modalTargets.size() - 1, modalCursor + 1);
                break;
            case KeyEvent.KEYCODE_BUTTON_A:
            case KeyEvent.KEYCODE_DPAD_CENTER:
            case KeyEvent.KEYCODE_ENTER:
            case KeyEvent.KEYCODE_NUMPAD_ENTER:
                if (down && e.getRepeatCount() == 0) {
                    if (modalCursor < 0) modalCursor = 0;
                    else { press(current(modalTargets.get(modalCursor))); swallow = e.getKeyCode(); }
                }
                break;
            case KeyEvent.KEYCODE_BUTTON_B:
            case KeyEvent.KEYCODE_BACK:
            case KeyEvent.KEYCODE_ESCAPE:
                if (down && e.getRepeatCount() == 0) {
                    for (Target t : modalTargets)
                        if ("Cancel".equalsIgnoreCase(t.control.text)) { press(t.control); break; }
                }
                break;
            default:
                return false;
        }
        for (int i = 0; i < modalTargets.size(); i++) mark(modalTargets.get(i).view, i == modalCursor);
        return true;
    }

    private void first() {
        if (targets.isEmpty()) return;
        // The first control on screen.
        int top = scroll.getScrollY();
        cursor = 0;
        for (int i = 0; i < targets.size(); i++) {
            if (offsetTop(targets.get(i).view) >= top) { cursor = i; break; }
        }
        showCursor();
    }

    private void moveRow(int direction) {
        if (targets.isEmpty()) return;
        if (cursor < 0) { first(); return; }
        Target at = targets.get(cursor);
        float x = centerX(at.view);
        int i = cursor;
        // To the next row that has a control, the one nearest across.
        while (i >= 0 && i < targets.size() && targets.get(i).row == at.row) i += direction;
        if (i < 0 || i >= targets.size()) {
            // The ends: show the page's first or last lines too.
            scroll.smoothScrollBy(0, direction * dp(ROW_DP));
            return;
        }
        int row = targets.get(i).row;
        int best = i;
        float bestDistance = Float.MAX_VALUE;
        for (int j = i; j >= 0 && j < targets.size() && targets.get(j).row == row; j += direction) {
            float d = Math.abs(centerX(targets.get(j).view) - x);
            if (d < bestDistance) { bestDistance = d; best = j; }
        }
        cursor = best;
        showCursor();
    }

    // A target's control as the latest description has it (targets keep the
    // one they were built from; values refresh in place).
    private Control current(Target t) {
        if (t.control == null) return null;
        Control now = findControl(t.control.key);
        return now != null ? now : t.control;
    }

    private void sideways(int direction) {
        if (cursor < 0) { first(); return; }
        Target t = targets.get(cursor);
        Control c = current(t);
        switch (t.kind) {
            case STEP_SLIDER:
                step(c, direction);
                return;
            case STEP_TOGGLE:
                if (c.flag(0) != (direction > 0)) press(c);
                return;
            case STEP_CHOICE: {
                int at = -1;
                for (int i = 0; i < c.options.size(); i++) if (c.options.get(i).selected) at = i;
                int next = at < 0 ? 0 : at + direction;
                if (next >= 0 && next < c.options.size()) pick(c, c.options.get(next).key);
                return;
            }
            default: {
                int next = cursor + direction;
                if (next >= 0 && next < targets.size() && targets.get(next).row == t.row) {
                    cursor = next;
                    showCursor();
                }
            }
        }
    }

    private void activate(Target t) {
        Control c = current(t);
        if (c == null) return;
        switch (t.kind) {
            case OPEN_LIST: openList(c); break;
            case STEP_CHOICE: {
                // A: the next option, round.
                int at = -1;
                for (int i = 0; i < c.options.size(); i++) if (c.options.get(i).selected) at = i;
                if (!c.options.isEmpty()) pick(c, c.options.get((at + 1) % c.options.size()).key);
                break;
            }
            case STEP_SLIDER: break;
            default: press(c);
        }
    }

    private void switchTab(int direction) {
        for (Row r : page.rows) {
            if (!"TABS".equals(r.type) || r.tabs.length == 0) continue;
            int next = r.tabSelected + direction;
            if (next >= 0 && next < r.tabs.length) {
                host.act("tab " + next);
                cursor = -1;
                cursorKey = null;
            }
        }
    }

    // Under the controller: a tile outlines itself (selected); a row gets an
    // outline drawn over it, as selected would spread to its tiles.
    private void mark(View v, boolean on) {
        if (v instanceof Button) { v.setSelected(on); return; }
        v.setForeground(on ? rounded(dp(16), 0, dp(3), accent) : null);
    }

    private void showCursor() {
        for (int i = 0; i < targets.size(); i++) mark(targets.get(i).view, i == cursor);
        if (cursor < 0 || cursor >= targets.size()) return;
        cursorKey = targetKey(targets.get(cursor));
        View v = targets.get(cursor).view;
        int top = offsetTop(v), bottom = top + v.getHeight();
        int y = scroll.getScrollY(), h = scroll.getHeight(), margin = dp(ROW_DP) / 2;
        if (top < y + margin) scroll.smoothScrollTo(0, Math.max(0, top - margin));
        else if (bottom > y + h - margin) scroll.smoothScrollTo(0, bottom - h + margin);
    }

    private int offsetTop(View v) {
        Rect r = new Rect();
        v.getDrawingRect(r);
        try { list.offsetDescendantRectToMyCoords(v, r); } catch (IllegalArgumentException notOurs) { return 0; }
        return r.top;
    }

    private float centerX(View v) {
        Rect r = new Rect();
        v.getDrawingRect(r);
        try { list.offsetDescendantRectToMyCoords(v, r); } catch (IllegalArgumentException notOurs) { return 0; }
        return r.exactCenterX();
    }

    // ---- style ---------------------------------------------------------------

    private int dp(float v) { return Math.round(v * density); }

    private int themed(int id, int fallback) {
        return Build.VERSION.SDK_INT >= 31 ? context.getResources().getColor(id, null) : fallback;
    }

    private static int withAlpha(int c, float a) {
        return (Math.round(a * 255) << 24) | (c & 0xFFFFFF);
    }

    private static GradientDrawable rounded(float radius, int color, int stroke, int strokeColor) {
        GradientDrawable g = new GradientDrawable();
        g.setCornerRadius(radius);
        g.setColor(color);
        if (stroke > 0) g.setStroke(stroke, strokeColor);
        return g;
    }

    // The grid's filled tonal tile, smaller: accent while lit (activated), an
    // outline under the controller (selected).
    private Button tile(String text, int sp) {
        Button b = new Button(context);
        b.setText(text);
        b.setAllCaps(false);
        b.setTextSize(TypedValue.COMPLEX_UNIT_SP, sp);
        b.setGravity(Gravity.CENTER);
        b.setStateListAnimator(null);
        b.setMinHeight(0);
        b.setMinimumHeight(0);
        b.setMinWidth(0);
        b.setMinimumWidth(0);
        b.setPadding(dp(8), 0, dp(8), 0);
        b.setFocusable(false);
        b.setTextColor(new ColorStateList(new int[][] { { android.R.attr.state_activated }, {} },
                new int[] { onAccent, onFill }));
        float radius = dp(16);
        int stroke = dp(3);
        StateListDrawable states = new StateListDrawable();
        states.addState(new int[] { android.R.attr.state_activated, android.R.attr.state_selected },
                rounded(radius, accent, stroke, onFill));
        states.addState(new int[] { android.R.attr.state_activated }, rounded(radius, accent, 0, 0));
        states.addState(new int[] { android.R.attr.state_selected }, rounded(radius, fill, stroke, accent));
        states.addState(new int[0], rounded(radius, fill, 0, 0));
        b.setBackground(new RippleDrawable(ColorStateList.valueOf(0x33FFFFFF), states,
                rounded(radius, Color.WHITE, 0, 0)));
        return b;
    }

    private Button textButton(String text) {
        Button b = new Button(context);
        b.setText(text);
        b.setAllCaps(false);
        b.setTextColor(accent);
        b.setTextSize(TypedValue.COMPLEX_UNIT_SP, 16);
        b.setStateListAnimator(null);
        b.setFocusable(false);
        b.setMinWidth(dp(64));
        b.setBackground(new RippleDrawable(ColorStateList.valueOf(0x33FFFFFF), null,
                rounded(dp(20), Color.WHITE, 0, 0)));
        return b;
    }

    // A row under the controller: outlined, as the grid's tiles are.
    private Drawable rowBackground() {
        StateListDrawable states = new StateListDrawable();
        states.addState(new int[0], rounded(dp(16), 0, 0, 0));
        return new RippleDrawable(ColorStateList.valueOf(0x22FFFFFF), states, rounded(dp(16), Color.WHITE, 0, 0));
    }
}
