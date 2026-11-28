// slikui/widgets/menus.hpp - Menu, MenuItem, MenuBar, shortcut labels.
//
// Menus are BORROWED popups: build them once (a MenuBar owns its menus; a
// standalone Menu is app-owned, e.g. as a widget's context menu) and opening
// pushes the existing object onto Context's popup stack. Nothing is cloned, so
// checkmark state read through callbacks stays live across opens.
//
// Popup-stack rules (see Context): opening a submenu closes its sibling
// submenus; clicking elsewhere in the parent menu closes the open submenu;
// Escape unwinds one level per press; click outside every popup closes all.
#pragma once

#include "slikui/context.hpp"
#include "slikui/style/anim.hpp"
#include "slikui/widgets/containers.hpp"
#include "slikui/widgets/env.hpp"
#include "slikui/widgets/widget.hpp"

#include <cctype>
#include <cstdio>
#include <cstring>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace slikui {

// Human-readable shortcut hint for menus and tooltips: "Ctrl+Shift+S",
// "Cmd+S", "Alt+Left". Plain ASCII on every platform, so it renders with any
// font and prints on any console. Complements Context::add_shortcut, which
// fires actions.
inline std::string shortcut_label(Key key, unsigned mods) {
    std::string out;
    if (mods & ModCtrl) out += "Ctrl+";
    if (mods & ModSuper) out += "Cmd+";
    if (mods & ModAlt) out += "Alt+";
    if (mods & ModShift) out += "Shift+";
    int k = int(key);
    if (k >= int(Key::A) && k <= int(Key::Z)) {
        out += char('A' + k - int(Key::A));
        return out;
    }
    if (k >= int(Key::Num0) && k <= int(Key::Num9)) {
        out += char('0' + k - int(Key::Num0));
        return out;
    }
    if (k >= int(Key::Kp0) && k <= int(Key::Kp9)) {
        out += "Num";
        out += char('0' + k - int(Key::Kp0));
        return out;
    }
    switch (key) {
    case Key::Enter: out += "Enter"; break;
    case Key::Escape: out += "Esc"; break;
    case Key::Space: out += "Space"; break;
    case Key::Tab: out += "Tab"; break;
    case Key::Backspace: out += "Bksp"; break;
    case Key::Delete: out += "Del"; break;
    case Key::Left: out += "Left"; break;
    case Key::Right: out += "Right"; break;
    case Key::Up: out += "Up"; break;
    case Key::Down: out += "Down"; break;
    case Key::Home: out += "Home"; break;
    case Key::End: out += "End"; break;
    case Key::PageUp: out += "PgUp"; break;
    case Key::PageDown: out += "PgDn"; break;
    case Key::Insert: out += "Ins"; break;
    case Key::Apostrophe: out += "'"; break;
    case Key::Comma: out += ","; break;
    case Key::Minus: out += "-"; break;
    case Key::Period: out += "."; break;
    case Key::Slash: out += "/"; break;
    case Key::Equal: out += "="; break;
    case Key::LeftBracket: out += "["; break;
    case Key::RightBracket: out += "]"; break;
    case Key::Backslash: out += "\\"; break;
    case Key::Semicolon: out += ";"; break;
    case Key::Grave: out += "`"; break;
    case Key::KpDecimal: out += "Num."; break;
    case Key::KpDivide: out += "Num/"; break;
    case Key::KpMultiply: out += "Num*"; break;
    case Key::KpSubtract: out += "Num-"; break;
    case Key::KpAdd: out += "Num+"; break;
    case Key::KpEqual: out += "Num="; break;
    default:
        if (k >= int(Key::F1) && k <= int(Key::F12))
            out += "F" + std::to_string(k - int(Key::F1) + 1);
        break;
    }
    return out;
}

