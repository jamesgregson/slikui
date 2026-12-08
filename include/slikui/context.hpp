// slikui/context.hpp - Context: root widget tree + theme + font + sink wiring.
//
// Typical frame:
//   while (running) {
//     while (event = window.poll()) ctx.handle(event);
//     ctx.tick({now, dt});   // attach -> layout -> widget animation ticks
//     ctx.render();          // paint -> sink
//   }
#pragma once

#include "slikui/core/file_dialog.hpp"
#include "slikui/layout/layout.hpp"
#include "slikui/render/sink.hpp"
#include "slikui/style/theme.hpp"
#include "slikui/text/font.hpp"
#include "slikui/text/text.hpp"
#include "slikui/widgets/env.hpp"
#include "slikui/widgets/widget.hpp"

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <functional>
#include <iterator>
#include <memory>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

namespace slikui {

class Menu; // widgets/menus.hpp - borrowed popups, opened by right-click
class Dialog; // widgets/shells.hpp - floating shell layer (see open_dialog)

// Where an anchored popup opens relative to its anchor widget. When the
// preferred side would leave the frame, the popup flips to the opposite side
// and is then clamped fully inside the frame.
enum class PopupDir : std::uint8_t { Below, Above, Right, Left };

// A file drag or drop as a host reports it (GlfwInput, SdlInput queue these
// beside their Events). Context::handle(drop) applies it: Over ->
// drag_files_over, Drop -> drop_files, End -> drag_files_end.
struct FileDropEvent {
    enum class Kind : std::uint8_t {
        Over, // files are being dragged at pos (SDL3 only)
        Drop, // paths were dropped at pos
        End,  // the drag left the window or was cancelled
    };
    Kind kind = Kind::Drop;
    Vec2 pos = Vec2::zero();        // logical px, like mouse events
    std::vector<std::string> paths; // Drop: UTF-8 paths
};

// Pushes a tooltip popup showing `text` at `pos`; returns it. Defined after
// Context (needs the complete type); declared here so Context can call it.
Widget& show_tooltip_for(Context& ctx, const std::string& text, Vec2 pos);

class Context {
public:
    explicit Context(IRenderSink& sink) : sink_(&sink) {
        fonts_.body().set_texture_id(next_texture_id());
        fonts_.set_texture_source([this] { return next_texture_id(); });
    }
    // Expire the liveness token first: borrowed widgets (Menu, Dialog) that
    // outlive this Context must not call back into it from their destructor.
    ~Context() {
        alive_.reset();
        clear_tree();
    }
    Context(const Context&) = delete;
    Context& operator=(const Context&) = delete;

    // --- configuration ---

    Theme& theme() { return theme_; }
    const Theme& theme() const { return theme_; }

    // The body font's regular face (what load_font_file loads).
    text::Font& font() { return fonts_.body(); }

    bool load_font_file(const std::string& path) { return fonts_.body().load_file(path); }
    bool load_font_memory(const std::uint8_t* data, size_t len) {
        return fonts_.body().load_memory(data, len);
    }

    // --- font families ---
    //
    // Fonts are registered by family name, one face per style. Three names
    // are roles every text call understands: "body" (the default - the font
    // load_font_file/load_font_memory load), "heading" and "mono". Asking
    // for an unregistered family falls back to "body"; asking for a style
    // the family lacks synthesizes it from the closest face.
    //
    //   ctx.add_font("mono", "/path/JetBrainsMono-Regular.ttf");
    //   ctx.add_font("body", "/path/Inter-Bold.ttf", text::FontStyle::Bold);
    //
    // `face` selects a face inside a .ttc collection; -1 picks the face whose
    // style bits (head.macStyle) match `style`. False when the file can't be
    // loaded; the family then keeps using its other faces.
    bool add_font(std::string_view family, const std::string& path,
                  text::FontStyle style = text::FontStyle::Regular, int face = 0) {
        return fonts_.add_font(family, path, style, face);
    }
    bool add_font_memory(std::string_view family, const std::uint8_t* data, size_t len,
                         text::FontStyle style = text::FontStyle::Regular, int face = 0) {
        return fonts_.add_font_memory(family, data, len, style, face);
    }
    bool has_font(std::string_view family) const { return fonts_.has_font(family); }

    text::FontLibrary& fonts() { return fonts_; }

    // --- text (logical px; see slikui/text/text.hpp) ---

    // Size of `s` drawn with `o`: widest line advance x block height. Wraps
    // when o.wrap and o.max_width > 0. Use it from measure().
    Size text_size(std::string_view s, const TextOpts& o = {}) {
        auto rq = fonts_.request(o, theme_);
        if (!rq.font->valid()) return {};
        float avail = o.max_width > 0 ? theme_.s(o.max_width) : 0.f;
        const text::TextLayout& lay =
            fonts_.layout(s, rq, o.wrap ? avail : 0.f,
                          o.overflow == TextOverflow::Ellipsis && !o.wrap ? avail : 0.f);
        float inv = 1.f / theme_.scale;
        return {text::layout_advance(lay) * inv, lay.size.h * inv};
    }

    TextMetrics text_metrics(const TextOpts& o = {}) {
        auto rq = fonts_.request(o, theme_);
        float inv = 1.f / theme_.scale;
        return {rq.font->ascent(rq.px) * inv, rq.font->descent(rq.px) * inv,
                rq.font->line_height(rq.px) * inv};
    }

    // A block to keep: draw with env.draw(block, pos), hit-test, caret and
    // selection queries. Wraps to `wrap_width` when > 0 (lines align inside
    // it per o.align); o.wrap / o.max_width are ignored here, except that
    // TextOverflow::Ellipsis truncates to o.max_width.
    TextBlock text_layout(std::string_view s, float wrap_width = 0, const TextOpts& o = {}) {
        auto rq = fonts_.request(o, theme_);
        float inv = 1.f / theme_.scale;
        Color col = o.color.a > 0 ? o.color : theme_.text;
        if (!rq.font->valid()) return TextBlock::make({}, std::string(s), inv, 0, o.align, col);
        float wrap = wrap_width > 0 ? theme_.s(wrap_width) : 0.f;
        float ell = o.overflow == TextOverflow::Ellipsis && wrap <= 0 && o.max_width > 0
                        ? theme_.s(o.max_width) : 0.f;
        text::TextLayout lay = text::layout_fitted(*rq.font, s, rq.px, wrap, ell, rq.flags);
        return TextBlock::make(std::move(lay), std::string(s), inv, wrap, o.align, col);
    }

    void set_frame_size(Vec2 size) { frame_ = size; }
    Vec2 frame_size() const { return frame_; }

    // --- cursor shapes (host-provided) ---
    //
    // The host turns Cursor values into real system cursors (GLFW does this
    // via attach); without a callback, widget cursor requests are no-ops.
    Context& set_cursor_host(std::function<void(Cursor)> f) {
        cursor_host_ = std::move(f);
        return *this;
    }

    // --- clipboard (host-provided) ---
    //
    // The window system owns the real clipboard; slikui reaches it through two
    // host callbacks (the GLFW wrapper installs glfwGetClipboardString /
    // glfwSetClipboardString via GlfwWindow::attach). Headless hosts (tests)
    // may inject fakes; with no callbacks set, clipboard operations are
    // silent no-ops.
    Context& set_clipboard_source(std::function<std::string()> f) {
        clipboard_source_ = std::move(f);
        return *this;
    }
    Context& set_clipboard_sink(std::function<void(std::string)> f) {
        clipboard_sink_ = std::move(f);
        return *this;
    }
    std::string clipboard_text() const {
        return clipboard_source_ ? clipboard_source_() : std::string{};
    }
    void set_clipboard_text(std::string text) {
        if (clipboard_sink_) clipboard_sink_(std::move(text));
    }

    // --- file drops (host-provided) ---
    //
    // Files dragged in from the desktop. The host reports them: GlfwInput and
    // SdlInput do (and GlfwWindow / SdlWindow through them). drop_files hands
    // the paths to the nearest widget under `pos` that takes them
    // (Widget::on_drop_files, filtered by its patterns), else to
    // on_files_dropped, and returns true when one of them took the drop.
    // A drop closes open popups unless it lands on one. While a modal dialog
    // is open only drops on it (or a popup) count, and while a host file
    // chooser is open none do. `pos` is in logical px, like mouse events.
    bool drop_files(Vec2 pos, std::vector<std::string> paths);
    // Optional, for hosts that report the drag before the drop (SDL3): files
    // are being dragged at `pos`. Sets file_drag_target(), which is
    // highlighted. File names are not known yet, so every widget with a drop
    // handler counts, whatever its patterns.
    void drag_files_over(Vec2 pos);
    // Applies a host's FileDropEvent (see above).
    void handle(const FileDropEvent& d) {
        switch (d.kind) {
        case FileDropEvent::Kind::Over: drag_files_over(d.pos); break;
        case FileDropEvent::Kind::Drop: drop_files(d.pos, d.paths); break;
        case FileDropEvent::Kind::End: drag_files_end(); break;
        }
    }
    // The drag left the window or was cancelled (drop_files ends it too).
    void drag_files_end() {
        file_drag_active_ = false;
        drag_target_ = nullptr;
    }
    bool file_drag_active() const { return file_drag_active_; }
    // The widget files dragged now would go to; null when none would (or
    // no drag is reported).
    Widget* file_drag_target() const { return drag_target_; }
    // Files dropped where no widget takes them, with the drop position.
    Context& on_files_dropped(std::function<void(std::vector<std::string>, Vec2)> f) {
        files_dropped_ = std::move(f);
        return *this;
    }
    // The accent outline over file_drag_target() (default on). Widgets that
    // paint their own (Widget::paints_drop_highlight) never get it.
    Context& set_drop_highlight(bool on) {
        drop_highlight_ = on;
        return *this;
    }
    bool drop_highlight() const { return drop_highlight_; }

