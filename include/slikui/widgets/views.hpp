// slikui/widgets/views.hpp - ScrollArea, ListView, Tabs, Dropdown.
#pragma once

#include "slikui/context.hpp"
#include "slikui/widgets/containers.hpp"
#include "slikui/widgets/controls.hpp"
#include "slikui/widgets/env.hpp"
#include "slikui/widgets/widget.hpp"

#include <algorithm>
#include <cmath>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace slikui {

// ---------------------------------------------------------------------------
// ScrollArea - vertical scroll region with a clipped content column.
// ---------------------------------------------------------------------------
class ScrollArea : public Widget {
public:
    explicit ScrollArea(std::string widget_id = {}) : Widget(std::move(widget_id)) {
        auto col = std::make_unique<Column>();
        col->set_gap(4);
        content_ = col.get();
        Widget::add(std::unique_ptr<Widget>(std::move(col))); // real child so events propagate
    }

    template <class T, class... Args>
    T& add(Args&&... args) {
        return content_->add<T>(std::forward<Args>(args)...);
    }
    Column& content() { return *content_; }

    // Children live in the content column (like add): never remove that.
    bool remove(Widget& child) override { return content_->remove(child); }
    void clear_children() override { content_->clear_children(); }

    // Space between the viewport edges and the content (logical px, default
    // 2 each side). The scrollbar gutter is added on the right while the
    // content scrolls. Larger insets keep e.g. drop shadows unclipped.
    ScrollArea& set_content_insets(float left, float right) {
        content_inset_l_ = std::fmax(left, 0.f);
        content_inset_r_ = std::fmax(right, 0.f);
        return *this;
    }

    // --- scroll position (logical px of content above the viewport) ---
    //
    // Setters take effect at the next arrange (Context::tick), which clamps
    // to [0, max_scroll()]; max_scroll() is as of the last arrange.
    float scroll_y() const { return std::clamp(scroll_y_, 0.f, max_scroll_); }
    float max_scroll() const { return max_scroll_; }
    ScrollArea& set_scroll_y(float y) { scroll_y_ = std::fmax(y, 0.f); return *this; }
    ScrollArea& scroll_to_top() { scroll_y_ = 0; return *this; }
    ScrollArea& scroll_to_bottom() { scroll_y_ = kInfinite; return *this; }
    // Scroll the least distance that brings `r` (absolute, current layout)
    // into view; a target taller than the view aligns its top. Returns how
    // far the content moves up (negative = down).
    float scroll_to(const Rect& r) { return scroll_into_view(r); }
    // Reveal a laid-out descendant (or a row rect: TreeView::row_rect).
    float scroll_to(const Widget& w) { return scroll_into_view(w.bounds); }

    Size measure(const Constraints& c) override { return c.clamp({hint_w_, hint_h_}); }

    void arrange(const Rect& area) override {
        bounds = area;
        Size content_size = content_->measure(Constraints::loose({area.w, kInfinite}));
        content_height_ = content_size.h;
        max_scroll_ = std::fmax(0.f, content_height_ - area.h);
        scroll_y_ = std::clamp(scroll_y_, 0.f, max_scroll_);
        // Inset the content a hair so antialiased edges at a widget's bounds
        // aren't clipped by the scroll region, and keep a small gap before
        // the scrollbar gutter (reserved only while scrolling).
        float right = content_inset_r_;
        if (max_scroll_ > 0) right += kBarGap + bar_w_ + 2.f;
        content_->arrange({area.x + content_inset_l_, area.y - scroll_y_,
                           std::fmax(0.f, area.w - content_inset_l_ - right),
                           content_height_});
    }

    std::optional<Rect> clip_rect() const override { return bounds; }