// `label` with Apple-style shortcut symbols (command, control, option,
// shift, arrows: U+2318, U+2303, U+2325, U+21E7, U+2190..U+2193) spelled
// out as ASCII ("Ctrl+Shift+S", "Cmd+Alt+Left"), so a hint written with them
// never needs the glyphs. Plain text passes through unchanged. `font` is
// unused (kept for API compatibility: labels are always spelled out).
inline std::string fit_shortcut_label(const text::Font& /*font*/, std::string label) {
    struct Sub {
        const char* utf8; // the symbol's UTF-8 bytes
        const char* text;
    };
    static constexpr Sub subs[] = {{"\xE2\x8C\x98", "Cmd+"},   // U+2318
                                   {"\xE2\x8C\x83", "Ctrl+"},  // U+2303
                                   {"\xE2\x8C\xA5", "Alt+"},   // U+2325
                                   {"\xE2\x87\xA7", "Shift+"}, // U+21E7
                                   {"\xE2\x86\x90", "Left"},   // U+2190
                                   {"\xE2\x86\x92", "Right"},  // U+2192
                                   {"\xE2\x86\x91", "Up"},     // U+2191
                                   {"\xE2\x86\x93", "Down"}};  // U+2193
    for (const Sub& s : subs) {
        const std::size_t n = std::strlen(s.utf8);
        for (std::size_t at = label.find(s.utf8); at != std::string::npos;
             at = label.find(s.utf8, at))
            label.replace(at, n, s.text);
    }
    return label;
}

// Kept for API compatibility: identical to shortcut_label(key, mods).
inline std::string shortcut_label(Key key, unsigned mods, const text::Font& font) {
    return fit_shortcut_label(font, shortcut_label(key, mods));
}

// ---------------------------------------------------------------------------
// MenuItem - one row of a Menu: label, optional checkmark, right-aligned
// shortcut hint, optional submenu (owned; pushed as its own popup on
// hover/click), disabled state.
// ---------------------------------------------------------------------------
class MenuItem : public Widget {
public:
    MenuItem(std::string label, std::function<void()> action, std::string hint = {},
             bool enabled = true, std::string widget_id = {})
        : Widget(std::move(widget_id)), label_(std::move(label)),
          action_(std::move(action)), hint_(std::move(hint)), enabled_(enabled) {}

    MenuItem& set_enabled(bool on) { enabled_ = on; return *this; }
    bool enabled() const { return enabled_; }
    // Checkmark state is read through a callback at paint time, so it stays
    // live however the app mutates its state.
    MenuItem& set_checked_fn(std::function<bool()> f) {
        checked_fn_ = std::move(f);
        return *this;
    }
    bool checked() const { return checked_fn_ && checked_fn_(); }
    // Non-owning: the parent Menu (or the app, for borrowed submenus) keeps
    // the Menu alive.
    void set_submenu(Menu* sub) { submenu_ = sub; }
    Menu* submenu() { return submenu_; }

    Size measure(const Constraints& c) override {
        refresh();
        float inv = 1.f / ui_scale();
        float w = text_x() + lays_.label.size.w * inv;
        if (!hint_.empty()) w += 24 + lays_.hint.size.w * inv;
        if (submenu_) w += 16;
        w += 12;
        float h = std::fmax(lays_.label.line_height * inv, 16.f) + 9.f;
        return c.clamp({w, h});
    }

    void paint(const PaintEnv& env) const override {
        refresh();
        const Theme& t = env.theme;
        float inv = 1.f / ui_scale();
        if (enabled_ && hover_.value > 0)
            env.list.rect(bounds,
                          t.surface_alt.lerp(t.hover(t.surface_alt), hover_.value), 4);
        float cy = bounds.center().y;
        if (checked()) {
            Color mark = enabled_ ? t.accent : t.text_dim;
            env.list.line({bounds.x + 11, cy}, {bounds.x + 15, cy + 4}, mark, 2);
            env.list.line({bounds.x + 15, cy + 4}, {bounds.x + 22, cy - 5}, mark, 2);
        }
        float tx = bounds.x + text_x();
        paint_text(env, lays_.label, {tx, cy - lays_.label.size.h * inv * .5f},
                   enabled_ ? t.text : t.text_dim, inv);
        if (!hint_.empty()) {
            float hx = bounds.right() - (submenu_ ? 28.f : 12.f) - lays_.hint.size.w * inv;
            paint_text(env, lays_.hint, {hx, cy - lays_.hint.size.h * inv * .5f},
                       t.text_dim.faded(enabled_ ? 1.f : .4f), inv);
        }
        if (submenu_) {
            float cx = bounds.right() - 14;
            Color mark = enabled_ ? t.text_dim : t.text_dim.faded(.4f);
            env.list.line({cx - 2, cy - 4}, {cx + 2, cy}, mark, 2);
            env.list.line({cx + 2, cy}, {cx - 2, cy + 4}, mark, 2);
        }
    }