    // --- posted work ---
    //
    // Runs `f` on the UI thread at the start of the next tick(), outside
    // event handling. Safe to call from any thread (e.g. a native dialog's
    // completion callback). Work posted while the queue runs runs in the
    // same tick, up to a few rounds; the rest waits for the next tick. If
    // `f` throws, the exception leaves tick() and the work queued after it
    // runs at the next tick.
    void post(std::function<void()> f) {
        std::lock_guard<std::mutex> lock(posted_->mutex);
        posted_->items.push_back(std::move(f));
    }

    // --- file choosers (host-provided) ---
    //
    // The host's native file chooser (see core/file_dialog.hpp). The SDL3
    // and GLFW backends install one in attach_services; without one,
    // show_file_dialog (widgets/shells.hpp) uses the in-UI FileBrowser.
    Context& set_file_dialog_host(FileDialogHost f) {
        file_dialog_host_ = std::move(f);
        return *this;
    }
    const FileDialogHost& file_dialog_host() const { return file_dialog_host_; }
    // True while a host file chooser is open. The app's input is blocked
    // meanwhile (as under a modal dialog): the chooser owns the user.
    bool host_dialog_open() const { return host_dialogs_open_ > 0; }

    // Hands a request to the host chooser: false when there is no host or
    // it declines (nothing else happens then). On acceptance the app's
    // input state is reset (the chooser takes the pointer and keyboard) and
    // input stays blocked until the result reaches `done`, on the UI thread
    // during a later tick(). Call it outside event handling - it may block
    // until the user closes the chooser. show_file_dialog does all this.
    bool start_host_file_dialog(const FileDialogOptions& o, const FileDialogDone& done) {
        if (!file_dialog_host_) return false;
        const std::uint64_t id = ++host_dialog_seq_;
        host_dialog_done_.push_back({id, done});
        // The host's callback carries only the id and a weak queue
        // reference: it may run on another thread, or after this Context
        // is gone. The app's callback stays here, on the UI thread.
        struct Token {
            std::weak_ptr<PostQueue> queue;
            Context* ctx;
            std::uint64_t id;
            std::atomic<bool> fired{false};
            void deliver(std::vector<std::string> paths) {
                if (fired.exchange(true)) return; // exactly once
                if (auto q = queue.lock()) {
                    std::lock_guard<std::mutex> lock(q->mutex);
                    q->items.push_back([c = ctx, i = id, p = std::move(paths)]() mutable {
                        c->finish_host_dialog(i, std::move(p));
                    });
                }
            }
            ~Token() { deliver({}); } // dropped uncalled: a cancel
        };
        auto token = std::make_shared<Token>();
        token->queue = posted_;
        token->ctx = this;
        token->id = id;
        bool accepted = file_dialog_host_(
            o, [token](std::vector<std::string> paths) { token->deliver(std::move(paths)); });
        if (!accepted) {
            token->fired = true; // no cancel for a declined request
            host_dialog_done_.pop_back();
            return false;
        }
        ++host_dialogs_open_;
        // The chooser took the pointer and keyboard: releases and key-ups
        // will not come back here.
        Event lost{};
        lost.type = Event::Type::FocusLost;
        handle(lost);
        return true;
    }

    // --- tree ---

    template <class T, class... Args>
    T& set_root(Args&&... args) {
        root_.reset(new T(std::forward<Args>(args)...));
        return *static_cast<T*>(root_.get());
    }
    void set_root(std::unique_ptr<Widget> w) { root_.reset(w.release()); }
    Widget* root() { return root_.get(); }

    Widget* find(const std::string& id) { return root_ ? root_->find(id) : nullptr; }

    // Destroys the widget tree, popups and deferred closures, releasing the
    // Python callbacks they hold. The Python bindings route App.close() /
    // App.__del__ through this: a callback capturing a widget wrapper forms a
    // cycle closed by C++ ownership, which the GC cannot traverse - destroying
    // the tree while the interpreter is alive is what makes shutdown
    // leak-free (see python/tests/test_shutdown_leaks.py). Not safe to call
    // from inside a widget callback: destruction is immediate, not deferred.
    void clear_tree() {
        // Teardown is silent: no FocusLost/MouseLeave callbacks into widgets
        // (or Python) that are about to be destroyed.
        if (focused_) focused_->focused = false; // flag while still alive
        focused_ = nullptr;
        focus_notes_.clear();
        mouse_capture_ = nullptr;
        hover_ = nullptr;
        reset_press_state();
        tooltip_open_ = false;
        tooltip_popup_ = nullptr;
        tooltip_text_.clear();
        pending_tip_.clear();
        tooltip_dismissed_ = false;
        hover_since_ = -1;
        inside_press_ = false;
        focus_visible_ = false;
        menu_bar_ = menu_return_ = nullptr;
        popups_.clear();  // popup widgets may hold callbacks
        dialogs_.clear(); // dialog entries (owned dialogs move to closing_)
        host_dialog_done_.clear(); // app callbacks of open host choosers
        host_dialogs_open_ = 0;
        files_dropped_ = nullptr; // may hold Python callables
        drag_files_end();
        {
            std::lock_guard<std::mutex> lock(posted_->mutex);
            posted_->items.clear(); // posted closures may hold callbacks
        }
        toasts_.clear();  // owned toast widgets
        root_.reset();    // the tree itself
        flush_closing();  // widgets deferred by close_popups()
        shortcuts_.clear(); // may hold Python callables
    }

    // --- input ---

    // NOTE: popup destruction is deferred to the end of handle() - callbacks
    // may close the popup they're executing in.
    void handle(const Event& e) {
        {
            Busy busy(*this); // focus notifications flush when this closes
            handle_event(e);
            end_menu_session_if_closed();
        }
        flush_closing();
    }

    // Open the menu bar of the active layer (the topmost modal dialog, else
    // the tree) from the keyboard: its menu opens with the first row
    // highlighted and focus on the title. When the menus close again - an
    // item chosen, Escape, a click elsewhere - focus returns to where it
    // was. F10 calls this; apps may bind other keys to it (e.g. a bare Alt
    // press, which hosts don't report as a key). False when the layer has
    // no visible menu bar.
    bool open_menu_bar() {
        Busy busy(*this);
        Widget* layer = topmost_modal();
        if (!layer) layer = root_.get();
        if (!layer) return false;
        Widget* back = focused_;
        Widget* bar = find_menu_bar(*layer);
        if (!bar) return false;
        focus_visible_ = true;
        menu_bar_ = bar;
        menu_return_ = back && !inside(back, bar) ? back : nullptr;
        return true;
    }

    Widget* focused() { return focused_; }
    Widget* hovered() { return hover_; }

    // True while focus should be drawn (a focus ring): from keyboard
    // navigation (Tab, arrows, Home/End, PageUp/PageDown) until the next
    // mouse press. Clicking a widget focuses it without a ring, like
    // :focus-visible on the web. Apps may set it, e.g. after focusing a
    // field in code for a keyboard user.
    bool focus_visible() const { return focus_visible_; }
    void set_focus_visible(bool v) { focus_visible_ = v; }

    // Scroll every scrolling ancestor of `w` so `r` (absolute, usually part
    // of `w`) is in view - e.g. a list keeping its keyboard selection visible.
    void reveal_rect(Widget& w, Rect r) {
        for (Widget* p = w.parent; p; p = p->parent) r.y -= p->scroll_into_view(r);
    }

    // Moves keyboard focus. The widget losing focus receives FocusLost and
    // the one gaining it FocusGained (no bubbling). Notifications are queued
    // and delivered once the Context is between operations, so a handler
    // may itself change focus or close popups safely.
    void set_focus(Widget* w) {
        if (focused_ == w) return;
        if (focused_) {
            focused_->focused = false;
            focus_notes_.push_back({focused_, Event::Type::FocusLost});
        }
        focused_ = w;
        if (focused_) {
            focused_->focused = true;
            focus_notes_.push_back({focused_, Event::Type::FocusGained});
        }
        if (busy_ == 0) flush_focus_notes();
    }

    // --- frame ---

