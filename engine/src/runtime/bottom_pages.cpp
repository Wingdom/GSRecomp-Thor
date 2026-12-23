// Thor fork: the settings pages on the bottom screen. See bottom_pages.h.
//
// How a pass reads a page. ImGui's item hooks (imgui_item_hooks.cpp) report
// every widget the page submits: its id, rectangle, label, whether it is
// disabled, and status flags (checkable/checked, openable/opened,
// inputable). ImGui's text log (LogToBuffer) gives the text drawn between
// them: setting labels, table row labels, notes, a combo's preview, a
// slider's value. The few things neither shows come from one-line hooks in
// upstream's helpers: captions (help that is only drawn on hover), panel
// titles, the Video tabs, a slider's range and step. Widgets on one line
// (same height on the page) make one row.
//
// How a tap is applied. Java names a widget by key (its ImGui id and how
// many times that id came before it in the pass). The next pass marks it
// activated just as ImGui's controller navigation does when A is pressed on
// it (NavActivateId), so Checkbox(), Button(), Selectable(), TreeNode() and
// BeginCombo() return what they return for a real press, and the page's own
// code runs: the same config value, the same "changed" flag, the same save.
// A slider is set through its helper, which then commits as on release.
// A helper's choice list is opened ahead of time every pass (combo_ahead), so
// its options are always known; a game's own combo opens when tapped.
#include "bottom_pages.h"

#include <atomic>
#include <cfloat>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <map>
#include <mutex>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#if defined(GBARECOMP_HAVE_IMGUI) || defined(GSR_BOTTOM_PAGES_STANDALONE)
#include "imgui.h"
#include "imgui_internal.h"

extern void (*gsr_imgui_item_add)(ImGuiContext*, ImGuiID, const ImRect&, const ImGuiLastItemData*);
extern void (*gsr_imgui_item_info)(ImGuiContext*, ImGuiID, const char*, ImGuiItemStatusFlags);

namespace gbarecomp::bottom_pages {
namespace {

// ImGuiItemStatusFlags_* that exist only under IMGUI_ENABLE_TEST_ENGINE.
constexpr int kOpenable = 1 << 20, kOpened = 1 << 21, kCheckable = 1 << 22,
              kChecked = 1 << 23, kInputable = 1 << 24;

enum WindowClass { kPage = 0, kComboPopup = 1, kModal = 2, kIgnored = 3 };

struct Option { std::string key, label; bool selected = false; };

struct Item {
    ImGuiID id = 0;
    int occ = 0;
    float y0 = 0, y1 = 0;
    bool disabled = false, info = false, helper_combo = false, header = false;
    int status = 0, col = -1;
    ImGuiID table = 0;
    std::string label, own, modal;
    int window = kPage;
    int combo = -1;                 // an option: index of its combo
    bool slider = false, integer = false, selected = false;
    double value = 0, lo = 0, hi = 0, step = 1;
    std::vector<Option> options;    // a combo: its options, when open
};

struct Elem {
    enum Type { Text, ItemRef, Caption, Heading, Tabs } type = Text;
    std::string text;
    float y = 0;
    bool y_known = false;
    int item = -1, window = kPage;
    std::string modal;
    std::vector<std::string> names;  // Tabs
    int selected = 0;
    bool panel = false;  // Heading: a panel's title, which it then prints too
};

struct Pass {
    ImGuiContext* ctx = nullptr;
    ImGuiWindow* page_window = nullptr;
    bool logging = false;
    std::vector<Item> items;
    std::vector<Elem> elems;
    std::unordered_map<ImGuiID, int> occ;
    int open = -1;              // the item last added, until closed
    int last_page_item = -1;    // the page's last item: a combo's popup follows it
    size_t mark = 0;            // how much of the log is taken
    float last_y = 0;
    ImGuiWindow* last_window = nullptr;
    bool activated = false;     // NavActivate* set by us, cleared after the item
    ImGuiID next_combo = 0;     // combo_ahead(): the item about to be added
    // This pass's action.
    ImGuiID target = 0;
    int target_occ = 0;
    int target_flags = 0;
    bool target_hit = false;
    ImGuiID slide_target = 0;
    int slide_occ = 0;
    double slide_value = 0;
    int tab_target = -1;
};

Pass* g_pass = nullptr;
ImGuiContext* g_ctx = nullptr;

// Kept across passes (UI thread only).
std::map<std::string, std::vector<Option>> g_option_cache;   // helper combos
std::unordered_set<std::string> g_raw_combos;                // last pass's game combos
std::string g_raw_open;                                      // one opened by a tap
bool g_close_popups = false;
std::string g_last_text;
int g_last_page = -1;

// Shared with Java's threads.
std::mutex g_lock;
std::deque<std::string> g_actions;
std::string g_published;
int g_serial = 0;
bool g_back = false;
std::atomic<bool> g_java_ready{false};
std::atomic<long long> g_java_polled{0};

long long now_ms() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
}

std::string key_of(ImGuiID id, int occ) {
    return std::to_string(id) + "." + std::to_string(occ);
}

bool parse_key(const std::string& s, ImGuiID* id, int* occ) {
    unsigned long a = 0;
    int b = 0;
    if (std::sscanf(s.c_str(), "%lu.%d", &a, &b) != 2) return false;
    *id = static_cast<ImGuiID>(a);
    *occ = b;
    return true;
}

// What a label shows: the part before "##"; a hidden label ("##Name") its id.
std::string visible(const char* label) {
    if (!label) return {};
    const char* hash = std::strstr(label, "##");
    if (!hash) return label;
    if (hash != label) return std::string(label, hash);
    const char* name = label;
    while (*name == '#') ++name;
    return name;
}

int window_class(const Pass& p, ImGuiWindow* w, std::string* modal) {
    if (!w) return kIgnored;
    ImGuiWindow* root = w->RootWindow ? w->RootWindow : w;
    if (root == p.page_window) return kPage;
    if (root->Flags & ImGuiWindowFlags_Tooltip) return kIgnored;
    if (root->Flags & ImGuiWindowFlags_Modal) {
        if (modal) *modal = visible(root->Name);
        return kModal;
    }
    if (std::strncmp(root->Name, "##Combo_", 8) == 0) return kComboPopup;
    return kIgnored;
}

std::string take(Pass& p, float* y_start, float* y_end) {
    ImGuiTextBuffer& buffer = p.ctx->LogBuffer;
    const size_t size = static_cast<size_t>(buffer.size());
    std::string s;
    if (size > p.mark) s.assign(buffer.begin() + p.mark, buffer.begin() + size);
    p.mark = size;
    *y_start = p.last_y;
    p.last_y = p.ctx->LogLinePosY;
    *y_end = p.last_y;
    return s;
}

std::string trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r')) ++a;
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r')) --b;
    return s.substr(a, b - a);
}