    bool on_event(const Event& e) override {
        switch (e.type) {
        case Event::Type::MouseLeave:
            // Moves stop arriving once the pointer is over another widget.
            hover_.target = 0.f;
            return false;
        case Event::Type::MouseMove: {
            bool over = bounds.contains(e.pos);
            hover_.target = over && enabled_ ? 1.f : 0.f;
            if (over && enabled_) note_hovered(); // keys continue from here
            if (over && enabled_ && submenu_ && !submenu_open())
                open_submenu(); // defined after Menu (needs the complete type)
            return false;
        }
        case Event::Type::MousePress:
            if (e.button != MouseLeft || !bounds.contains(e.pos)) return false;
            if (!enabled_) return true; // swallow: disabled rows don't dismiss
            if (submenu_) {
                if (submenu_open()) close_submenu();
                else open_submenu();
                return true;
            }
            activate();
            return true;
        default:
            return false;
        }
    }

    void tick(Time t) override { hover_.advance(t.dt); }

    const char* widget_type() const override { return "MenuItem"; }

    const std::string& label() const { return label_; }
    // Run the item as if chosen: open its submenu with the first row
    // highlighted (keyboard), or run the action and close the menus.
    void activate();

    void theme_changed() override { valid_ = false; } // scale/font may have changed

    // Rows stretch to the menu's width (stretch_cross() defaults to true): one
    // hover-highlight width, right-aligned hints and chevrons in a column.


private:
    friend class Menu;

    // Label inset: a checkmark gutter only when some row of this menu is
    // checkable, else plain padding. Defined after Menu.
    float text_x() const;

    // Defined after Menu (Menu must be complete to convert Menu* to Widget&
    // for the Context popup-stack calls).
    void open_submenu();
    void close_submenu();
    bool submenu_open() const;
    Menu* owner_menu();
    void note_opened_from(Menu* m) { opened_from_ = m; }
    void note_hovered();

    void refresh() const {
        if (valid_ || !ctx) return;
        const Theme& t = ctx->theme();
        lays_.label = ctx->font().layout(label_, t.s(t.base_font_px));
        if (!hint_.empty())
            lays_.hint = ctx->font().layout(fit_shortcut_label(ctx->font(), hint_),
                                            t.s(t.small_font_px));
        valid_ = true;
    }

    struct Lays {
        text::TextLayout label, hint;
    };
    std::string label_, hint_;
    std::function<void()> action_;
    std::function<bool()> checked_fn_;
    Menu* submenu_ = nullptr; // non-owning (Menu pool or app-owned)
    Menu* opened_from_ = nullptr; // set while this item's submenu is open
    bool enabled_ = true;
    Anim hover_{0, 0, 15};
    mutable Lays lays_;
    mutable bool valid_ = false;
};

// ---------------------------------------------------------------------------
// Menu - vertical list of MenuItems inside a bordered panel. Build once, open
// many times: open_for() pushes this object onto the popup stack.
//
// Keyboard (an open menu gets key presses before the focused widget): Up/
// Down move the highlight (wrapping, skipping disabled rows), Home/End jump
// to the ends, a letter jumps to the next row starting with it, Enter/Space
// choose, Right opens a submenu, Left closes one, Escape closes the menu. In
// a MenuBar menu, Right/Left at the top level switch to the next/previous
// menu.
// ---------------------------------------------------------------------------
class Menu : public Panel {
public:
    explicit Menu(std::string title = {}, std::string widget_id = {})
        : Panel(std::move(widget_id)), title_(std::move(title)) {
        set_padding(4).set_gap(1);
    }

    const std::string& title() const { return title_; }
    Menu& set_min_width(float w) { min_width_ = w; return *this; }
    // Fired each time the menu is about to open - refresh enabled flags there
    // (checkmarks read live through MenuItem::set_checked_fn callbacks).
    Menu& on_open(std::function<void()> f) { on_open_ = std::move(f); return *this; }
    // Fired when the menu leaves the screen for any reason (item chosen,
    // click outside, Escape, another menu opened, focus lost), after the
    // event that closed it - reopening from here is safe. When one menu
    // replaces another, the new one's on_open runs first.
    Menu& on_close(std::function<void()> f) { on_close_ = std::move(f); return *this; }