    void tick(Time t) {
        if (busy_ == 0) run_posted();
        {
            Busy busy(*this);
            tick_pass(t);
        }
        // Widgets retired during the pass (Widget::remove, expired toasts).
        if (busy_ == 0) flush_closing();
    }

private:
    void tick_pass(Time t) {
        now_ = t.now;
        end_menu_session_if_closed(); // menus closed by app code between events
        if (!(theme_ == seen_theme_)) { // zoom, preset, palette edit
            seen_theme_ = theme_;
            if (root_) root_->theme_changed_tree();
            for (auto& p : popups_) p.widget->theme_changed_tree();
            for (auto& ts : toasts_) ts.widget->theme_changed_tree();
            for (auto& d : dialogs_) d.widget->theme_changed_tree();
        }
        if (!root_) return;
        attach_tree(*root_);
        root_->measure(Constraints::tight({frame_.x, frame_.y}));
        root_->arrange({0, 0, frame_.x, frame_.y});
        root_->tick_tree(t);
        for (auto& p : popups_) {
            attach_tree(*p.widget); // like root_: catch subtrees grown since push
            layout_popup(p);
            p.widget->tick_tree(t); // menus animate hover, toasts fade
        }
        for (auto& d : dialogs_) {
            attach_tree(*d.widget);
            layout_dialog(d);
            d.widget->tick_tree(t);
        }
        // Expired toasts leave (destroyed at the end of this pass).
        for (size_t i = toasts_.size(); i-- > 0;) {
            if (t.now >= toasts_[i].expires_at) {
                if (focused_ && inside(focused_, toasts_[i].widget.get())) set_focus(nullptr);
                closing_.push_back(std::move(toasts_[i].widget));
                toasts_.erase(toasts_.begin() + long(i));
            }
        }
        layout_toasts();
        for (auto& ts : toasts_) ts.widget->tick_tree(t);
        update_tooltip(t);
    }

public:

    void render(bool clear = true) {
        if (!sink_) return;
        DrawList list;
        const PaintEnv env{list, theme_, fonts_.body(), &fonts_, {0, 0, frame_.x, frame_.y}};
        if (clear) list.rect({0, 0, frame_.x, frame_.y}, theme_.background);
        // Layers, bottom to top: tree, toasts, modal dim, dialogs, popups.
        // A file-drag outline goes on top of its target's layer.
        if (root_) {
            root_->paint_tree(env);
            paint_drop_highlight(env, root_.get());
        }
        for (auto& ts : toasts_) ts.widget->paint_tree(env);
        if (topmost_modal()) // dim everything under dialogs
            list.rect({0, 0, frame_.x, frame_.y}, Color::black().faded(.45f));
        for (auto& d : dialogs_) {
            d.widget->paint_tree(env);
            paint_drop_highlight(env, d.widget);
        }
        for (auto& p : popups_) {
            p.widget->paint_tree(env);
            paint_drop_highlight(env, p.widget);
        }
        // After painting: widgets that lay out text in paint() (Slider's
        // value) rasterize new glyphs into the atlas there, and the sink
        // must see them this frame, not the next.
        upload_dirty_textures();
        sink_->render(list, frame_);
        fonts_.end_frame(); // drop env.text() layouts nobody drew for a while
    }

    // --- popups ---
    //
    // Popups float above the tree - and above dialogs, so a Dropdown or
    // popover opened inside a dialog shows over it - and are dismissed by
    // clicking outside,
    // Escape (topmost only), or FocusLost. They form a stack - a submenu is
    // pushed above its parent menu - and clicks are resolved against the
    // topmost popup containing the cursor: everything above it closes, the
    // popup itself stays (unless the click lands outside every popup, which
    // closes the whole stack).
    //
    // Closing a popup that holds keyboard focus hands focus back to the
    // widget focused when it opened (a Dropdown opened from the keyboard,
    // Escape out of its list: focus is on the Dropdown again).
    //
    // Two ownership flavors: owned popups (tooltips, Dropdown) are destroyed
    // by Context on close; borrowed popups (Menu) stay owned by the caller and
    // must outlive their time on the stack.
    Widget& push_popup(std::unique_ptr<Widget> w, Vec2 pos) {
        Widget::WidgetPtr owned(w.release());
        Widget& ref = *owned;
        popups_.push_back(Popup{std::move(owned), &ref, nullptr, pos, PopupDir::Below});
        popups_.back().restore_focus = focused_;
        attach_tree(ref);
        layout_popup(popups_.back());
        return ref;
    }
    Widget& push_popup(Widget& w, Vec2 pos) {
        popups_.push_back(Popup{nullptr, &w, nullptr, pos, PopupDir::Below});
        popups_.back().restore_focus = focused_;
        attach_tree(w);
        layout_popup(popups_.back());
        return w;
    }
    // Anchored variants: open beside `anchor` toward `dir` (flipping to the
    // opposite side and clamping into the frame when needed).
    Widget& push_popup(std::unique_ptr<Widget> w, Widget& anchor, PopupDir dir) {
        Widget::WidgetPtr owned(w.release());
        Widget& ref = *owned;
        popups_.push_back(Popup{std::move(owned), &ref, &anchor, {}, dir});
        popups_.back().restore_focus = focused_;
        attach_tree(ref);
        layout_popup(popups_.back());
        return ref;
    }
    Widget& push_popup(Widget& w, Widget& anchor, PopupDir dir) {
        popups_.push_back(Popup{nullptr, &w, &anchor, {}, dir});
        popups_.back().restore_focus = focused_;
        attach_tree(w);
        layout_popup(popups_.back());
        return w;
    }
    // Open `w` (typically a Menu) as a floating popup at a screen position.
    // The right-click handler calls this for widgets with a context menu;
    // apps may call it directly for custom triggers.
    template <class W>
    Widget& open_context_menu(W& w, Vec2 pos) {
        return push_popup(w, pos);
    }

    void close_popups() {
        Busy busy(*this);
        for (size_t i = popups_.size(); i-- > 0;) retire_popup(popups_[i]); // topmost first
        popups_.clear();
    }
    bool has_popups() const { return !popups_.empty(); }
    // The text of the tooltip showing now; "" when none is.
    const std::string& tooltip_text() const {
        static const std::string none;
        return tooltip_open_ ? tooltip_text_ : none;
    }
    size_t popup_count() const { return popups_.size(); }
    Widget* popup(size_t i) { return popups_[i].widget; }
    // Index of the popup whose widget is exactly `w`, or -1 (menus use this to
    // detect "is my submenu already open" and toggle it).
    long popup_index(const Widget* w) const {
        for (size_t i = 0; i < popups_.size(); ++i)
            if (popups_[i].widget == w) return long(i);
        return -1;
    }
    bool popup_open(const Widget* w) const { return popup_index(w) >= 0; }
    // Close every popup above the one containing `anchor` (menus: opening a
    // submenu closes its siblings; an anchor outside all popups closes all).
    // Also used as "close the topmost popup" via close_topmost_popup (Escape).
    void close_popups_above(Widget& anchor) {
        long k = -1;
        for (long i = long(popups_.size()) - 1; i >= 0; --i)
            if (inside(&anchor, popups_[size_t(i)].widget)) {
                k = i;
                break;
            }
        close_popups_above_index(k);
    }
    void close_topmost_popup() {
        if (popups_.empty()) return;
        close_popups_above_index(long(popups_.size()) - 2);
    }

    // --- dialogs ---
    //
    // Floating shell windows above the tree and toasts, below popups
    // (Dialog, MessageBox, FileBrowser - widgets/shells.hpp). Borrowed
    // entries are app-owned and must outlive their stay; owned entries are
    // destroyed on close. A modal dialog dims the app and traps presses
    // outside it (and outside the popups opened over it).
    //
    // Opening or closing a dialog closes the popup stack: a menu or popover
    // that opened the dialog would otherwise sit above it, and a popup
    // opened from inside a closing dialog would outlive it.
    template <class D>
    Widget& open_dialog(std::unique_ptr<D> d) {
        close_popups();
        D& ref = *d; // D is complete at the call site
        Widget::WidgetPtr owned(d.release());
        dialogs_.push_back(DialogEntry{std::move(owned), &ref, ref.modal()});
        attach_tree(ref);
        layout_dialog(dialogs_.back());
        return ref;
    }
    // Borrowed flavor: the app keeps the dialog alive (like Menu).
    template <class D>
    Widget& open_dialog(D& d) {
        close_popups();
        dialogs_.push_back(DialogEntry{nullptr, &d, d.modal()});
        attach_tree(d);
        layout_dialog(dialogs_.back());
        return d;
    }
    void close_dialog(Widget& d) {
        Busy busy(*this);
        for (size_t i = dialogs_.size(); i-- > 0;) {
            if (dialogs_[i].widget == &d) {
                close_popups();
                if (focused_ && inside(focused_, dialogs_[i].widget))
                    set_focus(nullptr);
                focus_notes_.push_back({dialogs_[i].widget, Event::Type::PopupClosed});
                if (dialogs_[i].owned)
                    closing_.push_back(std::move(dialogs_[i].owned));
                if (dialogs_[i].hold)
                    closing_holds_.push_back({dialogs_[i].widget, std::move(dialogs_[i].hold)});
                dialogs_.erase(dialogs_.begin() + long(i));
            }
        }
    }
    size_t dialog_count() const { return dialogs_.size(); }

