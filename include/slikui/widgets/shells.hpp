// slikui/widgets/shells.hpp - Phase D floating shells & feedback:
// Dialog, MessageBox, FileBrowser (floating layer), Toast, StatusBar,
// LogView, SearchBox, GroupBox, ImageView, CompareView.
//
// Dialogs live on Context's dialog layer (below popups, so a Dropdown or
// popover inside a dialog shows over it; modal dialogs dim the app and trap
// outside presses). They are borrowed like Menus: build
// once, open/close many times - or hand Context ownership with
// open_dialog(std::unique_ptr<Dialog>).
#pragma once

#include "slikui/context.hpp"
#include "slikui/style/anim.hpp"
#include "slikui/widgets/containers.hpp"
#include "slikui/widgets/controls.hpp"
#include "slikui/widgets/icons.hpp"
#include "slikui/widgets/image.hpp"
#include "slikui/widgets/inputs.hpp"
#include "slikui/widgets/text.hpp"
#include "slikui/widgets/toolbar.hpp"
#include "slikui/widgets/views.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace slikui {

// ---------------------------------------------------------------------------
// Dialog - floating window: draggable title bar with a close button over a
// content column. Opened via Context::open_dialog; closed by the X button,
// close_dialog(), or Escape (topmost first). A modal dialog dims the app and
// swallows presses outside it.
// ---------------------------------------------------------------------------
class Dialog : public Panel {
public:
    Dialog(std::string title, std::string widget_id = {})
        : Panel(std::move(widget_id)), title_(std::move(title)) {
        set_padding(0).set_gap(0);
        auto& bar = Widget::add<Row>();
        bar.set_padding(8).set_gap(8);
        bar.add<Label>(title_);
        bar.add<Spacer>();
        bar.add<IconButton>(Icon::Close)
            .on_click([this] { request_close(); });
        content_ = &Widget::add<Column>();
        content_->set_padding(12).set_gap(8);
    }

    Column& content() { return *content_; }
    const std::string& title() const { return title_; }
    IconButton& close_button() { return *static_cast<IconButton*>(children[0]->children[2].get()); }
    Dialog& set_title(std::string t) {
        title_ = std::move(t);
        title_valid_ = false;
        static_cast<Label&>(*children[0]->children[0]).set_text(title_);
        return *this;
    }
    Dialog& set_modal(bool m) { modal_ = m; return *this; }
    bool modal() const { return modal_; }
    // Pin the dialog somewhere other than the default centered spot.
    Dialog& set_position(Vec2 p) { pos_ = p; pos_set_ = true; return *this; }
    Vec2 position() const { return pos_; }
    Dialog& on_close(std::function<void()> f) { on_close_ = std::move(f); return *this; }

    // Closes the dialog; on_close fires (once) for every way it closes -
    // this, Escape, Context::close_dialog - after the closing event.
    void request_close() {
        if (ctx) ctx->close_dialog(*this);  // -> PopupClosed -> on_close
        else if (on_close_) on_close_();     // never opened: fire directly
    }

    void attached(Context& c) override {
        Panel::attached(c);
        radius_ = c.theme().radius;
        draw_border_ = true;
    }

    // Pin to the requested position (set_position / drags) and stay inside
    // the frame - Context lays out at the current bounds, this corrects them.
    void arrange(const Rect& area) override {
        Rect a = area;
        if (pos_set_) {
            a.x = pos_.x;
            a.y = pos_.y;
        }
        Panel::arrange(a);
        if (ctx) {
            Vec2 lim = {std::fmax(ctx->frame_size().x - bounds.w, 0.f),
                        std::fmax(ctx->frame_size().y - bounds.h, 0.f)};
            bounds.x = std::clamp(bounds.x, 0.f, lim.x);
            bounds.y = std::clamp(bounds.y, 0.f, lim.y);
        }
    }

    bool on_event(const Event& e) override {
        switch (e.type) {
        case Event::Type::PopupClosed:
            if (on_close_) on_close_();
            return true;
        case Event::Type::MousePress:
            if (e.button == MouseLeft && enabled && children[0]->bounds.contains(e.pos) &&
                !children[0]->children[2]->bounds.contains(e.pos)) {
                ctx->capture_mouse(this);
                dragging_ = true;
                last_ = e.pos;
                return true;
            }
            return false;
        case Event::Type::MouseMove:
            if (dragging_) {
                // Move the live bounds; pos_ follows so arrange stays pinned.
                bounds.x += e.pos.x - last_.x;
                bounds.y += e.pos.y - last_.y;
                pos_ = {bounds.x, bounds.y};
                pos_set_ = true;
                last_ = e.pos;
                return true;
            }
            return false;
        case Event::Type::MouseRelease:
            if (e.button == MouseLeft && dragging_) {
                dragging_ = false;
                ctx->release_mouse(this);
                return true;
            }
            return false;
        default:
            return false;
        }
    }

    const char* widget_type() const override { return "Dialog"; }

private:
    std::string title_;
    Column* content_ = nullptr;
    bool modal_ = false, dragging_ = false, pos_set_ = false, title_valid_ = false;
    Vec2 pos_{}, last_{};
    std::function<void()> on_close_;
};

// ---------------------------------------------------------------------------
// MessageBox - a Dialog with a message and an action-button row.
//
// <windows.h> defines MessageBox as a macro (MessageBoxA / MessageBoxW). The
// class is declared with that macro switched off, and on Windows the A / W
// names are aliases of it, so slikui::MessageBox works whether <windows.h>
// came before slikui, after it, or not at all.
// ---------------------------------------------------------------------------
#pragma push_macro("MessageBox")
#undef MessageBox
class MessageBox : public Dialog {
public:
    MessageBox(std::string title, std::string message, std::string widget_id = {})
        : Dialog(std::move(title), std::move(widget_id)) {
        auto& text = content().add<Label>(std::move(message));
        (void)text;
        buttons_ = &content().add<Row>();
        buttons_->set_gap(8);
    }

    // Adds a right-aligned action button; the callback runs before close.
    Button& add_button(std::string label, std::function<void()> action) {
        auto& b = buttons_->add<Button>(std::move(label));
        b.on_click([this, action] {
            if (action) action();
            request_close();
        });
        return b;
    }

    const char* widget_type() const override { return "MessageBox"; }

private:
    Row* buttons_ = nullptr;
};
#ifdef _WIN32
using MessageBoxA = MessageBox; // what slikui::MessageBox reads as under
using MessageBoxW = MessageBox; // <windows.h>'s macro
#endif
#pragma pop_macro("MessageBox")