// A text line from the log without the tables' column marks.
std::string clean(const std::string& line) {
    std::string out;
    for (size_t i = 0; i < line.size(); ++i) {
        if (line[i] == '|' && (i == 0 || line[i - 1] == ' ') &&
            (i + 1 == line.size() || line[i + 1] == ' ')) continue;
        out += line[i];
    }
    // An icon button's empty marks ("[ ]": a "##" label) say nothing.
    for (const char* mark : {"[ ]", "[]", "{ }", "{}"})
        for (size_t at; (at = out.find(mark)) != std::string::npos;) out.erase(at, std::strlen(mark));
    // Collapse the runs of spaces the marks leave.
    std::string collapsed;
    for (char c : out)
        if (!(c == ' ' && !collapsed.empty() && collapsed.back() == ' ')) collapsed += c;
    return trim(collapsed);
}

void add_text(Pass& p, const std::string& chunk, float y_start, float y_end, ImGuiWindow* w) {
    std::string modal;
    const int wc = window_class(p, w, &modal);
    if (wc == kIgnored || wc == kComboPopup) return;
    std::vector<std::string> lines;
    size_t start = 0;
    for (;;) {
        const size_t nl = chunk.find('\n', start);
        lines.push_back(chunk.substr(start, nl == std::string::npos ? std::string::npos : nl - start));
        if (nl == std::string::npos) break;
        start = nl + 1;
    }
    const bool continues = chunk.empty() || chunk[0] != '\n';
    // A table cell resets the log's line (LogLinePosY = FLT_MAX): text in a
    // row is at the row's top.
    const auto known = [&](float y, float* out) {
        if (y < FLT_MAX * 0.5f) { *out = y; return true; }
        ImGuiTable* t = p.ctx->CurrentTable;
        if (t && t->InnerWindow == w && t->IsInsideRow) { *out = t->RowPosY1; return true; }
        return false;
    };
    for (size_t i = 0; i < lines.size(); ++i) {
        const std::string text = clean(lines[i]);
        if (text.empty()) continue;
        Elem e;
        e.type = Elem::Text;
        e.text = text;
        e.window = wc;
        e.modal = modal;
        if (text.compare(0, 4, "--- ") == 0) {  // SeparatorText (a section)
            e.type = Elem::Heading;
            e.text = trim(text.substr(4));
        } else if (lines.size() == 1 || i + 1 == lines.size()) {
            e.y_known = known(y_end, &e.y);
        } else if (i == 0 && continues) {
            e.y_known = known(y_start, &e.y);
        }
        p.elems.push_back(e);
    }
}