    // Keep `hold` alive while `w` is open as a popup or dialog; it is
    // released once `w` has closed (after its PopupClosed, at the same safe
    // point owned popups are destroyed). For a borrowed widget whose
    // lifetime something else manages - the Python bindings pin the
    // widget's Python object this way, so a temporary passed to push_popup
    // or open_dialog can't be freed while it is on screen. False when `w`
    // isn't open.
    bool hold_while_open(const Widget& w, std::shared_ptr<void> hold) {
        for (size_t i = popups_.size(); i-- > 0;)
            if (popups_[i].widget == &w) {
                popups_[i].hold = std::move(hold);
                return true;
            }
        for (auto& d : dialogs_)
            if (d.widget == &w) {
                d.hold = std::move(hold);
                return true;
            }
        return false;
    }
    Widget* dialog(size_t i) { return dialogs_[i].widget; }

    // --- toasts ---
    //
    // Transient corner notices: pushed owned, stacked upward from the
    // bottom-right corner (newest at the bottom), removed automatically after
    // `seconds` (measured from the last tick's time). Toasts are their own
    // layer - painted above the tree, below dialogs and popups - and are
    // passive: never
    // hit-tested, so clicks, hover and wheel pass through to what is under
    // them, and they neither close nor are closed by the popup stack.
    Widget& push_toast(std::unique_ptr<Widget> w, double seconds) {
        Widget& ref = *w;
        toasts_.push_back(ToastEntry{Widget::WidgetPtr(w.release()), now_ + seconds});
        attach_tree(ref);
        layout_toasts();
        return ref;
    }
    size_t toast_count() const { return toasts_.size(); }
    Widget* toast(size_t i) { return toasts_[i].widget.get(); }

    // --- shortcuts ---
    //
    // Global accelerators, checked on KeyPress before widget dispatch. A
    // shortcut requires at least one modifier so plain typing never fires one;
    // matching is exact (Ctrl+S != Ctrl+Shift+S).
    Context& add_shortcut(Key key, unsigned mods, std::function<void()> action) {
        shortcuts_.push_back(Shortcut{key, mods, std::move(action)});
        return *this;
    }
    void clear_shortcuts() { shortcuts_.clear(); }

    // --- textures ---

    std::uint32_t next_texture_id() { return next_tex_id_++; }

    // A texture id will never be drawn again (its owning widget died):
    // forwards to IRenderSink::release so the sink can free it.
    void release_texture(std::uint32_t id) {
        if (sink_ && id) sink_->release(id);
    }

    // The sink lost every texture it held (GPU context lost or recreated,
    // sink reset): re-upload the font atlas and every live widget texture
    // on the next render().
    void invalidate_textures() {
        fonts_.for_each_font([](text::Font& f) { f.mark_dirty(); });
        if (root_) root_->invalidate_tree();
        for (auto& p : popups_) p.widget->invalidate_tree();
        for (auto& ts : toasts_) ts.widget->invalidate_tree();
        for (auto& d : dialogs_) d.widget->invalidate_tree();
    }

    // --- host routing ---
    //
    // For hosts that share input between the UI and their own scene (a 3D
    // viewport behind a panel): send a pointer event to the UI when
    // wants_mouse(pos), else to the scene; keys when wants_keyboard().

    // True when the UI should get a pointer event at `pos` (logical px): a
    // drag or press is in progress in the UI (so its release must come back
    // here), a modal dialog is open, or a popup, dialog or any widget that
    // is not mouse_transparent() lies under `pos`. Pure layout (Column, Row,
    // Spacer) lets the pointer through to the scene.
    bool wants_mouse(Vec2 pos) {
        if (mouse_capture_ || topmost_modal() || host_dialog_open()) return true;
        for (Widget* t : press_target_)
            if (t) return true;
        for (auto& d : dialogs_)
            if (hit_test_in(*d.widget, pos)) return true;
        for (auto& p : popups_)
            if (hit_test_in(*p.widget, pos)) return true;
        if (!root_) return false;
        for (Widget* w = hit_test_in(*root_, pos); w; w = w->parent)
            if (!w->mouse_transparent()) return true;
        return false;
    }

    // True when the UI should get key events: a widget has keyboard focus
    // (text field, slider, ...) or a modal dialog is open.
    bool wants_keyboard() const {
        return focused_ != nullptr || topmost_modal() != nullptr || host_dialog_open();
    }

    // --- mouse capture ---

    // While captured, all mouse move/press/release events go to `w`, even
    // outside its bounds (dragging a slider, selecting text, ...).
    void capture_mouse(Widget* w) { mouse_capture_ = w; }
    void release_mouse(Widget* w) {
        if (mouse_capture_ == w) mouse_capture_ = nullptr;
    }

private:
    struct Shortcut {
        Key key;
        unsigned mods;
        std::function<void()> action;
    };

    struct DialogEntry {
        Widget::WidgetPtr owned; // null for borrowed dialogs
        Widget* widget = nullptr;
        bool modal = false;
        std::shared_ptr<void> hold; // see hold_while_open
        bool placed = false; // false until the first layout centers it
    };
    struct ToastEntry {
        Widget::WidgetPtr widget; // owned
        double expires_at = 0;
    };

    void layout_toasts() {
        const float margin = 12.f, gap = 8.f;
        float bottom = frame_.y - margin;
        for (size_t i = toasts_.size(); i-- > 0;) { // newest lowest
            Widget& w = *toasts_[i].widget;
            attach_tree(w);
            Size s = w.measure(Constraints::loose(frame_));
            s.w = std::fmin(s.w, std::fmax(frame_.x - 2 * margin, 40.f));
            float x = std::fmax(frame_.x - margin - s.w, 0.f);
            float y = std::fmax(bottom - s.h, 0.f);
            w.arrange({x, y, s.w, s.h});
            bottom = y - gap;
        }
    }

    struct Popup {
        Widget::WidgetPtr owned;  // null for borrowed popups
        Widget* widget = nullptr;
        Widget* anchor = nullptr; // position beside this widget (null = at pos)
        Vec2 pos;
        PopupDir dir = PopupDir::Below;
        std::shared_ptr<void> hold; // see hold_while_open
        Widget* restore_focus = nullptr; // focused when pushed (see retire_popup)
    };

    static bool inside(Widget* w, Widget* root) {
        for (Widget* chain = w; chain; chain = chain->parent)
            if (chain == root) return true;
        return false;
    }

    // True when `pos` is inside `modal`'s subtree bounds (dialogs are roots).
    bool inside_hit_any(Widget& modal, Vec2 pos) { return hit_test_in(modal, pos); }

    // Resolve the hover cursor from the hit chain and notify the host on
    // change (no-ops without a host callback).
    void update_cursor(Widget* hit) {
        Cursor cur = Cursor::Arrow;
        for (Widget* chain = hit; chain; chain = chain->parent)
            if (chain->cursor() != Cursor::Arrow) {
                cur = chain->cursor();
                break;
            }
        if (cur != cursor_current_) {
            cursor_current_ = cur;
            if (cursor_host_) cursor_host_(cur);
        }
    }

    void handle_event(const Event& e);
    void handle_press(const Event& e);
    void handle_release(const Event& e);

    // Marks "inside an operation": focus notifications queue until the
    // outermost Busy closes, then flush. Keeps widget callbacks from running
    // while a Context loop (popups, dialogs, tick) is mid-iteration.
    struct PostQueue {
        std::mutex mutex;
        std::vector<std::function<void()>> items;
    };
    void run_posted() {
        for (int round = 0; round < 4; ++round) {
            std::vector<std::function<void()>> batch;
            {
                std::lock_guard<std::mutex> lock(posted_->mutex);
                batch.swap(posted_->items);
            }
            if (batch.empty()) return;
            for (size_t i = 0; i < batch.size(); ++i) {
                try {
                    batch[i]();
                } catch (...) {
                    // Keep the rest for the next tick, ahead of anything
                    // posted since, then let the caller see the error.
                    std::lock_guard<std::mutex> lock(posted_->mutex);
                    posted_->items.insert(posted_->items.begin(),
                                          std::make_move_iterator(batch.begin() + long(i) + 1),
                                          std::make_move_iterator(batch.end()));
                    throw;
                }
            }
        }
    }
    void finish_host_dialog(std::uint64_t id, std::vector<std::string> paths) {
        auto it = std::find_if(host_dialog_done_.begin(), host_dialog_done_.end(),
                               [id](const auto& d) { return d.first == id; });
        if (it == host_dialog_done_.end()) return; // dropped by clear_tree
        FileDialogDone done = std::move(it->second);
        host_dialog_done_.erase(it);
        if (host_dialogs_open_ > 0) --host_dialogs_open_;
        if (done) done(std::move(paths));
    }