// ---------------------------------------------------------------------------
// GroupBox - titled panel section.
// ---------------------------------------------------------------------------
class GroupBox : public Panel {
public:
    explicit GroupBox(std::string title, std::string widget_id = {})
        : Panel(std::move(widget_id)), title_(std::move(title)) {
        set_padding(10).set_gap(6);
        title_label_ = &Widget::add<Label>(title_);
        title_label_->set_color(Color::transparent()); // resolved at paint
    }

    GroupBox& set_title(std::string t) {
        title_ = std::move(t);
        title_label_->set_text(title_);
        return *this;
    }
    const std::string& title() const { return title_; }

    void attached(Context& c) override {
        Panel::attached(c);
        radius_ = c.theme().radius;
        draw_border_ = true;
        title_label_->set_color(c.theme().text_dim);
        title_label_->set_font_size(c.theme().small_font_px);
    }

    const char* widget_type() const override { return "GroupBox"; }

private:
    std::string title_;
    Label* title_label_ = nullptr;
};

// ---------------------------------------------------------------------------
// SearchBox - magnifier + field + clear button, one control.
// ---------------------------------------------------------------------------
class SearchBox : public Widget {
public:
    explicit SearchBox(std::string widget_id = {}) : Widget(std::move(widget_id)) {
        Widget::add(std::make_unique<IconButton>(Icon::Search));
        icon_ = static_cast<IconButton*>(children[0].get());
        icon_->set_variant(Button::Variant::Ghost);
        // Decorative by default: Tab goes straight to the field. An app that
        // gives icon_button() an action can set_focusable(true) it.
        icon_->set_focusable(false);
        auto field = std::make_unique<TextField>();
        field_ = field.get();
        Widget::add(std::move(field));
        Widget::add(std::make_unique<IconButton>(Icon::Close));
        clear_ = static_cast<IconButton*>(children[2].get());
        clear_->set_variant(Button::Variant::Ghost);
        clear_->visible = false;
        clear_->on_click([this] {
            field_->set_text("");
            if (on_change_) on_change_("");
        });
        field_->on_change([this](std::string_view t) {
            clear_->visible = !t.empty();
            if (on_change_) on_change_(t);
        });
    }

    SearchBox& set_text(std::string t, bool fire_callback = false) {
        field_->set_text(std::move(t), fire_callback); // fires through the field
        clear_->visible = !field_->text().empty();
        return *this;
    }
    const std::string& text() const { return field_->text(); }
    SearchBox& set_placeholder(std::string p) {
        field_->set_placeholder(std::move(p));
        return *this;
    }
    SearchBox& on_change(std::function<void(std::string_view)> f) {
        on_change_ = std::move(f);
        return *this;
    }
    SearchBox& on_submit(std::function<void(std::string_view)> f) {
        field_->on_submit(std::move(f));
        return *this;
    }
    TextField& field() { return *field_; }
    IconButton& icon_button() { return *icon_; }
    IconButton& clear_button() { return *clear_; }

    // Not focusable itself - Tab reaches the inner TextField directly.

    Size measure(const Constraints& c) override {
        Size s = children[1]->measure(Constraints::loose({kInfinite, kInfinite}));
        return c.clamp({s.w + 44, std::fmax(s.h, 28.f)});
    }

    void arrange(const Rect& area) override {
        bounds = area;
        children[0]->arrange({area.x, area.y, 22, area.h});
        float right_pad = clear_->visible ? 22.f : 0.f;
        children[1]->arrange({area.x + 22, area.y,
                              std::fmax(area.w - 22 - right_pad, 0.f), area.h});
        if (clear_->visible)
            children[2]->arrange({area.right() - 22, area.y, 22, area.h});
    }

    const char* widget_type() const override { return "SearchBox"; }

private:
    IconButton* icon_ = nullptr;
    TextField* field_ = nullptr;
    IconButton* clear_ = nullptr;
    std::function<void(std::string_view)> on_change_;
};

// ---------------------------------------------------------------------------
// StatusBar - bottom strip: status text, transient messages, app-added
// widgets (ProgressBar/Spinner/labels) on the right.
// ---------------------------------------------------------------------------
class StatusBar : public Row {
public:
    explicit StatusBar(std::string widget_id = {}) : Row(std::move(widget_id)) {
        set_padding(4).set_gap(10);
        text_ = &add<Label>("");
        add<Spacer>();
    }

    StatusBar& set_text(std::string t) {
        base_ = std::move(t);
        transient_until_ = -1;
        text_->set_text(base_);
        return *this;
    }
    const std::string& text() const { return base_; }
    // Transient message shown for `seconds`, then the base text returns.
    StatusBar& show_message(std::string msg, double seconds = 3.0) {
        text_->set_text(std::move(msg));
        transient_until_ = last_now_ + seconds;
        return *this;
    }

    void tick(Time t) override {
        last_now_ = t.now;
        if (transient_until_ >= 0 && t.now >= transient_until_) {
            transient_until_ = -1;
            text_->set_text(base_);
        }
    }

    const char* widget_type() const override { return "StatusBar"; }

private:
    Label* text_ = nullptr;
    std::string base_;
    double transient_until_ = -1;
    double last_now_ = 0;
};

// ---------------------------------------------------------------------------
// LogView - severity-colored, autoscrolling console (shows the tail).
// ---------------------------------------------------------------------------
class LogView : public Widget {
public:
    enum class Level : std::uint8_t { Info, Success, Warning, Error };

    explicit LogView(std::string widget_id = {}) : Widget(std::move(widget_id)) {}

    LogView& log(Level level, std::string text) {
        // One line per entry; embedded newlines become spaces.
        for (auto& ch : text)
            if (ch == '\n' || ch == '\r') ch = ' ';
        lines_.push_back({std::move(text), level});
        if (back_ > 0) ++back_; // scrolled back: keep the same lines in view
        if (lines_.size() > kMaxLines) {
            lines_.erase(lines_.begin(),
                         lines_.begin() + long(lines_.size() - kMaxLines));
            lays_valid_ = false; // indices shifted; rebuild
        }
        lays_valid_ = false;
        return *this;
    }
    LogView& clear() {
        lines_.clear();
        back_ = 0;
        lays_valid_ = false;
        return *this;
    }
    size_t line_count() const { return lines_.size(); }

    // Scrollback, in lines above the newest: 0 (the default) follows the
    // tail as lines arrive; scrolled back, the view holds its place.
    size_t scrollback() const { return std::min(back_, max_back()); }
    LogView& set_scrollback(size_t lines) { back_ = lines; return *this; }

    // Wheel, and keyboard when focused (or hovered with nothing focused):
    // Up/Down a line, PageUp/PageDown a page, Home the oldest line, End
    // back to the tail.
    bool focusable() const override { return true; }