// An item that never reported ItemInfo (a combo, a separator, a table
// header, a child window): its own text is the decoration it logged first.
std::string split_own(const Item& it, std::string& chunk) {
    size_t i = 0;
    while (i < chunk.size() && (chunk[i] == '\n' || chunk[i] == ' ')) ++i;
    size_t end = std::string::npos;
    if (i < chunk.size() && chunk[i] == '{') {
        const size_t close = chunk.find('}', i);
        if (close != std::string::npos) end = close + 1;
    } else if (chunk.compare(i, 3, "---") == 0 || (it.header && i < chunk.size())) {
        end = chunk.find('\n', i);
        if (end == std::string::npos) end = chunk.size();
    }
    if (end == std::string::npos) return {};
    std::string own = chunk.substr(i, end - i);
    chunk.erase(0, end);
    return own;
}

void clear_activation(Pass& p) {
    if (!p.activated) return;
    p.ctx->NavActivateId = p.ctx->NavActivateDownId = p.ctx->NavActivatePressedId = 0;
    p.ctx->NavActivateFlags = 0;
    p.activated = false;
}

void flush(Pass& p, ImGuiWindow* text_window) {
    float y0 = 0, y1 = 0;
    std::string chunk = take(p, &y0, &y1);
    if (p.open >= 0) {
        Item& it = p.items[size_t(p.open)];
        p.open = -1;
        it.own += split_own(it, chunk);
        clear_activation(p);
    }
    if (!chunk.empty()) add_text(p, chunk, y0, y1, text_window);
}

void on_item_add(ImGuiContext* ctx, ImGuiID id, const ImRect& bb, const ImGuiLastItemData* data) {
    Pass* p = g_pass;
    if (!p || ctx != p->ctx || !p->logging) return;
    ImGuiWindow* w = ctx->CurrentWindow;
    if (!data) {  // a window begins: what came before is the last window's
        flush(*p, p->last_window);
        p->last_window = w;
        return;
    }
    flush(*p, w);
    p->last_window = w;
    Item it;
    const int wc = window_class(*p, w, &it.modal);
    it.id = id;
    it.occ = p->occ[id]++;
    it.y0 = bb.Min.y;
    it.y1 = bb.Max.y;
    it.disabled = (data->ItemFlags & ImGuiItemFlags_Disabled) != 0;
    it.window = wc;
    it.helper_combo = id == p->next_combo;
    if (it.helper_combo) p->next_combo = 0;
    if (ImGuiTable* t = ctx->CurrentTable; t && wc == kPage && t->InnerWindow == w) {
        it.header = (t->RowFlags & ImGuiTableRowFlags_Headers) != 0;
        it.col = t->CurrentColumn;
        it.table = t->ID;
    }
    if (wc == kComboPopup) it.combo = p->last_page_item;
    const int index = int(p->items.size());
    if (wc == kPage) p->last_page_item = index;
    if (id == p->target && it.occ == p->target_occ && !it.disabled) {
        // As if A were pressed on it (ImGui's own controller activation).
        ctx->NavActivateId = ctx->NavActivateDownId = ctx->NavActivatePressedId = id;
        ctx->NavActivateFlags = p->target_flags;
        p->activated = true;
        p->target_hit = true;
    }
    p->items.push_back(std::move(it));
    p->open = index;
    if (wc == kPage || wc == kModal) {
        Elem e;
        e.type = Elem::ItemRef;
        e.item = index;
        e.window = wc;
        e.modal = p->items.back().modal;
        p->elems.push_back(e);
    }
}

void on_item_info(ImGuiContext* ctx, ImGuiID id, const char* label, ImGuiItemStatusFlags flags) {
    Pass* p = g_pass;
    if (!p || ctx != p->ctx || !p->logging) return;
    if (p->open < 0 || p->items[size_t(p->open)].id != id) return;  // a window's own
    Item& it = p->items[size_t(p->open)];
    float y0 = 0, y1 = 0;
    it.own += take(*p, &y0, &y1);
    it.info = true;
    it.status = flags;
    it.label = label ? label : "";
    p->open = -1;
    clear_activation(*p);
}

