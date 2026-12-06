// slikui/widgets/widget.hpp - Widget base class and tree protocol.
//
// Frames are ABSOLUTE framebuffer coordinates, assigned during arrange().
// That makes hit-testing, painting and clipping trivial for every widget.
//
//   measure(Constraints) -> intrinsic Size
//   arrange(Rect abs)    -> assign own frame, then arrange children
//   paint(DrawList&)     -> append draw commands
//   on_event(Event)      -> return true if consumed (children see it first)
//   tick(Time)           -> advance animation state
#pragma once

#include "slikui/core/file_dialog.hpp"
#include "slikui/core/input.hpp"
#include "slikui/core/math.hpp"
#include "slikui/core/time.hpp"
#include "slikui/layout/layout.hpp"
#include "slikui/render/draw_list.hpp"
#include "slikui/render/sink.hpp"
#include "slikui/widgets/env.hpp"

#include <algorithm>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace slikui {

struct Theme;   // style/theme.hpp
struct PaintEnv; // widgets/env.hpp - draw list + theme + font for paint()
class Context;   // context.hpp - back-reference set during arrange
class Widget;

// Defined in context.hpp: logical px per framebuffer px for a widget's context.
float theme_scale_of(const Context* ctx);
// Defined in context.hpp: drop every Context reference (focus, hover, mouse
// capture, press targets) to a widget that is being destroyed.
void context_forget(Context* ctx, const Widget* w) noexcept;
// Defined in context.hpp: true while focus rings should show (keyboard
// navigation since the last mouse press - Context::focus_visible).
bool context_focus_visible(const Context* ctx);
// Defined in context.hpp: tell the context's sink a texture id is dead.
void context_release_texture(Context* ctx, std::uint32_t id) noexcept;
// Defined in context.hpp: attach a subtree to `ctx` (sets ctx, calls attached()).
void context_attach(Context* ctx, Widget& w);
// Defined in context.hpp: drop every Context reference into a subtree that
// was just detached; true when its destruction must wait (a handle()/tick()
// pass is running - see Widget::remove).
bool context_detach(Context* ctx, Widget& w);
// Defined in context.hpp: hand a detached subtree to the Context, which
// destroys it at the end of the running handle()/tick() pass.
void context_defer_destroy(Context* ctx, Widget* w) noexcept;

class Widget {
public:
    Widget() = default;
    explicit Widget(std::string id) : id(std::move(id)) {}
    // A destroyed widget must not stay focused/hovered/captured: the Context
    // would later dispatch into freed memory. ctx_alive_ guards the reverse
    // case - a borrowed widget (Menu, Dialog) outliving its Context.
    virtual ~Widget() {
        if (destroy_hook) destroy_hook(this);
        if (ctx && !ctx_alive_.expired()) context_forget(ctx, this);
    }

    // Called from every ~Widget with the dying widget (by then only its
    // address is meaningful). Null by default; the Python bindings set it to
    // invalidate wrappers of widgets the tree destroys.
    static inline void (*destroy_hook)(Widget*) noexcept = nullptr;

    Widget(const Widget&) = delete;
    Widget& operator=(const Widget&) = delete;

    // --- tree ---

    template <class T, class... Args>
    T& add(Args&&... args) {
        WidgetPtr child(new T(std::forward<Args>(args)...));
        T& ref = *static_cast<T*>(child.get());
        ref.parent = this;
        children.push_back(std::move(child));
        adopted(ref);
        return ref;
    }

    void add(std::unique_ptr<Widget> child) {
        if (!child) return;
        child->parent = this;
        Widget& ref = *child;
        children.push_back(WidgetPtr(child.release()));
        adopted(ref);
    }

private:
    // A child added to an attached widget joins the context immediately, so
    // children created lazily (e.g. inside measure()) can lay out text in
    // the same frame - and inside popups/dialogs, whose trees the Context
    // does not re-walk every tick.
    void adopted(Widget& child) {
        if (ctx && !ctx_alive_.expired()) context_attach(ctx, child);
    }

public:
    // Detach and destroy a direct child with its subtree; false when `child`
    // is not a direct child. Context references into the subtree (focus -
    // with FocusLost - hover, mouse capture, press targets, popup anchors)
    // are dropped at once. Safe from event handlers and callbacks (on_click,
    // tick, Python handlers): destruction waits until the running
    // handle()/tick() pass returns. Not from inside the parent's own
    // measure/arrange/paint loop. Containers that own internal parts
    // (ScrollArea forwards to its content column) override this.
    virtual bool remove(Widget& child) {
        for (size_t i = 0; i < children.size(); ++i) {
            if (children[i].get() != &child) continue;
            WidgetPtr owned = std::move(children[i]);
            children.erase(children.begin() + long(i));
            owned->parent = nullptr;
            bool live = ctx && !ctx_alive_.expired();
            if (live && context_detach(ctx, *owned))
                context_defer_destroy(ctx, owned.release());
            return true; // else `owned` destroys it here
        }
        return false;
    }
    // remove() every child, last first.
    virtual void clear_children() {
        while (!children.empty()) remove(*children.back());
    }