    bool on_event(const Event& e) override {
        // Nothing to scroll back: wheel and keys go on to a parent.
        if (max_back() == 0) return false;
        if (e.type == Event::Type::Scroll && bounds.contains(e.pos)) {
            scroll_by(long(std::lround(e.scroll.y * 3.f)));
            return true;
        }
        if (e.type != Event::Type::KeyPress || e.shortcut_mod()) return false;
        const long page = std::max(1L, long(shown_rows()) - 1);
        switch (e.key) {
        case Key::Up:       scroll_by(1); return true;
        case Key::Down:     scroll_by(-1); return true;
        case Key::PageUp:   scroll_by(page); return true;
        case Key::PageDown: scroll_by(-page); return true;
        case Key::Home:     back_ = max_back(); return true;
        case Key::End:      back_ = 0; return true;
        default:            return false;
        }
    }

    Size measure(const Constraints& c) override {
        // Layouts are built here (not in paint) so new glyphs reach the font
        // atlas in the same frame's texture upload.
        refresh_layouts();
        return c.clamp({220.f, 100.f});
    }
    bool expands_main() const override { return true; }

    void paint(const PaintEnv& env) const override {
        refresh_layouts();
        const Theme& t = env.theme;
        float inv = ui_scale_inv();
        float line_h = line_height_ * inv;
        env.list.rect(bounds, t.surface, t.radius);
        env.list.hollow_rect(bounds, t.border, t.border_width, t.radius);
        if (line_h <= 0) return;
        size_t shown = size_t(std::fmax(bounds.h / line_h, 1.f));
        size_t end = lines_.size() - scrollback(); // one past the last line shown
        size_t first = end > shown ? end - shown : 0;

        env.list.push_clip(bounds);
        float y = bounds.y;
        for (size_t i = first; i < end; ++i) {
            const auto& lay = lays_[i];
            float text_h = lay.size.h * inv;
            for (const auto& pg : lay.glyphs) {
                const text::Glyph& g = *pg.glyph;
                if (g.uv.empty()) continue;
                env.list.glyph({bounds.x + 8 + pg.pos.x * inv,
                                y + (line_h - text_h) * .5f + pg.pos.y * inv,
                                g.size.w * inv, g.size.h * inv},
                               g.tex_id, g.uv, level_color(t, lines_[i].level));
            }
            y += line_h;
        }
        env.list.pop_clip();
    }

    const char* widget_type() const override { return "LogView"; }

    void theme_changed() override { lays_valid_ = false; } // scale/font may have changed

private:
    struct Line {
        std::string text;
        Level level;
    };
    static constexpr size_t kMaxLines = 512;

    static Color level_color(const Theme& t, Level l) {
        switch (l) {
        case Level::Success: return t.success;
        case Level::Warning: return t.warning;
        case Level::Error: return t.danger;
        default: return t.text;
        }
    }
    float ui_scale_inv() const { return 1.f / ui_scale(); }

    size_t shown_rows() const {
        float line_h = line_height_ * ui_scale_inv();
        return line_h > 0 ? size_t(std::fmax(bounds.h / line_h, 1.f)) : 1;
    }
    size_t max_back() const {
        size_t shown = shown_rows();
        return lines_.size() > shown ? lines_.size() - shown : 0;
    }
    void scroll_by(long lines) { // > 0: toward older lines
        long b = long(scrollback()) + lines;
        back_ = size_t(std::clamp(b, 0L, long(max_back())));
    }

    void refresh_layouts() const {
        if (lays_valid_ || !ctx) return;
        const Theme& t = ctx->theme();
        lays_.resize(lines_.size());
        line_height_ = 0;
        for (size_t i = 0; i < lines_.size(); ++i) {
            lays_[i] = ctx->font().layout(lines_[i].text, t.s(t.small_font_px));
            line_height_ = std::fmax(line_height_, lays_[i].line_height);
        }
        lays_valid_ = true;
    }

    std::vector<Line> lines_;
    size_t back_ = 0; // scrollback (lines above the newest); see scrollback()
    mutable std::vector<text::TextLayout> lays_;
    mutable float line_height_ = 0;
    mutable bool lays_valid_ = false;
};

// ---------------------------------------------------------------------------
// FileBrowser - in-UI directory listing + name field on a Dialog shell.
// Directories navigate on double-click; files land in the name field.
// Open/Save commits through on_pick; Cancel closes. `..` navigates up.
// Mode::Folder picks a directory instead: only folders are listed, there is
// no name field, and Choose picks the selected folder (or, with none
// selected, the one being shown).
// set_multiple(true) lets Open pick several files (Ctrl/Cmd- and
// Shift-click); the name field then lists them quoted: "a.png" "b.png".
//
// Apps usually reach this through show_file_dialog, which prefers the
// host's native chooser and falls back to a FileBrowser.
// ---------------------------------------------------------------------------
class FileBrowser : public Dialog {
public:
    using Mode = FileDialogMode;

    FileBrowser(Mode mode, std::string title = {}, std::string widget_id = {})
        : Dialog(title.empty() ? default_title(mode) : std::move(title),
                 std::move(widget_id)),
          mode_(mode) {
        path_label_ = &content().add<Label>("");
        // The list scrolls inside a pane that shrinks to fit the window, so
        // the name field and buttons below it stay reachable.
        pane_ = &content().add<ListPane>();
        list_ = &pane_->add<ListView>();
        list_->on_select([this](size_t i) { entry_selected(long(i)); });
        list_->on_selection_change([this](const std::vector<size_t>&) { selection_changed(); });
        list_->on_activate([this](size_t i) { entry_activated(long(i)); });
        name_ = &content().add<TextField>();
        name_->set_placeholder("file name");
        name_->on_submit([this](std::string_view) { commit(); });
        name_->visible = mode_ != Mode::Folder; // a folder needs no name
        auto& buttons = content().add<Row>();
        buttons.set_gap(8);
        buttons.add<Spacer>();
        buttons.add<Button>("Cancel").on_click([this] { request_close(); });
        open_button_ = &buttons.add<Button>(mode_ == Mode::Open   ? "Open"
                                            : mode_ == Mode::Save ? "Save"
                                                                  : "Choose");
        open_button_->set_variant(Button::Variant::Primary)
            .on_click([this] { commit(); });
        set_path(".");
    }