// ---- rows and the description ------------------------------------------------

enum Kind { kNone, kButton, kToggle, kChoice, kSlider, kTree, kInput };

bool is_combo(const Item& it) {
    return it.helper_combo || !it.options.empty() || (!it.info && !it.own.empty() && it.own[0] == '{');
}

Kind kind_of(const Item& it) {
    if (it.window == kComboPopup) return kNone;
    if (it.slider) return kSlider;
    if (is_combo(it)) return kChoice;
    if (!it.info) return kNone;
    if (it.status & kOpenable) return kTree;
    if (it.status & kCheckable) return kToggle;
    if (it.status & kInputable) return kInput;
    return kButton;
}

std::string braces(const std::string& own) {
    const size_t a = own.find('{'), b = own.rfind('}');
    if (a == std::string::npos || b == std::string::npos || b <= a) return {};
    return trim(own.substr(a + 1, b - a - 1));
}

std::string field(std::string s) {
    for (char& c : s)
        if (c == '\x1e' || c == '\x1f' || c == '\n' || c == '\r' || c == '\t') c = ' ';
    return s;
}

struct Row {
    enum Type { Heading, Text, Controls, Header, Tabs } type = Text;
    std::string label, caption, modal;
    std::vector<int> controls;
    std::vector<std::pair<int, std::string>> headers;
    std::vector<std::string> names;
    int selected = 0, window = kPage;
    float y0 = 0, y1 = 0;
    bool y_known = false;
};