    Menu& add_item(std::string label, std::function<void()> action,
                   std::string hint = {}, bool enabled = true) {
        add<MenuItem>(std::move(label), std::move(action), std::move(hint), enabled);
        return *this;
    }
    Menu& add_checkable(std::string label, std::function<bool()> is_checked,
                        std::function<void()> toggle, std::string hint = {},
                        bool enabled = true) {
        auto& it = add<MenuItem>(std::move(label), std::move(toggle), std::move(hint),
                                 enabled);
        it.set_checked_fn(std::move(is_checked));
        return *this;
    }
    // The submenu is owned by this Menu (C++ callers) and pushed as its own
    // popup when its item is hovered/clicked (right, or left at the edge).
    Menu& add_submenu(std::string label, std::unique_ptr<Menu> sub,
                      std::string hint = {}, bool enabled = true) {
        Menu& ref = *sub;
        owned_submenus_.push_back(std::move(sub));
        attach_submenu(label, ref, std::move(hint), enabled);
        return ref;
    }
    // Borrowed flavor: the caller keeps the submenu alive (Python bindings
    // use this - keep a reference to the Menu on the Python side).
    Menu& add_submenu(std::string label, Menu& sub, std::string hint = {},
                      bool enabled = true) {
        attach_submenu(label, sub, std::move(hint), enabled);
        return sub;
    }
    Menu& add_separator() {
        add<Divider>(true);
        return *this;
    }

    // The highlighted row (hovered, or picked with the keys), or null.
    MenuItem* active_item() const { return active_; }
    // Highlight the first / last enabled row (opening from the keyboard).
    void highlight_first() { set_active(step(nullptr, +1)); }
    void highlight_last() { set_active(step(nullptr, -1)); }

    // Open beside `anchor` (a MenuBar title or a parent-menu item) with menu
    // stack discipline: everything above the anchor's popup closes first.
    // The menu takes its Context from the anchor - standalone menus aren't
    // attached to any tree until first opened.
    void open_for(Widget& anchor, PopupDir dir = PopupDir::Below) {
        Context* c = ctx ? ctx : anchor.context();
        if (!c) return;
        if (on_open_) on_open_();
        c->close_popups_above(anchor);
        c->push_popup(*this, anchor, dir);
    }

    Size measure(const Constraints& c) override {
        Size s = Panel::measure(c);
        s.w = std::fmax(s.w, min_width_);
        return c.clamp(s);
    }

    bool on_event(const Event& e) override {
        if (e.type == Event::Type::PopupClosed) {
            // Borrowed menus are reopened later: don't come back with the
            // last-hovered row still lit (no ticks run while closed).
            for (auto& c : children)
                if (auto* it = dynamic_cast<MenuItem*>(c.get())) it->hover_ = Anim{0, 0, 15};
            if (opened_item_) opened_item_->note_opened_from(nullptr);
            opened_item_ = nullptr;
            active_ = nullptr;
            parent_item_ = nullptr;
            if (on_close_) on_close_();
            return true;
        }
        if (e.type == Event::Type::KeyPress) return on_key(e);
        if (e.type == Event::Type::TextInput) return true; // letters jump rows
        if (e.type == Event::Type::MouseMove && ctx && opened_item_ &&
            ctx->popup_open(opened_item_->submenu_) &&
            !opened_item_->bounds.contains(e.pos)) {
            // Cursor moved to a different row: close the open submenu.
            ctx->close_popups_above(*this);
            opened_item_->note_opened_from(nullptr);
            opened_item_ = nullptr;
        }
        if (e.type == Event::Type::MousePress && e.button == MouseLeft && ctx && opened_item_ &&
            ctx->popup_open(opened_item_->submenu_) &&
            bounds.contains(e.pos)) {
            // Click on this menu's dead area (padding, separator): the open
            // submenu closes; items manage their own clicks.
            ctx->close_popups_above(*this);
            opened_item_->note_opened_from(nullptr);
            opened_item_ = nullptr;
        }
        return false;
    }

    const char* widget_type() const override { return "Menu"; }

private:
    friend class MenuItem;
    friend class MenuBar;