    FileBrowser& set_path(std::string dir) {
        path_ = std::filesystem::path(std::move(dir)).lexically_normal();
        refresh();
        return *this;
    }
    std::string path() const { return path_.string(); }
    // Glob patterns (`*` and `?`, case-insensitive) a file name must match
    // one of, e.g. {"*.png", "*.jpg"}; empty (the default) lists every file.
    // Directories are always listed (Folder mode lists nothing else).
    FileBrowser& set_filters(std::vector<std::string> patterns) {
        filters_ = std::move(patterns);
        refresh();
        return *this;
    }
    const std::vector<std::string>& filters() const { return filters_; }
    // Dotfiles and dot-directories are hidden by default.
    FileBrowser& set_show_hidden(bool on) {
        show_hidden_ = on;
        refresh();
        return *this;
    }
    bool show_hidden() const { return show_hidden_; }
    // Open mode only: pick several files at once (see selections()).
    FileBrowser& set_multiple(bool on) {
        multiple_ = on && mode_ == Mode::Open;
        list_->set_multi_select(multiple_);
        return *this;
    }
    bool multiple() const { return multiple_; }
    // Every chosen path: the files named in the name field (several, quoted,
    // with set_multiple), or the one selection(). Empty when nothing is
    // chosen; Folder mode: always the one folder.
    std::vector<std::string> selections() const {
        std::vector<std::string> out;
        if (mode_ == Mode::Folder) {
            out.push_back(selection());
            return out;
        }
        sync_from_list();
        for (const std::string& n : field_names())
            out.push_back((path_ / n).lexically_normal().string());
        return out;
    }
    // The selected file (path + name field); empty when nothing is chosen.
    // A file selected via list().set_selected() counts as chosen.
    // Folder mode: the selected folder, or the folder being shown when none
    // (or "..") is selected - never empty.
    std::string selection() const {
        if (mode_ == Mode::Folder) {
            long i = list_->selected();
            if (i >= 0 && size_t(i) < entries_.size() && entries_[size_t(i)] != "..") {
                const std::string& d = entries_[size_t(i)];
                return (path_ / d.substr(0, d.size() - 1)).lexically_normal().string();
            }
            return path_.string();
        }
        std::vector<std::string> all = selections();
        return all.empty() ? std::string{} : all.front();
    }
    Mode mode() const { return mode_; }
    // The pick, once per commit. With set_multiple, on_pick gets the first
    // path and on_pick_many all of them (both fire when both are set).
    FileBrowser& on_pick(std::function<void(std::string)> f) {
        on_pick_ = std::move(f);
        return *this;
    }
    FileBrowser& on_pick_many(std::function<void(std::vector<std::string>)> f) {
        on_pick_many_ = std::move(f);
        return *this;
    }
    ListView& list() { return *list_; }
    ScrollArea& list_scroll() { return *pane_; }
    TextField& name_field() { return *name_; }
    Button& open_button() { return *open_button_; }
    // Pick the current selection (as the Open/Save button does). False when
    // nothing is chosen; a selected directory is entered instead.
    // Folder mode always picks (see selection()).
    bool commit() {
        std::vector<std::string> picks = selections();
        if (picks.empty()) {
            long i = list_->selected();
            if (i >= 0 && size_t(i) < entries_.size() && is_dir_[size_t(i)]) enter(size_t(i));
            return false;
        }
        if (on_pick_many_) on_pick_many_(picks);
        if (on_pick_) on_pick_(picks.front());
        request_close();
        return true;
    }

    void attached(Context& c) override {
        Dialog::attached(c);
        path_label_->set_color(c.theme().text_dim);
    }

    // The list pane takes its preferred height, less whatever the dialog
    // would overflow the space it is given (measure: the window; arrange:
    // the area the Context settled on, which may be smaller still).
    Size measure(const Constraints& c) override {
        pane_->cap = kListHeight;
        Size s = Dialog::measure(c);
        if (s.h > c.max.y) {
            pane_->cap = std::fmax(kMinListHeight, kListHeight - (s.h - c.max.y));
            s = Dialog::measure(c);
        }
        return s;
    }
    void arrange(const Rect& area) override {
        Size want = Dialog::measure(Constraints::loose({area.w, kInfinite}));
        if (want.h > area.h)
            pane_->cap = std::fmax(kMinListHeight, pane_->cap - (want.h - area.h));
        Dialog::arrange(area);
    }

    void tick(Time t) override {
        Dialog::tick(t);
        sync_from_list(); // show a programmatic selection in the name field
    }

    const char* widget_type() const override { return "FileBrowser"; }

    // Implementation detail, public only so add<ListPane> can instantiate.
    class ListPane : public ScrollArea {
    public:
        float cap = 320.f;
        Size measure(const Constraints& c) override { return c.clamp({420.f, cap}); }
    };

private:
    static constexpr float kListHeight = 320.f, kMinListHeight = 48.f;

    static const char* default_title(Mode m) {
        return m == Mode::Open ? "Open" : m == Mode::Save ? "Save As" : "Choose Folder";
    }

    bool passes_filter(const std::string& name) const {
        if (filters_.empty()) return true;
        for (const auto& f : filters_)
            if (slikui::glob_match(f, name)) return true;
        return false;
    }

    void refresh() {
        entries_.clear();
        is_dir_.clear();
        std::error_code ec;
        std::vector<std::string> dirs;
        if (path_.has_parent_path()) {
            entries_.push_back("..");
            is_dir_.push_back(true);
        }
        std::vector<std::string> files;
        for (const auto& it : std::filesystem::directory_iterator(path_, ec)) {
            std::string name = it.path().filename().string();
            if (!show_hidden_ && !name.empty() && name[0] == '.') continue;
            bool dir = it.is_directory(ec);
            if (dir) dirs.push_back(name + "/");
            else if (mode_ != Mode::Folder && passes_filter(name)) files.push_back(name);
        }
        std::sort(dirs.begin(), dirs.end());
        std::sort(files.begin(), files.end());
        for (auto& d : dirs) {
            entries_.push_back(d);
            is_dir_.push_back(true);
        }
        for (auto& f : files) {
            entries_.push_back(f);
            is_dir_.push_back(false);
        }
        list_->set_items(entries_).set_selected(-1);
        synced_sel_ = -1;
        synced_rows_.clear();
        field_from_list_ = false;
        pane_->scroll_to_top();
        path_label_->set_text(path_.string());
    }