    float scroll_into_view(const Rect& r) override {
        // Small margin keeps focus rings visible; a target taller than the
        // view aligns its top.
        const float m = 4.f;
        float top = bounds.y + m, bot = bounds.bottom() - m;
        float dy = 0;
        if (r.y < top || r.h > bot - top) dy = r.y - top;
        else if (r.bottom() > bot) dy = r.bottom() - bot;
        float old = scroll_y_;
        scroll_y_ = std::clamp(scroll_y_ + dy, 0.f, max_scroll_);
        return scroll_y_ - old;
    }

    Rect bar_rect() const {
        float bar_h = std::fmax(24.f, bounds.h * bounds.h / content_height_);
        float track = bounds.h - bar_h;
        float y = bounds.y + (max_scroll_ > 0 ? scroll_y_ / max_scroll_ * track : 0.f);
        return {bounds.right() - bar_w_ - 2.f, y, bar_w_, bar_h};
    }

    void paint(const PaintEnv& env) const override {
        // scrollbar thumb in its reserved gutter (content is clipped around it)
        if (max_scroll_ > 0 && bounds.h > 0) {
            Rect bar = bar_rect();
            Color c = env.theme.text_dim.faded(drag_bar_ ? .75f : .4f);
            env.list.rect(bar, c, bar.w * .5f);
        }
    }

    bool on_event(const Event& e) override {
        using T = Event::Type;
        if (drag_bar_) {
            if (e.type == T::MouseMove) {
                float bar_h = bar_rect().h;
                float track = bounds.h - bar_h;
                if (track > 1.f)
                    scroll_y_ = std::clamp(
                        (e.pos.y - drag_grab_ - bounds.y) / track * max_scroll_, 0.f,
                        max_scroll_);
                return true;
            }
            if (e.type == T::MouseRelease && e.button == MouseLeft) {
                drag_bar_ = false;
                ctx->release_mouse(this);
                return true;
            }
            return false;
        }
        switch (e.type) {
        case T::MousePress: {
            if (e.button != MouseLeft || max_scroll_ <= 0 || !bounds.contains(e.pos))
                return false;
            Rect bar = bar_rect();
            if (bar.contains(e.pos)) { // grab the thumb
                drag_bar_ = true;
                drag_grab_ = e.pos.y - bar.y;
                ctx->capture_mouse(this);
                return true;
            }
            if (e.pos.x >= bounds.right() - bar_w_ - 6.f) { // click on the track: jump+drag
                drag_bar_ = true;
                drag_grab_ = bar.h * .5f;
                ctx->capture_mouse(this);
                Event move = e; // reuse press position as the first drag move
                move.type = T::MouseMove;
                return on_event(move);
            }
            return false;
        }
        case T::Scroll:
            if (!bounds.contains(e.pos)) return false;
            scroll_y_ = std::clamp(scroll_y_ - e.scroll.y * 40.f, 0.f, max_scroll_);
            return true;
        case T::KeyPress: {
            // Keys a widget inside left unconsumed (or, with nothing
            // focused, keys over the area): Up/Down a line, PageUp/PageDown
            // a viewport, Home/End the ends. Chords and other keys bubble on.
            if (max_scroll_ <= 0 || e.mods & (ModCtrl | ModSuper | ModAlt)) return false;
            const float line = 40.f, page = std::fmax(bounds.h - line, line);
            float to;
            switch (e.key) {
            case Key::Up:       to = scroll_y_ - line; break;
            case Key::Down:     to = scroll_y_ + line; break;
            case Key::PageUp:   to = scroll_y_ - page; break;
            case Key::PageDown: to = scroll_y_ + page; break;
            case Key::Home:     to = 0; break;
            case Key::End:      to = max_scroll_; break;
            default:            return false;
            }
            scroll_y_ = std::clamp(to, 0.f, max_scroll_);
            return true;
        }
        default:
            return false;
        }
    }

    const char* widget_type() const override { return "ScrollArea"; }