std::string describe(const Pass& p, int page_id, const char* title, bool armed) {
    const float line = p.ctx->FontSize > 0 ? p.ctx->FontSize : 13.0f;
#if defined(GSR_BOTTOM_PAGES_STANDALONE)
    if (std::getenv("BP_DUMP"))
        for (const Elem& e : p.elems)
            std::fprintf(stderr, "elem %d '%s' y=%.1f known=%d item=%d %s\n", int(e.type), e.text.c_str(), e.y,
                         int(e.y_known), e.item, e.item >= 0 ? (std::to_string(p.items[size_t(e.item)].y0) + "-" +
                         std::to_string(p.items[size_t(e.item)].y1) + " own='" + p.items[size_t(e.item)].own + "'").c_str() : "");
#endif
    std::vector<Row> rows;
    std::string skip;  // a panel title's own text line, already a heading
    Row* cur = nullptr;
    auto start = [&](Row::Type type, int window, const std::string& modal) -> Row& {
        rows.emplace_back();
        rows.back().type = type;
        rows.back().window = window;
        rows.back().modal = modal;
        cur = &rows.back();
        return rows.back();
    };
    auto overlaps = [&](float a0, float a1) {
        return cur && cur->y_known && a0 < cur->y1 && a1 > cur->y0;
    };
    for (const Elem& e : p.elems) {
        switch (e.type) {
        case Elem::Heading: {
            Row& r = start(Row::Heading, e.window, e.modal);
            r.label = e.text;
            // A panel prints its title after naming it; a section's own
            // first setting may share its name ("Colours").
            skip = e.panel ? e.text : std::string();
            cur = nullptr;
            break;
        }
        case Elem::Tabs: {
            Row& r = start(Row::Tabs, e.window, e.modal);
            r.names = e.names;
            r.selected = e.selected;
            cur = nullptr;
            break;
        }
        case Elem::Caption:
            if (!rows.empty()) {
                Row& r = rows.back();
                r.caption += (r.caption.empty() ? "" : " ") + e.text;
            }
            break;
        case Elem::Text: {
            if (!skip.empty() && e.text == skip) { skip.clear(); break; }
            skip.clear();
            if (e.y_known && cur && cur->window == e.window && cur->type != Row::Header &&
                overlaps(e.y, e.y + line)) {
                cur->label += (cur->label.empty() ? "" : " ") + e.text;
            } else {
                Row& r = start(Row::Text, e.window, e.modal);
                r.label = e.text;
                r.y_known = e.y_known;
                r.y0 = e.y;
                r.y1 = e.y + line;
            }
            break;
        }
        case Elem::ItemRef: {
            skip.clear();
            const Item& it = p.items[size_t(e.item)];
            if (it.header) {
                if (!(cur && cur->type == Row::Header && overlaps(it.y0, it.y1))) {
                    Row& r = start(Row::Header, e.window, e.modal);
                    r.y_known = true;
                    r.y0 = it.y0;
                    r.y1 = it.y1;
                }
                cur->headers.push_back({it.col, it.info ? visible(it.label.c_str()) : clean(it.own)});
                break;
            }
            const Kind k = kind_of(it);
            if (k == kNone) {
                if (it.own.compare(0, 3, "---") == 0) {
                    Row& r = start(Row::Heading, e.window, e.modal);
                    r.label = trim(it.own.substr(3));
                    cur = nullptr;
                }
                break;
            }
            if (!(cur && cur->window == e.window && cur->type != Row::Header &&
                  cur->type != Row::Heading && overlaps(it.y0, it.y1))) {
                Row& r = start(Row::Controls, e.window, e.modal);
                r.y_known = true;
                r.y0 = it.y0;
                r.y1 = it.y1;
            }
            cur->type = Row::Controls;
            cur->controls.push_back(e.item);
            cur->y0 = std::min(cur->y0, it.y0);
            cur->y1 = std::max(cur->y1, it.y1);
            break;
        }
        }
    }

    // A short line over a row of controls with no label of its own is that
    // row's label ("Walking character" over its list, "Coins: 100" over its box).
    for (size_t i = 0; i + 1 < rows.size(); ++i) {
        Row& text = rows[i];
        Row& next = rows[i + 1];
        if (text.type == Row::Text && text.caption.empty() && text.label.size() <= 32 &&
            next.type == Row::Controls && next.label.empty() && next.window == text.window) {
            next.label = text.label;
            rows.erase(rows.begin() + long(i));
        }
    }

    std::string out;
    auto rec = [&](std::initializer_list<std::string> fields) {
        bool first = true;
        for (const std::string& f : fields) {
            if (!first) out += '\x1f';
            out += field(f);
            first = false;
        }
        out += '\x1e';
    };
    rec({"P", "0", std::to_string(page_id), title ? title : "", armed ? "1" : "0"});
    std::string modal_open;
    for (const Row& r : rows) {
        if (r.window == kModal && modal_open != r.modal) {
            modal_open = r.modal;
            rec({"M", r.modal});
        }
        const std::string w = std::to_string(r.window);
        switch (r.type) {
        case Row::Heading: rec({"H", r.label, w}); break;
        case Row::Text:
            rec({"T", r.label, w});
            if (!r.caption.empty()) rec({"T", r.caption, w});
            break;
        case Row::Tabs: {
            out += "TABS\x1f" + std::to_string(r.selected);
            for (const std::string& n : r.names) out += "\x1f" + field(n);
            out += '\x1e';
            break;
        }
        case Row::Header: {
            out += "HDR\x1f" + w;
            for (const auto& h : r.headers) out += "\x1f" + std::to_string(h.first) + "\x1f" + field(h.second);
            out += '\x1e';
            break;
        }
        case Row::Controls: {
            rec({"R", w, r.label, r.caption, std::to_string(r.controls.size())});
            for (int index : r.controls) {
                const Item& it = p.items[size_t(index)];
                const std::string key = key_of(it.id, it.occ);
                const std::string on = it.disabled ? "0" : "1";
                const std::string col = std::to_string(it.col);
                std::string text = visible(it.label.c_str());
                switch (kind_of(it)) {
                case kSlider: {
                    char v[32], lo[32], hi[32], st[32];
                    std::snprintf(v, sizeof v, "%.6g", it.value);
                    std::snprintf(lo, sizeof lo, "%.6g", it.lo);
                    std::snprintf(hi, sizeof hi, "%.6g", it.hi);
                    std::snprintf(st, sizeof st, "%.6g", it.step);
                    rec({"K", "s", key, on, braces(it.own), col, v, lo, hi, st, it.integer ? "1" : "0"});
                    break;
                }
                case kChoice: {
                    const auto cached = g_option_cache.find(key);
                    const std::vector<Option>& options = it.options.empty() &&
                        cached != g_option_cache.end() ? cached->second : it.options;
                    std::string current = braces(it.own);
                    for (const Option& o : options)
                        if (o.selected) current = o.label;
                    const bool raw = !it.helper_combo;
                    rec({"K", "c", key, on, current, col, raw ? "1" : "0",
                         raw && !it.options.empty() ? "1" : "0", std::to_string(options.size())});
                    for (const Option& o : options) rec({"O", o.key, o.label, o.selected ? "1" : "0"});
                    break;
                }
                case kToggle:
                    rec({"K", "t", key, on, text, col, (it.status & kChecked) ? "1" : "0"});
                    break;
                case kTree:
                    rec({"K", "n", key, on, text, col, (it.status & kOpened) ? "1" : "0"});
                    break;
                case kInput:
                    rec({"K", "i", key, on, braces(it.own), col});
                    break;
                default:
                    rec({"K", "b", key, on, text, col});
                    break;
                }
            }
            break;
        }
        }
    }
    return out;
}