    // A selected file fills the name field; a directory leaves it alone.
    void entry_selected(long i) {
        synced_sel_ = i;
        if (mode_ == Mode::Folder) return; // no name field
        if (multiple_) return;             // see selection_changed
        if (i < 0 || size_t(i) >= entries_.size() || is_dir_[size_t(i)]) return;
        name_->set_text(entries_[size_t(i)]);
    }
    // Multi-select: the selected files fill the name field (quoted when
    // more than one); a selection of only folders leaves it alone.
    void selection_changed() const {
        if (!multiple_) return;
        std::vector<size_t> rows = list_->selection();
        synced_rows_ = rows;
        std::vector<std::string> names;
        for (size_t r : rows)
            if (r < entries_.size() && !is_dir_[r]) names.push_back(entries_[r]);
        if (names.empty()) {
            // Deselected down to no files: drop the names the list put
            // there (a typed name stays, as in single-select).
            if (field_from_list_) name_->set_text("");
            field_from_list_ = false;
            return;
        }
        std::string text;
        if (names.size() == 1) text = names.front();
        else
            for (const auto& n : names) text += (text.empty() ? "\"" : " \"") + n + "\"";
        name_->set_text(text);
        field_from_list_ = true;
    }
    // File names in the name field: one name, or (multi-select) several
    // quoted ones. Unquoted text is a single name.
    std::vector<std::string> field_names() const {
        const std::string& t = name_->text();
        std::vector<std::string> out;
        if (multiple_ && t.find('"') != std::string::npos) {
            size_t p = 0;
            while ((p = t.find('"', p)) != std::string::npos) {
                size_t q = t.find('"', p + 1);
                if (q == std::string::npos) break;
                if (q > p + 1) out.push_back(t.substr(p + 1, q - p - 1));
                p = q + 1;
            }
        } else if (!t.empty()) {
            out.push_back(t);
        }
        return out;
    }
    // Double-click: enter a directory, pick a file.
    void entry_activated(long i) {
        if (i < 0 || size_t(i) >= entries_.size()) return;
        if (is_dir_[size_t(i)]) {
            enter(size_t(i));
        } else {
            name_->set_text(entries_[size_t(i)]); // the file double-clicked
            commit();
        }
    }
    void enter(size_t i) {
        std::string name = entries_[i];
        if (name == "..") path_ = path_.parent_path();
        else path_ /= name.substr(0, name.size() - 1); // strip "/"
        refresh();
    }
    // Keep the name field in step with a selection made through list()
    // directly (set_selected does not fire on_select).
    void sync_from_list() const {
        if (mode_ == Mode::Folder) return;
        if (multiple_) {
            if (list_->selection() != synced_rows_)
                selection_changed();
            return;
        }
        long i = list_->selected();
        if (i == synced_sel_) return;
        synced_sel_ = i;
        if (i >= 0 && size_t(i) < entries_.size() && !is_dir_[size_t(i)])
            name_->set_text(entries_[size_t(i)]);
    }

    Mode mode_;
    Label* path_label_ = nullptr;
    ListPane* pane_ = nullptr;
    ListView* list_ = nullptr;
    TextField* name_ = nullptr;
    Button* open_button_ = nullptr;
    std::filesystem::path path_;
    std::vector<std::string> entries_;
    std::vector<bool> is_dir_;
    std::vector<std::string> filters_;
    bool show_hidden_ = false;
    bool multiple_ = false;
    mutable long synced_sel_ = -1;
    mutable std::vector<size_t> synced_rows_; // multi-select: rows last shown
    mutable bool field_from_list_ = false;    // multi-select: field holds list names
    std::function<void(std::string)> on_pick_;
    std::function<void(std::vector<std::string>)> on_pick_many_;
};

// ---------------------------------------------------------------------------
// show_file_dialog - ask the user for files or a folder (the options and
// result are in core/file_dialog.hpp).
//
// With a host chooser installed (Context::set_file_dialog_host - the SDL3
// and GLFW backends' attach_services do this), the request runs at the
// start of the next tick, outside event handling, since a native chooser
// may block until it closes. Without one, or when the host declines (say,
// no chooser program on Linux), a modal FileBrowser opens with the same
// options: at once without a host, at that tick otherwise.
//
// `done` runs once, on the UI thread: with the chosen paths, or with none
// when the user cancels. (Tearing the Context down with a chooser open
// drops it uncalled.) Returns the FileBrowser when one opened at once - a
// handle for tests and scripted UIs - else nullptr.
// ---------------------------------------------------------------------------
inline FileBrowser& open_file_browser(Context& ctx, const FileDialogOptions& o,
                                      FileDialogDone done) {
    auto fb = std::make_unique<FileBrowser>(o.mode, o.title);
    fb->set_modal(true);
    if (!o.start_dir.empty()) fb->set_path(o.start_dir);
    std::vector<std::string> globs;
    for (const auto& f : o.filters) globs.insert(globs.end(), f.patterns.begin(), f.patterns.end());
    if (!globs.empty()) fb->set_filters(std::move(globs));
    fb->set_multiple(o.multiple);
    if (o.mode == FileDialogMode::Save && !o.default_name.empty())
        fb->name_field().set_text(o.default_name);
    // A pick closes the browser too: whichever comes first answers.
    auto pending = std::make_shared<FileDialogDone>(std::move(done));
    auto answer = [pending](std::vector<std::string> paths) {
        if (!*pending) return;
        FileDialogDone d = std::move(*pending);
        *pending = nullptr;
        d(std::move(paths));
    };
    fb->on_pick_many(answer);
    fb->on_close([answer] { answer({}); });
    FileBrowser& ref = *fb;
    ctx.open_dialog(std::move(fb));
    return ref;
}

inline FileBrowser* show_file_dialog(Context& ctx, FileDialogOptions o, FileDialogDone done) {
    if (!done) done = [](std::vector<std::string>) {};
    if (!ctx.file_dialog_host()) return &open_file_browser(ctx, o, std::move(done));
    ctx.post([&ctx, o = std::move(o), done = std::move(done)]() mutable {
        if (!ctx.start_host_file_dialog(o, done)) open_file_browser(ctx, o, std::move(done));
    });
    return nullptr;
}

// ---------------------------------------------------------------------------
// Toast - transient corner notice. Pushed owned via Context::push_toast:
// positioned in the bottom-right corner, removed automatically after the
// requested seconds (see Context::tick).
// ---------------------------------------------------------------------------
class Toast : public Widget {
public:
    explicit Toast(std::string text, std::string widget_id = {})
        : Widget(std::move(widget_id)), text_(std::move(text)) {}

    Toast& set_icon(Icon icon) {
        icon_ = icon;
        has_icon_ = true;
        return *this;
    }

    Size measure(const Constraints& c) override {
        refresh();
        float inv = ui_scale_inv();
        float w = 14 + (has_icon_ ? 20.f : 0.f) + lay_.size.w * inv + 14;
        return c.clamp({w, lay_.size.h * inv + 12.f});
    }

    void paint(const PaintEnv& env) const override {
        refresh();
        const Theme& t = env.theme;
        float inv = ui_scale_inv();
        env.list.rect(bounds, t.surface_alt, t.radius);
        env.list.hollow_rect(bounds, t.border, t.border_width, t.radius);
        float x = bounds.x + 14;
        if (has_icon_) {
            float side = bounds.h - 10;
            paint_icon(env.list, icon_, {x, bounds.center().y - side * .5f, side, side},
                       t.accent);
            x += 20;
        }
        paint_text(env, lay_, {x, bounds.center().y - lay_.size.h * inv * .5f},
                   t.text, inv);
    }