    float hint_w_ = 200, hint_h_ = 150;

private:
    Column* content_ = nullptr;
    float scroll_y_ = 0, max_scroll_ = 0, content_height_ = 0;
    static constexpr float kBarGap = 6; // content -> thumb
    float bar_w_ = 8;           // thumb width; sits 2px from the right edge
    float content_inset_l_ = 2; // breathing room inside the clip rect
    float content_inset_r_ = 2;
    bool drag_bar_ = false;
    float drag_grab_ = 0;  // cursor offset inside the thumb while dragging
};

// ---------------------------------------------------------------------------
// ListView - vertical list of string rows with selection.
//
// Keyboard (when focused): Up/Down move the selection, Home/End jump to the
// ends, PageUp/PageDown move by a viewport of rows; each move fires
// on_select and scrolls the row into view. Enter or Space fires on_activate.
// ---------------------------------------------------------------------------
class ListView : public Widget {
public:
    explicit ListView(std::string widget_id = {}) : Widget(std::move(widget_id)) {}

    ListView& set_items(std::vector<std::string> items) {
        items_ = std::move(items);
        valid_ = false;
        return *this;
    }
    ListView& set_selected(long index, bool fire_callback = false) {
        const bool changed = index != selected_;
        selected_ = index;
        if (fire_callback && changed && index >= 0 && size_t(index) < items_.size() && on_select_)
            on_select_(size_t(index));
        return *this;
    }
    long selected() const { return selected_; }
    ListView& on_select(std::function<void(size_t)> f) { on_select_ = std::move(f); return *this; }
    // Double-click on an item (after its on_select for the first click), or
    // Enter / Space on the selection.
    ListView& on_activate(std::function<void(size_t)> f) { on_activate_ = std::move(f); return *this; }
    // A single click activates too (after on_select) - pick lists such as
    // Dropdown's, where arrow keys browse and a click or Enter commits.
    ListView& set_single_click_activate(bool on) { single_click_activate_ = on; return *this; }

    bool focusable() const override { return true; }

    // Absolute rect of item `index` in the current layout (empty if out of
    // range) - e.g. ScrollArea::scroll_to(list.row_rect(i)).
    Rect row_rect(size_t index) const {
        if (index >= items_.size() || line_height_ <= 0) return {};
        return {bounds.x, bounds.y + float(index) * row_height(), bounds.w, row_height()};
    }

    Size measure(const Constraints& c) override {
        refresh_metrics();
        return c.clamp({natural_w_, float(items_.size()) * row_height()});
    }

    void paint(const PaintEnv& env) const override {
        refresh_metrics();
        const Theme& t = env.theme;
        TextOpts o;
        o.color = t.text;
        o.valign = TextVAlign::Middle;
        o.overflow = TextOverflow::Ellipsis; // long items stay inside the list
        // Only the rows inside the visible rect (fixed height: a division).
        float rh = row_height(), n = float(items_.size());
        page_rows_ = std::max(1L, long(bounds.intersect(env.visible_rect).h / rh));
        size_t first = size_t(std::clamp(std::floor((env.visible_rect.y - bounds.y) / rh), 0.f, n));
        size_t last = size_t(std::clamp(std::ceil((env.visible_rect.bottom() - bounds.y) / rh), 0.f, n));
        for (size_t i = first; i < last; ++i) {
            Rect row{bounds.x, bounds.y + float(i) * rh, bounds.w, rh};
            if (long(i) == selected_) env.list.rect(row, t.accent.faded(.25f), 4);
            else if (i == hovered_ && enabled)
                env.list.rect(row, t.surface_alt, 4);

            if (line_height_ > 0)
                env.text_in({row.x + 8, row.y, std::fmax(row.w - 16.f, 0.f), row.h},
                            items_[i], o);
        }
    }