    Widget* find(const std::string& widget_id) {
        if (id == widget_id) return this;
        for (auto& c : children)
            if (Widget* w = c->find(widget_id)) return w;
        return nullptr;
    }

    // --- protocol ---

    virtual Size measure(const Constraints&) { return {0, 0}; }

    virtual void arrange(const Rect& area) { bounds = area; }

    virtual void paint(const PaintEnv&) const {}

    // Paints after (on top of) the subtree, outside this widget's own
    // clip_rect: decorations over children - marks on a wrapped Slider's
    // track, selection outlines, focus rings around content.
    virtual void paint_over(const PaintEnv&) const {}

    // Paints this widget and its visible subtree: paint, children (inside
    // clip_rect), then paint_over, then - when it has keyboard focus and
    // the Context shows focus (Context::focus_visible) - a focus ring.
    void paint_tree(const PaintEnv& env) const {
        if (!visible) return;
        paint(env);
        std::optional<Rect> clip = clip_rect();
        if (clip) env.list.push_clip(*clip);
        const PaintEnv inner = clip ? env.clipped(*clip) : env;
        for (const auto& c : children) {
            std::optional<Rect> child_clip = child_clip_rect(*c);
            if (child_clip) {
                env.list.push_clip(*child_clip);
                c->paint_tree(inner.clipped(*child_clip));
                env.list.pop_clip();
            } else {
                c->paint_tree(inner);
            }
        }
        if (clip) env.list.pop_clip();
        paint_over(env);
        if (focused && !draws_own_focus() && context_focus_visible(ctx))
            paint_focus_ring(env);
    }

    // True for widgets whose own paint already shows focus (TextField's
    // accent border): no focus ring is drawn over them.
    virtual bool draws_own_focus() const { return false; }
    // The keyboard focus ring: an accent outline just outside focus_rect().
    virtual Rect focus_rect() const { return bounds; }
    virtual void paint_focus_ring(const PaintEnv& env) const {
        const float w = 2.f, gap = 1.f;
        Rect r = focus_rect().inset(-(w + gap));
        env.list.hollow_rect(r, env.theme.accent, w, env.theme.radius + w + gap);
    }

    // Children get the event first (topmost child first). Return true to
    // consume so ancestors/siblings don't act on it.
    virtual bool on_event(const Event&) { return false; }

    virtual void tick(Time) {}

    virtual bool focusable() const { return false; }
    // Whether a click on a descendant focuses this widget (when nothing
    // focusable lies between them). False for containers whose own focus
    // means something narrower - a Splitter is focused for its divider, not
    // for clicks anywhere in its panes.
    virtual bool focus_on_child_click() const { return true; }
    // F10 / Context::open_menu_bar: a menu bar opens its menu with keyboard
    // focus on the title and returns true. Others return false.
    virtual bool activate_menu_bar() { return false; }

    // Children marked expanding share leftover main-axis space (Spacer).
    // set_expand(true) opts any widget in - e.g. a ScrollArea or Splitter
    // filling the rest of a Column instead of keeping its size hint.
    virtual bool expands_main() const { return expand_; }
    Widget& set_expand(bool on = true) { expand_ = on; return *this; }
    bool expand() const { return expand_; }

    // Whether containers may stretch this widget along their cross axis.
    // Fixed-size controls (buttons, switches, ...) opt out and hug.
    virtual bool stretch_cross() const { return true; }

protected:
    // Logical px per framebuffer px (from the context theme).
    float ui_scale() const { return theme_scale_of(ctx); }

    // Optional clip region applied to the subtree while painting children.
    // Hit-testing honors it too: children are not pickable outside it.
    virtual std::optional<Rect> clip_rect() const { return {}; }

    // Optional extra clip for one child's subtree (inside clip_rect), e.g.
    // a Splitter keeping each pane's overflow off the divider and the other
    // pane. Honored by painting and hit-testing alike.
    virtual std::optional<Rect> child_clip_rect(const Widget&) const { return {}; }