    struct Busy {
        Context& c;
        explicit Busy(Context& ctx) : c(ctx) { ++c.busy_; }
        ~Busy() {
            if (--c.busy_ == 0) c.flush_focus_notes();
        }
        Busy(const Busy&) = delete;
        Busy& operator=(const Busy&) = delete;
    };

    void flush_focus_notes() {
        ++busy_; // focus changes made by handlers queue onto this same pass
        for (size_t i = 0; i < focus_notes_.size(); ++i) {
            FocusNote n = focus_notes_[i];
            if (!n.widget) continue; // forgotten (destroyed) meanwhile
            // Closed and reopened within one pass (menus re-pushing
            // themselves): it never really closed.
            if (n.type == Event::Type::PopupClosed && on_screen(n.widget)) continue;
            Event e{};
            e.type = n.type;
            n.widget->on_event(e);
        }
        focus_notes_.clear();
        --busy_;
    }

    void reset_press_state() {
        for (int b = 0; b < kButtons; ++b) {
            press_target_[b] = nullptr;
            swallow_release_[b] = false;
        }
        inside_press_ = false;
        std::fill(key_down_.begin(), key_down_.end(), false);
    }

    // A widget is being destroyed: drop every raw pointer to it. Touches only
    // pointer fields (never containers being cleared) - it can run from
    // inside popups_.clear(), closing_.clear() or a dialog erase.
    void forget(const Widget* w) noexcept {
        if (focused_ == w) focused_ = nullptr;
        if (mouse_capture_ == w) mouse_capture_ = nullptr;
        if (hover_ == w) hover_ = nullptr;
        for (auto& t : press_target_)
            if (t == w) t = nullptr;
        for (auto& n : focus_notes_)
            if (n.widget == w) n.widget = nullptr;
        if (menu_bar_ == w) menu_bar_ = nullptr;
        if (menu_return_ == w) menu_return_ = nullptr;
        if (drag_target_ == w) drag_target_ = nullptr;
        // A popup anchored to it stays where it is, unanchored.
        for (auto& p : popups_) {
            if (p.anchor == w) {
                p.anchor = nullptr;
                p.pos = {p.widget->bounds.x, p.widget->bounds.y};
            }
            if (p.restore_focus == w) p.restore_focus = nullptr;
        }
    }
    friend void context_forget(Context* ctx, const Widget* w) noexcept;
    friend bool context_detach(Context* ctx, Widget& w);
    friend void context_defer_destroy(Context* ctx, Widget* w) noexcept;

    // Widget::remove: `w`'s subtree just left the tree.
    bool detach(Widget& w) {
        if (focused_ && inside(focused_, &w)) set_focus(nullptr); // FocusLost
        forget_tree(w);
        return busy_ > 0;
    }
    void forget_tree(const Widget& w) noexcept {
        forget(&w);
        for (const auto& c : w.children) forget_tree(*c);
    }
    friend void context_attach(Context* ctx, Widget& w);

    static size_t key_index(Key k) { return size_t(k) & 0xFF; }
    static bool is_navigation_key(Key k) {
        switch (k) {
        case Key::Up: case Key::Down: case Key::Left: case Key::Right:
        case Key::Home: case Key::End: case Key::PageUp: case Key::PageDown:
            return true;
        default:
            return false;
        }
    }

    // Files at `pos` go nowhere: a host chooser is open, or a modal dialog
    // and `pos` is outside it (popups above it still count).
    bool drop_blocked(Vec2 pos) {
        if (host_dialog_open()) return true;
        Widget* modal = topmost_modal();
        return modal && topmost_popup_containing(pos) < 0 && !inside_hit_any(*modal, pos);
    }
    static bool takes_drops(const Widget& w) { return w.drop_fn_ && w.enabled; }

    // The accent outline over the file-drag target, when it is in `layer`
    // (a root, dialog or popup), clipped like the target's content.
    void paint_drop_highlight(const PaintEnv& env, const Widget* layer) const {
        const Widget* t = drag_target_;
        if (!t || !drop_highlight_ || t->paints_drop_highlight()) return;
        Rect r = t->bounds;
        const Widget* top = t;
        for (const Widget* w = t; w; w = w->parent) {
            if (!w->visible) return;
            if (w != t)
                if (std::optional<Rect> c = w->clip_rect()) r = r.intersect(*c);
            top = w;
        }
        if (top != layer || r.empty()) return;
        env.list.rect(r, theme_.accent.faded(.12f), theme_.radius);
        env.list.hollow_rect(r.inset(1.f), theme_.accent, 2.f, theme_.radius);
    }

    // Topmost widget under `pos`, ignoring mouse capture.
    Widget* hit_test_uncaptured(Vec2 pos) {
        Widget* saved = mouse_capture_;
        mouse_capture_ = nullptr;
        Widget* w = hit_test(pos);
        mouse_capture_ = saved;
        return w;
    }

    void layout_popup(Popup& p) {
        Size s = p.widget->measure(Constraints::loose(frame_));
        s.w = std::fmin(s.w, std::fmax(frame_.x, 40.f));
        s.h = std::fmin(s.h, std::fmax(frame_.y, 40.f));
        Vec2 pos = p.pos;
        if (p.anchor && p.anchor->ctx == this) {
            const Rect& a = p.anchor->bounds;
            switch (p.dir) {
            case PopupDir::Below: pos = {a.x, a.bottom() + 2}; break;
            case PopupDir::Above: pos = {a.x, a.y - s.h - 2}; break;
            case PopupDir::Right: pos = {a.right() + 2, a.y}; break;
            case PopupDir::Left:  pos = {a.x - s.w - 2, a.y}; break;
            }
            // Flip to the opposite side when the preferred one overflows.
            switch (p.dir) {
            case PopupDir::Below:
                if (pos.y + s.h > frame_.y && a.y - s.h - 2 >= 0)
                    pos.y = a.y - s.h - 2;
                break;
            case PopupDir::Above:
                if (pos.y < 0 && a.bottom() + 2 + s.h <= frame_.y)
                    pos.y = a.bottom() + 2;
                break;
            case PopupDir::Right:
                if (pos.x + s.w > frame_.x && a.x - s.w - 2 >= 0)
                    pos.x = a.x - s.w - 2;
                break;
            case PopupDir::Left:
                if (pos.x < 0 && a.right() + 2 + s.w <= frame_.x)
                    pos.x = a.right() + 2;
                break;
            }
        }
        // Clamp fully inside the frame (a free popup near an edge slides in
        // instead of being clipped; a popup taller than the frame keeps its
        // clamped size and sits at the top-left corner).
        pos.x = std::clamp(pos.x, 0.f, std::fmax(frame_.x - s.w, 0.f));
        pos.y = std::clamp(pos.y, 0.f, std::fmax(frame_.y - s.h, 0.f));
        p.widget->arrange({pos.x, pos.y, s.w, s.h});
    }

    // Topmost popup whose bounds contain `pos`, or -1.
    long topmost_popup_containing(Vec2 pos) const {
        for (long i = long(popups_.size()) - 1; i >= 0; --i)
            if (popups_[size_t(i)].widget->bounds.contains(pos)) return i;
        return -1;
    }
    void close_popups_above_index(long k) {
        Busy busy(*this);
        for (long i = long(popups_.size()) - 1; i > k; --i) retire_popup(popups_[size_t(i)]);
        if (k + 1 < long(popups_.size())) popups_.resize(size_t(k + 1));
    }

    // A popup is leaving the stack: move focus inside it back to where it
    // was when the popup opened, queue its PopupClosed, and defer an owned
    // popup's destruction past that notification (closing_ is cleared after
    // the notes flush).
    void retire_popup(Popup& p) {
        if (focused_ && inside(focused_, p.widget)) {
            Widget* back = p.restore_focus;
            if (back && (inside(back, p.widget) || !on_screen_tree(back))) back = nullptr;
            set_focus(back);
        }
        focus_notes_.push_back({p.widget, Event::Type::PopupClosed});
        if (p.owned) closing_.push_back(std::move(p.owned));
        if (p.hold) closing_holds_.push_back({p.widget, std::move(p.hold)});
    }

    // Deferred destruction: retired widgets first, then the holds that kept
    // borrowed ones alive (releasing one may destroy its widget). A widget
    // closed and reopened in the same pass (a menu re-pushing itself) gets
    // its hold back instead.
    void flush_closing() {
        closing_.clear();
        auto holds = std::move(closing_holds_);
        closing_holds_.clear();
        for (auto& [w, hold] : holds) {
            for (auto& p : popups_)
                if (hold && p.widget == w && !p.hold) p.hold = std::move(hold);
            for (auto& d : dialogs_)
                if (hold && d.widget == w && !d.hold) d.hold = std::move(hold);
        }
        holds.clear(); // releases what wasn't handed back
    }

    // Dispatch an event up the chain from `w` to the root, until consumed.
    void dispatch(Widget& w, const Event& e) {
        for (Widget* chain = &w; chain; chain = chain->parent)
            if (chain->on_event(e)) return;
    }