    std::vector<MenuItem*> items() const {
        std::vector<MenuItem*> out;
        for (const auto& c : children)
            if (auto* it = dynamic_cast<MenuItem*>(c.get()); it && it->visible) out.push_back(it);
        return out;
    }
    // Next enabled row after `from` in direction `d` (wrapping); from null,
    // the first (d > 0) or last (d < 0). Null when no row is enabled.
    MenuItem* step(MenuItem* from, int d) const {
        std::vector<MenuItem*> v = items();
        const long n = long(v.size());
        long i = -1;
        for (long k = 0; k < n; ++k)
            if (v[size_t(k)] == from) i = k;
        if (i < 0) i = d > 0 ? -1 : n;
        for (long k = 0; k < n; ++k) {
            i = ((i + d) % n + n) % n;
            if (v[size_t(i)]->enabled()) return v[size_t(i)];
        }
        return nullptr;
    }
    void set_active(MenuItem* it) {
        active_ = it;
        for (MenuItem* m : items()) {
            float on = m == it ? 1.f : 0.f;
            m->hover_.target = on;
            m->hover_.value = on; // keyboard moves show at once
        }
    }
    bool on_key(const Event& e) {
        if (e.shortcut_mod()) return false; // chords bubble (shortcuts)
        switch (e.key) {
        case Key::Down: set_active(step(active_, +1)); return true;
        case Key::Up:   set_active(step(active_, -1)); return true;
        case Key::Home: highlight_first(); return true;
        case Key::End:  highlight_last(); return true;
        case Key::Enter:
        case Key::Space:
            if (active_ && active_->enabled()) active_->activate();
            return true;
        case Key::Right:
            if (active_ && active_->enabled() && active_->submenu_) active_->activate();
            else if (bar_step_ && !parent_item_) bar_step_(+1);
            return true;
        case Key::Left:
            if (parent_item_ && ctx) {
                MenuItem* item = parent_item_; // cleared by PopupClosed
                ctx->close_popups_above(*item);
            } else if (bar_step_) {
                bar_step_(-1);
            }
            return true;
        default:
            if (e.key >= Key::A && e.key <= Key::Z) {
                jump_to_letter(char('a' + (int(e.key) - int(Key::A))));
                return true;
            }
            if (e.key >= Key::F1 && e.key <= Key::F12) return false; // F10 closes, ...
            return true; // an open menu swallows other keys
        }
    }
    void jump_to_letter(char c) {
        std::vector<MenuItem*> v = items();
        const long n = long(v.size());
        long start = -1;
        for (long k = 0; k < n; ++k)
            if (v[size_t(k)] == active_) start = k;
        for (long k = 1; k <= n; ++k) {
            MenuItem* it = v[size_t(((start + k) % n + n) % n)];
            const std::string& l = it->label();
            if (it->enabled() && !l.empty() &&
                std::tolower(static_cast<unsigned char>(l[0])) == c) {
                set_active(it);
                return;
            }
        }
    }

    void note_submenu_open(MenuItem* item) {
        if (opened_item_ && opened_item_ != item && ctx &&
            ctx->popup_open(opened_item_->submenu_))
            ctx->close_popups_above(*this);
        if (opened_item_) opened_item_->note_opened_from(nullptr);
        opened_item_ = item;
        item->note_opened_from(this);
    }

    std::string title_;
    float min_width_ = 140.f;
    std::function<void()> on_open_, on_close_;
    std::vector<std::unique_ptr<Menu>> owned_submenus_;
    MenuItem* opened_item_ = nullptr; // item whose submenu is currently open
    MenuItem* active_ = nullptr;      // highlighted row (hover / keys)
    MenuItem* parent_item_ = nullptr; // while open as a submenu: its item
    std::function<void(int)> bar_step_; // set by MenuBar: Left/Right switch menus

    void attach_submenu(std::string& label, Menu& sub, std::string hint, bool enabled) {
        auto& it = add<MenuItem>(std::move(label), std::function<void()>{},
                                 std::move(hint), enabled);
        it.set_submenu(&sub);
    }
};

inline float MenuItem::text_x() const {
    if (parent)
        for (const auto& c : parent->children)
            if (auto* it = dynamic_cast<const MenuItem*>(c.get()); it && it->checked_fn_)
                return 32.f;
    return 12.f;
}