    const char* widget_type() const override { return "Toast"; }

    void theme_changed() override { valid_ = false; } // scale/font may have changed

    bool stretch_cross() const override { return false; }

private:
    float ui_scale_inv() const { return 1.f / ui_scale(); }
    void refresh() const {
        if (valid_ || !ctx) return;
        lay_ = ctx->font().layout(text_, ctx->theme().s(ctx->theme().base_font_px));
        valid_ = true;
    }

    std::string text_;
    bool has_icon_ = false;
    Icon icon_ = Icon::Check;
    mutable text::TextLayout lay_;
    mutable bool valid_ = false;
};

// ---------------------------------------------------------------------------
// ImageView - pan/zoom preview over an RGBA bitmap (textures, render
// targets). Wheel zooms around the cursor, drag pans (grab cursor),
// checkerboard shows through transparent regions.
// ---------------------------------------------------------------------------
class ImageView : public Widget {
public:
    explicit ImageView(std::string widget_id = {})
        : Widget(std::move(widget_id)) {
        hover_cursor_ = Cursor::Grab;
    }

    ImageView& set_pixels(int w, int h, const std::uint8_t* rgba) {
        if (w <= 0 || h <= 0 || !rgba) return *this;
        w_ = w;
        h_ = h;
        pixels_.assign(rgba, rgba + size_t(w) * h * 4);
        dirty_ = true;
        fit_pending_ = true;
        return *this;
    }
    bool set_file(const std::string& path) {
        int w = 0, h = 0, n = 0;
        std::uint8_t* px = stbi_load(path.c_str(), &w, &h, &n, 4);
        if (!px) return false;
        set_pixels(w, h, px);
        stbi_image_free(px);
        return true;
    }
    int width() const { return w_; }
    int height() const { return h_; }
    float zoom() const { return zoom_; }
    Vec2 pan() const { return pan_; }

    ~ImageView() override { release_texture(tex_id_); }

    // A fresh id per context: mark pixels dirty so the new sink gets them.
    void attached(Context& c) override {
        tex_id_ = c.next_texture_id();
        dirty_ = !pixels_.empty();
    }

    void invalidate_uploads() override { dirty_ = !pixels_.empty(); }

    Size measure(const Constraints& c) override { return c.clamp({200.f, 150.f}); }
    bool expands_main() const override { return true; }

    void paint(const PaintEnv& env) const override {
        const Theme& t = env.theme;
        // checkerboard: 8px squares in two grays
        float cell = 8.f;
        Color a = t.surface_alt, b = t.surface;
        for (float y = bounds.y; y < bounds.bottom(); y += cell)
            for (float x = bounds.x; x < bounds.right(); x += cell) {
                bool odd = (int(std::floor(x / cell)) + int(std::floor(y / cell))) % 2;
                env.list.rect({x, y, std::fmin(cell, bounds.right() - x),
                               std::fmin(cell, bounds.bottom() - y)},
                              odd ? b : a, 0);
            }
        if (w_ <= 0) return;
        if (fit_pending_) {
            zoom_ = std::fmin(bounds.w / float(w_), bounds.h / float(h_));
            pan_ = {0, 0};
            fit_pending_ = false;
        }
        env.list.push_clip(bounds);
        Rect dst{bounds.center().x - float(w_) * zoom_ * .5f + pan_.x,
                 bounds.center().y - float(h_) * zoom_ * .5f + pan_.y,
                 float(w_) * zoom_, float(h_) * zoom_};
        env.list.image(dst, tex_id_, {0, 0, float(w_), float(h_)});
        env.list.pop_clip();
        env.list.hollow_rect(bounds, t.border, t.border_width, 0);
    }

    bool on_event(const Event& e) override {
        switch (e.type) {
        case Event::Type::Scroll:
            if (!bounds.contains(e.pos)) return false;
            zoom_at(e.pos, std::exp(e.scroll.y * .15f)); // wheel up = zoom in
            return true;
        case Event::Type::MousePress:
            if (e.button == MouseLeft && enabled && bounds.contains(e.pos)) {
                ctx->capture_mouse(this);
                panning_ = true;
                last_ = e.pos;
                return true;
            }
            return false;
        case Event::Type::MouseMove:
            if (panning_) {
                pan_ += {e.pos.x - last_.x, e.pos.y - last_.y};
                last_ = e.pos;
                return true;
            }
            return false;
        case Event::Type::MouseRelease:
            if (e.button == MouseLeft && panning_) {
                panning_ = false;
                ctx->release_mouse(this);
                return true;
            }
            return false;
        default:
            return false;
        }
    }

    void collect_uploads(std::vector<TexUpload>& out) override {
        if (dirty_ && !pixels_.empty() && tex_id_) {
            out.push_back(TexUpload{tex_id_, w_, h_, TexFormat::Rgba8, pixels_.data()});
            dirty_ = false;
        }
    }

    const char* widget_type() const override { return "ImageView"; }

private:
    void zoom_at(Vec2 anchor, float factor) {
        float old = zoom_;
        zoom_ = std::clamp(zoom_ * factor, .05f, 32.f);
        if (zoom_ == old) return;
        // keep the anchored point fixed: adjust pan around the view center
        Vec2 c = bounds.center();
        Vec2 rel{anchor.x - c.x - pan_.x, anchor.y - c.y - pan_.y};
        pan_.x += rel.x * (1.f - zoom_ / old);
        pan_.y += rel.y * (1.f - zoom_ / old);
    }

    int w_ = 0, h_ = 0;
    std::vector<std::uint8_t> pixels_;
    std::uint32_t tex_id_ = 0;
    bool dirty_ = false, panning_ = false;
    mutable bool fit_pending_ = false;
    mutable float zoom_ = 1;
    mutable Vec2 pan_{};
    Vec2 last_{};
};

// ---------------------------------------------------------------------------
// CompareView - before/after A|B split: two images drawn over the same rect,
// each clipped to its side of a draggable divider (tonemap/filter A-B).
// ---------------------------------------------------------------------------
class CompareView : public Widget {
public:
    explicit CompareView(std::string widget_id = {})
        : Widget(std::move(widget_id)) {
        hover_cursor_ = Cursor::ResizeH;
    }

    // Both images are stretched over the full view; A fills [0, frac],
    // B fills [frac, 1]. Call both setters once per frame at most.
    CompareView& set_pixels_a(int w, int h, const std::uint8_t* rgba) {
        return store(a_, w, h, rgba);
    }
    CompareView& set_pixels_b(int w, int h, const std::uint8_t* rgba) {
        return store(b_, w, h, rgba);
    }
    CompareView& set_fraction(float f) {
        fraction_ = clamp01(f);
        return *this;
    }
    float fraction() const { return fraction_; }