    // Scrolling containers (ScrollArea) adjust their offset so `r` (absolute,
    // in the current layout) is in view, and return how far the content
    // moved up (px; negative = down). Context calls it on each ancestor of a
    // widget that keyboard focus moved to. Takes effect at the next arrange.
    virtual float scroll_into_view(const Rect&) { return 0.f; }

    // Called by Context once per widget when it enters a context.
    virtual void attached(Context&) {}

public:
    // Called by Context::tick on every widget (root tree, popups, toasts,
    // dialogs) when Context::theme() changed since the previous tick: UI
    // scale (zoom), palette or metrics. Widgets that cache text layouts or
    // theme-derived colors drop them here; the next measure/paint rebuilds.
    virtual void theme_changed() {}
    void theme_changed_tree() {
        theme_changed();
        for (auto& c : children) c->theme_changed_tree();
    }

protected:

public:
    // True for pure layout widgets that paint nothing (Column, Row, Spacer):
    // the pointer "falls through" them to the host's scene in
    // Context::wants_mouse. A subclass of one of those that paints must
    // return false again (Toolbar, MenuBar do).
    virtual bool mouse_transparent() const { return false; }

protected:

    // Texture-owning widgets call this from their destructor (and before
    // dropping an id): the context's sink frees the texture. Silent when the
    // widget is detached or its context is already gone. Zeroes `id`.
    void release_texture(std::uint32_t& id) noexcept {
        if (id && ctx && !ctx_alive_.expired()) context_release_texture(ctx, id);
        id = 0;
    }

public:
    virtual const char* widget_type() const { return "Widget"; }

    // --- destruction protocol ---
    //
    // The tree destroys widgets through unique_ptr<Widget, Deleter>, which
    // calls release(). The default destroys a C++-owned widget. Bindings
    // override release() for widgets whose storage is owned by the Python
    // runtime (Python-subclass instances live inside a PyObject allocation,
    // where `delete` is undefined behavior) - see
    // docs/python-custom-widgets.md.
    virtual void release() noexcept { delete this; }

    struct Deleter {
        void operator()(Widget* w) const noexcept { w->release(); }
    };
    using WidgetPtr = std::unique_ptr<Widget, Deleter>;

    // --- tooltips ---

    // Text shown in a popup after hovering this widget (Context manages the
    // popup: 0.6 s hover delay, dismissed by moving away or pressing).
    // NOTE: returns Widget& - in fluent chains, call base-class setters last
    // (pre-C++23 has no deducing-this, so Widget& can't know the leaf type).
    // A tooltip that is showing follows changes (new text swaps it, "" closes it).
    Widget& set_tooltip(std::string t) { tooltip_ = std::move(t); return *this; }
    const std::string& tooltip() const { return tooltip_; }

    // The tooltip text for the pointer at `pos` (logical px, inside this
    // widget); "" = none. Defaults to set_tooltip's text. Widgets with parts
    // override it for per-part tips - TreeView / ListView rows, Segmented
    // segments. The Context asks each tick while the pointer hovers: new
    // text swaps a showing tooltip, "" closes it.
    virtual std::string tooltip_at(Vec2 pos) const {
        (void)pos;
        return tooltip_;
    }

    // --- context menu ---
    //
    // Widget shown when the user right-clicks this widget or anything inside
    // it (the nearest ancestor with one wins). Pass a Menu (widgets/menus.hpp;
    // any popup-suitable widget works). Borrowed, never owned: keep it alive in
    // your shell/app code for as long as this widget lives. Context::handle
    // opens it as a floating popup at the cursor.
    Widget& set_context_menu(Widget* w) { context_menu_ = w; return *this; }
    Widget* context_menu() const { return context_menu_; }

    // --- hover cursor ---
    //
    // Cursor shape requested while the mouse is over this widget (the nearest
    // ancestor with a non-Arrow cursor wins). The host renders it; nothing
    // happens without a host callback.
    Widget& set_cursor(Cursor c) { hover_cursor_ = c; return *this; }
    Cursor cursor() const { return hover_cursor_; }