inline void MenuItem::open_submenu() {
    if (!ctx || !submenu_) return;
    if (Menu* m = owner_menu()) {
        m->note_submenu_open(this);
        ctx->close_popups_above(*m);
    }
    ctx->push_popup(*submenu_, *this, PopupDir::Right);
    submenu_->parent_item_ = this;
}

inline void MenuItem::activate() {
    if (!enabled_) return;
    if (submenu_) {
        if (!submenu_open()) open_submenu();
        submenu_->highlight_first();
        return;
    }
    if (action_) action_();
    if (ctx) ctx->close_popups();
}

inline void MenuItem::note_hovered() {
    if (Menu* m = owner_menu()) {
        if (m->active_ && m->active_ != this) m->active_->hover_.target = 0.f;
        m->active_ = this;
    }
}

inline void MenuItem::close_submenu() {
    if (!ctx || !submenu_) return;
    if (Menu* m = owner_menu()) ctx->close_popups_above(*m);
    else ctx->close_topmost_popup();
}

inline bool MenuItem::submenu_open() const {
    return ctx && ctx->popup_open(submenu_);
}

inline Menu* MenuItem::owner_menu() {
    for (Widget* p = parent; p; p = p->parent)
        if (auto* m = dynamic_cast<Menu*>(p)) return m;
    return nullptr;
}

// ---------------------------------------------------------------------------
// MenuBar - top strip of menu titles. Click a title to open its menu below it;
// with a menu already open, moving over another title switches to it.
//
// Keyboard: F10 opens the bar's menu from anywhere in its window (focus
// returns where it was once the menus close). The bar is also one Tab stop
// (the title last used). Left/Right move
// between titles; Down, Enter or Space open the menu with its first row
// highlighted, Up with its last. Inside an open menu, Left/Right switch to
// the neighbouring menu.
// ---------------------------------------------------------------------------
class MenuBar : public Row {
public:
    explicit MenuBar(std::string widget_id = {}) : Row(std::move(widget_id)) {
        set_gap(2);
    }

    // Creates the menu (owned by the bar) and its title button; fill the
    // returned Menu with items.
    Menu& add_menu(std::string title) {
        menus_.push_back(std::make_unique<Menu>(std::move(title)));
        Menu& m = *menus_.back();
        buttons_.push_back(&add<MenuButton>(this, &m));
        m.bar_step_ = [this, &m](int d) { step_menu(m, d); };
        return m;
    }

    Size measure(const Constraints& c) override {
        Size s = Row::measure(c);
        s.h = std::fmax(s.h, 26.f);
        return c.clamp(s);
    }

    // Fill behind the bar; transparent (the default) shows the window
    // background, like Toolbar.
    MenuBar& set_background(Color c) { background_ = c; return *this; }

    void paint(const PaintEnv& env) const override {
        if (background_.a > 0) env.list.rect(bounds, background_, 0);
        env.list.line({bounds.x, bounds.bottom() - 1},
                      {bounds.right(), bounds.bottom() - 1}, env.theme.border, 1);
    }

    const char* widget_type() const override { return "MenuBar"; }
    bool mouse_transparent() const override { return false; } // paints a bar

    // F10 (Context::open_menu_bar): open the Tab-stop title's menu - the
    // first, or the one last used - with focus on the title.
    bool activate_menu_bar() override {
        if (!ctx || buttons_.empty()) return false;
        MenuButton* b = tab_stop_ ? tab_stop_ : buttons_.front();
        ctx->close_popups();
        ctx->set_focus(b);
        b->open_menu();
        b->menu_->highlight_first();
        return true;
    }

    // Implementation detail, public only so Widget::add<MenuButton> can
    // instantiate (nested-private classes are inaccessible in the template).
    class MenuButton : public Widget {
    public:
        MenuButton(MenuBar* bar, Menu* menu) : bar_(bar), menu_(menu) {}

        bool open() const { return ctx && ctx->popup_open(menu_); }

        // One Tab stop for the whole bar: the title last used.
        bool focusable() const override { return bar_->tab_stop() == this; }

        Size measure(const Constraints& c) override {
            refresh();
            float inv = 1.f / ui_scale();
            return c.clamp({lay_.size.w * inv + 20.f,
                            std::fmax(lay_.line_height * inv + 8.f, 24.f)});
        }