    void attach_tree(Widget& w) {
        // expired(): a new Context reusing a destroyed one's address must
        // still re-attach (and hand out its own liveness token).
        if (w.ctx != this || w.ctx_alive_.expired()) {
            w.ctx = this;
            w.ctx_alive_ = alive_;
            w.attached(*this);
        }
        for (auto& c : w.children) attach_tree(*c);
        // NOTE: popups are attached individually in push_popup - never here,
        // or a popup re-attaching its own subtree recurses forever.
    }

    void upload_dirty_textures() {
        fonts_.for_each_font([this](text::Font& f) {
            if (!f.valid()) return;
            for (auto& page : f.atlas().pages()) {
                if (!page->dirty) continue;
                sink_->upload(TexUpload{page->tex_id, text::kAtlasPage, text::kAtlasPage,
                                        TexFormat::Alpha8, page->pixels.data()});
                page->dirty = false;
            }
        });
        // Widgets that own textures (Image, ...) report pending uploads.
        uploads_.clear();
        if (root_) root_->collect_tree(uploads_);
        for (auto& p : popups_) p.widget->collect_tree(uploads_);
        for (auto& ts : toasts_) ts.widget->collect_tree(uploads_);
        for (auto& d : dialogs_) d.widget->collect_tree(uploads_);
        for (const auto& up : uploads_) sink_->upload(up);
    }

    // --- tooltips ---

    // Hover change: MouseLeave to every widget on the old hover chain that is
    // not on the new one (deepest first), then MouseEnter down the new chain
    // (outermost first). Moving from a container onto its own child is not a
    // leave. Neither event bubbles.
    void set_hover(Widget* w, Vec2 pos) {
        hover_pos_ = pos;
        if (w == hover_) return;
        Widget* old = hover_;
        hover_ = w;
        hover_since_ = -1;
        tooltip_dismissed_ = false;
        close_tooltip();
        Event ev{};
        ev.pos = pos;
        ev.type = Event::Type::MouseLeave;
        for (Widget* c = old; c && !inside(w, c); c = c->parent) {
            c->on_event(ev);
            if (hover_ != w) return; // a handler moved hover (re-entrant move)
        }
        std::vector<Widget*> enter;
        for (Widget* c = w; c && !inside(old, c); c = c->parent) enter.push_back(c);
        ev.type = Event::Type::MouseEnter;
        for (auto it = enter.rbegin(); it != enter.rend(); ++it) {
            (*it)->on_event(ev);
            if (hover_ != w) return;
        }
    }

    // Each tick: the hovered widget's tooltip text at the pointer decides.
    // After a 0.6 s hover with the same text, it shows; while it shows, new
    // text swaps it at once (moving between rows of a list), "" closes it.
    void update_tooltip(Time t) {
        std::string want = hover_ && !inside_press_ ? hover_->tooltip_at(hover_pos_)
                                                    : std::string();
        if (tooltip_open_) {
            if (popup_index(tooltip_popup_) < 0) {
                // Closed by someone else (close_popups, a press): stay closed
                // until the text changes or the pointer moves on.
                tooltip_open_ = false;
                tooltip_popup_ = nullptr;
                tooltip_dismissed_ = true;
                pending_tip_ = tooltip_text_;
                return;
            }
            if (want == tooltip_text_) return;
            close_tooltip();
            if (!want.empty() && popups_.empty()) open_tooltip(std::move(want));
            else hover_since_ = -1;
            return;
        }
        if (want.empty() || !popups_.empty()) {
            hover_since_ = -1;
            pending_tip_.clear();
            tooltip_dismissed_ = false;
            return;
        }
        if (want == pending_tip_ && tooltip_dismissed_) return;
        if (hover_since_ < 0 || want != pending_tip_) { // new text: restart the delay
            hover_since_ = t.now;
            pending_tip_ = std::move(want);
            tooltip_dismissed_ = false;
            return;
        }
        if (t.now - hover_since_ >= 0.6) open_tooltip(std::move(want));
    }

    void open_tooltip(std::string text) {
        tooltip_popup_ =
            &show_tooltip_for(*this, text, {hover_pos_.x + 12, hover_pos_.y + 18});
        tooltip_text_ = std::move(text);
        tooltip_open_ = true;
    }

    // Close just the tooltip (and anything pushed above it).
    void close_tooltip() {
        if (!tooltip_open_) return;
        long i = popup_index(tooltip_popup_);
        if (i >= 0) close_popups_above_index(i - 1);
        tooltip_open_ = false;
        tooltip_popup_ = nullptr;
        tooltip_text_.clear();
    }

    Widget* hit_test(Vec2 pos) {
        if (mouse_capture_) return mouse_capture_;
        for (auto it = popups_.rbegin(); it != popups_.rend(); ++it) {
            // Popups float above dialogs and the root tree; the topmost one
            // wins so a submenu overlapping its parent menu gets the click.
            if (Widget* w = hit_test_in(*it->widget, pos)) return w;
        }
        for (auto it = dialogs_.rbegin(); it != dialogs_.rend(); ++it)
            if (Widget* w = hit_test_in(*it->widget, pos)) return w;
        return root_ ? hit_test_in(*root_, pos) : nullptr;
    }

    void layout_dialog(DialogEntry& d) {
        Size s = d.widget->measure(Constraints::loose(frame_));
        s.w = std::fmin(s.w, std::fmax(frame_.x - 16.f, 60.f));
        s.h = std::fmin(s.h, std::fmax(frame_.y - 16.f, 40.f));
        // First layout centers; afterwards the widget's bounds carry the
        // position (dragging moves bounds; Dialog::arrange re-pins + clamps).
        Vec2 pos = d.placed
                       ? Vec2{d.widget->bounds.x, d.widget->bounds.y}
                       : Vec2{(frame_.x - s.w) * .5f, (frame_.y - s.h) * .5f};
        d.widget->arrange({pos.x, pos.y, s.w, s.h});
        d.placed = true;
    }

    Widget* topmost_modal() const {
        for (auto it = dialogs_.rbegin(); it != dialogs_.rend(); ++it)
            if (it->modal) return it->widget;
        return nullptr;
    }
    Widget* hit_test_in(Widget& w, Vec2 pos) {
        if (!w.visible) return nullptr;
        // Children are only pickable where they are painted: a clipping
        // widget (ScrollArea) hides content scrolled out of view, so that
        // content must not steal clicks from widgets outside the clip.
        std::optional<Rect> clip = w.clip_rect();
        if (!clip || clip->contains(pos)) {
            for (auto it = w.children.rbegin(); it != w.children.rend(); ++it) {
                std::optional<Rect> child_clip = w.child_clip_rect(**it);
                if (child_clip && !child_clip->contains(pos)) continue;
                if (Widget* hit_child = hit_test_in(**it, pos)) return hit_child;
            }
        }
        return w.bounds.contains(pos) ? &w : nullptr;
    }

    // The widget a click on `w` focuses: `w` itself, or the nearest
    // focusable ancestor that takes focus from child clicks.
    Widget* nearest_focusable(Widget* w) {
        if (w && w->focusable()) return w;
        for (w = w ? w->parent : nullptr; w; w = w->parent)
            if (w->focusable()) return w->focus_on_child_click() ? w : nullptr;
        return nullptr;
    }

    void cycle_focus(bool backwards) {
        // Tab order follows the layers: tree, dialogs, popups. A modal
        // dialog confines it to itself, the dialogs above it and the popups.
        std::vector<Widget*> focusables;
        size_t first_dialog = 0;
        for (size_t i = dialogs_.size(); i-- > 0;)
            if (dialogs_[i].modal) {
                first_dialog = i;
                break;
            }
        if (!topmost_modal()) collect_focusables(root_.get(), focusables);
        for (size_t i = first_dialog; i < dialogs_.size(); ++i)
            collect_focusables(dialogs_[i].widget, focusables);
        for (auto& p : popups_) collect_focusables(p.widget, focusables);
        if (focusables.empty()) return;
        const size_t n = focusables.size();
        size_t cur = n; // n = nothing focused (or focus outside the cycle)
        for (size_t i = 0; i < n; ++i)
            if (focusables[i] == focused_) cur = i;
        size_t next;
        if (backwards) next = cur == n ? n - 1 : (cur + n - 1) % n;
        else next = cur == n ? 0 : (cur + 1) % n;
        focus_visible_ = true;
        set_focus(focusables[next]);
        reveal(focusables[next]);
    }

    // Scroll every scrolling ancestor so `w` is in view (inner first; each
    // ancestor sees the frame shifted by the scrolls already applied).
    void reveal(Widget* w) { reveal_rect(*w, w->bounds); }

    void collect_focusables(Widget* w, std::vector<Widget*>& out) {
        if (!w || !w->visible) return;
        if (w->focusable() && w->enabled) out.push_back(w);
        for (auto& c : w->children) collect_focusables(c.get(), out);
    }