    ~CompareView() override {
        release_texture(tex_a_);
        release_texture(tex_b_);
    }

    // Fresh ids per context: mark both slots dirty so the new sink gets them.
    void attached(Context& c) override {
        tex_a_ = c.next_texture_id();
        tex_b_ = c.next_texture_id();
        invalidate_uploads();
    }

    void invalidate_uploads() override {
        a_.dirty = !a_.px.empty();
        b_.dirty = !b_.px.empty();
    }

    Size measure(const Constraints& c) override { return c.clamp({220.f, 140.f}); }

    void paint(const PaintEnv& env) const override {
        const Theme& t = env.theme;
        float split = bounds.x + fraction_ * bounds.w;
        if (a_.w > 0) {
            env.list.push_clip({bounds.x, bounds.y, split - bounds.x, bounds.h});
            env.list.image(bounds, tex_a_, {0, 0, float(a_.w), float(a_.h)});
            env.list.pop_clip();
        }
        if (b_.w > 0) {
            env.list.push_clip({split, bounds.y, bounds.right() - split, bounds.h});
            env.list.image(bounds, tex_b_, {0, 0, float(b_.w), float(b_.h)});
            env.list.pop_clip();
        }
        env.list.line({split, bounds.y}, {split, bounds.bottom()}, Color::white(), 2);
    }

    bool on_event(const Event& e) override {
        switch (e.type) {
        case Event::Type::MousePress:
            if (e.button == MouseLeft && enabled && bounds.contains(e.pos) &&
                std::fabs(e.pos.x - (bounds.x + fraction_ * bounds.w)) < 8.f) {
                ctx->capture_mouse(this);
                dragging_ = true;
                return true;
            }
            return false;
        case Event::Type::MouseMove:
            if (dragging_) {
                set_fraction((e.pos.x - bounds.x) / std::fmax(bounds.w, 1.f));
                return true;
            }
            return false;
        case Event::Type::MouseRelease:
            if (e.button == MouseLeft && dragging_) {
                dragging_ = false;
                ctx->release_mouse(this);
                return true;
            }
            return false;
        default:
            return false;
        }
    }

    void collect_uploads(std::vector<TexUpload>& out) override {
        if (a_.dirty && tex_a_) {
            out.push_back(TexUpload{tex_a_, a_.w, a_.h, TexFormat::Rgba8, a_.px.data()});
            a_.dirty = false;
        }
        if (b_.dirty && tex_b_) {
            out.push_back(TexUpload{tex_b_, b_.w, b_.h, TexFormat::Rgba8, b_.px.data()});
            b_.dirty = false;
        }
    }

    const char* widget_type() const override { return "CompareView"; }

private:
    struct Slot {
        int w = 0, h = 0;
        std::vector<std::uint8_t> px;
        bool dirty = false;
    };
    CompareView& store(Slot& s, int w, int h, const std::uint8_t* rgba) {
        if (w <= 0 || h <= 0 || !rgba) return *this;
        s.w = w;
        s.h = h;
        s.px.assign(rgba, rgba + size_t(w) * h * 4);
        s.dirty = true;
        return *this;
    }

    Slot a_, b_;
    std::uint32_t tex_a_ = 0, tex_b_ = 0;
    float fraction_ = .5f;
    bool dragging_ = false;
};

// ---------------------------------------------------------------------------
// DropZone - a dashed box to drop files on, or click to choose them.
//
//   panel.add<DropZone>("Drop images here")
//       .set_patterns({"*.png", "*.jpg"})  // filters drops and the chooser
//       .set_multiple(true)
//       .on_files([](std::vector<std::string> paths) { load(paths); });
//
// A click, or Enter / Space while focused, opens show_file_dialog (the
// system chooser when the host has one, else a FileBrowser); files dropped
// on it arrive the same way. Either path calls on_files with at least one
// path - a cancelled chooser or a drop nothing matched calls nothing.
// Without set_multiple only the first file is kept. In Folder mode drops
// keep only folders (patterns are not used). While files are dragged over
// it (hosts that report the drag: SDL3) it lights up in the accent color.
//
// It takes drops through Widget::on_drop_files: calling on_drop_files on it
// yourself replaces that.
// ---------------------------------------------------------------------------
class DropZone : public Widget {
public:
    explicit DropZone(std::string title = "Drop files here", std::string widget_id = {})
        : Widget(std::move(widget_id)), title_(std::move(title)) {
        set_cursor(Cursor::Hand);
        install_drop();
    }

    DropZone& set_title(std::string t) { title_ = std::move(t); return *this; }
    const std::string& title() const { return title_; }
    // The second line ("or click to browse"); "" hides it.
    DropZone& set_hint(std::string h) { hint_ = std::move(h); return *this; }
    const std::string& hint() const { return hint_; }
    // Globs on the file name ("*.png"): which dropped files count, and the
    // chooser's filter. Empty (the default): every file.
    DropZone& set_patterns(std::vector<std::string> p) {
        patterns_ = std::move(p);
        install_drop();
        return *this;
    }
    const std::vector<std::string>& patterns() const { return patterns_; }
    // Several files per drop or pick (default: one).
    DropZone& set_multiple(bool on) { multiple_ = on; return *this; }
    bool multiple() const { return multiple_; }
    // Open (files, the default) or Folder; Save counts as Open.
    DropZone& set_mode(FileDialogMode m) {
        mode_ = m == FileDialogMode::Folder ? m : FileDialogMode::Open;
        install_drop();
        return *this;
    }
    FileDialogMode mode() const { return mode_; }
    // The chooser's title; "" uses the zone's title.
    DropZone& set_dialog_title(std::string t) { dialog_title_ = std::move(t); return *this; }
    DropZone& on_files(std::function<void(std::vector<std::string>)> f) {
        on_files_ = std::move(f);
        return *this;
    }

    // Opens the chooser now, as a click does. Its answer may come after this
    // widget is gone: it is then dropped.
    void browse() {
        if (!ctx || !enabled) return;
        FileDialogOptions o;
        o.mode = mode_;
        o.title = dialog_title_.empty() ? title_ : dialog_title_;
        o.multiple = multiple_ && mode_ == FileDialogMode::Open;
        if (!patterns_.empty() && mode_ == FileDialogMode::Open)
            o.filters.push_back({title_.empty() ? "Files" : title_, patterns_});
        std::weak_ptr<char> alive = alive_;
        show_file_dialog(*ctx, std::move(o), [this, alive](std::vector<std::string> paths) {
            if (!alive.expired()) deliver(std::move(paths));
        });
    }