void apply_action(Pass& p, const std::string& action) {
    char verb[16] = {0}, key[48] = {0};
    double value = 0;
    const int n = std::sscanf(action.c_str(), "%15s %47s %lf", verb, key, &value);
    if (n < 1) return;
    const std::string v = verb;
    if (v == "back") {
        std::lock_guard<std::mutex> lock(g_lock);
        g_back = true;
    } else if (v == "close") {
        g_close_popups = true;
        g_raw_open.clear();
    } else if (v == "tab" && n >= 2) {
        p.tab_target = std::atoi(key);
    } else if (v == "press" && n >= 2 && parse_key(key, &p.target, &p.target_occ)) {
        if (g_raw_combos.count(key)) {
            g_raw_open = key;           // a game's combo: keep it open
            g_close_popups = true;      // after closing any other
        }
    } else if (v == "slide" && n >= 3 && parse_key(key, &p.slide_target, &p.slide_occ)) {
        p.slide_value = value;
    }
}

}  // namespace

bool recording() { return g_pass && g_pass->logging; }

void record(int page_id, const char* title, bool armed, DrawFn draw, void* user) {
    ImGuiContext* main = ImGui::GetCurrentContext();
    if (!main || !draw) return;
    if (page_id != g_last_page) {
        g_option_cache.clear();
        g_raw_combos.clear();
        g_raw_open.clear();
        g_last_page = page_id;
    }
    ImFontAtlas* fonts = main->IO.Fonts;
    if (!fonts || !fonts->IsBuilt()) return;
    if (!g_ctx) {
        g_ctx = ImGui::CreateContext(fonts);
        ImGui::SetCurrentContext(g_ctx);
        ImGuiIO& io = ImGui::GetIO();
        io.IniFilename = nullptr;
        io.LogFilename = nullptr;
        io.ConfigFlags = ImGuiConfigFlags_None;
        ImGui::SetCurrentContext(main);
        gsr_imgui_item_add = on_item_add;
        gsr_imgui_item_info = on_item_info;
    }
    const bool fonts_locked = fonts->Locked;
    const ImVec2 size(main->IO.DisplaySize.x > 0 ? main->IO.DisplaySize.x : 1280.0f, 30000.0f);
    const ImGuiStyle style = main->Style;
    const float font_scale = main->IO.FontGlobalScale;
    ImFont* font_default = main->IO.FontDefault;
    ImGui::SetCurrentContext(g_ctx);
    {
        ImGuiIO& io = ImGui::GetIO();
        io.DisplaySize = size;
        io.DeltaTime = 1.0f / 60.0f;
        io.FontGlobalScale = font_scale;
        io.FontDefault = font_default;
        ImGui::GetStyle() = style;
    }
    g_ctx->TestEngineHookItems = true;

    Pass pass;
    pass.ctx = g_ctx;
    std::string action;
    {
        std::lock_guard<std::mutex> lock(g_lock);
        if (!g_actions.empty()) {
            action = g_actions.front();
            g_actions.pop_front();
        }
    }
    if (!action.empty()) apply_action(pass, action);

    ImGui::NewFrame();
    // Nothing a pass pressed stays held into the next one.
    ImGui::ClearActiveID();
    if (g_close_popups) {
        ImGui::ClosePopupsExceptModals();
        g_close_popups = false;
    }
    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(size);
    ImGui::Begin("##BottomPage", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoSavedSettings |
                 ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBackground);
    pass.page_window = ImGui::GetCurrentWindow();
    pass.last_window = pass.page_window;
    ImGui::LogToBuffer(0);
    pass.mark = static_cast<size_t>(g_ctx->LogBuffer.size());
    pass.last_y = g_ctx->LogLinePosY;
    pass.logging = true;
    g_pass = &pass;
    draw(user);
    flush(pass, ImGui::GetCurrentWindow());
    pass.logging = false;
    g_pass = nullptr;
    ImGui::LogFinish();
    ImGui::End();
    ImGui::EndFrame();
    g_ctx->TestEngineHookItems = false;
    ImGui::SetCurrentContext(main);
    fonts->Locked = fonts_locked;

    // What the next pass needs to know: the game's combos, and the options of
    // the helpers' (opened every pass, unless a game's combo is open).
    g_raw_combos.clear();
    bool raw_still_open = false;
    for (size_t i = 0; i < pass.items.size(); ++i) {
        Item& it = pass.items[i];
        if (it.window == kComboPopup && it.combo >= 0 && size_t(it.combo) < pass.items.size()) {
            Item& owner = pass.items[size_t(it.combo)];
            owner.options.push_back({key_of(it.id, it.occ), visible(it.label.c_str()),
                                     it.selected || (it.status & kChecked) != 0});
        }
    }
    for (Item& it : pass.items) {
        if (it.window == kComboPopup || !is_combo(it) || it.helper_combo) continue;
        bool any = false;
        for (const Option& o : it.options) any |= o.selected;
        const std::string preview = braces(it.own);
        for (Option& o : it.options)
            if (!any && o.label == preview) { o.selected = true; any = true; }
    }
    for (const Item& it : pass.items) {
        if (it.window == kComboPopup || !is_combo(it)) continue;
        const std::string key = key_of(it.id, it.occ);
        if (it.helper_combo) {
            if (!it.options.empty()) g_option_cache[key] = it.options;
        } else {
            g_raw_combos.insert(key);
            if (key == g_raw_open && !it.options.empty()) raw_still_open = true;
        }
    }
    if (!raw_still_open) g_raw_open.clear();

    const std::string text = describe(pass, page_id, title, armed);
    if (text != g_last_text) {
        g_last_text = text;
        std::lock_guard<std::mutex> lock(g_lock);
        ++g_serial;
        // The serial in the P record.
        const size_t a = text.find('\x1f');
        const size_t b = a == std::string::npos ? a : text.find('\x1f', a + 1);
        g_published = a == std::string::npos || b == std::string::npos ? text
            : text.substr(0, a + 1) + std::to_string(g_serial) + text.substr(b);
    }
}