    IRenderSink* sink_;
    Theme theme_;
    text::FontLibrary fonts_;
    Widget::WidgetPtr root_;
    Widget* focused_ = nullptr;
    Vec2 frame_{};
    std::uint32_t next_tex_id_ = 1;
    std::vector<Popup> popups_;
    std::vector<Widget::WidgetPtr> closing_; // deferred destruction
    // Holds of closed popups/dialogs, released after closing_ (with the
    // widget they kept alive, to hand back if it reopened).
    std::vector<std::pair<const Widget*, std::shared_ptr<void>>> closing_holds_;
    bool inside_press_ = false; // mouse button held from a press inside the tree
    bool focus_visible_ = false; // see focus_visible()
    // Keyboard menu-bar session (open_menu_bar): the bar, and the widget
    // focused before it, to return to when its menus close.
    Widget* menu_bar_ = nullptr;
    Widget* menu_return_ = nullptr;
    Widget* mouse_capture_ = nullptr;

    // Liveness token handed to attached widgets (see Widget::ctx_alive_).
    std::shared_ptr<const bool> alive_ = std::make_shared<const bool>(true);

    // Focus notifications waiting for a safe point (see set_focus / Busy).
    // Queued widget notifications: FocusLost / FocusGained / PopupClosed.
    struct FocusNote {
        Widget* widget;
        Event::Type type;
    };
    bool on_screen(const Widget* w) const {
        if (popup_open(w)) return true;
        for (const auto& d : dialogs_)
            if (d.widget == w) return true;
        return false;
    }
    // True when `w` is in a layer being shown: the root tree, an open popup
    // or an open dialog (not a retired popup awaiting destruction).
    // Depth-first: the first visible widget that opens as a menu bar.
    static Widget* find_menu_bar(Widget& w) {
        if (!w.visible) return nullptr;
        if (w.activate_menu_bar()) return &w;
        for (auto& c : w.children)
            if (Widget* hit = find_menu_bar(*c)) return hit;
        return nullptr;
    }
    // A keyboard menu-bar session ends when its menus have all closed:
    // focus left on the bar's title goes back where it was before F10.
    void end_menu_session_if_closed() {
        if (!menu_bar_ || !popups_.empty()) return;
        Widget* bar = menu_bar_;
        Widget* back = menu_return_;
        menu_bar_ = menu_return_ = nullptr;
        if (focused_ && inside(focused_, bar)) set_focus(back && on_screen_tree(back) ? back : nullptr);
    }
    bool focus_in_popup() const {
        for (const auto& p : popups_)
            if (inside(focused_, p.widget)) return true;
        return false;
    }
    bool on_screen_tree(const Widget* w) const {
        if (!w) return false;
        while (w->parent) w = w->parent;
        return w == root_.get() || on_screen(w);
    }
    std::vector<FocusNote> focus_notes_;
    int busy_ = 0;

    // Click synthesis, per mouse button (left/middle/right).
    static constexpr int kButtons = 3;
    Widget* press_target_[kButtons] = {};   // widget the press dispatched to
    bool swallow_release_[kButtons] = {};   // press opened a context menu
    int click_count_ = 0;                   // consecutive presses (Event::clicks)
    int last_press_button_ = -1;
    double last_press_time_ = -1e9;
    Vec2 last_press_pos_{};

    // Keys whose KeyPress reached a widget: only those get a KeyRelease.
    std::vector<bool> key_down_ = std::vector<bool>(256, false);

    // clipboard host callbacks (may be empty)
    std::function<std::string()> clipboard_source_;
    std::function<void(std::string)> clipboard_sink_;

    // posted work (see post) and host file choosers in flight
    std::shared_ptr<PostQueue> posted_ = std::make_shared<PostQueue>();
    FileDialogHost file_dialog_host_;
    std::vector<std::pair<std::uint64_t, FileDialogDone>> host_dialog_done_;
    std::uint64_t host_dialog_seq_ = 0;
    int host_dialogs_open_ = 0;

    // global accelerators (see add_shortcut)
    std::vector<Shortcut> shortcuts_;

    // floating shell layer (below popups) + toast expiry tracking
    std::vector<DialogEntry> dialogs_;
    std::vector<ToastEntry> toasts_;
    Theme seen_theme_; // theme as of the last tick (theme_changed detection)

    // file drops: app fallback, drag-over state
    std::function<void(std::vector<std::string>, Vec2)> files_dropped_;
    Widget* drag_target_ = nullptr;
    bool file_drag_active_ = false;
    bool drop_highlight_ = true;

    // cursor shape host callback + last-requested shape
    std::function<void(Cursor)> cursor_host_;
    Cursor cursor_current_ = Cursor::Arrow;

    // last tick's time (toast expiry reference)
    double now_ = 0;

    // tooltip state
    Widget* hover_ = nullptr;
    Vec2 hover_pos_{};
    double hover_since_ = -1;
    bool tooltip_open_ = false;
    Widget* tooltip_popup_ = nullptr; // the open tooltip (compared, never dereferenced)
    std::string tooltip_text_;        // its text
    std::string pending_tip_;         // text waiting out the hover delay
    bool tooltip_dismissed_ = false;  // closed early; stays shut until the text changes
    std::vector<TexUpload> uploads_;
};

// Free accessor used by Widget::ui_scale() (Context is complete here).
inline float theme_scale_of(const Context* ctx) {
    return ctx ? ctx->theme().scale : 1.f;
}

inline bool context_focus_visible(const Context* ctx) {
    return ctx && ctx->focus_visible();
}

// Called from ~Widget (Context is complete here).
inline void context_forget(Context* ctx, const Widget* w) noexcept {
    if (ctx) ctx->forget(w);
}

inline void context_attach(Context* ctx, Widget& w) {
    if (ctx) ctx->attach_tree(w);
}

inline bool context_detach(Context* ctx, Widget& w) {
    return ctx && ctx->detach(w);
}

inline void context_defer_destroy(Context* ctx, Widget* w) noexcept {
    if (!w) return;
    if (ctx) ctx->closing_.push_back(Widget::WidgetPtr(w));
    else w->release();
}

// noexcept: runs from widget destructors. A sink's release() must not throw
// (the Python trampoline reports Python exceptions as unraisable).
inline void context_release_texture(Context* ctx, std::uint32_t id) noexcept {
    if (ctx) ctx->release_texture(id);
}

// Minimal text widget for tooltip popups. Lives in this header (not
// widgets/text.hpp) to keep Context free of include cycles.
class TooltipLabel : public Widget {
public:
    explicit TooltipLabel(std::string text) : text_(std::move(text)) {}

    Size measure(const Constraints& c) override {
        if (!valid_ && ctx && ctx->font().valid()) {
            lay_ = ctx->font().layout(text_, ctx->theme().s(ctx->theme().small_font_px));
            valid_ = true;
        }
        float inv = 1.f / ui_scale();
        return c.clamp({lay_.size.w * inv, lay_.size.h * inv});
    }

    void paint(const PaintEnv& env) const override {
        paint_text(env, lay_, {bounds.x, bounds.y}, env.theme.text, 1.f / env.theme.scale);
    }

    const char* widget_type() const override { return "TooltipLabel"; }

    void theme_changed() override { valid_ = false; } // scale/font may have changed
    bool stretch_cross() const override { return false; }

private:
    std::string text_;
    mutable text::TextLayout lay_;
    mutable bool valid_ = false;
};

// Rounded box + tooltip text, anchored just below-right of the cursor
// (Context::layout_popup clamps it into the frame). Self-contained: uses only
// primitives defined in this header, so containers.hpp can include context.hpp.
class TooltipBox : public Widget {
public:
    explicit TooltipBox(std::string text) {
        auto lab = std::make_unique<TooltipLabel>(std::move(text));
        Widget::add(std::move(lab));
    }

    Size measure(const Constraints& c) override {
        Size s = children[0]->measure(Constraints::loose({kInfinite, kInfinite}));
        return c.clamp({s.w + 12, s.h + 10});
    }

    void arrange(const Rect& area) override {
        bounds = area;
        children[0]->arrange({area.x + 6, area.y + 5,
                              std::fmax(area.w - 12, 0.f), std::fmax(area.h - 10, 0.f)});
    }

    void paint(const PaintEnv& env) const override {
        env.list.rect(bounds, env.theme.surface, 4);
        env.list.hollow_rect(bounds, env.theme.border, env.theme.border_width, 4);
        // label painted by Widget::paint_tree
    }