    bool on_event(const Event& e) override {
        if (e.type == Event::Type::MouseLeave) {
            hovered_ = size_t(-1);
            return false;
        }
        if (e.type == Event::Type::MouseMove) {
            hovered_ = row_at(e.pos.y);
            return false;
        }
        if (e.type == Event::Type::MousePress && e.button == MouseLeft && enabled && bounds.contains(e.pos)) {
            long idx = row_at(e.pos.y);
            if (idx >= 0) {
                selected_ = idx;
                if (on_select_) on_select_(size_t(idx));
                if ((e.clicks == 2 || single_click_activate_) && on_activate_)
                    on_activate_(size_t(idx));
            }
            return true;
        }
        if (e.type == Event::Type::KeyPress && focused && enabled && !items_.empty())
            return on_key(e);
        return false;
    }

    // The ring sits just inside the part of the list on screen, so a list
    // taller than its ScrollArea still shows all four sides.
    void paint_focus_ring(const PaintEnv& env) const override {
        paint_inner_focus_ring(env, bounds);
    }

    const char* widget_type() const override { return "ListView"; }

    // An item drawn cut off with "..." shows its full text; else the
    // widget's own tooltip.
    std::string tooltip_at(Vec2 pos) const override {
        long idx = bounds.contains(pos) ? row_at(pos.y) : -1;
        if (idx >= 0 && ctx && line_height_ > 0) {
            const std::string& it = items_[size_t(idx)];
            if (ctx->text_size(it).w > bounds.w - 16.f + 0.01f) return it;
        }
        return Widget::tooltip_at(pos);
    }

    void theme_changed() override { valid_ = false; } // scale/font may have changed

private:
    bool on_key(const Event& e) {
        long to = list_key_target(e.key, selected_, long(items_.size()), page_rows_);
        if (to >= 0) return move_to(to);
        switch (e.key) {
        case Key::Enter:
        case Key::Space:
            if (selected_ >= 0 && size_t(selected_) < items_.size() && on_activate_)
                on_activate_(size_t(selected_));
            return true;
        default:
            return false;
        }
    }
    bool move_to(long idx) {
        idx = std::clamp(idx, 0L, long(items_.size()) - 1);
        if (idx != selected_) {
            selected_ = idx;
            if (on_select_) on_select_(size_t(idx));
        }
        if (ctx) ctx->reveal_rect(*this, row_rect(size_t(idx)));
        return true; // consumed even at the ends
    }

    // Row height in logical px.
    float row_height() const { return line_height_ + 10.f; }
    long row_at(float y) const {
        if (line_height_ <= 0 || y < bounds.y || y >= bounds.bottom()) return -1;
        long idx = long((y - bounds.y) / row_height());
        return idx < long(items_.size()) ? idx : -1;
    }
    // Line height and natural width (logical px), recomputed when the
    // items or the UI scale change. Fontless: rows stay 10 px, no text.
    void refresh_metrics() const {
        if (!ctx) return;
        float sc = ctx->theme().scale;
        if (valid_ && valid_scale_ == sc) return;
        if (!ctx->font().valid()) return; // valid_ stays false: a later font rebuilds
        line_height_ = ctx->text_metrics().line_height;
        natural_w_ = 0;
        for (const auto& it : items_)
            natural_w_ = std::fmax(natural_w_, ctx->text_size(it).w + 16.f);
        valid_ = true;
        valid_scale_ = sc;
    }

    std::vector<std::string> items_;
    long selected_ = -1;
    size_t hovered_ = size_t(-1);
    bool single_click_activate_ = false;
    mutable long page_rows_ = 10; // rows on screen, from the last paint
    mutable float line_height_ = 0, natural_w_ = 100, valid_scale_ = 0;
    mutable bool valid_ = false;
    std::function<void(size_t)> on_select_, on_activate_;
};

// ---------------------------------------------------------------------------
// Tabs - header row with active underline.
//
// Keyboard (when focused): Left/Right select the previous/next tab
// (wrapping), Home/End the first/last, firing on_change.
// ---------------------------------------------------------------------------
class Tabs : public Widget {
public:
    explicit Tabs(std::string widget_id = {}) : Widget(std::move(widget_id)) {}