        void paint(const PaintEnv& env) const override {
            refresh();
            const Theme& t = env.theme;
            float inv = 1.f / ui_scale();
            if (open())
                env.list.rect(bounds, t.surface_alt, t.radius);
            else if (hover_.value > 0)
                env.list.rect(bounds, t.surface_alt.lerp(t.hover(t.surface_alt),
                                                         hover_.value * .6f),
                              t.radius);
            paint_text(env, lay_, {bounds.x + 10,
                                   bounds.center().y - lay_.size.h * inv * .5f},
                       t.text, inv);
        }

        bool on_event(const Event& e) override {
            switch (e.type) {
            case Event::Type::MouseLeave:
                hover_.target = 0.f;
                return false;
            case Event::Type::MouseMove: {
                bool over = bounds.contains(e.pos);
                hover_.target = over ? 1.f : 0.f;
                // Hover-while-open: only when the topmost popup is a Menu, so
                // an unrelated context menu isn't swapped away.
                if (over && ctx && ctx->has_popups() && !open()) {
                    Widget* top = ctx->popup(ctx->popup_count() - 1);
                    if (dynamic_cast<Menu*>(top)) open_menu();
                }
                return false;
            }
            case Event::Type::MousePress:
                if (e.button == MouseLeft && bounds.contains(e.pos)) {
                    if (open()) ctx->close_popups();
                    else open_menu();
                    return true;
                }
                return false;
            case Event::Type::KeyPress:
                if (!focused) return false;
                switch (e.key) {
                case Key::Down:
                case Key::Enter:
                case Key::Space:
                    open_menu();
                    menu_->highlight_first();
                    return true;
                case Key::Up:
                    open_menu();
                    menu_->highlight_last();
                    return true;
                case Key::Right: bar_->step_focus(this, +1); return true;
                case Key::Left:  bar_->step_focus(this, -1); return true;
                default: return false;
                }
            default:
                return false;
            }
        }

        void tick(Time t) override { hover_.advance(t.dt); }

        const char* widget_type() const override { return "MenuButton"; }

        void theme_changed() override { valid_ = false; } // scale/font may have changed

        bool stretch_cross() const override { return false; }

    private:
        void open_menu() { menu_->open_for(*this, PopupDir::Below); }
        void refresh() const {
            if (valid_ || !ctx) return;
            lay_ = ctx->font().layout(menu_->title(),
                                      ctx->theme().s(ctx->theme().base_font_px));
            valid_ = true;
        }

        friend class MenuBar;
        MenuBar* bar_;
        Menu* menu_;
        Anim hover_{0, 0, 15};
        mutable text::TextLayout lay_;
        mutable bool valid_ = false;
    };

    // The title that is the bar's Tab stop (the first until another is used).
    const Widget* tab_stop() const {
        if (tab_stop_) return tab_stop_;
        return buttons_.empty() ? nullptr : buttons_.front();
    }

private:
    size_t index_of(const Menu& m) const {
        for (size_t i = 0; i < menus_.size(); ++i)
            if (menus_[i].get() == &m) return i;
        return 0;
    }
    MenuButton* neighbour(size_t i, int d) const {
        const long n = long(buttons_.size());
        return buttons_[size_t(((long(i) + d) % n + n) % n)];
    }
    // Left/Right on a focused title: move focus (and the Tab stop).
    void step_focus(MenuButton* from, int d) {
        for (size_t i = 0; i < buttons_.size(); ++i)
            if (buttons_[i] == from) {
                MenuButton* to = neighbour(i, d);
                tab_stop_ = to;
                if (ctx) ctx->set_focus(to);
                return;
            }
    }
    // Left/Right inside an open bar menu: open the neighbouring one.
    void step_menu(Menu& m, int d) {
        if (!ctx || buttons_.empty()) return;
        MenuButton* to = neighbour(index_of(m), d);
        const bool focus_follows = ctx->focused() && ctx->focused()->parent == this;
        ctx->close_popups();
        tab_stop_ = to;
        if (focus_follows) ctx->set_focus(to);
        to->open_menu();
        to->menu_->highlight_first();
    }

    std::vector<std::unique_ptr<Menu>> menus_;
    std::vector<MenuButton*> buttons_;
    MenuButton* tab_stop_ = nullptr;
    Color background_ = Color::transparent();
};

} // namespace slikui