    const char* widget_type() const override { return "TooltipBox"; }
};

inline Widget& show_tooltip_for(Context& ctx, const std::string& text, Vec2 pos) {
    return ctx.push_popup(std::make_unique<TooltipBox>(text), pos);
}

// --- input routing ---------------------------------------------------------

inline void Context::handle_event(const Event& e) {
    using T = Event::Type;

    // A host file chooser is open: it owns the user, so the app's input
    // stays out (resizes and focus loss still apply).
    if (host_dialog_open() && e.type != T::FrameResize && e.type != T::FocusLost) return;

    switch (e.type) {
    case T::FrameResize:
        // e.pos is the framebuffer size in px; the layout frame is logical.
        frame_ = {e.pos.x / theme_.scale, e.pos.y / theme_.scale};
        return;
    case T::FocusLost: {
        // The app lost focus: releases may never arrive. Tell the captured
        // widget (if it is not also the focused one - set_focus covers that)
        // so drags can cancel, then drop all transient input state.
        if (mouse_capture_ && mouse_capture_ != focused_)
            focus_notes_.push_back({mouse_capture_, T::FocusLost});
        mouse_capture_ = nullptr;
        reset_press_state();
        set_focus(nullptr);
        close_popups();
        return;
    }
    case T::MouseMove: {
        Widget* hit = hit_test(e.pos);
        set_hover(hit, e.pos); // Leave/Enter before the move itself
        if (hit) dispatch(*hit, e);
        update_cursor(hit);
        return;
    }
    case T::MousePress:
        handle_press(e);
        return;
    case T::MouseRelease:
        handle_release(e);
        return;
    case T::Scroll:
        if (Widget* hit = hit_test(e.pos)) dispatch(*hit, e);
        return;
    case T::TextInput:
        // An open popup gets first refusal, like KeyPress: typing a menu
        // letter must not also type into the field behind the menu.
        if (!popups_.empty() && !(focused_ && focus_in_popup()))
            if (popups_.back().widget->on_event(e)) return;
        if (focused_) dispatch(*focused_, e); // text goes to the focused field
        return;
    case T::KeyPress: {
        if (e.key == Key::Escape) {
            if (has_popups()) {
                close_topmost_popup(); // submenus unwind one level per Esc
                return;
            }
            if (!dialogs_.empty()) {
                close_dialog(*dialogs_.back().widget); // then dialogs
                return;
            }
            set_focus(nullptr);
            return;
        }
        if (e.key == Key::Tab) {
            cycle_focus(e.shift());
            return;
        }
        if (e.mods != 0 && !shortcuts_.empty()) {
            for (auto& s : shortcuts_) {
                if (s.key == e.key && s.mods == e.mods && s.action) {
                    s.action();
                    return;
                }
            }
        }
        // An open popup gets the keys first unless focus is already inside
        // one: a Menu opened by click, right-click or a MenuBar navigates
        // with the arrow keys without taking focus. Unconsumed keys fall
        // through to the usual target.
        if (!popups_.empty() && !(focused_ && focus_in_popup())) {
            if (popups_.back().widget->on_event(e)) return;
        }
        // F10 opens the menu bar (or, with a popup open, closes the stack).
        if (e.key == Key::F10 && e.mods == 0) {
            if (has_popups()) {
                close_popups();
                return;
            }
            if (open_menu_bar()) return;
        }
        // Focused widget first; with nothing focused, the widget under the
        // pointer (key events carry no position of their own).
        Widget* target = focused_ ? focused_ : hover_;
        if (focused_ && is_navigation_key(e.key)) focus_visible_ = true;
        if (target) {
            key_down_[key_index(e.key)] = true;
            dispatch(*target, e);
        }
        return;
    }
    case T::KeyRelease: {
        // Only for presses a widget received: no orphan releases for Tab,
        // Escape or shortcut chords.
        size_t k = key_index(e.key);
        if (!key_down_[k]) return;
        key_down_[k] = false;
        Widget* target = focused_ ? focused_ : hover_;
        if (target) dispatch(*target, e);
        return;
    }
    // Synthesized by the Context itself; hosts never send these.
    case T::Click:
    case T::DoubleClick:
    case T::MouseEnter:
    case T::MouseLeave:
    case T::FocusGained:
    case T::PopupClosed:
        return;
    }
}

inline bool Context::drop_files(Vec2 pos, std::vector<std::string> paths) {
    drag_files_end();
    if (paths.empty() || host_dialog_open()) return false;
    bool taken = false;
    {
        Busy busy(*this);
        close_tooltip();
        if (has_popups() && topmost_popup_containing(pos) < 0) close_popups();
        if (!drop_blocked(pos)) {
            for (Widget* w = hit_test_uncaptured(pos); w && !taken; w = w->parent) {
                if (!takes_drops(*w)) continue;
                std::vector<std::string> ok;
                for (const auto& p : paths)
                    if (path_matches(w->drop_patterns_, p)) ok.push_back(p);
                if (ok.empty()) continue;
                auto fn = w->drop_fn_; // the handler may remove its widget
                fn(std::move(ok));
                taken = true;
            }
            if (!taken && files_dropped_) {
                auto fn = files_dropped_;
                fn(std::move(paths), pos);
                taken = true;
            }
        }
        end_menu_session_if_closed();
    }
    flush_closing();
    return taken;
}

inline void Context::drag_files_over(Vec2 pos) {
    file_drag_active_ = true;
    drag_target_ = nullptr;
    if (drop_blocked(pos)) return;
    for (Widget* w = hit_test_uncaptured(pos); w; w = w->parent)
        if (takes_drops(*w)) {
            drag_target_ = w;
            return;
        }
}

inline void Context::handle_press(const Event& in) {
    Event e = in;
    const int b = e.button;
    const bool tracked = b >= 0 && b < kButtons;

    // Consecutive-click counting (Event::clicks), on the tick clock.
    Vec2 d{e.pos.x - last_press_pos_.x, e.pos.y - last_press_pos_.y};
    bool multi = b == last_press_button_ &&
                 now_ - last_press_time_ < Event::kMultiClickTime &&
                 d.length() <= Event::kMultiClickSlop;
    click_count_ = multi ? click_count_ + 1 : 1;
    last_press_button_ = b;
    last_press_time_ = now_;
    last_press_pos_ = e.pos;
    e.clicks = click_count_;
    if (tracked) {
        press_target_[b] = nullptr;
        swallow_release_[b] = false;
    }
    focus_visible_ = false; // pointer interaction: no focus ring

    if (tooltip_open_) {
        close_tooltip();
        hover_since_ = -1;
    }

    // A press outside every popup closes the whole stack (and does nothing
    // else); a press inside one dispatches into it untouched - menu items
    // manage their own sub-stack. Popups sit above dialogs, so this comes
    // before the modal trap: a Dropdown list hanging past a modal dialog's
    // edge stays clickable, and a press on the dimmed backdrop closes it.
    const bool in_popup = topmost_popup_containing(e.pos) >= 0;
    if (has_popups() && !in_popup) {
        close_popups();
        return;
    }

    // A modal dialog traps presses outside it (and its popups) - including
    // right-clicks, so the app behind it opens no context menu.
    if (Widget* modal = topmost_modal()) {
        if (!in_popup && !inside_hit_any(*modal, e.pos)) return;
    }

    // Right-click opens the nearest ancestor's context menu, if any; the
    // matching release is swallowed.
    if (b == MouseRight) {
        if (Widget* hit = hit_test(e.pos)) {
            for (Widget* chain = hit; chain; chain = chain->parent) {
                if (chain->context_menu_) {
                    close_popups();
                    open_context_menu(*chain->context_menu_, e.pos);
                    swallow_release_[b] = true;
                    return;
                }
            }
        }
    }

    Widget* hit = hit_test(e.pos);
    if (!hit) {
        if (b == MouseLeft) set_focus(nullptr);
        return;
    }
    inside_press_ = true;
    if (tracked) press_target_[b] = hit;
    dispatch(*hit, e);
    // Focus what was pressed - unless the press closed the popup it was in
    // (a Dropdown row): focus then stays where the close put it.
    if (b == MouseLeft && on_screen_tree(hit))
        if (Widget* f = nearest_focusable(hit)) set_focus(f);
}

inline void Context::handle_release(const Event& in) {
    Event e = in;
    const int b = e.button;
    const bool tracked = b >= 0 && b < kButtons;
    if (tracked && swallow_release_[b]) {
        swallow_release_[b] = false;
        return;
    }
    e.clicks = b == last_press_button_ ? click_count_ : 1;
    inside_press_ = false;

    // Where the pointer really is (capture redirects the release itself).
    // Decide "landed on the pressed widget" before dispatching: the release
    // handler may destroy widgets (forget() then nulls press_target_).
    Widget* under = hit_test_uncaptured(e.pos);
    bool landed = tracked && press_target_[b] && under && inside(under, press_target_[b]);
    if (Widget* hit = hit_test(e.pos)) dispatch(*hit, e);

    // Click: the release landed inside the widget that received the press.
    Widget* target = tracked ? press_target_[b] : nullptr; // null if destroyed
    if (landed && target) {
        Event click = e;
        click.type = Event::Type::Click;
        dispatch(*target, click);
        // Still alive after the Click handler? (it may have closed a dialog)
        if (e.clicks == 2 && press_target_[b] == target) {
            Event dbl = click;
            dbl.type = Event::Type::DoubleClick;
            dispatch(*target, dbl);
        }
    }
    if (tracked) press_target_[b] = nullptr;
}

} // namespace slikui