    // --- file drops ---
    //
    // Files dragged from the desktop (Explorer, Finder, ...) and dropped on
    // this widget or anything inside it. The nearest ancestor with a handler
    // whose `patterns` match at least one path takes the drop and gets the
    // matching paths; when none match, the search continues outward, then
    // ends at Context::on_files_dropped. Patterns are globs on the file name
    // ("*.png"; `*`, `?`, case-insensitive); empty accepts every path,
    // folders included. Pass an empty function to stop taking drops.
    //
    // While files are dragged over the window (hosts that report it: SDL3),
    // the widget that would take them is Context::file_drag_target() and
    // gets an accent outline (Context::set_drop_highlight).
    Widget& on_drop_files(std::function<void(std::vector<std::string>)> f,
                          std::vector<std::string> patterns = {}) {
        drop_fn_ = std::move(f);
        drop_patterns_ = std::move(patterns);
        return *this;
    }
    bool accepts_file_drops() const { return bool(drop_fn_); }
    const std::vector<std::string>& drop_patterns() const { return drop_patterns_; }
    // True for widgets that draw their own drag-over state (DropZone): the
    // Context then skips its outline.
    virtual bool paints_drop_highlight() const { return false; }

    // --- texture ownership (Image and friends) ---

    // Widgets that own GPU-side textures (fonts, images) report pending
    // uploads here; Context collects the whole tree every frame.
    virtual void collect_uploads(std::vector<TexUpload>&) {}
    void collect_tree(std::vector<TexUpload>& out) {
        collect_uploads(out);
        for (auto& c : children) c->collect_tree(out);
    }

    // The sink lost its textures (context loss, sink swap): mark every
    // texture this widget owns dirty so the next collect re-uploads it.
    virtual void invalidate_uploads() {}
    void invalidate_tree() {
        invalidate_uploads();
        for (auto& c : children) c->invalidate_tree();
    }

    // --- state ---

    std::string id;             // optional, for Context::find()
    Rect bounds;                // absolute frame (assigned by arrange)
    Widget* parent = nullptr;
    std::vector<WidgetPtr> children;
    bool visible = true;
    bool enabled = true;
    bool focused = false;       // maintained by Context

protected:
    Context* ctx = nullptr;     // set by Context::arrange_tree (theme/font access)
    std::weak_ptr<const bool> ctx_alive_; // expires when ctx is destroyed
    std::string tooltip_;       // hover-delay tooltip text
    Widget* context_menu_ = nullptr;  // right-click target (borrowed, see above)
    Cursor hover_cursor_ = Cursor::Arrow; // requested while hovered
    std::function<void(std::vector<std::string>)> drop_fn_; // on_drop_files
    std::vector<std::string> drop_patterns_;
    bool expand_ = false;       // set_expand: share leftover main-axis space

    friend class Context;

public:

    // The Context this widget is attached to (null while detached). Menus and
    // other popup widgets read it off their anchor when first opened.
    Context* context() const { return ctx; }

    void tick_tree(Time t) {
        tick(t);
        // By index: a tick() may remove() a sibling (the vector shrinks).
        for (size_t i = 0; i < children.size(); ++i) children[i]->tick_tree(t);
    }
};

// Common hit-test helper.
inline bool hit(const Widget& w, Vec2 p) {
    return w.visible && w.bounds.contains(p);
}

// Row lists (ListView, TreeView, Table): the row a navigation key moves the
// selection to, among `count` rows with `cur` selected (-1 = none) and
// `page` rows on screen - Up/Down one row, Home/End the ends, PageUp/
// PageDown a screenful, clamped. From no selection, every key but Up and
// End lands on the first row. -1 when `k` is not a navigation key or there
// are no rows.
inline long list_key_target(Key k, long cur, long count, long page) {
    if (count <= 0) return -1;
    const long last = count - 1;
    long to;
    switch (k) {
    case Key::Down:     to = cur < 0 ? 0 : cur + 1; break;
    case Key::Up:       to = cur < 0 ? last : cur - 1; break;
    case Key::Home:     to = 0; break;
    case Key::End:      to = last; break;
    case Key::PageDown: to = cur < 0 ? 0 : cur + std::max(page, 1L); break;
    case Key::PageUp:   to = cur < 0 ? 0 : cur - std::max(page, 1L); break;
    default:            return -1;
    }
    return std::clamp(to, 0L, last);
}

// Focus ring drawn just inside the part of `r` that is on screen - for
// widgets that are often taller than the ScrollArea showing them (lists,
// trees, tables), so all four sides stay visible.
inline void paint_inner_focus_ring(const PaintEnv& env, Rect r) {
    r = r.intersect(env.visible_rect).inset(1.f);
    if (r.w > 0 && r.h > 0) env.list.hollow_rect(r, env.theme.accent, 2.f, 4.f);
}

} // namespace slikui