void closed() {
    if (g_last_page == -1 && g_last_text.empty()) return;
    g_last_page = -1;
    g_last_text.clear();
    g_option_cache.clear();
    g_raw_combos.clear();
    g_raw_open.clear();
    std::lock_guard<std::mutex> lock(g_lock);
    g_published.clear();
    g_actions.clear();
    g_back = false;
}

bool take_back() {
    std::lock_guard<std::mutex> lock(g_lock);
    const bool back = g_back;
    g_back = false;
    return back;
}

void caption(const char* text) {
    if (!recording() || !text || !*text) return;
    flush(*g_pass, ImGui::GetCurrentWindow());
    Elem e;
    e.type = Elem::Caption;
    e.text = text;
    e.window = window_class(*g_pass, ImGui::GetCurrentWindow(), &e.modal);
    g_pass->elems.push_back(e);
}

void heading(const char* text) {
    if (!recording() || !text || !*text) return;
    flush(*g_pass, ImGui::GetCurrentWindow());
    Elem e;
    e.type = Elem::Heading;
    e.text = text;
    e.panel = true;
    e.window = window_class(*g_pass, ImGui::GetCurrentWindow(), &e.modal);
    g_pass->elems.push_back(e);
}

bool slider(ImGuiID id, double* value, double lo, double hi, double step, bool integer) {
    if (!recording()) return false;
    Pass& p = *g_pass;
    Item* it = nullptr;
    for (size_t i = p.items.size(); i-- > 0;)
        if (p.items[i].id == id) { it = &p.items[i]; break; }
    if (!it) return false;
    it->slider = true;
    it->value = *value;
    it->lo = lo;
    it->hi = hi;
    it->step = step > 0 ? step : 1;
    it->integer = integer;
    if (p.slide_target != id || p.slide_occ != it->occ || it->disabled) return false;
    p.slide_target = 0;
    double v = p.slide_value < lo ? lo : p.slide_value > hi ? hi : p.slide_value;
    if (integer) v = double(static_cast<long long>(v + (v < 0 ? -0.5 : 0.5)));
    if (v == *value) return false;
    *value = v;
    it->value = v;
    return true;
}