    Tabs& set_tabs(std::vector<std::string> labels) {
        labels_ = std::move(labels);
        valid_ = false;
        return *this;
    }
    Tabs& set_selected(size_t index, bool fire_callback = false) {
        const bool changed = index != selected_;
        selected_ = index;
        if (fire_callback && changed && index < labels_.size() && on_change_) on_change_(index);
        return *this;
    }
    size_t selected() const { return selected_; }
    Tabs& on_change(std::function<void(size_t)> f) { on_change_ = std::move(f); return *this; }

    bool focusable() const override { return true; }

    Size measure(const Constraints& c) override {
        refresh_metrics();
        float inv = 1.f / ui_scale();
        return c.clamp({natural_w_ * inv, (cached_line_height_ + ctx->theme().s(16.f)) * inv});
    }

    void paint(const PaintEnv& env) const override {
        refresh_metrics();
        const Theme& t = env.theme;
        float sc = ui_scale(), inv = 1.f / sc;
        float x = bounds.x;
        env.list.line({bounds.x, bounds.bottom()}, {bounds.right(), bounds.bottom()}, t.border, 1);
        for (size_t i = 0; i < labels_.size(); ++i) {
            const auto& lay = layouts_[i];
            Color col = i == selected_ ? t.text : t.text_dim;
            bool active = i == selected_;
            for (const auto& pg : lay.glyphs) {
                const text::Glyph& g = *pg.glyph;
                if (g.uv.empty()) continue;
                env.list.glyph({x + pg.pos.x * inv, bounds.y + 8 + pg.pos.y * inv,
                                g.size.w * inv, g.size.h * inv},
                               g.tex_id, g.uv, col);
            }
            if (active)
                env.list.rect({x, bounds.bottom() - 2, lay.size.w * inv, 2}, t.accent, 1);
            if (i == hovered_ && !active)
                env.list.rect({x, bounds.bottom() - 2, lay.size.w * inv, 2}, t.border, 1);
            x += lay.size.w * inv + 20;
        }
    }

    bool on_event(const Event& e) override {
        if (e.type == Event::Type::MouseLeave) {
            hovered_ = size_t(-1);
            return false;
        }
        if (e.type == Event::Type::MouseMove) {
            hovered_ = tab_at(e.pos.x);
            return false;
        }
        if (e.type == Event::Type::MousePress && e.button == MouseLeft && enabled && bounds.contains(e.pos)) {
            size_t idx = tab_at(e.pos.x);
            if (idx != size_t(-1) && idx != selected_) {
                selected_ = idx;
                if (on_change_) on_change_(idx);
            }
            return true;
        }
        if (e.type == Event::Type::KeyPress && focused && enabled && !labels_.empty()) {
            const size_t n = labels_.size();
            size_t to;
            switch (e.key) {
            case Key::Right: to = (selected_ + 1) % n; break;
            case Key::Left:  to = (selected_ + n - 1) % n; break;
            case Key::Home:  to = 0; break;
            case Key::End:   to = n - 1; break;
            default:         return false;
            }
            if (to != selected_) {
                selected_ = to;
                if (on_change_) on_change_(to);
            }
            return true;
        }
        return false;
    }

    const char* widget_type() const override { return "Tabs"; }