    // True while files are dragged over this zone.
    bool drag_over() const { return ctx && ctx->file_drag_target() == this; }

    bool focusable() const override { return true; }
    bool paints_drop_highlight() const override { return true; }

    Size measure(const Constraints& c) override {
        float w = 0, h = 2 * kPad + kIcon;
        if (ctx) {
            Size ts = ctx->text_size(title_);
            w = ts.w;
            h += kGap + ts.h;
            if (!hint_.empty()) {
                Size hs = ctx->text_size(hint_, hint_opts(ctx->theme()));
                w = std::fmax(w, hs.w);
                h += 2.f + hs.h;
            }
        }
        return c.clamp({std::fmax(w + 2 * kPad, 160.f), h});
    }

    void paint(const PaintEnv& env) const override {
        const Theme& t = env.theme;
        const bool over = drag_over() && enabled;
        const float hv = enabled ? hover_.value : 0.f;
        Color fill = t.surface.lerp(t.surface_alt, .5f * hv);
        if (over) fill = t.surface.lerp(t.accent, .18f);
        env.list.rect(bounds, fill, t.radius);
        Color edge = over ? t.accent : t.border.lerp(t.accent, .6f * hv);
        if (!enabled) edge = t.border.faded(.6f);
        if (over) env.list.hollow_rect(bounds.inset(1.f), edge, 2.f, t.radius);
        else paint_dashes(env, bounds.inset(.5f), edge, t.radius);

        // Icon, title and hint, centred as a block.
        float title_h = ctx ? ctx->text_metrics().line_height : 0.f;
        float hint_h = ctx && !hint_.empty() ? ctx->text_metrics(hint_opts(t)).line_height + 2.f : 0.f;
        float block = kIcon + kGap + title_h + hint_h;
        float y = bounds.center().y - block * .5f;
        Color ink = !enabled ? t.text_dim : over ? t.accent : t.text;
        paint_icon(env.list, mode_ == FileDialogMode::Folder ? Icon::Folder : Icon::Upload,
                   {bounds.center().x - kIcon * .5f, y, kIcon, kIcon},
                   over ? t.accent : t.text_dim);
        y += kIcon + kGap;
        TextOpts o;
        o.color = ink;
        o.align = TextAlign::Center;
        o.overflow = TextOverflow::Ellipsis;
        Rect line{bounds.x + kPad * .5f, y, std::fmax(bounds.w - kPad, 0.f), title_h};
        env.text_in(line, title_, o);
        if (!hint_.empty()) {
            TextOpts h = hint_opts(t);
            h.align = TextAlign::Center;
            h.overflow = TextOverflow::Ellipsis;
            env.text_in({line.x, y + title_h + 2.f, line.w, hint_h}, hint_, h);
        }
    }

    bool on_event(const Event& e) override {
        switch (e.type) {
        case Event::Type::MouseMove:
            hover_.target = bounds.contains(e.pos) ? 1.f : 0.f;
            return false;
        case Event::Type::MouseLeave:
            hover_.target = 0.f;
            return false;
        case Event::Type::MousePress:
            return e.button == MouseLeft && enabled && bounds.contains(e.pos);
        case Event::Type::Click:
            if (e.button != MouseLeft || !enabled) return false;
            browse();
            return true;
        case Event::Type::KeyPress:
            if (focused && (e.key == Key::Enter || e.key == Key::Space)) {
                browse();
                return true;
            }
            return false;
        default:
            return false;
        }
    }

    void tick(Time t) override { hover_.advance(t.dt); }

    const char* widget_type() const override { return "DropZone"; }

private:
    static constexpr float kPad = 16.f, kIcon = 24.f, kGap = 6.f;

    TextOpts hint_opts(const Theme& t) const {
        TextOpts o;
        o.size = t.small_font_px;
        o.color = t.text_dim;
        return o;
    }

    void install_drop() {
        // Folder drops are checked on arrival; files by pattern.
        std::vector<std::string> pats = mode_ == FileDialogMode::Folder
                                            ? std::vector<std::string>{}
                                            : patterns_;
        on_drop_files([this](std::vector<std::string> paths) { deliver(std::move(paths)); },
                      std::move(pats));
    }

    void deliver(std::vector<std::string> paths) {
        if (mode_ == FileDialogMode::Folder) {
            std::vector<std::string> dirs;
            for (auto& p : paths) {
                std::error_code ec;
                const std::filesystem::path fp(std::u8string(p.begin(), p.end())); // UTF-8
                if (std::filesystem::is_directory(fp, ec))
                    dirs.push_back(std::move(p));
            }
            paths = std::move(dirs);
        }
        if (paths.empty()) return;
        if (!multiple_) paths.resize(1);
        if (on_files_) {
            auto fn = on_files_; // the handler may remove this zone
            fn(std::move(paths));
        }
    }

    // A dashed outline: dashes along the straight edges, between the
    // rounded corners.
    static void paint_dashes(const PaintEnv& env, Rect r, Color c, float radius) {
        const float dash = 6.f, gap = 4.f, w = 1.5f;
        const float rad = std::fmin(radius, std::fmin(r.w, r.h) * .5f);
        auto edge = [&](Vec2 a, Vec2 b) {
            Vec2 d{b.x - a.x, b.y - a.y};
            float len = std::sqrt(d.x * d.x + d.y * d.y);
            if (len <= 0) return;
            Vec2 u{d.x / len, d.y / len};
            // Centre the pattern so both ends look alike.
            float n = std::floor((len + gap) / (dash + gap));
            if (n < 1) {
                env.list.line(a, b, c, w);
                return;
            }
            float off = (len - (n * dash + (n - 1) * gap)) * .5f;
            for (float i = 0; i < n; ++i) {
                float s = off + i * (dash + gap);
                env.list.line({a.x + u.x * s, a.y + u.y * s},
                              {a.x + u.x * (s + dash), a.y + u.y * (s + dash)}, c, w);
            }
        };
        edge({r.x + rad, r.y}, {r.right() - rad, r.y});
        edge({r.right(), r.y + rad}, {r.right(), r.bottom() - rad});
        edge({r.right() - rad, r.bottom()}, {r.x + rad, r.bottom()});
        edge({r.x, r.bottom() - rad}, {r.x, r.y + rad});
    }

    std::string title_, hint_ = "or click to browse", dialog_title_;
    std::vector<std::string> patterns_;
    bool multiple_ = false;
    FileDialogMode mode_ = FileDialogMode::Open;
    Anim hover_{0, 0, 15};
    std::function<void(std::vector<std::string>)> on_files_;
    std::shared_ptr<char> alive_ = std::make_shared<char>(); // browse() answers check it
};

} // namespace slikui