void combo_ahead(const char* imgui_id) {
    if (!recording() || !imgui_id) return;
    ImGuiWindow* w = ImGui::GetCurrentWindow();
    const ImGuiID id = w->GetID(imgui_id);
    g_pass->next_combo = id;
    if (!g_raw_open.empty()) return;  // a game's list is open: leave it so
    ImGui::OpenPopupEx(ImHashStr("##ComboPopup", 0, id), ImGuiPopupFlags_None);
}

void option(bool selected) {
    if (!recording() || g_pass->items.empty()) return;
    Item& it = g_pass->items.back();
    if (it.window == kComboPopup) it.selected = selected;
}

void tabs(const char* const* names, int count, int* selected) {
    if (!recording() || !names || !selected) return;
    Pass& p = *g_pass;
    flush(p, ImGui::GetCurrentWindow());
    if (p.tab_target >= 0 && p.tab_target < count) *selected = p.tab_target;
    p.tab_target = -1;
    Elem e;
    e.type = Elem::Tabs;
    for (int i = 0; i < count; ++i) e.names.push_back(names[i] ? names[i] : "");
    e.selected = *selected;
    p.elems.push_back(e);
}

std::string page() {
    std::lock_guard<std::mutex> lock(g_lock);
    return g_published;
}

void act(const std::string& action) {
    std::lock_guard<std::mutex> lock(g_lock);
    if (g_published.empty() && action != "back") return;
    if (g_actions.size() < 16) g_actions.push_back(action);
}

void set_java_ready(bool on) {
    g_java_ready.store(on);
    g_java_polled.store(now_ms());
}

bool java_ready() {
    return g_java_ready.load() && now_ms() - g_java_polled.load() < 1000;
}

// Desktop tests (no Java): GSR_BOTTOM_PAGES_PAGE=<ConfigPage id> records that
// page every frame; GSR_BOTTOM_PAGES_DUMP=<dir> gets each new description as
// <dir>/page-<n>.txt, one record a line, and <dir>/actions feeds act() one
// line a frame ("wait N" skips N frames).
int test_page() {
#if defined(__ANDROID__)
    return -1;
#else
    static const int page = [] {
        const char* p = std::getenv("GSR_BOTTOM_PAGES_PAGE");
        return p && *p ? std::atoi(p) : -1;
    }();
    return page;
#endif
}

void test_frame() {
    static const char* dir = std::getenv("GSR_BOTTOM_PAGES_DUMP");
    if (!dir || test_page() < 0) return;
    static std::vector<std::string> lines;
    static size_t next = 0;
    static int wait = 0;
    static bool loaded = false;
    static std::string last;
    if (!loaded) {
        loaded = true;
        if (FILE* f = std::fopen((std::string(dir) + "/actions").c_str(), "r")) {
            char buf[256];
            while (std::fgets(buf, sizeof buf, f)) {
                std::string l = buf;
                while (!l.empty() && (l.back() == '\n' || l.back() == '\r')) l.pop_back();
                if (!l.empty()) lines.push_back(l);
            }
            std::fclose(f);
        }
    }
    const std::string now = page();
    if (now != last) {
        last = now;
        static int n = 0;
        if (FILE* f = std::fopen((std::string(dir) + "/page-" + std::to_string(n++) + ".txt").c_str(), "w")) {
            for (char c : now) {
                if (c == '\x1e') std::fputc('\n', f);
                else if (c == '\x1f') std::fputs(" | ", f);
                else std::fputc(c, f);
            }
            std::fclose(f);
        }
    }
    if (wait > 0) { --wait; return; }
    if (next < lines.size()) {
        const std::string& l = lines[next++];
        if (l.compare(0, 5, "wait ") == 0) wait = std::atoi(l.c_str() + 5);
        else {
            std::fprintf(stderr, "[bottom-pages] act %s\n", l.c_str());
            act(l);
        }
    }
}

}  // namespace gbarecomp::bottom_pages

#else  // no ImGui: no pages to show

namespace gbarecomp::bottom_pages {
void record(int, const char*, bool, DrawFn, void*) {}
bool recording() { return false; }
void closed() {}
bool take_back() { return false; }
void caption(const char*) {}
void heading(const char*) {}
bool slider(ImGuiID, double*, double, double, double, bool) { return false; }
void combo_ahead(const char*) {}
void option(bool) {}
void tabs(const char* const*, int, int*) {}
std::string page() { return {}; }
void act(const std::string&) {}
void set_java_ready(bool) {}
bool java_ready() { return false; }
int test_page() { return -1; }
void test_frame() {}
}  // namespace gbarecomp::bottom_pages

#endif