    void theme_changed() override { valid_ = false; } // scale/font may have changed

private:
    float sc() const { return ctx ? ctx->theme().scale : 1.f; }
    size_t tab_at(float x) const {
        float cx = bounds.x;
        for (size_t i = 0; i < layouts_.size(); ++i) {
            float w = layouts_[i].size.w / sc() + 20;
            if (x >= cx && x < cx + w) return i;
            cx += w;
        }
        return size_t(-1);
    }
    void refresh_metrics() const {
        if (valid_ || !ctx) return;
        if (!ctx->font().valid()) {
            // Fontless: see ListView::refresh_metrics - one empty layout per
            // tab keeps paint()'s layouts_[i] in bounds.
            if (layouts_.size() != labels_.size()) layouts_.assign(labels_.size(), {});
            return;
        }
        const Theme& t = ctx->theme();
        float px = t.s(t.base_font_px);
        cached_line_height_ = ctx->font().line_height(px);
        layouts_.clear();
        natural_w_ = 0;
        for (const auto& l : labels_) {
            text::TextLayout lay = ctx->font().layout(l, px);
            natural_w_ += lay.size.w + t.s(20.f);
            layouts_.push_back(std::move(lay));
        }
        valid_ = true;
    }

    std::vector<std::string> labels_;
    mutable std::vector<text::TextLayout> layouts_;
    size_t selected_ = 0, hovered_ = size_t(-1);
    mutable float cached_line_height_ = 0, natural_w_ = 0;
    mutable bool valid_ = false;
    std::function<void(size_t)> on_change_;
};

// ---------------------------------------------------------------------------
// Dropdown - button that opens a ListView popup.
//
// Keyboard (when focused): Space, Enter or Alt+Down open the list with
// focus in it (Up/Down browse, Enter or a click commits, Escape closes and
// focus returns to the Dropdown). While closed, Up/Down step the selection
// and Home/End jump to the ends, firing on_select.
// ---------------------------------------------------------------------------
class Dropdown : public Widget {
public:
    explicit Dropdown(std::string widget_id = {}) : Widget(std::move(widget_id)) {}

    Dropdown& set_items(std::vector<std::string> items) {
        items_ = std::move(items);
        label_valid_ = false;
        return *this;
    }
    Dropdown& set_placeholder(std::string p) { placeholder_ = std::move(p); return *this; }
    Dropdown& set_selected(long index, bool fire_callback = false) {
        const bool changed = index != selected_;
        selected_ = index;
        label_valid_ = false;
        if (fire_callback && changed && index >= 0 && size_t(index) < items_.size() && on_select_)
            on_select_(size_t(index));
        return *this;
    }
    long selected() const { return selected_; }
    Dropdown& on_select(std::function<void(size_t)> f) { on_select_ = std::move(f); return *this; }
    // The open popup's list, or null while closed.
    ListView* popup_list() const {
        ListView* l = *open_list_;
        return l && ctx && l->parent && ctx->popup_open(l->parent) ? l : nullptr;
    }

    bool focusable() const override { return true; }

    Size measure(const Constraints& c) override {
        refresh_label();
        const Theme& t = ctx->theme();
        float inv = 1.f / ui_scale();
        return c.clamp({std::fmax(label_w_ * inv + 34.f, 120.f),
                        std::fmax(cached_line_height_ * inv + 12.f, 30.f)});
    }

    void paint(const PaintEnv& env) const override {
        refresh_label();
        const Theme& t = env.theme;
        float inv = 1.f / ui_scale();
        env.list.rect(bounds, t.surface_alt, t.radius);
        env.list.hollow_rect(bounds, t.border, t.border_width, t.radius);

        float text_y = bounds.center().y - label_.size.h * inv * .5f;
        for (const auto& pg : label_.glyphs) {
            const text::Glyph& g = *pg.glyph;
            if (g.uv.empty()) continue;
            env.list.glyph({bounds.x + 10 + pg.pos.x * inv, text_y + pg.pos.y * inv,
                            g.size.w * inv, g.size.h * inv},
                           g.tex_id, g.uv, t.text);
        }
        // caret triangle
        float cx = bounds.right() - 14, cy = bounds.center().y;
        env.list.line({cx - 4, cy - 2}, {cx, cy + 2}, t.text_dim, 2);
        env.list.line({cx, cy + 2}, {cx + 4, cy - 2}, t.text_dim, 2);
    }

    bool on_event(const Event& e) override {
        if (e.type == Event::Type::MousePress && e.button == MouseLeft && enabled && bounds.contains(e.pos)) {
            // Focus first, so closing the list hands focus back here.
            ctx->set_focus(this);
            open_popup();
            return true;
        }
        if (e.type == Event::Type::KeyPress && focused && enabled) return on_key(e);
        return false;
    }

    const char* widget_type() const override { return "Dropdown"; }

    void theme_changed() override { label_valid_ = false; } // scale/font may have changed

private:
    void refresh_label() const {
        if (label_valid_ || !ctx) return;
        const Theme& t = ctx->theme();
        std::string text = selected_ >= 0 && size_t(selected_) < items_.size()
                               ? items_[size_t(selected_)]
                               : placeholder_;
        label_ = ctx->font().layout(text, t.s(t.base_font_px));
        label_w_ = label_.size.w;
        cached_line_height_ = label_.line_height;
        label_valid_ = true;
    }

    bool on_key(const Event& e) {
        // Opened with the mouse, focus stayed here: the list takes over.
        if (ListView* l = popup_list()) {
            ctx->set_focus(l);
            return l->on_event(e);
        }
        const long last = long(items_.size()) - 1;
        switch (e.key) {
        case Key::Space:
        case Key::Enter:
            open_popup(true);
            return true;
        case Key::Down:
            if (e.mods & ModAlt) {
                open_popup(true);
                return true;
            }
            return step_to(selected_ < 0 ? 0 : selected_ + 1);
        case Key::Up:   return step_to(selected_ < 0 ? 0 : selected_ - 1);
        case Key::Home: return step_to(0);
        case Key::End:  return step_to(last);
        default:        return false;
        }
    }
    bool step_to(long idx) {
        if (items_.empty()) return true;
        idx = std::clamp(idx, 0L, long(items_.size()) - 1);
        if (idx != selected_) {
            set_selected(idx);
            if (on_select_) on_select_(size_t(idx));
        }
        return true;
    }

    // The popup panel clears the shared cell when it is destroyed, so the
    // Dropdown never reaches a list that is gone.
    struct PopupPanel : Panel {
        std::shared_ptr<ListView*> cell;
        ~PopupPanel() override {
            if (cell) *cell = nullptr;
        }
    };

    void open_popup(bool keyboard = false) {
        auto panel = std::make_unique<PopupPanel>();
        panel->cell = open_list_;
        panel->set_padding(4);
        panel->set_radius(ctx->theme().radius);
        panel->background_ = ctx->theme().surface;
        panel->border_ = ctx->theme().border;
        panel->draw_border_ = true;
        auto& list = panel->add<ListView>();
        list.set_items(items_).set_selected(selected_);
        // Arrow keys only move the highlight; a click or Enter commits.
        list.set_single_click_activate(true);
        list.on_activate([this](size_t idx) {
            set_selected(long(idx));
            if (on_select_) on_select_(idx);
            ctx->close_popups();
        });
        *open_list_ = &list;
        // Longest item decides popup width.
        float inv = 1.f / ui_scale();
        float w = 0;
        for (const auto& it : items_)
            w = std::fmax(w, ctx->font().measure_width(it, ctx->theme().s(ctx->theme().base_font_px)) * inv + 40.f);
        ctx->push_popup(std::move(panel), {bounds.x, bounds.bottom() + 2});
        (void)w; // width derives from ListView natural size (see Context::push_popup)
        if (keyboard) ctx->set_focus(&list);
    }

    std::vector<std::string> items_;
    std::string placeholder_;
    long selected_ = -1;
    mutable bool label_valid_ = false;
    mutable text::TextLayout label_;
    mutable float label_w_ = 0, cached_line_height_ = 0;
    std::function<void(size_t)> on_select_;
    std::shared_ptr<ListView*> open_list_ = std::make_shared<ListView*>(nullptr);
};

} // namespace slikui
