// slikui/_slikui - nanobind bindings, M0 slice.
//
// Bound here: values (Color, Vec2, Time), the software backend
// (Target - owning or borrowed-from-numpy - and Sink), Context, and the first
// widgets (Widget/Container/Column/Row/Spacer/Label/Button).
//
// Binding rules (see docs/python-bindings-plan.md):
//   * C++ fluent setters return a base-class reference (no deducing-this).
//     Each setter is re-bound as a method returning `self` with
//     rv_policy::reference, so Python chains work and identity is stable -
//     nanobind re-attaches the existing wrapper for an object it wrapped.
//   * The tree owns children (unique_ptr in C++); Python holds non-owning
//     views. Widget-returning methods on widgets (`add_*`, `content()`,
//     `field`, ...) return plain `reference`: a keep_alive edge from child
//     wrapper to host wrapper is invisible to the GC, so a Python widget
//     storing its own child (`self.slider = self.add(...)`) would form an
//     uncollectable cycle. Views are valid while the tree holds the widget
//     (App.close() destroys it). Context methods (`set_root_*`, popups)
//     keep reference_internal: the Context outlives none of those cycles
//     because close() clears its tree first.
//   * Every call holds the GIL; the software rasterizer is milliseconds-fast.

#include <nanobind/nanobind.h>
#include <nanobind/ndarray.h>
#include <nanobind/trampoline.h>
#include <nanobind/stl/function.h>
#include <nanobind/stl/optional.h>
#include <nanobind/stl/pair.h>
#include <nanobind/stl/string.h>
#include <nanobind/stl/string_view.h>
#include <nanobind/stl/variant.h>
#include <nanobind/stl/vector.h>

#include <slikui/slikui.hpp>
#include <slikui/backends/software/software.hpp>
#include <slikui/platform/native_file_dialog.hpp>
#include <slikui/text/default_font.hpp>
#include <slikui/text/system_fonts.hpp>
#include <slikui/version.hpp>

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <functional>
#include <memory>
#include <type_traits>
#include <string>
#include <utility>
#include <variant>

namespace nb = nanobind;
using namespace slikui;

// [slikui patch] in third_party/nanobind/src/nb_type.cpp - see
// third_party/nanobind/SLIKUI_PATCHES.md.
NAMESPACE_BEGIN(NB_NAMESPACE)
NAMESPACE_BEGIN(detail)
void nb_inst_forget_refs(PyTypeObject *tp, void *ptr) noexcept;
NAMESPACE_END(detail)
NAMESPACE_END(NB_NAMESPACE)

namespace {

// Shortest round-trippable-enough float text for __repr__ ("12", "0.25").
std::string fmt_float(float v) {
    char buf[32];
    std::snprintf(buf, sizeof buf, "%g", double(v));
    return buf;
}

// A position from Python: a Vec2 or an (x, y) pair.
using PosArg = std::variant<Vec2, std::pair<float, float>>;
Vec2 as_pos(const PosArg& p) {
    if (const Vec2* v = std::get_if<Vec2>(&p)) return *v;
    const auto& xy = std::get<std::pair<float, float>>(p);
    return {xy.first, xy.second};
}

// Bind one C++ setter `W& W::f(V)` under `name`, returning the same wrapper.
template <typename W, typename... Bs, typename V>
void def_setter(nb::class_<W, Bs...>& cls, const char* name, W& (W::*f)(V)) {
    cls.def(name, [f](W& w, V v) -> W& { return (w.*f)(std::move(v)); },
            nb::rv_policy::reference, nb::arg("value"));
}

// Bind a value setter `W& W::f(V, bool fire_callback)`: fire_callback is
// False by default, as in C++ - a setter changes the widget without calling
// its callback unless asked to.
template <typename W, typename... Bs, typename V>
void def_fire_setter(nb::class_<W, Bs...>& cls, const char* name, W& (W::*f)(V, bool),
                     const char* arg = "value") {
    cls.def(name, [f](W& w, V v, bool fire) -> W& { return (w.*f)(std::move(v), fire); },
            nb::rv_policy::reference, nb::arg(arg), nb::arg("fire_callback") = false);
}

// ---------------------------------------------------------------------- //
// Text options: TextOpts as typed keyword-only arguments. align / valign /
// overflow take the enum or its lowercase name ("center", "ellipsis", ...).
// ---------------------------------------------------------------------- //

using AlignArg = std::variant<TextAlign, std::string>;
using VAlignArg = std::variant<TextVAlign, std::string>;
using OverflowArg = std::variant<TextOverflow, std::string>;

template <class E, size_t N>
E parse_enum_arg(const std::variant<E, std::string>& v, const char* what,
                 const std::pair<const char*, E> (&names)[N]) {
    if (const E* e = std::get_if<E>(&v)) return *e;
    const std::string& s = std::get<std::string>(v);
    std::string valid;
    for (const auto& [name, value] : names) {
        if (s == name) return value;
        valid += valid.empty() ? "" : ", ";
        valid += std::string("'") + name + "'";
    }
    throw nb::value_error((std::string(what) + " must be one of " + valid + " (got '" + s + "')").c_str());
}

// Lowercase names accepted wherever Python takes an alignment.
const std::pair<const char*, TextAlign> kAlignNames[] = {
    {"left", TextAlign::Left}, {"center", TextAlign::Center}, {"right", TextAlign::Right}};
const std::pair<const char*, TextVAlign> kVAlignNames[] = {
    {"top", TextVAlign::Top}, {"middle", TextVAlign::Middle},
    {"baseline", TextVAlign::Baseline}, {"bottom", TextVAlign::Bottom}};

TextOpts make_text_opts(const std::string& font, float size, const std::optional<Color>& color,
                        bool bold, bool italic, bool underline, bool strike,
                        const AlignArg& align, const VAlignArg& valign, bool wrap, float max_width,
                        const OverflowArg& overflow) {
    static const std::pair<const char*, TextOverflow> overflows[] = {
        {"visible", TextOverflow::Visible}, {"clip", TextOverflow::Clip},
        {"ellipsis", TextOverflow::Ellipsis}};
    TextOpts o;
    o.font = font; // string_view: `font` outlives the call using these opts
    o.size = size;
    if (color) o.color = *color;
    o.bold = bold;
    o.italic = italic;
    o.underline = underline;
    o.strike = strike;
    o.align = parse_enum_arg(align, "align", kAlignNames);
    o.valign = parse_enum_arg(valign, "valign", kVAlignNames);
    o.wrap = wrap;
    o.max_width = max_width;
    o.overflow = parse_enum_arg(overflow, "overflow", overflows);
    return o;
}

#define SLIKUI_TEXT_PARAMS                                                              \
    const std::string &font, float size, std::optional<Color> color, bool bold,         \
        bool italic, bool underline, bool strike, AlignArg align, VAlignArg valign,     \
        bool wrap, float max_width, OverflowArg overflow
#define SLIKUI_TEXT_OPTS                                                                \
    make_text_opts(font, size, color, bold, italic, underline, strike, align, valign,   \
                   wrap, max_width, overflow)
#define SLIKUI_TEXT_ARGS                                                                \
    nb::kw_only(), nb::arg("font") = "", nb::arg("size") = 0.f,                         \
        nb::arg("color").none() = nb::none(), nb::arg("bold") = false,                  \
        nb::arg("italic") = false, nb::arg("underline") = false,                        \
        nb::arg("strike") = false, nb::arg("align") = TextAlign::Left,                  \
        nb::arg("valign") = TextVAlign::Top, nb::arg("wrap") = false,                   \
        nb::arg("max_width") = 0.f, nb::arg("overflow") = TextOverflow::Visible

// TextBlock speaks UTF-8 byte offsets; Python speaks str indices (codepoints).
size_t byte_to_char(const std::string& s, size_t byte) {
    size_t n = 0;
    for (size_t i = 0; i < s.size() && i < byte; ++i)
        if ((std::uint8_t(s[i]) & 0xC0) != 0x80) ++n;
    return n;
}
size_t char_to_byte(const std::string& s, size_t index) {
    size_t n = 0;
    for (size_t i = 0; i < s.size(); ++i) {
        if ((std::uint8_t(s[i]) & 0xC0) != 0x80) {
            if (n == index) return i;
            ++n;
        }
    }
    return s.size();
}

// Vec2Edit/Vec3Edit/Vec4Edit share one API; bind it once per instantiation.
template <size_t N>
void bind_vec_edit(nb::class_<slikui::VecNEdit<N>, slikui::Widget>& cls) {
    using Vec = slikui::VecNEdit<N>;
    def_setter(cls, "set_labels", &Vec::set_labels);
    def_setter(cls, "on_change", &Vec::on_change);
    cls.def("set_range",
            [](Vec& v, float min, float max) -> Vec& { return v.set_range(min, max); },
            nb::arg("min"), nb::arg("max"), nb::rv_policy::reference)
        .def("set_axis_range",
             [](Vec& v, size_t axis, float min, float max) -> Vec& {
                 return v.set_axis_range(axis, min, max);
             },
             nb::arg("axis"), nb::arg("min"), nb::arg("max"), nb::rv_policy::reference)
        .def("set_int_mode", [](Vec& v, bool on) -> Vec& { return v.set_int_mode(on); },
             nb::arg("on"), nb::rv_policy::reference)
        .def("set_step", [](Vec& v, float step) -> Vec& { return v.set_step(step); },
             nb::arg("step"), nb::rv_policy::reference);
}

// Swatch - a small clickable color chip that highlights when its
// `is_selected` callback says so. Kept as the C++ reference for the Python
// custom-widget trampoline: python/tests/test_custom_widgets.py renders a
// pure-Python Swatch (subclassing slikui.Widget) and asserts the frames are
// pixel-identical. New custom widgets should be written in Python - see
// docs/python-custom-widgets.md.
class Swatch : public slikui::Widget {
public:
    Swatch(slikui::Color c, nb::callable is_selected, nb::callable on_pick)
        : Widget(""), color_(c), is_selected_(std::move(is_selected)),
          on_pick_(std::move(on_pick)) {}

    slikui::Size measure(const slikui::Constraints& c) override { return c.clamp({22.f, 22.f}); }
    bool stretch_cross() const override { return false; }

    void paint(const slikui::PaintEnv& env) const override {
        nb::gil_scoped_acquire gil;
        bool sel = false;
        try {
            sel = nb::cast<bool>(is_selected_());
        } catch (const std::exception&) {
        }
        env.list.rect(bounds, color_, 4.f);
        env.list.hollow_rect(bounds, env.theme.border, 1, 4.f);
        if (sel) env.list.hollow_rect(bounds.inflate(2, 2), env.theme.accent, 2, 6.f);
    }

    bool on_event(const slikui::Event& e) override {
        if (e.type == slikui::Event::Type::MousePress && enabled && bounds.contains(e.pos)) {
            nb::gil_scoped_acquire gil;
            try {
                on_pick_();
            } catch (const std::exception&) {
            }
            return true;
        }
        return false;
    }

    const char* widget_type() const override { return "Swatch"; }

    // The tree may destroy this during tick/render, which run without the
    // GIL: drop the Python callables under it.
    ~Swatch() override {
        if (!nb::is_alive()) { // interpreter gone: leak rather than touch it
            is_selected_.release();
            on_pick_.release();
            return;
        }
        nb::gil_scoped_acquire gil;
        is_selected_.reset();
        on_pick_.reset();
    }

private:
    slikui::Color color_;
    nb::callable is_selected_;
    nb::callable on_pick_;
};

// `host.add_<Name>(ctor args)` factories, bound on Widget so every widget can
// host children. ScrollArea re-binds the whole set: its C++ add<T> routes
// children into the scrolling content column instead of direct children.
template <typename Host, typename... Bs>
void bind_add(nb::class_<Host, Bs...>& cls) {
    cls.def("add_column", [](Host& h) -> Column& { return h.template add<Column>(); },
            nb::rv_policy::reference)
        .def("add_row", [](Host& h) -> Row& { return h.template add<Row>(); },
             nb::rv_policy::reference)
        .def("add_spacer", [](Host& h) -> Spacer& { return h.template add<Spacer>(); },
             nb::rv_policy::reference)
        .def("add_divider",
             [](Host& h, bool horizontal) -> Divider& {
                 return h.template add<Divider>(horizontal);
             },
             nb::arg("horizontal") = true, nb::rv_policy::reference)
        .def("add_panel", [](Host& h) -> Panel& { return h.template add<Panel>(); },
             nb::rv_policy::reference)
        .def("add_expander",
             [](Host& h, std::string title) -> Expander& {
                 return h.template add<Expander>(std::move(title));
             },
             nb::arg("title") = "", nb::rv_policy::reference)
        .def("add_accordion", [](Host& h) -> Accordion& { return h.template add<Accordion>(); },
             nb::rv_policy::reference)
        .def("add_label",
             [](Host& h, std::string text) -> Label& {
                 return h.template add<Label>(std::move(text));
             },
             nb::arg("text") = "", nb::rv_policy::reference)
        .def("add_button",
             [](Host& h, std::string text) -> Button& {
                 return h.template add<Button>(std::move(text));
             },
             nb::arg("text") = "", nb::rv_policy::reference)
        .def("add_checkbox",
             [](Host& h, std::string label, bool checked) -> Checkbox& {
                 return h.template add<Checkbox>(std::move(label), checked);
             },
             nb::arg("label") = "", nb::arg("checked") = false,
             nb::rv_policy::reference)
        .def("add_radio",
             [](Host& h, std::string label, bool checked) -> Radio& {
                 return h.template add<Radio>(std::move(label), checked);
             },
             nb::arg("label") = "", nb::arg("checked") = false,
             nb::rv_policy::reference)
        .def("add_switch", [](Host& h) -> Switch& { return h.template add<Switch>(); },
             nb::rv_policy::reference)
        .def("add_swatch",
             [](Host& h, Color color, nb::callable is_selected, nb::callable on_pick) -> Swatch& {
                 return h.template add<Swatch>(color, std::move(is_selected),
                                               std::move(on_pick));
             },
             nb::arg("color"), nb::arg("is_selected"), nb::arg("on_pick"),
             nb::rv_policy::reference)
        .def("add_slider",
             [](Host& h, float min, float max) -> Slider& {
                 return h.template add<Slider>(min, max);
             },
             nb::arg("min") = 0.f, nb::arg("max") = 1.f,
             nb::rv_policy::reference)
        .def("add_dragvalue",
             [](Host& h, float value) -> DragValue& {
                 return h.template add<DragValue>(value);
             },
             nb::arg("value") = 0.f, nb::rv_policy::reference)
        .def("add_vec2edit",
             [](Host& h, nb::ndarray<nb::numpy, float, nb::ndim<1>> values) -> Vec2Edit& {
                 if (values.shape(0) != 2)
                     throw nb::value_error("Vec2Edit needs a float32 array of length 2");
                 return h.template add<Vec2Edit>(values.data());
             },
             nb::arg("values"), nb::rv_policy::reference)
        .def("add_vec3edit",
             [](Host& h, nb::ndarray<nb::numpy, float, nb::ndim<1>> values) -> Vec3Edit& {
                 if (values.shape(0) != 3)
                     throw nb::value_error("Vec3Edit needs a float32 array of length 3");
                 return h.template add<Vec3Edit>(values.data());
             },
             nb::arg("values"), nb::rv_policy::reference)
        .def("add_vec4edit",
             [](Host& h, nb::ndarray<nb::numpy, float, nb::ndim<1>> values) -> Vec4Edit& {
                 if (values.shape(0) != 4)
                     throw nb::value_error("Vec4Edit needs a float32 array of length 4");
                 return h.template add<Vec4Edit>(values.data());
             },
             nb::arg("values"), nb::rv_policy::reference)
        .def("add_plot", [](Host& h) -> Plot& { return h.template add<Plot>(); },
             nb::rv_policy::reference)
        .def("add_vec2pad", [](Host& h) -> Vec2Pad& { return h.template add<Vec2Pad>(); },
             nb::rv_policy::reference)
        .def("add_treeview", [](Host& h) -> TreeView& { return h.template add<TreeView>(); },
             nb::rv_policy::reference)
        .def("add_table", [](Host& h) -> Table& { return h.template add<Table>(); },
             nb::rv_policy::reference)
        .def("add_propertygrid",
             [](Host& h) -> PropertyGrid& { return h.template add<PropertyGrid>(); },
             nb::rv_policy::reference)
        .def("add_iconbutton",
             [](Host& h, Icon icon) -> IconButton& {
                 return h.template add<IconButton>(icon);
             },
             nb::arg("icon"), nb::rv_policy::reference)
        .def("add_toolbar", [](Host& h) -> Toolbar& { return h.template add<Toolbar>(); },
             nb::rv_policy::reference)
        .def("add_menubar", [](Host& h) -> MenuBar& { return h.template add<MenuBar>(); },
             nb::rv_policy::reference)
        .def("add_coloredit",
             [](Host& h, Color color) -> ColorEdit& {
                 return h.template add<ColorEdit>(color);
             },
             nb::arg("color") = Color::white(), nb::rv_policy::reference)
        .def("add_segmented", [](Host& h) -> Segmented& { return h.template add<Segmented>(); },
             nb::rv_policy::reference)
        .def("add_groupbox",
             [](Host& h, std::string title) -> GroupBox& {
                 return h.template add<GroupBox>(std::move(title));
             },
             nb::arg("title"), nb::rv_policy::reference)
        .def("add_searchbox", [](Host& h) -> SearchBox& { return h.template add<SearchBox>(); },
             nb::rv_policy::reference)
        .def("add_statusbar", [](Host& h) -> StatusBar& { return h.template add<StatusBar>(); },
             nb::rv_policy::reference)
        .def("add_logview", [](Host& h) -> LogView& { return h.template add<LogView>(); },
             nb::rv_policy::reference)
        .def("add_imageview", [](Host& h) -> ImageView& { return h.template add<ImageView>(); },
             nb::rv_policy::reference)
        .def("add_compareview",
             [](Host& h) -> CompareView& { return h.template add<CompareView>(); },
             nb::rv_policy::reference)
        .def("add_progressbar",
             [](Host& h) -> ProgressBar& { return h.template add<ProgressBar>(); },
             nb::rv_policy::reference)
        .def("add_spinner", [](Host& h) -> Spinner& { return h.template add<Spinner>(); },
             nb::rv_policy::reference)
        .def("add_textfield",
             [](Host& h) -> TextField& { return h.template add<TextField>(); },
             nb::rv_policy::reference)
        .def("add_textarea",
             [](Host& h) -> TextArea& { return h.template add<TextArea>(); },
             nb::rv_policy::reference)
        .def("add_scrollarea",
             [](Host& h) -> ScrollArea& { return h.template add<ScrollArea>(); },
             nb::rv_policy::reference)
        .def("add_listview",
             [](Host& h) -> ListView& { return h.template add<ListView>(); },
             nb::rv_policy::reference)
        .def("add_tabs", [](Host& h) -> Tabs& { return h.template add<Tabs>(); },
             nb::rv_policy::reference)
        .def("add_dropdown",
             [](Host& h) -> Dropdown& { return h.template add<Dropdown>(); },
             nb::rv_policy::reference)
        .def("add_dropzone",
             [](Host& h, std::string title) -> DropZone& {
                 return h.template add<DropZone>(std::move(title));
             },
             nb::arg("title") = "Drop files here", nb::rv_policy::reference)
        .def("add_image",
             [](Host& h, std::string name) -> Image& {
                 return h.template add<Image>(std::move(name));
             },
             nb::arg("name"), nb::rv_policy::reference)
        .def("add_splitter",
             [](Host& h, bool vertical) -> Splitter& {
                 return h.template add<Splitter>(vertical);
             },
             nb::arg("vertical") = false, nb::rv_policy::reference);
}

// PyRenderSink - trampoline so Python classes can implement the
// IRenderSink contract (upload()/render()). This is what makes a pure-Python
// backend possible: slikui pushes a DrawList, Python decides where pixels go.
struct PyRenderSink : IRenderSink {
    NB_TRAMPOLINE(IRenderSink);

    void upload(const TexUpload& up) override { NB_OVERRIDE_PURE(upload, up); }

    void render(const DrawList& list, Vec2 framebuffer_size) override {
        NB_OVERRIDE_PURE(render, list, framebuffer_size);
    }

    // Optional override. Runs from widget destructors (noexcept paths), so a
    // Python exception is reported as unraisable instead of propagating.
    void release(std::uint32_t id) override {
        try {
            release_py(id);
        } catch (nb::python_error& e) {
            // The override's GIL hold ended with it; reporting needs the GIL
            // (widget destructors run inside tick/render, which release it).
            nb::gil_scoped_acquire gil;
            e.discard_as_unraisable("slikui.RenderSink.release");
        } catch (...) {
        }
    }

private:
    void release_py(std::uint32_t id) { NB_OVERRIDE(release, id); }
};

// DrawList.as_array() views std::vector<DrawCmd> as a numpy structured array
// whose dtype (slikui/_py/drawcmd.py) is built from these offsets. Pin the
// field types so a layout change fails here, not as garbage in Python.
static_assert(std::is_standard_layout_v<DrawCmd>);
static_assert(sizeof(DrawCmd::Type) == 1);
static_assert(sizeof(Rect) == 16 && alignof(Rect) == 4);
static_assert(sizeof(Color) == 4 && alignof(Color) == 1);
static_assert(sizeof(bool) == 1);
static_assert(sizeof(std::uint32_t) == 4);
static_assert(offsetof(DrawCmd, type) == 0);
static_assert(sizeof(DrawCmd) == 56, "update DRAWCMD_DTYPE if DrawCmd changes");
static_assert(std::is_trivially_copyable_v<DrawCmd>, "DrawList.extend memcpys DrawCmds");

// GpuBatcher.build() views its vectors as (N, 20) float32 / (M, 7) int32.
static_assert(std::is_standard_layout_v<GpuInstance> && offsetof(GpuInstance, rect) == 0);
static_assert(std::is_standard_layout_v<GpuBatch> && offsetof(GpuBatch, first) == 0);

// PyOwned - what the bindings need from any widget trampoline, whatever
// built-in it derives from: the tree-ownership protocol plus the C++ base
// implementations that the bound protocol methods forward to.
struct PyOwned {
    virtual ~PyOwned() = default;
    virtual void anchor_self() = 0;
    virtual bool anchored() const = 0;
    virtual std::optional<Rect> base_clip_rect() const = 0;
    virtual void base_attached(Context& c) = 0;
};

// PyWidgetT<Base> - trampoline so Python classes can implement the Widget
// contract (measure/paint/on_event/...) on top of slikui.Widget or one of
// the built-ins bound with it (Panel, Column, Row). See
// docs/python-custom-widgets.md. Overrides that call super() reach the C++
// base: nanobind's trampoline detects the re-dispatch.
//
// Lifetime model (spike-verified): Python-created widgets live in
// nanobind-colocated storage, so the C++ tree must never `delete` them. The
// tree destroys every widget through Widget::Deleter -> virtual release();
// release() here drops the anchor - a reference to the instance's own
// wrapper - and nanobind then runs the destructor and frees the storage.
// While the tree holds the pointer, the anchor keeps the wrapper alive.
template <class Base>
struct PyWidgetT : Base, PyOwned {
    NB_TRAMPOLINE(Base);

    Size measure(const Constraints& c) override { NB_OVERRIDE(measure, c); }

    void arrange(const Rect& area) override { NB_OVERRIDE(arrange, area); }

    void paint(const PaintEnv& env) const override { NB_OVERRIDE(paint, env); }

    void paint_over(const PaintEnv& env) const override { NB_OVERRIDE(paint_over, env); }

    // Protected in C++; the bound names below forward to these.
    std::optional<Rect> clip_rect() const override { NB_OVERRIDE(clip_rect); }
    // Manual dispatch: NB_OVERRIDE would try to COPY the (non-copyable)
    // Context into the call; pass it by reference instead.
    void attached(Context& c) override {
        constexpr std::uint64_t nb_hash = nb::detail::str_hash("attached");
        nb::detail::ticket t(nb_trampoline, "attached", nb_hash, false);
        if (t.key.is_valid()) {
            nb_trampoline.base().attr(t.key)(nb::cast(&c, nb::rv_policy::reference));
            return;
        }
        Base::attached(c);
    }
    std::optional<Rect> base_clip_rect() const override { return Base::clip_rect(); }
    void base_attached(Context& c) override { Base::attached(c); }

    bool on_event(const Event& e) override { NB_OVERRIDE(on_event, e); }

    void tick(Time t) override { NB_OVERRIDE(tick, t); }

    void theme_changed() override { NB_OVERRIDE(theme_changed); }

    bool stretch_cross() const override { NB_OVERRIDE(stretch_cross); }

    bool expands_main() const override { NB_OVERRIDE(expands_main); }
    bool mouse_transparent() const override { NB_OVERRIDE(mouse_transparent); }
    std::string tooltip_at(Vec2 pos) const override { NB_OVERRIDE(tooltip_at, pos); }

    bool focusable() const override { NB_OVERRIDE(focusable); }
    bool draws_own_focus() const override { NB_OVERRIDE(draws_own_focus); }
    bool paints_drop_highlight() const override { NB_OVERRIDE(paints_drop_highlight); }

    // widget_type() returns const char* - NB_OVERRIDE would hand back a
    // dangling pointer (nanobind materializes a temporary for the str ->
    // const char* cast). Dispatch manually; copy into a cache.
    const char* widget_type() const override {
        constexpr std::uint64_t nb_hash = nb::detail::str_hash("widget_type");
        nb::detail::ticket t(nb_trampoline, "widget_type", nb_hash, false);
        if (t.key.is_valid()) {
            type_cache_ = nb::borrow<nb::str>(nb_trampoline.base().attr(t.key)()).c_str();
            return type_cache_.c_str();
        }
        return Base::widget_type();
    }

    // NOT dispatched to Python: this is the destruction protocol. Dropping
    // the anchor may deallocate `this` re-entrantly - touch nothing after.
    //
    // The subtree is destroyed eagerly, before the anchor drops. Dropping the
    // anchor alone does not guarantee the destructor runs: Python may still
    // hold the wrapper - and the subtree itself can be what holds it.
    // Callbacks inside the subtree can capture this wrapper: a cycle through
    // C++ ownership the GC cannot see, so the whole subtree would leak (found
    // via examples/showcase.py: a Fill container hosting every page). The
    // tree is tearing this widget down, so its children go now, whatever
    // Python does with the detached wrapper afterwards. The anchor still
    // pins `this` while they die; moving them out first keeps `children`
    // consistent if their teardown re-enters Python.
    void release() noexcept override {
        nb::gil_scoped_acquire gil;
        {
            auto doomed = std::move(this->children);
            this->children.clear();
        } // children destroyed here (nested trampolines release recursively)
        anchor.reset();
    }

    // Called by add_widget()/set_root_widget() when the tree takes over.
    void anchor_self() override { anchor = nb::borrow(nb::handle(nb_trampoline.self)); }
    bool anchored() const override { return anchor.is_valid(); }

    nb::object anchor;          // set once the tree owns the pointer
    mutable std::string type_cache_;
};

using PyWidget = PyWidgetT<slikui::Widget>;

// Widget::destroy_hook: when the C++ tree destroys a widget, detach the
// Python wrappers that merely referenced it. Without this a stale wrapper
// stays registered at the address: using it reads freed memory, and a new
// widget allocated there is handed out as the old wrapper (wrong type).
PyTypeObject* g_widget_type = nullptr;

void forget_widget_wrappers(Widget* w) noexcept {
    if (!g_widget_type || !nb::is_alive()) return;
    nb::gil_scoped_acquire gil;
    nb::detail::nb_inst_forget_refs(g_widget_type, w);
}

// A token that keeps a Python object alive (Context::hold_while_open). Its
// release can happen inside tick/handle, which run without the GIL.
std::shared_ptr<void> py_hold(nb::handle h) {
    return std::shared_ptr<void>(new nb::object(nb::borrow(h)), [](void* p) {
        auto* o = static_cast<nb::object*>(p);
        if (!nb::is_alive()) { // interpreter gone: leak rather than touch it
            o->release();
            delete o;
            return;
        }
        nb::gil_scoped_acquire gil;
        delete o;
    });
}

// Pin `w`'s Python object while it is open as a borrowed popup or dialog,
// so `ctx.push_popup(Panel(), ...)` - a temporary - is safe.
Widget& hold_while_open(Context& c, Widget& w) {
    nb::object self = nb::find(&w);
    if (self.is_valid()) c.hold_while_open(w, py_hold(self));
    return w;
}

// Hand a Python-created widget to the C++ tree (add_widget, set_root_widget).
// Only trampolined instances - Python subclasses of Widget, Panel, Column or
// Row - live in storage the tree may own this way.
Widget& adopt_py_widget(Widget& w, const char* where) {
    auto* po = dynamic_cast<PyOwned*>(&w);
    if (!po)
        throw nb::type_error(
            (std::string(where) +
             "(): custom widgets must subclass slikui.Widget, Panel, Column or "
             "Row - other bound widget types cannot dispatch overrides")
                .c_str());
    if (po->anchored())
        throw nb::type_error(
            (std::string(where) + "(): widget is already in a widget tree").c_str());
    po->anchor_self();
    return w;
}

} // namespace

NB_MODULE(_slikui, m) {
    m.doc() = "slikui Python bindings - thin layer over the C++20 UI library.";
    m.attr("__version__") = SLIKUI_VERSION_STRING;
    // GUI apps legitimately hold widget wrappers until process exit; the
    // shutdown-order "leak" report is noise there. Opt-out for apps (tests
    // keep the checker on).
    m.def("set_leak_warnings", &nb::set_leak_warnings, nb::arg("enabled"));

    // ------------------------------------------------------------------ //
    // Values
    // ------------------------------------------------------------------ //

    nb::class_<Vec2>(m, "Vec2")
        .def(nb::init<float, float>(), nb::arg("x") = 0.f, nb::arg("y") = 0.f)
        .def_rw("x", &Vec2::x)
        .def_rw("y", &Vec2::y)
        .def("__eq__", [](const Vec2& a, const Vec2& b) { return a == b; },
             nb::arg("other"), nb::is_operator())
        .def("__repr__", [](const Vec2& v) {
            return "Vec2(" + fmt_float(v.x) + ", " + fmt_float(v.y) + ")";
        });

    nb::class_<Color>(m, "Color")
        .def(nb::init<std::uint8_t, std::uint8_t, std::uint8_t, std::uint8_t>(),
             nb::arg("r") = 0, nb::arg("g") = 0, nb::arg("b") = 0, nb::arg("a") = 255)
        .def_rw("r", &Color::r)
        .def_rw("g", &Color::g)
        .def_rw("b", &Color::b)
        .def_rw("a", &Color::a)
        .def_static("from_hex",
                    [](std::uint32_t rgb, std::uint8_t alpha) { return Color::from_hex(rgb, alpha); },
                    nb::arg("rgb"), nb::arg("alpha") = 255)
        .def_static("from_float", &Color::from_float, nb::arg("r"), nb::arg("g"),
                    nb::arg("b"), nb::arg("a") = 1.f,
                    "Channels as 0..1 floats (Color() itself takes 0..255 ints).")
        .def("with_alpha", &Color::with_alpha, nb::arg("alpha"))
        .def("faded", &Color::faded, nb::arg("f"))
        .def("lerp", &Color::lerp, nb::arg("other"), nb::arg("t"))
        .def("to_abgr", &Color::to_abgr)
        .def("to_hsv",
             [](const Color& c) {
                 auto hsv = c.to_hsv();
                 return nb::make_tuple(hsv[0], hsv[1], hsv[2]);
             },
             "(h, s, v) in [0,1]; h=0 for achromatic colors.")
        .def_static("from_hsv",
                    [](float h, float s, float v, std::uint8_t alpha) {
                        return Color::from_hsv(h, s, v, alpha);
                    },
                    nb::arg("h"), nb::arg("s"), nb::arg("v"), nb::arg("alpha") = 255,
                    "h wraps; s/v clamp to [0,1].")
        .def_static("black", &Color::black)
        .def_static("white", &Color::white)
        .def("__eq__", [](const Color& a, const Color& b) { return a == b; },
             nb::arg("other"), nb::is_operator());

    nb::class_<Time>(m, "Time")
        .def("__init__",
             [](Time* t, double now, double dt) { new (t) Time{now, dt}; },
             nb::arg("now") = 0.0, nb::arg("dt") = 0.0)
        .def_rw("now", &Time::now)
        .def_rw("dt", &Time::dt);

    nb::enum_<Cursor>(m, "Cursor")
        .value("Arrow", Cursor::Arrow)
        .value("IBeam", Cursor::IBeam)
        .value("Hand", Cursor::Hand)
        .value("Grab", Cursor::Grab)
        .value("Crosshair", Cursor::Crosshair)
        .value("ResizeH", Cursor::ResizeH)
        .value("ResizeV", Cursor::ResizeV);

    nb::enum_<PopupDir>(m, "PopupDir")
        .value("Below", PopupDir::Below)
        .value("Above", PopupDir::Above)
        .value("Right", PopupDir::Right)
        .value("Left", PopupDir::Left);

    {
        auto icon_enum = nb::enum_<Icon>(m, "Icon");
#define SLIKUI_PY_ICON_(name, str) icon_enum.value(#name, Icon::name);
        SLIKUI_ICONS(SLIKUI_PY_ICON_)
#undef SLIKUI_PY_ICON_
    }

    nb::enum_<CrossMode>(m, "CrossMode")
        .value("Stretch", CrossMode::Stretch)
        .value("Center", CrossMode::Center)
        .value("Start", CrossMode::Start);

    nb::class_<Rect>(m, "Rect")
        .def(nb::init<float, float, float, float>(), nb::arg("x") = 0.f,
             nb::arg("y") = 0.f, nb::arg("w") = 0.f, nb::arg("h") = 0.f)
        .def_rw("x", &Rect::x)
        .def_rw("y", &Rect::y)
        .def_rw("w", &Rect::w)
        .def_rw("h", &Rect::h)
        .def("contains", &Rect::contains, nb::arg("p"))
        .def("inflate", &Rect::inflate, nb::arg("dx"), nb::arg("dy"))
        .def("right", &Rect::right)
        .def("bottom", &Rect::bottom)
        .def("center", &Rect::center)
        .def("__eq__", [](const Rect& a, const Rect& b) { return a == b; },
             nb::arg("other"), nb::is_operator())
        .def("__repr__", [](const Rect& r) {
            return "Rect(" + fmt_float(r.x) + ", " + fmt_float(r.y) + ", " +
                   fmt_float(r.w) + ", " + fmt_float(r.h) + ")";
        });

    nb::class_<Size>(m, "Size")
        .def(nb::init<float, float>(), nb::arg("w") = 0.f, nb::arg("h") = 0.f)
        .def_rw("w", &Size::w)
        .def_rw("h", &Size::h)
        .def("__eq__", [](const Size& a, const Size& b) { return a == b; },
             nb::arg("other"), nb::is_operator())
        .def("__repr__", [](const Size& z) {
            return "Size(" + fmt_float(z.w) + ", " + fmt_float(z.h) + ")";
        });

    nb::class_<Constraints>(m, "Constraints")
        .def(nb::init<>())
        .def("__init__",
             [](Constraints* c, Vec2 min, Vec2 max) { new (c) Constraints{min, max}; },
             nb::arg("min"), nb::arg("max"))
        .def_rw("min", &Constraints::min)
        .def_rw("max", &Constraints::max)
        .def_static("loose",
                    [](Vec2 maximum) { return Constraints::loose(maximum); },
                    nb::arg("maximum") = Vec2(kInfinite, kInfinite))
        .def_static("tight", [](Size s) { return Constraints::tight(s); },
                    nb::arg("size"))
        .def("clamp", &Constraints::clamp, nb::arg("size"))
        .def_prop_ro("is_bounded_x", &Constraints::is_bounded_x)
        .def_prop_ro("is_bounded_y", &Constraints::is_bounded_y);

    // ------------------------------------------------------------------ //
    // Input events (one vocabulary, translated by the window layer)
    // ------------------------------------------------------------------ //

    nb::enum_<Key>(m, "Key")
        .value("Unknown", Key::Unknown)
        .value("Enter", Key::Enter)
        .value("Tab", Key::Tab)
        .value("Backspace", Key::Backspace)
        .value("Delete", Key::Delete)
        .value("Escape", Key::Escape)
        .value("Space", Key::Space)
        .value("Apostrophe", Key::Apostrophe)
        .value("Comma", Key::Comma)
        .value("Minus", Key::Minus)
        .value("Period", Key::Period)
        .value("Slash", Key::Slash)
        .value("Left", Key::Left)
        .value("Right", Key::Right)
        .value("Up", Key::Up)
        .value("Down", Key::Down)
        .value("Home", Key::Home)
        .value("End", Key::End)
        .value("PageUp", Key::PageUp)
        .value("PageDown", Key::PageDown)
        .value("Insert", Key::Insert)
        .value("CapsLock", Key::CapsLock)
        .value("F1", Key::F1)
        .value("F2", Key::F2)
        .value("F3", Key::F3)
        .value("F4", Key::F4)
        .value("F5", Key::F5)
        .value("F6", Key::F6)
        .value("F7", Key::F7)
        .value("F8", Key::F8)
        .value("F9", Key::F9)
        .value("F10", Key::F10)
        .value("F11", Key::F11)
        .value("F12", Key::F12)
        .value("A", Key::A)
        .value("B", Key::B)
        .value("C", Key::C)
        .value("D", Key::D)
        .value("E", Key::E)
        .value("F", Key::F)
        .value("G", Key::G)
        .value("H", Key::H)
        .value("I", Key::I)
        .value("J", Key::J)
        .value("K", Key::K)
        .value("L", Key::L)
        .value("M", Key::M)
        .value("N", Key::N)
        .value("O", Key::O)
        .value("P", Key::P)
        .value("Q", Key::Q)
        .value("R", Key::R)
        .value("S", Key::S)
        .value("T", Key::T)
        .value("U", Key::U)
        .value("V", Key::V)
        .value("W", Key::W)
        .value("X", Key::X)
        .value("Y", Key::Y)
        .value("Z", Key::Z)
        .value("Num0", Key::Num0)
        .value("Num1", Key::Num1)
        .value("Num2", Key::Num2)
        .value("Num3", Key::Num3)
        .value("Num4", Key::Num4)
        .value("Num5", Key::Num5)
        .value("Num6", Key::Num6)
        .value("Num7", Key::Num7)
        .value("Num8", Key::Num8)
        .value("Num9", Key::Num9)
        .value("Equal", Key::Equal)
        .value("LeftBracket", Key::LeftBracket)
        .value("RightBracket", Key::RightBracket)
        .value("Backslash", Key::Backslash)
        .value("Semicolon", Key::Semicolon)
        .value("Grave", Key::Grave)
        .value("Kp0", Key::Kp0)
        .value("Kp1", Key::Kp1)
        .value("Kp2", Key::Kp2)
        .value("Kp3", Key::Kp3)
        .value("Kp4", Key::Kp4)
        .value("Kp5", Key::Kp5)
        .value("Kp6", Key::Kp6)
        .value("Kp7", Key::Kp7)
        .value("Kp8", Key::Kp8)
        .value("Kp9", Key::Kp9)
        .value("KpDecimal", Key::KpDecimal)
        .value("KpDivide", Key::KpDivide)
        .value("KpMultiply", Key::KpMultiply)
        .value("KpSubtract", Key::KpSubtract)
        .value("KpAdd", Key::KpAdd)
        .value("KpEqual", Key::KpEqual);

    nb::enum_<Mod>(m, "Mod", nb::is_arithmetic())
        .value("ModNone", ModNone)
        .value("ModShift", ModShift)
        .value("ModCtrl", ModCtrl)
        .value("ModAlt", ModAlt)
        .value("ModSuper", ModSuper);

    nb::enum_<MouseButton>(m, "MouseButton", nb::is_arithmetic())
        .value("MouseLeft", MouseLeft)
        .value("MouseMiddle", MouseMiddle)
        .value("MouseRight", MouseRight);

    nb::enum_<Event::Type>(m, "EventType", nb::is_arithmetic(),
                           "Event kinds. Context-synthesized (never sent by hosts): "
                           "Click, DoubleClick, MouseEnter, MouseLeave, FocusGained; "
                           "FocusLost is both host->Context (app lost focus) and "
                           "Context->widget (this widget lost focus).")
        .value("MouseMove", Event::Type::MouseMove)
        .value("MousePress", Event::Type::MousePress)
        .value("MouseRelease", Event::Type::MouseRelease)
        .value("Scroll", Event::Type::Scroll)
        .value("KeyPress", Event::Type::KeyPress)
        .value("KeyRelease", Event::Type::KeyRelease)
        .value("TextInput", Event::Type::TextInput)
        .value("FocusLost", Event::Type::FocusLost)
        .value("FrameResize", Event::Type::FrameResize)
        .value("Click", Event::Type::Click)
        .value("DoubleClick", Event::Type::DoubleClick)
        .value("MouseEnter", Event::Type::MouseEnter)
        .value("MouseLeave", Event::Type::MouseLeave)
        .value("FocusGained", Event::Type::FocusGained)
        .value("PopupClosed", Event::Type::PopupClosed);

    nb::class_<Event>(m, "Event")
        .def("__init__",
             [](Event* e, Event::Type type) { new (e) Event{}; e->type = type; },
             nb::arg("type"))
        .def_rw("type", &Event::type)
        .def_rw("pos", &Event::pos)
        .def_rw("delta", &Event::delta)
        .def_rw("scroll", &Event::scroll)
        .def_rw("button", &Event::button)
        .def_rw("key", &Event::key)
        .def_rw("codepoint", &Event::codepoint)
        .def_rw("mods", &Event::mods)
        .def_rw("clicks", &Event::clicks,
                "Consecutive-click count on MousePress/MouseRelease/Click "
                "(1, 2, 3...); 0 on other events.")
        .def_rw("repeat", &Event::repeat, "KeyPress generated by key auto-repeat.")
        .def_prop_ro("shift", &Event::shift)
        .def_prop_ro("ctrl", &Event::ctrl)
        .def_prop_ro("alt", &Event::alt)
        .def_prop_ro("super", &Event::super)
        .def_prop_ro("shortcut_mod", &Event::shortcut_mod,
                     "Ctrl, or Cmd on macOS: the copy/paste chord modifier.")
        .def("__repr__", [](const Event& e) {
            using T = Event::Type;
            auto enum_name = [](auto v) {
                // nb::cast<std::string> on an explicit nb::object: building
                // nb::str straight from the attr accessor is ambiguous on MSVC.
                nb::object name = nb::cast(v).attr("name");
                return nb::cast<std::string>(name);
            };
            std::string out = "Event(" + enum_name(e.type);
            auto pos = [&] { out += " pos=(" + fmt_float(e.pos.x) + ", " + fmt_float(e.pos.y) + ")"; };
            switch (e.type) {
            case T::MouseMove:
                pos();
                out += " delta=(" + fmt_float(e.delta.x) + ", " + fmt_float(e.delta.y) + ")";
                break;
            case T::MousePress: case T::MouseRelease: case T::Click: case T::DoubleClick:
                pos();
                out += " button=" + std::to_string(e.button) + " clicks=" + std::to_string(e.clicks);
                break;
            case T::Scroll:
                pos();
                out += " scroll=(" + fmt_float(e.scroll.x) + ", " + fmt_float(e.scroll.y) + ")";
                break;
            case T::KeyPress: case T::KeyRelease:
                out += " key=" + enum_name(e.key);
                if (e.repeat) out += " repeat";
                break;
            case T::TextInput:
                out += " codepoint=" + std::to_string(e.codepoint);
                break;
            case T::MouseEnter: case T::MouseLeave:
                pos();
                break;
            default:
                break;
            }
            if (e.mods) out += " mods=" + std::to_string(e.mods);
            return out + ")";
        });

    auto file_drop = nb::class_<FileDropEvent>(m, "FileDropEvent",
        "A file drag or drop as a host reports it; Context.handle(drop) "
        "applies it. GlfwInput / SdlInput queue these among their events.");
    nb::enum_<FileDropEvent::Kind>(file_drop, "Kind")
        .value("Over", FileDropEvent::Kind::Over, "Files are being dragged at pos (SDL3).")
        .value("Drop", FileDropEvent::Kind::Drop, "paths were dropped at pos.")
        .value("End", FileDropEvent::Kind::End, "The drag left the window or was cancelled.");
    file_drop
        .def("__init__",
             [](FileDropEvent* d, FileDropEvent::Kind kind, PosArg pos,
                std::vector<std::string> paths) {
                 new (d) FileDropEvent{kind, as_pos(pos), std::move(paths)};
             },
             nb::arg("kind") = FileDropEvent::Kind::Drop,
             nb::arg("pos") = PosArg{Vec2{}}, nb::arg("paths") = std::vector<std::string>{})
        .def_rw("kind", &FileDropEvent::kind)
        .def_rw("pos", &FileDropEvent::pos)
        .def_rw("paths", &FileDropEvent::paths)
        .def("__repr__", [](const FileDropEvent& d) {
            const char* k = d.kind == FileDropEvent::Kind::Over ? "Over"
                            : d.kind == FileDropEvent::Kind::Drop ? "Drop" : "End";
            std::string out = std::string("FileDropEvent(") + k + " pos=(" + fmt_float(d.pos.x) +
                              ", " + fmt_float(d.pos.y) + ")";
            if (!d.paths.empty()) out += " paths=" + std::to_string(d.paths.size());
            return out + ")";
        });

    // Multi-click thresholds (Event.clicks): seconds on the tick clock, px.
    m.attr("Event").attr("MULTI_CLICK_TIME") = Event::kMultiClickTime;
    m.attr("Event").attr("MULTI_CLICK_SLOP") = Event::kMultiClickSlop;

    // ------------------------------------------------------------------ //
    // Render contract: TexUpload, DrawCmd, DrawList, and the RenderSink
    // trampoline. A Python class subclassing RenderSink receives every
    // frame slikui produces - this is the "your renderer" seam.
    // ------------------------------------------------------------------ //

    nb::enum_<TexFormat>(m, "TexFormat")
        .value("Alpha8", TexFormat::Alpha8)
        .value("Rgba8", TexFormat::Rgba8);

    // TexUpload is passed to a sink's upload() override; it borrows the pixel
    // buffer, which stays valid for the duration of the call only.
    nb::class_<TexUpload>(m, "TexUpload")
        .def_prop_ro("id", [](const TexUpload& t) { return t.id; })
        .def_prop_ro("width", [](const TexUpload& t) { return t.width; })
        .def_prop_ro("height", [](const TexUpload& t) { return t.height; })
        .def_prop_ro("format", [](const TexUpload& t) { return t.format; })
        // Zero-copy, read-only view: (H, W) uint8 for Alpha8, (H, W, 4) for
        // Rgba8. Valid only during upload() - copy it (np.array / GL upload)
        // before returning. bytes(up.pixels) still works.
        .def_prop_ro(
            "pixels",
            [](nb::handle self) {
                const auto& t = nb::cast<const TexUpload&>(self);
                static const std::uint8_t empty = 0;
                const std::uint8_t* p = t.pixels ? t.pixels : &empty;
                std::size_t h = t.pixels ? std::size_t(t.height) : 0;
                std::size_t w = t.pixels ? std::size_t(t.width) : 0;
                std::size_t shape[3] = {h, w, 4};
                return nb::ndarray<nb::numpy, const std::uint8_t>(
                    p, t.format == TexFormat::Rgba8 ? 3 : 2, shape, self);
            },
            nb::sig("def pixels(self) -> NDArray[numpy.uint8]"));

    nb::enum_<DrawCmd::Type>(m, "DrawCmdType")
        .value("Rect", DrawCmd::Type::Rect)
        .value("Line", DrawCmd::Type::Line)
        .value("Glyph", DrawCmd::Type::Glyph)
        .value("Image", DrawCmd::Type::Image)
        .value("ClipPush", DrawCmd::Type::ClipPush)
        .value("ClipPop", DrawCmd::Type::ClipPop);

    nb::class_<DrawCmd>(m, "DrawCmd") // read-only: produced by slikui, consumed by sinks
        .def(nb::init<>())
        .def_ro("type", &DrawCmd::type)
        .def_ro("rect", &DrawCmd::rect)
        .def_ro("radius", &DrawCmd::radius)
        .def_ro("thickness", &DrawCmd::thickness)
        .def_ro("hollow", &DrawCmd::hollow)
        .def_ro("color", &DrawCmd::color)
        .def_ro("tex_id", &DrawCmd::tex_id)
        .def_ro("uv", &DrawCmd::uv);

    nb::class_<DrawList>(m, "DrawList")
        .def(nb::init<>(),
             "An empty list: record drawing into it once, then replay it each "
             "frame with env.list.append(recorded, offset).")
        // Mutators - what a Python paint() override emits.
        .def("rect", &DrawList::rect, nb::arg("rect"), nb::arg("color"),
             nb::arg("radius") = 0.f)
        .def("hollow_rect", &DrawList::hollow_rect, nb::arg("rect"),
             nb::arg("color"), nb::arg("width"), nb::arg("radius") = 0.f)
        .def("line", &DrawList::line, nb::arg("a"), nb::arg("b"),
             nb::arg("color"), nb::arg("thickness") = 1.f)
        .def("circle", &DrawList::circle, nb::arg("center"), nb::arg("radius"),
             nb::arg("color"))
        .def("image", &DrawList::image, nb::arg("dst"), nb::arg("tex_id"),
             nb::arg("uv"))
        .def("glyph", &DrawList::glyph, nb::arg("dst"), nb::arg("tex_id"),
             nb::arg("uv"), nb::arg("color"))
        .def("push_clip", &DrawList::push_clip, nb::arg("rect"))
        .def("pop_clip", &DrawList::pop_clip)
        .def("clear", &DrawList::clear)
        .def("reserve", &DrawList::reserve, nb::arg("n"))
        .def_prop_ro("clip_balanced", &DrawList::clip_balanced,
                     "Every push_clip has its pop_clip.")
        .def(
            "append",
            [](DrawList& l, const DrawList& other, Vec2 offset) {
                if (!other.clip_balanced())
                    throw nb::value_error("DrawList.append: unbalanced push_clip/pop_clip");
                l.append(other, offset);
            },
            nb::arg("other"), nb::arg("offset") = Vec2{},
            "Append every command of `other`, moved by `offset` - one call to "
            "replay a recorded list (e.g. cached static drawing).")
        .def(
            "extend",
            [](DrawList& l, nb::handle arr, Vec2 offset) {
                nb::module_ np = nb::module_::import_("numpy");
                nb::object dtype =
                    nb::module_::import_("slikui._py.drawcmd").attr("DRAWCMD_DTYPE");
                nb::object a = np.attr("asarray")(arr);
                if (!a.attr("dtype").equal(dtype))
                    throw nb::type_error("DrawList.extend: expected an array of "
                                         "slikui.DRAWCMD_DTYPE (DrawList.as_array())");
                if (nb::cast<int>(a.attr("ndim")) != 1)
                    throw nb::value_error("DrawList.extend: expected a 1-D array");
                nb::object raw = np.attr("ascontiguousarray")(a)
                                     .attr("view")(np.attr("uint8"))
                                     .attr("reshape")(-1, sizeof(DrawCmd));
                auto bytes = nb::cast<
                    nb::ndarray<const std::uint8_t, nb::ndim<2>, nb::c_contig, nb::device::cpu>>(raw);
                std::size_t n = bytes.shape(0);
                const std::uint8_t* p = bytes.data();
                // Validate before copying: a bad type or bool byte is UB in
                // C++, an unbalanced clip corrupts everything drawn after.
                int depth = 0;
                for (std::size_t i = 0; i < n; ++i) {
                    const std::uint8_t* c = p + i * sizeof(DrawCmd);
                    std::uint8_t type = c[offsetof(DrawCmd, type)];
                    if (type > std::uint8_t(DrawCmd::Type::ClipPop))
                        throw nb::value_error("DrawList.extend: invalid command type");
                    if (c[offsetof(DrawCmd, hollow)] > 1)
                        throw nb::value_error("DrawList.extend: invalid 'hollow' value");
                    if (type == std::uint8_t(DrawCmd::Type::ClipPush)) ++depth;
                    if (type == std::uint8_t(DrawCmd::Type::ClipPop) && --depth < 0) break;
                }
                if (depth != 0)
                    throw nb::value_error("DrawList.extend: unbalanced push_clip/pop_clip");
                std::vector<DrawCmd> cmds(n);
                if (n) std::memcpy(cmds.data(), p, n * sizeof(DrawCmd));
                l.append(cmds.data(), n, offset);
            },
            nb::arg("array"), nb::arg("offset") = Vec2{},
            nb::sig("def extend(self, array: NDArray[numpy.void], offset: Vec2 = ...) -> None"),
            "Append commands from a DRAWCMD_DTYPE array (as_array()'s format), "
            "moved by `offset`. Validated: command types, flags, clip balance.")
        // Zero-copy, read-only (N,) structured array over the command storage
        // (dtype slikui.DRAWCMD_DTYPE). The fast path for sinks: no per-
        // command Python objects. Inside RenderSink.render() it is valid for
        // that call only - copy it to keep it.
        .def(
            "as_array",
            [](nb::handle self) {
                const auto& l = nb::cast<const DrawList&>(self);
                static const std::uint8_t empty = 0;
                std::size_t n = l.size();
                const std::uint8_t* p =
                    n ? reinterpret_cast<const std::uint8_t*>(l.commands().data()) : &empty;
                std::size_t shape[2] = {n, sizeof(DrawCmd)};
                nb::object raw =
                    nb::cast(nb::ndarray<nb::numpy, const std::uint8_t, nb::ndim<2>>(p, 2, shape, self));
                nb::object dtype = nb::module_::import_("slikui._py.drawcmd").attr("DRAWCMD_DTYPE");
                return raw.attr("view")(dtype).attr("reshape")(n);
            },
            nb::sig("def as_array(self) -> NDArray[numpy.void]"))
        .def_prop_ro("commands", [](const DrawList& l) { return l.commands(); })
        .def_prop_ro("size", [](const DrawList& l) { return l.size(); })
        .def("__len__", [](const DrawList& l) { return l.size(); })
        .def("__getitem__",
             [](const DrawList& l, std::size_t i) { return l.commands().at(i); })
        .def("__iter__",
             [](const DrawList& l) { return nb::cast(l.commands()).attr("__iter__")(); });

    // ------------------------------------------------------------------ //
    // Text: styles, metrics, kept blocks
    // ------------------------------------------------------------------ //

    nb::enum_<text::FontStyle>(m, "FontStyle")
        .value("Regular", text::FontStyle::Regular)
        .value("Bold", text::FontStyle::Bold)
        .value("Italic", text::FontStyle::Italic)
        .value("BoldItalic", text::FontStyle::BoldItalic);

    nb::enum_<TextAlign>(m, "TextAlign")
        .value("Left", TextAlign::Left)
        .value("Center", TextAlign::Center)
        .value("Right", TextAlign::Right);

    nb::enum_<TextVAlign>(m, "TextVAlign")
        .value("Top", TextVAlign::Top)
        .value("Middle", TextVAlign::Middle)
        .value("Baseline", TextVAlign::Baseline)
        .value("Bottom", TextVAlign::Bottom);

    nb::enum_<TextOverflow>(m, "TextOverflow")
        .value("Visible", TextOverflow::Visible)
        .value("Clip", TextOverflow::Clip)
        .value("Ellipsis", TextOverflow::Ellipsis);

    nb::class_<TextMetrics>(m, "TextMetrics")
        .def_ro("ascent", &TextMetrics::ascent)
        .def_ro("descent", &TextMetrics::descent)
        .def_ro("line_height", &TextMetrics::line_height)
        .def("__repr__", [](const TextMetrics& t) {
            return "TextMetrics(ascent=" + fmt_float(t.ascent) + ", descent=" +
                   fmt_float(t.descent) + ", line_height=" + fmt_float(t.line_height) + ")";
        });

    // TextBlock - a kept layout (Context.text_layout). Positions are logical
    // px relative to the block's top-left; indices are str indices.
    nb::class_<TextBlock>(m, "TextBlock")
        .def_prop_ro("size", &TextBlock::size)
        .def_prop_ro("line_count", &TextBlock::line_count)
        .def_prop_ro("line_height", &TextBlock::line_height)
        .def_prop_ro("text", [](const TextBlock& b) { return b.text(); })
        .def_prop_ro("empty", &TextBlock::empty)
        .def_prop_ro("align", &TextBlock::align)
        .def_prop_ro("color", &TextBlock::color)
        .def("hit_test",
             [](const TextBlock& b, Vec2 pos) { return byte_to_char(b.text(), b.hit_test(pos)); },
             nb::arg("pos"), "Index of the caret position nearest `pos` (block-local).")
        .def("caret_rect",
             [](const TextBlock& b, size_t index) {
                 return b.caret_rect(char_to_byte(b.text(), index));
             },
             nb::arg("index"), "Caret rectangle before str index `index` (block-local).")
        .def("selection_rects",
             [](const TextBlock& b, size_t start, size_t end) {
                 return b.selection_rects(char_to_byte(b.text(), start),
                                          char_to_byte(b.text(), end));
             },
             nb::arg("start"), nb::arg("end"),
             "Highlight rectangles for str indices [start, end), one per line.");

    nb::class_<SystemFont>(m, "SystemFont")
        .def_ro("path", &SystemFont::path)
        .def_ro("face", &SystemFont::face)
        .def("__bool__", [](const SystemFont& f) { return bool(f); })
        .def("__repr__", [](const SystemFont& f) {
            return "SystemFont(path='" + f.path + "', face=" + std::to_string(f.face) + ")";
        });

    // PaintEnv - the environment a paint() override receives: the frame's
    // draw list, the active theme and text drawing. A view over context
    // state, valid only during the call.
    nb::class_<PaintEnv>(m, "PaintEnv")
        .def("text",
             [](PaintEnv& e, Vec2 pos, const std::string& s, SLIKUI_TEXT_PARAMS) {
                 return e.text(pos, s, SLIKUI_TEXT_OPTS);
             },
             nb::arg("pos"), nb::arg("text"), SLIKUI_TEXT_ARGS,
             "Draw `text` anchored at `pos` (top-left by default; align/valign\n"
             "move the anchor). Returns the Rect the text occupies.")
        .def("text_in",
             [](PaintEnv& e, Rect box, const std::string& s, SLIKUI_TEXT_PARAMS) {
                 return e.text_in(box, s, SLIKUI_TEXT_OPTS);
             },
             nb::arg("rect"), nb::arg("text"), SLIKUI_TEXT_ARGS,
             "Draw `text` inside `rect`, aligned per align/valign; wrap=True wraps\n"
             "to the rect width. Returns the Rect the text occupies.")
        .def("draw",
             [](PaintEnv& e, const TextBlock& b, Vec2 pos, std::optional<Color> color) {
                 e.draw(b, pos, color.value_or(Color::transparent()));
             },
             nb::arg("block"), nb::arg("pos"), nb::arg("color").none() = nb::none(),
             "Draw a kept TextBlock with its top-left at `pos`.")
        .def_prop_ro("list",
                     [](PaintEnv& e) -> DrawList& { return e.list; },
                     nb::rv_policy::reference_internal)
        .def_prop_ro("visible_rect", [](PaintEnv& e) { return e.visible_rect; },
                     "The part of the frame this widget's drawing can show through "
                     "(window narrowed by enclosing clips, e.g. a ScrollArea "
                     "viewport). Skip drawing outside it.")
        .def_prop_ro("theme",
                     [](PaintEnv& e) -> Theme& {
                         // PaintEnv carries the theme as const&, but it is
                         // context-owned mutable state; expose it as such.
                         return const_cast<Theme&>(e.theme);
                     },
                     nb::rv_policy::reference_internal);

    nb::class_<IRenderSink>(m, "IRenderSink"); // abstract base, never constructed directly

    nb::class_<PyRenderSink, IRenderSink>(m, "RenderSink")
        .def(nb::init<>())
        // Default no-op; override to free a texture whose widget died.
        .def("release", [](PyRenderSink&, std::uint32_t) {}, nb::arg("tex_id"));

    // ------------------------------------------------------------------ //
    // GpuBatcher - DrawList -> instanced-draw arrays for GPU sinks.
    // ------------------------------------------------------------------ //

    nb::enum_<GpuKind>(m, "GpuKind")
        .value("Rect", GpuKind::Rect)
        .value("Glyph", GpuKind::Glyph)
        .value("Image", GpuKind::Image)
        .value("Line", GpuKind::Line);

    nb::class_<GpuBatcher>(m, "GpuBatcher",
                           "Turns a DrawList into GPU-ready arrays: one 20-float instance per "
                           "drawable command and scissor/texture batches. See "
                           "docs/guide/backends.md.")
        .def(nb::init<>())
        .def(
            "build",
            [](nb::handle self, const DrawList& list, Vec2 frame, float scale) {
                auto& b = nb::cast<GpuBatcher&>(self);
                b.build(list, frame, scale);
                static float empty_f = 0;
                static std::int32_t empty_i = 0;
                const auto& in = b.instances();
                const auto& bt = b.batches();
                std::size_t ishape[2] = {in.size(), 20};
                std::size_t bshape[2] = {bt.size(), 7};
                auto inst = nb::ndarray<nb::numpy, const float, nb::ndim<2>>(
                    in.empty() ? &empty_f : &in[0].rect[0], 2, ishape, self);
                auto bat = nb::ndarray<nb::numpy, const std::int32_t, nb::ndim<2>>(
                    bt.empty() ? &empty_i : &bt[0].first, 2, bshape, self);
                return nb::make_tuple(inst, bat);
            },
            nb::arg("list"), nb::arg("frame"), nb::arg("scale") = 1.f,
            nb::sig("def build(self, list: DrawList, frame: Vec2, scale: float = 1.0) -> "
                    "tuple[Annotated[NDArray[numpy.float32], dict(shape=(None, 20))], "
                    "Annotated[NDArray[numpy.int32], dict(shape=(None, 7))]]"),
            "Rebuild for one frame. Returns read-only zero-copy views (instances (N, 20) "
            "float32, batches (M, 7) int32: first, count, tex_id, scissor x, y, w, h). "
            "They stay valid until the next build() on this batcher.")
        .def_prop_ro("framebuffer_width", &GpuBatcher::framebuffer_width)
        .def_prop_ro("framebuffer_height", &GpuBatcher::framebuffer_height)
        .def_prop_ro("scale", &GpuBatcher::scale);

    m.attr("GPU_VERTEX_SHADER") = kGpuVertexShader;
    m.attr("GPU_FRAGMENT_SHADER") = kGpuFragmentShader;

    m.def("_drawcmd_layout", [] {
        nb::dict d;
        d["type"] = offsetof(DrawCmd, type);
        d["rect"] = offsetof(DrawCmd, rect);
        d["radius"] = offsetof(DrawCmd, radius);
        d["thickness"] = offsetof(DrawCmd, thickness);
        d["hollow"] = offsetof(DrawCmd, hollow);
        d["color"] = offsetof(DrawCmd, color);
        d["tex_id"] = offsetof(DrawCmd, tex_id);
        d["uv"] = offsetof(DrawCmd, uv);
        d["itemsize"] = sizeof(DrawCmd);
        return d;
    });

    // ------------------------------------------------------------------ //
    // Software backend (CPU rasterizer)
    // ------------------------------------------------------------------ //

    nb::class_<software::Target>(m, "Target")
        .def(nb::init<int, int>(), nb::arg("width"), nb::arg("height"))
        // Borrowed framebuffer: a (H, W) uint32 numpy array IS the framebuffer.
        .def("__init__",
             [](software::Target* t, nb::ndarray<nb::numpy, std::uint32_t, nb::ndim<2>> arr) {
                 if (arr.stride(1) != 1 || arr.stride(0) != arr.shape(1))
                     throw nb::value_error("pixels must be a C-contiguous (H, W) uint32 array");
                 new (t) software::Target(const_cast<std::uint32_t*>(arr.data()),
                                          static_cast<int>(arr.shape(1)),
                                          static_cast<int>(arr.shape(0)));
             },
             nb::arg("pixels"), nb::keep_alive<0, 1>())
        .def_prop_ro("width", &software::Target::width)
        .def_prop_ro("height", &software::Target::height)
        // Owned mode only: re-allocates the framebuffer (zero-initialized,
        // so a transparent UI layer can render with clear=False).
        .def("resize", &software::Target::resize, nb::arg("width"), nb::arg("height"))
        .def("clear", &software::Target::clear, nb::arg("color"))
        // Zero-copy view of the framebuffer, (H, W) uint32; keeps the target alive.
        .def("pixels",
             [](nb::handle self) -> nb::ndarray<nb::numpy, std::uint32_t, nb::ndim<2>> {
                 auto* t = nb::cast<software::Target*>(self);
                 std::size_t shape[2] = {static_cast<std::size_t>(t->height()),
                                         static_cast<std::size_t>(t->width())};
                 return nb::ndarray<nb::numpy, std::uint32_t, nb::ndim<2>>(t->data(), 2, shape,
                                                                           self);
             },
             nb::rv_policy::reference_internal);

    nb::class_<software::Sink, IRenderSink>(m, "Sink")
        .def(nb::init<software::Target&>(), nb::arg("target"), nb::keep_alive<0, 1>())
        .def("set_target", &software::Sink::set_target, nb::arg("target"),
             nb::keep_alive<0, 1>())
        .def("set_scale", &software::Sink::set_scale, nb::arg("scale"))
        .def_prop_ro("scale", &software::Sink::scale)
        .def_prop_ro("texture_count", &software::Sink::texture_count);

    // ------------------------------------------------------------------ //
    // Context
    // ------------------------------------------------------------------ //

    // File chooser requests (core/file_dialog.hpp). FileDialogMode is bound
    // as FileBrowser.Mode (the same C++ type); slikui/__init__.py aliases it.
    nb::class_<FileFilter>(m, "FileFilter")
        .def(nb::init<>())
        .def("__init__",
             [](FileFilter* f, std::string name, std::vector<std::string> patterns) {
                 new (f) FileFilter{std::move(name), std::move(patterns)};
             },
             nb::arg("name"), nb::arg("patterns"))
        .def_rw("name", &FileFilter::name)
        .def_rw("patterns", &FileFilter::patterns,
                "Globs (`*`, `?`, case-insensitive), e.g. ['*.png', '*.jpg'].");
    nb::class_<FileDialogOptions>(m, "FileDialogOptions")
        .def(nb::init<>())
        .def_rw("mode", &FileDialogOptions::mode)
        .def_rw("title", &FileDialogOptions::title)
        .def_rw("start_dir", &FileDialogOptions::start_dir)
        .def_rw("default_name", &FileDialogOptions::default_name)
        .def_rw("filters", &FileDialogOptions::filters)
        .def_rw("multiple", &FileDialogOptions::multiple);
    m.def("filter_extensions", &filter_extensions, nb::arg("filter"),
          "The extensions a filter's globs name ('*.png' -> 'png'); ['*'] "
          "when a pattern has none (every file).");

    nb::class_<Context>(m, "Context")
        .def(nb::init<IRenderSink&>(), nb::arg("sink"), nb::keep_alive<0, 1>())
        .def("set_frame_size",
             [](Context& c, float w, float h) { c.set_frame_size({w, h}); },
             nb::arg("width"), nb::arg("height"))
        .def_prop_ro("frame_size", [](Context& c) { return c.frame_size(); })
        // tick / render / handle release the GIL: other Python threads (an
        // audio callback, a worker) run during the frame. Every path back
        // into Python re-acquires it - trampolined overrides (paint,
        // on_event, a Python RenderSink), callbacks (std::function wrappers
        // of Python callables) and the destroy/release hooks.
        .def("tick", [](Context& c, Time t) { c.tick(t); }, nb::arg("time"),
             nb::call_guard<nb::gil_scoped_release>())
        .def("tick",
             [](Context& c, double now, double dt) { c.tick(Time{now, dt}); },
             nb::arg("now") = 0.0, nb::arg("dt") = 0.0,
             nb::call_guard<nb::gil_scoped_release>())
        .def("render", &Context::render, nb::arg("clear") = true,
             nb::call_guard<nb::gil_scoped_release>())
        .def("load_font_file", &Context::load_font_file, nb::arg("path"))
        .def("load_default_font",
             [](Context& c) {
                 return c.load_font_memory(slikui::text::default_font_data(),
                                           slikui::text::default_font_size());
             },
             "Load the bundled DejaVu Sans subset (always available).")
        .def("add_font",
             [](Context& c, const std::string& family, const std::string& path,
                text::FontStyle style, int face) { return c.add_font(family, path, style, face); },
             nb::arg("family"), nb::arg("path"), nb::arg("style") = text::FontStyle::Regular,
             nb::arg("face") = 0,
             "Register a font face under a family name (\"body\", \"heading\",\n"
             "\"mono\" or your own). face picks a .ttc face; -1 matches `style`.")
        .def("add_font_memory",
             [](Context& c, const std::string& family, nb::bytes data, text::FontStyle style,
                int face) {
                 return c.add_font_memory(family,
                                          reinterpret_cast<const std::uint8_t*>(data.c_str()),
                                          data.size(), style, face);
             },
             nb::arg("family"), nb::arg("data"), nb::arg("style") = text::FontStyle::Regular,
             nb::arg("face") = 0)
        .def("has_font", [](const Context& c, const std::string& family) { return c.has_font(family); },
             nb::arg("family"))
        .def("text_size",
             [](Context& c, const std::string& s, SLIKUI_TEXT_PARAMS) {
                 return c.text_size(s, SLIKUI_TEXT_OPTS);
             },
             nb::arg("text"), SLIKUI_TEXT_ARGS,
             "Logical size of `text` drawn with these options (for measure()).")
        .def("text_metrics",
             [](Context& c, SLIKUI_TEXT_PARAMS) { return c.text_metrics(SLIKUI_TEXT_OPTS); },
             SLIKUI_TEXT_ARGS, "Ascent, descent and line height for a style.")
        .def("text_layout",
             [](Context& c, const std::string& s, float wrap_width, SLIKUI_TEXT_PARAMS) {
                 return c.text_layout(s, wrap_width, SLIKUI_TEXT_OPTS);
             },
             nb::arg("text"), nb::arg("wrap_width") = 0.f, SLIKUI_TEXT_ARGS,
             "A kept TextBlock: draw with env.draw(); hit_test / caret_rect /\n"
             "selection_rects for interactive widgets.")
        .def("set_root_column", [](Context& c) -> Column& { return c.set_root<Column>(); },
             nb::rv_policy::reference_internal)
        .def("set_root_row", [](Context& c) -> Row& { return c.set_root<Row>(); },
             nb::rv_policy::reference_internal)
        .def("set_root_widget",
             [](Context& c, Widget& w) -> Widget& {
                 adopt_py_widget(w, "set_root_widget");
                 c.set_root(std::unique_ptr<Widget>(&w));
                 return w;
             },
             nb::arg("widget"), nb::rv_policy::reference)
        .def_prop_rw("theme",
                     [](Context& c) -> Theme& { return c.theme(); },
                     [](Context& c, const Theme& t) { c.theme() = t; },
                     nb::rv_policy::reference_internal)
        .def("next_texture_id", &Context::next_texture_id)
        .def("release_texture", &Context::release_texture, nb::arg("tex_id"))
        // The sink lost its textures (GL context recreated): re-upload the
        // font atlas and every live widget texture on the next render().
        .def("invalidate_textures", &Context::invalidate_textures)
        .def("find", [](Context& c, const std::string& widget_id) -> Widget* {
                 return c.find(widget_id);
             },
             nb::arg("id"), nb::rv_policy::reference)
        .def("handle", nb::overload_cast<const Event&>(&Context::handle), nb::arg("event"),
             nb::call_guard<nb::gil_scoped_release>())
        .def("handle", nb::overload_cast<const FileDropEvent&>(&Context::handle),
             nb::arg("drop"), nb::call_guard<nb::gil_scoped_release>(),
             "Apply a host's FileDropEvent (drag over, drop, end).")
        .def("set_focus", [](Context& c, Widget* w) { c.set_focus(w); },
             nb::arg("widget").none(),
             "Move keyboard focus (None clears it); notifies both widgets.")
        .def_prop_ro("focused", [](Context& c) { return c.focused(); },
                     nb::rv_policy::reference)
        .def_prop_ro("hovered", [](Context& c) { return c.hovered(); },
                     nb::rv_policy::reference)
        .def("open_menu_bar", &Context::open_menu_bar,
             "Open the active layer's MenuBar from the keyboard, as F10 does: "
             "its menu opens with focus on the title, and focus returns when "
             "the menus close. False when there is no menu bar.")
        .def_prop_rw("focus_visible", &Context::focus_visible, &Context::set_focus_visible,
                     "True while focus rings show: after keyboard navigation "
                     "(Tab, arrows, Home/End, PageUp/PageDown) until the next "
                     "mouse press.")
        .def_prop_ro("root", [](Context& c) { return c.root(); },
                     nb::rv_policy::reference, "The root widget (None before set_root).")
        .def("capture_mouse", [](Context& c, Widget& w) { c.capture_mouse(&w); },
             nb::arg("widget"),
             "Route every mouse event to `widget` until release_mouse - call "
             "on MousePress so a drag survives the pointer leaving it.")
        .def("release_mouse", [](Context& c, Widget& w) { c.release_mouse(&w); },
             nb::arg("widget"))
        .def("add_shortcut",
             [](Context& c, Key key, unsigned mods, std::function<void()> action) -> Context& {
                 return c.add_shortcut(key, mods, std::move(action));
             },
             nb::arg("key"), nb::arg("mods"), nb::arg("action"), nb::rv_policy::reference,
             "Global accelerator: fires on key+mods (needs a modifier) before "
             "widget dispatch.")
        .def("clear_shortcuts", &Context::clear_shortcuts)
        .def("push_popup",
             [](Context& c, Widget& w, Vec2 pos) -> Widget& {
                 return hold_while_open(c, c.push_popup(w, pos));
             },
             nb::arg("widget"), nb::arg("pos"), nb::rv_policy::reference_internal,
             "Popup at a screen position. The context keeps the widget alive "
             "while it is open.")
        .def("push_popup",
             [](Context& c, Widget& w, Widget& anchor, PopupDir dir) -> Widget& {
                 return hold_while_open(c, c.push_popup(w, anchor, dir));
             },
             nb::arg("widget"), nb::arg("anchor"), nb::arg("dir"),
             nb::rv_policy::reference_internal,
             "Popup anchored beside a widget (flips + clamps). The context "
             "keeps the widget alive while it is open.")
        .def("open_context_menu",
             [](Context& c, Menu& m, Vec2 pos) -> Widget& {
                 return hold_while_open(c, c.open_context_menu(m, pos));
             },
             nb::arg("menu"), nb::arg("pos"), nb::rv_policy::reference_internal,
             "Open a Menu as a floating popup at pos (the right-click path "
             "does this for widgets with set_context_menu).")
        .def("set_clipboard_source",
             [](Context& c, std::function<std::string()> f) -> Context& {
                 return c.set_clipboard_source(std::move(f));
             },
             nb::arg("source"), nb::rv_policy::reference,
             "Host clipboard read callback; absent = clipboard ops are no-ops.")
        .def("set_clipboard_sink",
             [](Context& c, std::function<void(std::string)> f) -> Context& {
                 return c.set_clipboard_sink(std::move(f));
             },
             nb::arg("sink"), nb::rv_policy::reference)
        .def("post",
             [](Context& c, std::function<void()> fn) { c.post(std::move(fn)); },
             nb::arg("fn"),
             "Run fn on the UI thread at the start of the next tick. Safe to "
             "call from any thread.")
        .def("set_file_dialog_host",
             [](Context& c, std::function<bool(FileDialogOptions, FileDialogDone)> fn) -> Context& {
                 if (!fn) return c.set_file_dialog_host({});
                 return c.set_file_dialog_host(
                     [fn](const FileDialogOptions& o, FileDialogDone done) {
                         return fn(o, std::move(done)); // o copied: Python may keep it
                     });
             },
             nb::arg("host").none(), nb::rv_policy::reference,
             "A host file chooser for show_file_dialog: host(options, done) -> "
             "bool. Return False to decline (the FileBrowser opens), or True "
             "and call done(paths) once, from any thread ([] = cancelled). "
             "None removes it.")
        .def("use_native_file_dialogs",
             [](Context& c, std::uintptr_t parent) {
                 FileDialogHost host = native::file_dialog_host(reinterpret_cast<void*>(parent));
                 bool ok = bool(host);
                 c.set_file_dialog_host(std::move(host));
                 return ok;
             },
             nb::arg("parent") = 0,
             "Use the system file chooser for show_file_dialog (Windows "
             "IFileDialog, macOS NSOpenPanel, zenity/kdialog on Linux). "
             "parent: the native window handle to keep it over (HWND, "
             "NSWindow*), or 0. False when this platform has none. The GLFW "
             "and SDL attach_services call this.")
        .def("drop_files",
             [](Context& c, PosArg pos, std::vector<std::string> paths) {
                 nb::gil_scoped_release release; // handlers take the GIL themselves
                 return c.drop_files(as_pos(pos), std::move(paths));
             },
             nb::arg("pos"), nb::arg("paths"),
             "Files dropped at pos (logical px): the nearest widget under it "
             "whose on_drop_files patterns match takes them, else "
             "on_files_dropped. True when one of them took the drop.")
        .def("drag_files_over",
             [](Context& c, PosArg pos) { c.drag_files_over(as_pos(pos)); }, nb::arg("pos"),
             "Files are being dragged at pos (hosts that report it: SDL3); "
             "sets file_drag_target, which is highlighted.")
        .def("drag_files_end", &Context::drag_files_end,
             "The drag left the window or was cancelled.")
        .def_prop_ro("file_drag_active", &Context::file_drag_active)
        .def_prop_ro("file_drag_target", &Context::file_drag_target, nb::rv_policy::reference,
                     "The widget files dragged now would go to, or None.")
        .def("on_files_dropped",
             [](Context& c, std::function<void(std::vector<std::string>, Vec2)> fn) -> Context& {
                 return c.on_files_dropped(std::move(fn));
             },
             nb::arg("fn").none(), nb::rv_policy::reference,
             "fn(paths, pos) for files dropped where no widget takes them; "
             "None removes it.")
        .def_prop_rw("drop_highlight", &Context::drop_highlight,
                     [](Context& c, bool on) { c.set_drop_highlight(on); },
                     "Accent outline over file_drag_target (default True).")
        .def_prop_ro("host_dialog_open", &Context::host_dialog_open,
                     "True while a host file chooser is open; app input is "
                     "blocked meanwhile.")
        .def("close_popups", &Context::close_popups)
        .def("clear_tree", &Context::clear_tree)
        .def("wants_mouse",
             [](Context& c, float x, float y) { return c.wants_mouse({x, y}); },
             nb::arg("x"), nb::arg("y"),
             "Host routing: should a pointer event at (x, y) go to the UI? True "
             "during a UI press/drag, with a modal dialog open, or over any popup, "
             "dialog or widget that is not mouse_transparent (Column/Row/Spacer let "
             "the pointer through to your scene).")
        .def("wants_keyboard", &Context::wants_keyboard,
             "Host routing: should key events go to the UI? (a widget has focus, "
             "or a modal dialog is open)")
        .def_prop_ro("has_popups", &Context::has_popups)
        .def_prop_ro("toast_count", &Context::toast_count)
        .def("toast",
             [](Context& c, std::size_t i) -> Widget* {
                 return i < c.toast_count() ? c.toast(i) : nullptr;
             },
             nb::arg("index"), nb::rv_policy::reference)
        .def_prop_ro("popup_count", &Context::popup_count)
        .def_prop_ro("tooltip_text", [](Context& c) { return c.tooltip_text(); },
                     "Text of the tooltip showing now; '' when none is.")
        .def("popup",
             [](Context& c, std::size_t i) -> Widget* {
                 return i < c.popup_count() ? c.popup(i) : nullptr;
             },
             nb::arg("index"), nb::rv_policy::reference)
        .def("set_cursor_host",
             // A std::function parameter: nanobind's wrapper takes the GIL
             // to call, copy or drop the Python callable (GLFW pumps events,
             // and tick/render run, without it).
             [](Context& c, std::function<void(Cursor)> fn) -> Context& {
                 c.set_cursor_host(std::move(fn));
                 return c;
             },
             nb::arg("host"), nb::rv_policy::reference,
             "Host callback receiving a Cursor whenever the hovered widget "
             "requests a shape (GLFW attach sets the real cursor in C++).")
        .def("open_dialog",
             [](Context& c, Dialog& d) -> Dialog& {
                 return static_cast<Dialog&>(hold_while_open(c, c.open_dialog(d)));
             },
             nb::arg("dialog"), nb::rv_policy::reference_internal,
             "Put a Dialog on the floating shell layer; the context keeps it "
             "alive while it is open. Modal dialogs dim the app and trap "
             "outside presses. Default position is centered.")
        .def("close_dialog",
             [](Context& c, Dialog& d) { c.close_dialog(d); }, nb::arg("dialog"))
        .def_prop_ro("dialog_count", &Context::dialog_count)
        .def("dialog",
             [](Context& c, std::size_t i) -> Widget* {
                 return i < c.dialog_count() ? c.dialog(i) : nullptr;
             },
             nb::arg("index"), nb::rv_policy::reference)
        .def("push_toast",
             [](Context& c, std::string text, double seconds,
                std::optional<Icon> icon) -> Toast& {
                 auto t = std::make_unique<Toast>(std::move(text));
                 Toast* raw = t.get();
                 if (icon) raw->set_icon(*icon);
                 c.push_toast(std::move(t), seconds);
                 return *raw;
             },
             nb::arg("text"), nb::arg("seconds") = 3.0,
             nb::arg("icon") = nb::none(), nb::rv_policy::reference,
             "Transient corner notice, owned by the context; auto-dismisses "
             "after `seconds` (measured from the last tick's time).");

    // ------------------------------------------------------------------ //
    // Widgets
    // ------------------------------------------------------------------ //

    auto widget_cls = nb::class_<Widget, PyWidget>(m, "Widget")
        .def(nb::init<>()) // super().__init__() for Python subclasses
        // The virtual protocol is bound by name so the trampoline can resolve
        // overrides on Python subclasses (NB_OVERRIDE looks the name up in
        // the MRO; unbound names would raise "lookup failed" on dispatch).
        .def("measure",
             [](Widget& w, const Constraints& c) { return w.measure(c); },
             nb::arg("constraints"),
             "Override: intrinsic size under `constraints`; return "
             "constraints.clamp(Size(w, h)). Layout runs in Context.tick(), "
             "not render() - bounds are zero until the first tick.")
        .def("arrange",
             [](Widget& w, const Rect& area) { w.arrange(area); },
             nb::arg("area"),
             "Runs the C++ arrange (custom containers call this on their "
             "child after assigning their own bounds).")
        .def("paint",
             [](Widget& w, const PaintEnv& e) { w.paint(e); },
             nb::arg("env"),
             "Override: append draw commands to env.list (rect, hollow_rect, "
             "line, circle, image, push_clip/pop_clip) using env.theme colors, "
             "in absolute coordinates (self.bounds). Painted BEFORE children; "
             "see paint_over for drawing on top of them.")
        .def("paint_over",
             [](Widget& w, const PaintEnv& e) { w.paint_over(e); },
             nb::arg("env"),
             "Override: drawn AFTER (on top of) the children, outside this "
             "widget's clip_rect - decorations over wrapped widgets.")
        .def("clip_rect",
             [](Widget& w) {
                 auto* po = dynamic_cast<PyOwned*>(&w);
                 return po ? po->base_clip_rect() : std::optional<Rect>{};
             },
             "Override: Rect to clip the children to while painting, or None.")
        .def("attached",
             [](Widget& w, Context& c) {
                 if (auto* po = dynamic_cast<PyOwned*>(&w)) po->base_attached(c);
             },
             nb::arg("context"),
             "Override: called once when the widget joins a Context (when it "
             "is added to an attached parent, else on the next tick).")
        .def("theme_changed", [](Widget&) {},
             "Override: called on the tick after Context.theme changed (UI "
             "scale, preset, palette or metrics); drop theme-derived caches.")
        .def("on_event",
             [](Widget& w, const Event& e) { return w.on_event(e); },
             nb::arg("event"),
             "Override: return True to consume. Mouse events (MouseMove, "
             "MousePress, MouseRelease, Click, DoubleClick, Scroll) reach the "
             "widget under the pointer - or the mouse-capture widget - and "
             "bubble to ancestors until consumed; every button is delivered "
             "(check event.button). Key events go to the focused widget "
             "(falling back to the hovered one) and bubble; KeyRelease only "
             "follows a KeyPress the widget tree received. TextInput needs "
             "focus (focusable() -> True). MouseEnter/MouseLeave and "
             "FocusGained/FocusLost go to the affected widget only. Use "
             "context.capture_mouse(self) on press so a drag keeps receiving "
             "moves and the release outside your bounds.")
        .def("tick", [](Widget& w, Time t) { w.tick(t); }, nb::arg("time"),
             "Override: per-frame update; time.now / time.dt in seconds. "
             "Use this clock, not wall time, for animation.")
        .def("stretch_cross", [](Widget& w) { return w.stretch_cross(); })
        .def("expands_main", [](Widget& w) { return w.expands_main(); })
        .def("set_expand",
             [](Widget& w, bool on) -> Widget& { return w.set_expand(on); },
             nb::arg("value") = true, nb::rv_policy::reference,
             "Share leftover main-axis space in a Column/Row (like Spacer) - "
             "e.g. a ScrollArea filling the rest of a Column. Builder kwarg: "
             "expand=True.")
        .def_prop_ro("expand", [](const Widget& w) { return w.expand(); })
        .def("mouse_transparent", [](Widget& w) { return w.mouse_transparent(); },
             "True for pure layout that paints nothing: Context.wants_mouse lets "
             "the pointer through it to the host's scene. Override to return True "
             "in a custom widget that only arranges children.")
        .def("focusable", [](Widget& w) { return w.focusable(); })
        .def("draws_own_focus", [](Widget& w) { return w.draws_own_focus(); },
             "Override to return True when paint() already shows keyboard "
             "focus: no focus ring is drawn over the widget then. The ring "
             "shows while context.focus_visible (after Tab / arrow keys).")
        .def("tooltip_at", [](Widget& w, Vec2 pos) { return w.tooltip_at(pos); },
             nb::arg("pos"),
             "Override: tooltip text for the pointer at `pos` ('' = none); "
             "default the set_tooltip text. Asked each tick while hovered - "
             "new text swaps a showing tooltip, '' closes it.")
        .def("widget_type",
             [](Widget& w) { return std::string(w.widget_type()); })
        .def_rw("id", &Widget::id)
        .def_rw("visible", &Widget::visible)
        .def_rw("enabled", &Widget::enabled)
        .def_prop_ro("focused", [](Widget& w) { return w.focused; },
                     "True while this widget holds keyboard focus.")
        .def_prop_ro("context", [](Widget& w) { return w.context(); },
                     nb::rv_policy::reference,
                     "The Context this widget is attached to (None until the "
                     "first tick after it joined a tree).")
        .def("request_focus",
             [](Widget& w) {
                 if (!w.context())
                     throw nb::value_error(
                         "request_focus(): widget is not attached to a Context "
                         "yet (call after the first tick)");
                 w.context()->set_focus(&w);
             },
             "Give this widget keyboard focus (it receives FocusGained).")
        .def("on_drop_files",
             [](Widget& w, std::function<void(std::vector<std::string>)> fn,
                std::vector<std::string> patterns) -> Widget& {
                 return w.on_drop_files(std::move(fn), std::move(patterns));
             },
             nb::arg("fn").none(), nb::arg("patterns") = std::vector<std::string>{},
             nb::rv_policy::reference,
             "fn(paths) for files dropped on this widget or inside it. "
             "patterns: globs on the file name (['*.png']; empty: every "
             "path) - fn gets the matching paths, and a drop with none moves "
             "on outward. None stops taking drops.")
        .def_prop_ro("accepts_file_drops", &Widget::accepts_file_drops)
        .def_prop_ro("drop_patterns", &Widget::drop_patterns)
        .def("paints_drop_highlight", [](Widget& w) { return w.paints_drop_highlight(); },
             "Override to return True when the widget draws its own drag-over "
             "state (check ctx.file_drag_target); the Context outline is "
             "then skipped.")
        .def("set_cursor",
             [](Widget& w, Cursor c) -> Widget& { return w.set_cursor(c); },
             nb::arg("cursor"), nb::rv_policy::reference,
             "Cursor shape requested while hovered (needs a cursor host).")
        .def_prop_ro("type", [](Widget& w) { return std::string(w.widget_type()); })
        .def_prop_ro("tooltip", [](Widget& w) { return w.tooltip(); })
        .def_prop_rw("bounds",
                     [](Widget& w) { return w.bounds; },
                     [](Widget& w, Rect area) { w.bounds = area; },
                     "Readable always; writable for custom widgets that "
                     "implement arrange() (the C++ side assigns bounds via "
                     "Widget::arrange, which Python overrides).")
        .def_prop_ro("children",
                     [](Widget& w) {
                         nb::list out;
                         for (const auto& c : w.children) out.append(c.get());
                         return out;
                     },
                     nb::rv_policy::reference) // non-owning: the tree owns them
        .def("find",
             [](Widget& w, const std::string& widget_id) -> Widget* { return w.find(widget_id); },
             nb::arg("id"), nb::rv_policy::reference)
        .def("remove", [](Widget& w, Widget& child) { return w.remove(child); },
             nb::arg("child"),
             "Detach and destroy a direct child and its subtree (ScrollArea: a "
             "child of its content). False if `child` is not a direct child. "
             "Safe from event handlers and callbacks. Afterwards, handles to "
             "removed built-in widgets are invalid - drop them; a removed custom "
             "widget object survives (empty) and may be added again.")
        .def("clear_children", [](Widget& w) { w.clear_children(); },
             "remove() every child.")
        .def("set_context_menu",
             // Not pinned (unlike open popups): a context menu's callbacks
             // usually reference the widget, and a C++-held reference would
             // close a cycle the GC can't see. Keep the Menu alive yourself.
             [](Widget& w, Menu* m) -> Widget& { return w.set_context_menu(m); },
             nb::arg("menu").none(), nb::rv_policy::reference,
             "Right-click target for this widget and its subtree (None "
             "clears it). Borrowed: keep the Menu alive on the Python side.")
        .def("set_tooltip",
             [](Widget& w, std::string t) -> Widget& { return w.set_tooltip(std::move(t)); },
             nb::arg("text"), nb::rv_policy::reference)
        .def("add_widget",
             [](Widget& host, Widget& child) -> Widget& {
                 adopt_py_widget(child, "add_widget");
                 host.add(std::unique_ptr<Widget>(&child));
                 return child;
             },
             nb::arg("widget"), nb::rv_policy::reference);
    bind_add(widget_cls);
    g_widget_type = (PyTypeObject*) widget_cls.ptr();
    Widget::destroy_hook = &forget_widget_wrappers;

    nb::class_<Container, Widget>(m, "Container")
        .def("set_padding",
             [](Container& c, float all) -> Container& { return c.set_padding(all); },
             nb::arg("all"), nb::rv_policy::reference)
        .def("set_padding",
             [](Container& c, float left, float top, float right, float bottom) -> Container& {
                 return c.set_padding(Padding{left, top, right, bottom});
             },
             nb::arg("left"), nb::arg("top"), nb::arg("right"), nb::arg("bottom"),
             nb::rv_policy::reference,
             "Per-side padding - e.g. right=0 so a ScrollArea's scrollbar sits "
             "at a pane's edge.")
        .def("set_gap",
             [](Container& c, float g) -> Container& { return c.set_gap(g); },
             nb::arg("value"), nb::rv_policy::reference)
        .def("set_cross",
             [](Container& c, CrossMode mode) -> Container& { return c.set_cross(mode); },
             nb::arg("value"), nb::rv_policy::reference);

    // Column, Row and Panel carry the widget trampoline, so Python may
    // subclass them and override the protocol (on_event, paint, measure,
    // ...) like slikui.Widget; super() reaches the built-in behaviour.
    auto column_cls = nb::class_<Column, Container, PyWidgetT<Column>>(m, "Column");
    column_cls.def(nb::init<>()); // for Python subclasses (add with add_widget)
    auto row_cls = nb::class_<Row, Container, PyWidgetT<Row>>(m, "Row");
    row_cls.def(nb::init<>());
    auto spacer_cls = nb::class_<Spacer, Widget>(m, "Spacer");
    (void)spacer_cls;

    auto panel_cls = nb::class_<Panel, Container, PyWidgetT<Panel>>(m, "Panel");
    panel_cls.def(nb::init<>()); // standalone popups (Menus, anchored panels)
    def_setter(panel_cls, "set_background", &Panel::set_background);
    def_setter(panel_cls, "set_border", &Panel::set_border);
    def_setter(panel_cls, "set_radius", &Panel::set_radius);
    panel_cls.def_rw("draw_border", &Panel::draw_border_);

    auto divider_cls = nb::class_<Divider, Widget>(m, "Divider");
    (void)divider_cls;

    nb::class_<Swatch, Widget>(m, "Swatch")
        .def("__init__",
             [](Swatch* s, Color color, nb::callable is_selected, nb::callable on_pick) {
                 new (s) Swatch(color, std::move(is_selected), std::move(on_pick));
             },
             nb::arg("color"), nb::arg("is_selected"), nb::arg("on_pick"));

    nb::enum_<Button::Variant>(m, "ButtonVariant")
        .value("Default", Button::Variant::Default)
        .value("Primary", Button::Variant::Primary)
        .value("Danger", Button::Variant::Danger)
        .value("Ghost", Button::Variant::Ghost);

    auto label = nb::class_<Label, Widget>(m, "Label");
    def_setter(label, "set_text", &Label::set_text);
    def_setter(label, "set_font_size", &Label::set_font_size);
    def_setter(label, "set_color", &Label::set_color);
    def_setter(label, "set_wrap_width", &Label::set_wrap_width);
    def_setter(label, "set_font", &Label::set_font);
    for (auto [name, fn] : {std::pair{"set_bold", &Label::set_bold},
                            std::pair{"set_italic", &Label::set_italic},
                            std::pair{"set_underline", &Label::set_underline},
                            std::pair{"set_strike", &Label::set_strike}})
        label.def(name, [fn](Label& l, bool on) -> Label& { return (l.*fn)(on); },
                  nb::arg("value") = true, nb::rv_policy::reference);
    label.def_prop_ro("text", [](Label& l) { return l.text(); });
    label.def_prop_ro("bold", &Label::bold);
    label.def_prop_ro("italic", &Label::italic);
    label.def_prop_ro("underline", &Label::underline);
    label.def_prop_ro("strike", &Label::strike);
    label.def_prop_ro("font", [](Label& l) { return l.font(); });
    label.def("set_align",
              [](Label& l, AlignArg a) -> Label& {
                  return l.set_align(parse_enum_arg(a, "align", kAlignNames));
              },
              nb::arg("value"), nb::rv_policy::reference,
              "Each line's place within the label's width: TextAlign or "
              "'left' / 'center' / 'right'.")
        .def("set_valign",
             [](Label& l, VAlignArg v) -> Label& {
                 return l.set_valign(parse_enum_arg(v, "valign", kVAlignNames));
             },
             nb::arg("value"), nb::rv_policy::reference,
             "The text's place within the label's height: TextVAlign or "
             "'top' / 'middle' / 'bottom' ('baseline' acts like 'top').")
        .def_prop_ro("align", &Label::align)
        .def_prop_ro("valign", &Label::valign);

    auto button = nb::class_<Button, Widget>(m, "Button");
    def_setter(button, "set_text", &Button::set_text);
    def_setter(button, "set_variant", &Button::set_variant);
    button.def_prop_ro("text", [](Button& b) { return b.text(); });
    button.def("set_padding",
               [](Button& b, float h, float v) -> Button& { return b.set_padding(h, v); },
               nb::arg("h"), nb::arg("v"), nb::rv_policy::reference)
           .def("on_click",
                [](Button& b, std::function<void()> f) -> Button& {
                    return b.on_click(std::move(f)); // holds the callable alive
                },
                nb::arg("callback"), nb::rv_policy::reference);

    auto checkbox = nb::class_<Checkbox, Widget>(m, "Checkbox");
    def_setter(checkbox, "on_change", &Checkbox::on_change);
    checkbox.def("set_checked",
                 [](Checkbox& c, bool v, bool fire) -> Checkbox& {
                     return c.set_checked(v, fire);
                 },
                 nb::arg("value"), nb::arg("fire_callback") = false,
                 nb::rv_policy::reference)
             .def_prop_ro("checked", &Checkbox::checked);

    auto radio = nb::class_<Radio, Widget>(m, "Radio");
    def_setter(radio, "on_change", &Radio::on_change);
    radio.def("set_checked",
             [](Radio& r, bool v, bool fire) -> Radio& {
                 return r.set_checked(v, fire);
             },
             nb::arg("value"), nb::arg("fire_callback") = false,
             nb::rv_policy::reference)
         .def_prop_ro("checked", &Radio::checked);

    auto swtch = nb::class_<Switch, Widget>(m, "Switch");
    def_setter(swtch, "on_change", &Switch::on_change);
    swtch.def("set_checked",
              [](Switch& s, bool v, bool fire) -> Switch& {
                  return s.set_checked(v, fire);
              },
              nb::arg("value"), nb::arg("fire_callback") = false,
              nb::rv_policy::reference)
           .def_prop_ro("checked", &Switch::checked);

    auto slider = nb::class_<Slider, Widget>(m, "Slider");
    def_setter(slider, "on_change", &Slider::on_change);
    def_setter(slider, "set_label", &Slider::set_label);
    def_setter(slider, "set_format", &Slider::set_format);
    def_setter(slider, "set_log_scale", &Slider::set_log_scale);
    def_setter(slider, "set_step", &Slider::set_step);
    slider.def("set_range",
               [](Slider& s, float min, float max) -> Slider& {
                   return s.set_range(min, max);
               },
               nb::arg("min"), nb::arg("max"), nb::rv_policy::reference)
           .def("set_value",
                [](Slider& s, float v, bool fire) -> Slider& {
                    return s.set_value(v, fire);
                },
                nb::arg("value"), nb::arg("fire_callback") = false,
                nb::rv_policy::reference)
           .def_prop_ro("value", &Slider::value);

    auto progress = nb::class_<ProgressBar, Widget>(m, "ProgressBar");
    def_setter(progress, "set_value", &ProgressBar::set_value);

    auto dragvalue = nb::class_<DragValue, Widget>(m, "DragValue");
    def_setter(dragvalue, "on_change", &DragValue::on_change);
    def_setter(dragvalue, "set_speed", &DragValue::set_speed);
    def_setter(dragvalue, "set_step", &DragValue::set_step);
    def_setter(dragvalue, "set_int_mode", &DragValue::set_int_mode);
    def_setter(dragvalue, "set_prefix", &DragValue::set_prefix);
    def_setter(dragvalue, "set_suffix", &DragValue::set_suffix);
    def_setter(dragvalue, "set_format", &DragValue::set_format);
    dragvalue.def("set_value",
                  [](DragValue& d, float v, bool fire) -> DragValue& {
                      return d.set_value(v, fire);
                  },
                  nb::arg("value"), nb::arg("fire_callback") = false,
                  nb::rv_policy::reference)
             .def("set_range",
                  [](DragValue& d, float min, float max) -> DragValue& {
                      return d.set_range(min, max);
                  },
                  nb::arg("min"), nb::arg("max"), nb::rv_policy::reference)
             .def_prop_ro("value", &DragValue::value);

    // VecNEdit borrows a float32 array: edits write into it, the fields
    // mirror it every tick. Keep the numpy array alive as long as the widget.
    auto vec2 = nb::class_<Vec2Edit, Widget>(m, "Vec2Edit");
    vec2.def("__init__",
             [](Vec2Edit* w, nb::ndarray<nb::numpy, float, nb::ndim<1>> values,
                std::string labels) {
                 if (values.shape(0) != 2)
                     throw nb::value_error("Vec2Edit needs a float32 array of length 2");
                 new (w) Vec2Edit(values.data(), std::move(labels));
             },
             nb::arg("values"), nb::arg("labels") = "XY");
    bind_vec_edit(vec2);

    auto vec3 = nb::class_<Vec3Edit, Widget>(m, "Vec3Edit");
    vec3.def("__init__",
             [](Vec3Edit* w, nb::ndarray<nb::numpy, float, nb::ndim<1>> values,
                std::string labels) {
                 if (values.shape(0) != 3)
                     throw nb::value_error("Vec3Edit needs a float32 array of length 3");
                 new (w) Vec3Edit(values.data(), std::move(labels));
             },
             nb::arg("values"), nb::arg("labels") = "XYZ");
    bind_vec_edit(vec3);

    auto vec4 = nb::class_<Vec4Edit, Widget>(m, "Vec4Edit");
    vec4.def("__init__",
             [](Vec4Edit* w, nb::ndarray<nb::numpy, float, nb::ndim<1>> values,
                std::string labels) {
                 if (values.shape(0) != 4)
                     throw nb::value_error("Vec4Edit needs a float32 array of length 4");
                 new (w) Vec4Edit(values.data(), std::move(labels));
             },
             nb::arg("values"), nb::arg("labels") = "XYZW");
    bind_vec_edit(vec4);

    auto coloredit = nb::class_<ColorEdit, Widget>(m, "ColorEdit");
    def_setter(coloredit, "on_change", &ColorEdit::on_change);
    coloredit.def("set_color",
                  [](ColorEdit& c, Color color, bool fire) -> ColorEdit& {
                      return c.set_color(color, fire);
                  },
                  nb::arg("color"), nb::arg("fire_callback") = false,
                  nb::rv_policy::reference)
               .def_prop_ro("color", &ColorEdit::color);

    auto segmented = nb::class_<Segmented, Widget>(m, "Segmented");
    def_setter(segmented, "set_items", &Segmented::set_items);
    def_setter(segmented, "on_select", &Segmented::on_select);
    segmented.def("set_fill",
                  [](Segmented& s, bool on) -> Segmented& { return s.set_fill(on); },
                  nb::arg("value") = true, nb::rv_policy::reference,
                  "Span the parent instead of hugging the labels; segments share "
                  "the width as evenly as their labels allow.")
        .def_prop_ro("fill", &Segmented::fill)
        .def("segment_rect", &Segmented::segment_rect, nb::arg("index"),
             "Absolute rect of segment `index` (current layout); empty if out of range.");
    segmented.def("set_selected",
                  [](Segmented& s, long index, bool fire) -> Segmented& {
                      return s.set_selected(index, fire);
                  },
                  nb::arg("index"), nb::arg("fire_callback") = false,
                  nb::rv_policy::reference)
               .def_prop_ro("selected", &Segmented::selected);

    // --- menus & toolbars (Phase B) -----------------------------------
    auto menu = nb::class_<Menu, Panel>(m, "Menu");
    menu.def(nb::init<std::string, std::string>(), nb::arg("title") = "",
             nb::arg("id") = "")
        .def("add_item",
             [](Menu& m, std::string label, std::function<void()> action,
                std::string hint, bool enabled) -> Menu& {
                 return m.add_item(std::move(label), std::move(action),
                                   std::move(hint), enabled);
             },
             nb::arg("label"), nb::arg("action"), nb::arg("hint") = "",
             nb::arg("enabled") = true, nb::rv_policy::reference)
        .def("add_checkable",
             [](Menu& m, std::string label, std::function<bool()> is_checked,
                std::function<void()> toggle, std::string hint, bool enabled) -> Menu& {
                 return m.add_checkable(std::move(label), std::move(is_checked),
                                        std::move(toggle), std::move(hint), enabled);
             },
             nb::arg("label"), nb::arg("is_checked"), nb::arg("toggle"),
             nb::arg("hint") = "", nb::arg("enabled") = true,
             nb::rv_policy::reference)
        .def("add_submenu",
             [](Menu& m, std::string label, Menu& sub, std::string hint,
                bool enabled) -> Menu& {
                 return m.add_submenu(std::move(label), sub, std::move(hint),
                                      enabled);
             },
             nb::arg("label"), nb::arg("submenu"), nb::arg("hint") = "",
             nb::arg("enabled") = true, nb::rv_policy::reference,
             "Borrowed submenu: keep the Menu object alive on the Python side.")
        .def("add_separator", [](Menu& m) -> Menu& { return m.add_separator(); },
             nb::rv_policy::reference)
        .def("set_min_width", [](Menu& m, float w) -> Menu& { return m.set_min_width(w); },
             nb::arg("w"), nb::rv_policy::reference)
        .def("on_open", [](Menu& m, std::function<void()> f) -> Menu& { return m.on_open(std::move(f)); },
             nb::arg("f"), nb::rv_policy::reference)
        .def("on_close", [](Menu& m, std::function<void()> f) -> Menu& { return m.on_close(std::move(f)); },
             nb::arg("f"), nb::rv_policy::reference,
             "Fired when the menu leaves the screen for any reason, after the "
             "closing event (reopening from here is safe).")
        .def("open_for",
             [](Menu& m, Widget& anchor, PopupDir dir) {
                 m.open_for(anchor, dir);
             },
             nb::arg("anchor"), nb::arg("dir") = PopupDir::Below,
             "Push this menu onto the popup stack beside anchor.");

    auto menubar = nb::class_<MenuBar, Row>(m, "MenuBar");
    menubar.def(nb::init<std::string>(), nb::arg("id") = "")
        .def("add_menu",
             [](MenuBar& b, std::string title) -> Menu& {
                 return b.add_menu(std::move(title));
             },
             nb::arg("title"), nb::rv_policy::reference)
        .def("set_background",
             [](MenuBar& b, Color c) -> MenuBar& { return b.set_background(c); },
             nb::arg("color"), nb::rv_policy::reference,
             "Fill behind the bar (default transparent: the window background).");

    auto iconbutton = nb::class_<IconButton, Widget>(m, "IconButton");
    def_setter(iconbutton, "on_click", &IconButton::on_click);
    def_setter(iconbutton, "set_focusable", &IconButton::set_focusable);
    iconbutton.def(nb::init<Icon, std::string>(), nb::arg("icon"), nb::arg("id") = "")
        .def("set_icon",
             [](IconButton& b, Icon i) -> IconButton& { return b.set_icon(i); },
             nb::arg("icon"), nb::rv_policy::reference)
        .def("set_variant",
             [](IconButton& b, Button::Variant v) -> IconButton& {
                 return b.set_variant(v);
             },
             nb::arg("variant"), nb::rv_policy::reference)
        .def("set_icon_px",
             [](IconButton& b, float px) -> IconButton& { return b.set_icon_px(px); },
             nb::arg("px"), nb::rv_policy::reference)
        .def("set_icon_painter",
             // A DrawList* parameter: nanobind would hand Python a COPY of a
             // DrawList& argument, and the drawing would never reach the frame.
             [](IconButton& b, std::function<void(DrawList*, Rect, Color)> py) -> IconButton& {
                 return b.set_icon_painter(
                     [py = std::move(py)](DrawList& l, Rect a, Color c) { py(&l, a, c); });
             },
             nb::arg("painter"), nb::rv_policy::reference,
             "Custom icon: painter(list, area, color) draws into `list` inside "
             "the square `area` in `color` (the tint a built-in icon would get). "
             "`list` is valid only during the call. set_icon() switches back.")
        .def_prop_ro("has_icon_painter", &IconButton::has_icon_painter)
        .def_prop_ro("icon", &IconButton::icon)
        .def_prop_ro("variant", &IconButton::variant);

    // --- data display (Phase C) ----------------------------------------
    auto plot = nb::class_<Plot, Widget>(m, "Plot");
    def_setter(plot, "set_bars", &Plot::set_bars);
    def_setter(plot, "set_fill", &Plot::set_fill);
    def_setter(plot, "set_markers", &Plot::set_markers);
    plot.def(nb::init<std::string>(), nb::arg("id") = "")
        .def("set_series",
             [](Plot& p, nb::ndarray<nb::numpy, float, nb::ndim<1>> ys, Color color) -> Plot& {
                 std::vector<Vec2> pts;
                 pts.reserve(ys.shape(0));
                 for (size_t i = 0; i < ys.shape(0); ++i)
                     pts.push_back({float(i), ys.data()[i]});
                 return p.clear_series().add_series(std::move(pts), color);
             },
             nb::arg("ys"), nb::arg("color"), nb::rv_policy::reference,
             "Single y-series with x = 0..n-1 (numpy float32, copied).")
        .def("add_series",
             [](Plot& p, nb::ndarray<nb::numpy, float, nb::ndim<1>> xs,
                nb::ndarray<nb::numpy, float, nb::ndim<1>> ys, Color color) -> Plot& {
                 if (xs.shape(0) != ys.shape(0))
                     throw nb::value_error("xs and ys must have the same length");
                 std::vector<Vec2> pts;
                 pts.reserve(ys.shape(0));
                 for (size_t i = 0; i < ys.shape(0); ++i)
                     pts.push_back({xs.data()[i], ys.data()[i]});
                 return p.add_series(std::move(pts), color);
             },
             nb::arg("xs"), nb::arg("ys"), nb::arg("color"), nb::rv_policy::reference)
        .def("clear_series", [](Plot& p) -> Plot& { return p.clear_series(); },
             nb::rv_policy::reference)
        .def("set_x_range",
             [](Plot& p, float a, float b) -> Plot& { return p.set_x_range(a, b); },
             nb::arg("min"), nb::arg("max"), nb::rv_policy::reference)
        .def("set_y_range",
             [](Plot& p, float a, float b) -> Plot& { return p.set_y_range(a, b); },
             nb::arg("min"), nb::arg("max"), nb::rv_policy::reference);

    auto vec2pad = nb::class_<Vec2Pad, Widget>(m, "Vec2Pad");
    def_setter(vec2pad, "on_change", &Vec2Pad::on_change);
    vec2pad.def(nb::init<std::string>(), nb::arg("id") = "")
        .def("set_value",
             [](Vec2Pad& p, Vec2 v, bool fire) -> Vec2Pad& {
                 return p.set_value(v, fire);
             },
             nb::arg("value"), nb::arg("fire_callback") = false,
             nb::rv_policy::reference)
        .def("set_range",
             [](Vec2Pad& p, Vec2 min, Vec2 max) -> Vec2Pad& {
                 return p.set_range(min, max);
             },
             nb::arg("min"), nb::arg("max"), nb::rv_policy::reference,
             "Corner vectors: min corner, then max corner.")
        .def_prop_ro("value", &Vec2Pad::value);

    auto treeview = nb::class_<TreeView, Widget>(m, "TreeView");
    nb::class_<TreeView::Row>(treeview, "Row")
        .def(nb::init<std::string, int, bool, bool, std::string>(), nb::arg("label"),
             nb::arg("depth") = 0, nb::arg("expandable") = false,
             nb::arg("expanded") = true, nb::arg("tooltip") = "")
        .def_rw("label", &TreeView::Row::label)
        .def_rw("depth", &TreeView::Row::depth)
        .def_rw("expandable", &TreeView::Row::expandable)
        .def_rw("expanded", &TreeView::Row::expanded,
                "Initial open state of an expandable row (set_rows reads it).")
        .def_rw("tooltip", &TreeView::Row::tooltip,
                "Hover text; '' = the full label when the row shows it elided.");
    def_setter(treeview, "on_select", &TreeView::on_select);
    def_setter(treeview, "on_toggle", &TreeView::on_toggle);
    def_setter(treeview, "on_activate", &TreeView::on_activate);
    treeview.def("set_natural_width",
                 [](TreeView& t, float w) -> TreeView& { return t.set_natural_width(w); },
                 nb::arg("width"), nb::rv_policy::reference,
                 "Fixed natural width (logical px): no label is measured. 0 = widest "
                 "visible row.")
        .def_prop_ro("natural_width", &TreeView::natural_width);
    treeview.def("row_rect", &TreeView::row_rect, nb::arg("index"),
                 "Absolute rect of row `index` (current layout); empty when hidden "
                 "under a collapsed parent or out of range.");
    treeview.def(nb::init<std::string>(), nb::arg("id") = "")
        .def("set_rows",
             [](TreeView& t, std::vector<TreeView::Row> rows) -> TreeView& {
                 return t.set_rows(std::move(rows));
             },
             nb::arg("rows"), nb::rv_policy::reference)
        .def("set_expanded",
             [](TreeView& t, size_t index, bool open, bool fire) -> TreeView& {
                 return t.set_expanded(index, open, fire);
             },
             nb::arg("index"), nb::arg("open"), nb::arg("fire_callback") = false,
             nb::rv_policy::reference)
        .def("expanded", &TreeView::expanded, nb::arg("index"))
        .def("set_selected",
             [](TreeView& t, long index, bool fire) -> TreeView& {
                 return t.set_selected(index, fire);
             },
             nb::arg("index"), nb::arg("fire_callback") = false, nb::rv_policy::reference)
        .def_prop_ro("selected", &TreeView::selected)
        .def_prop_ro("visible_count", &TreeView::visible_count);

    auto table = nb::class_<Table, Widget>(m, "Table");
    nb::class_<Table::ColumnSpec>(table, "ColumnSpec")
        .def(nb::init<std::string, float, bool>(), nb::arg("title"),
             nb::arg("width") = 0.f, nb::arg("right_align") = false)
        .def_rw("title", &Table::ColumnSpec::title)
        .def_rw("width", &Table::ColumnSpec::width)
        .def_rw("right_align", &Table::ColumnSpec::right_align);
    def_setter(table, "on_select", &Table::on_select);
    def_setter(table, "on_activate", &Table::on_activate);
    table.def("row_rect", &Table::row_rect, nb::arg("index"),
              "Absolute rect of row `index` (current layout); empty if out of range.");
    table.def(nb::init<std::string>(), nb::arg("id") = "")
        .def("set_columns",
             [](Table& t, std::vector<Table::ColumnSpec> cols) -> Table& {
                 return t.set_columns(std::move(cols));
             },
             nb::arg("columns"), nb::rv_policy::reference)
        .def("set_rows",
             [](Table& t, std::vector<std::vector<std::string>> rows) -> Table& {
                 return t.set_rows(std::move(rows));
             },
             nb::arg("rows"), nb::rv_policy::reference)
        .def("set_selected",
             [](Table& t, long index, bool fire) -> Table& { return t.set_selected(index, fire); },
             nb::arg("index"), nb::arg("fire_callback") = false, nb::rv_policy::reference)
        .def_prop_ro("selected", &Table::selected);

    auto propertygrid = nb::class_<PropertyGrid, Column>(m, "PropertyGrid");
    bind_add(propertygrid);
    propertygrid.def(nb::init<std::string>(), nb::arg("id") = "")
        .def("add_property",
             [](PropertyGrid& g, std::string label, float label_w) -> PropertyRow& {
                 return g.add_property(std::move(label), label_w);
             },
             nb::arg("label"), nb::arg("label_width") = 110.f,
             nb::rv_policy::reference,
             "Returns the row - add the editor widget into it.")
        .def("add_section",
             [](PropertyGrid& g, std::string title, bool open) -> PropertyGrid& {
                 return g.add_section(std::move(title), open);
             },
             nb::arg("title"), nb::arg("open") = false,
             nb::rv_policy::reference);

    auto propertyrow = nb::class_<PropertyRow, Widget>(m, "PropertyRow");
    bind_add(propertyrow); // so `row.add(slikui.Slider, ...)` builds editors
    propertyrow.def("label", [](PropertyRow& r) -> Label& { return r.label(); },
                    nb::rv_policy::reference)
                 .def("editor", [](PropertyRow& r) -> Widget& { return r.editor(); },
                      nb::rv_policy::reference);

    auto toolbar = nb::class_<Toolbar, Row>(m, "Toolbar");
    toolbar.def(nb::init<std::string>(), nb::arg("id") = "")
        .def("add_button",
             [](Toolbar& t, Icon icon, std::function<void()> on_click,
                std::string tip) -> IconButton& {
                 return t.add_button(icon, std::move(on_click), std::move(tip));
             },
             nb::arg("icon"), nb::arg("on_click"), nb::arg("tip") = "",
             nb::rv_policy::reference)
        .def("add_labeled_button",
             [](Toolbar& t, Icon icon, std::string label,
                std::function<void()> on_click, std::string tip) -> IconButton& {
                 return t.add_button(icon, std::move(label), std::move(on_click),
                                     std::move(tip));
             },
             nb::arg("icon"), nb::arg("label"), nb::arg("on_click"),
             nb::arg("tip") = "", nb::rv_policy::reference)
        .def("add_separator", [](Toolbar& t) { t.add_separator(); })
        .def("set_icon_px",
             [](Toolbar& t, float px) -> Toolbar& { return t.set_icon_px(px); },
             nb::arg("px"), nb::rv_policy::reference)
        .def("set_background",
             [](Toolbar& t, Color c) -> Toolbar& { return t.set_background(c); },
             nb::arg("color"), nb::rv_policy::reference);

    auto spinner = nb::class_<Spinner, Widget>(m, "Spinner");
    def_setter(spinner, "set_speed", &Spinner::set_speed);

    auto textfield = nb::class_<TextField, Widget>(m, "TextField");
    textfield.def_prop_ro("scroll_x", &TextField::scroll_x,
                          "Horizontal scroll of the text (logical px; 0 = start shown).");
    def_fire_setter(textfield, "set_text", &TextField::set_text);
    textfield.def_prop_rw("text",
                          [](TextField& t) { return t.text(); },
                          [](TextField& t, std::string s) { t.set_text(std::move(s)); });
    def_setter(textfield, "set_placeholder", &TextField::set_placeholder);
    def_setter(textfield, "set_password", &TextField::set_password);
    def_setter(textfield, "on_change", &TextField::on_change);
    def_setter(textfield, "on_submit", &TextField::on_submit);

    auto textarea = nb::class_<TextArea, Widget>(m, "TextArea");
    def_fire_setter(textarea, "set_text", &TextArea::set_text);
    textarea.def_prop_rw("text",
                         [](TextArea& t) { return t.text(); },
                         [](TextArea& t, std::string s) { t.set_text(std::move(s)); });
    def_setter(textarea, "set_placeholder", &TextArea::set_placeholder);
    def_setter(textarea, "set_rows", &TextArea::set_rows);
    def_setter(textarea, "on_change", &TextArea::on_change);

    auto scroll = nb::class_<ScrollArea, Widget>(m, "ScrollArea");
    scroll.def_rw("hint_w", &ScrollArea::hint_w_).def_rw("hint_h", &ScrollArea::hint_h_);
    bind_add(scroll); // routes into the scrolling content column
    scroll.def_prop_ro("content",
                       [](ScrollArea& s) -> Column& { return s.content(); },
                       nb::rv_policy::reference);
    scroll.def("set_content_insets", &ScrollArea::set_content_insets, nb::arg("left"),
               nb::arg("right"), nb::rv_policy::reference,
               "Viewport edge -> content spacing (default 2, 2); the scrollbar "
               "gutter is added on the right while scrolling.")
        .def("set_fit_content", &ScrollArea::set_fit_content, nb::arg("max_height"),
             nb::rv_policy::reference,
             "Size to the content (up to max_height logical px; taller content "
             "scrolls) instead of hint_w / hint_h. 0 uses the hints.")
        .def_prop_ro("fit_content", &ScrollArea::fit_content)
        .def_prop_ro("scroll_y", &ScrollArea::scroll_y)
        .def_prop_ro("max_scroll", &ScrollArea::max_scroll)
        .def("set_scroll_y", &ScrollArea::set_scroll_y, nb::arg("y"), nb::rv_policy::reference,
             "Content px above the viewport; applied (and clamped) at the next tick.")
        .def("scroll_to_top", &ScrollArea::scroll_to_top, nb::rv_policy::reference)
        .def("scroll_to_bottom", &ScrollArea::scroll_to_bottom, nb::rv_policy::reference)
        .def("scroll_to", nb::overload_cast<const Rect&>(&ScrollArea::scroll_to), nb::arg("rect"),
             "Least scroll that brings `rect` (absolute, current layout) into view, "
             "e.g. tree.row_rect(i). Returns how far the content moves up.")
        .def("scroll_to", nb::overload_cast<const Widget&>(&ScrollArea::scroll_to),
             nb::arg("widget"), "Reveal a laid-out descendant.");

    auto listview = nb::class_<ListView, Widget>(m, "ListView");
    def_setter(listview, "set_items", &ListView::set_items);
    def_fire_setter(listview, "set_selected", &ListView::set_selected);
    def_setter(listview, "on_select", &ListView::on_select);
    def_setter(listview, "on_activate", &ListView::on_activate);
    def_setter(listview, "set_single_click_activate", &ListView::set_single_click_activate);
    def_setter(listview, "set_multi_select", &ListView::set_multi_select);
    def_setter(listview, "on_selection_change", &ListView::on_selection_change);
    listview.def("set_selection",
                 [](ListView& l, std::vector<size_t> rows, bool fire) -> ListView& {
                     return l.set_selection(rows, fire);
                 },
                 nb::arg("rows"), nb::arg("fire_callback") = false, nb::rv_policy::reference,
                 "Replace the selected rows (one row without multi-select); "
                 "the last becomes the lead.");
    listview.def_prop_ro("multi_select", &ListView::multi_select);
    listview.def_prop_ro("selection", &ListView::selection,
                         "The selected rows, ascending.");
    listview.def("is_selected", &ListView::is_selected, nb::arg("row"));
    listview.def_prop_ro("selected", &ListView::selected);
    listview.def("row_rect", &ListView::row_rect, nb::arg("index"),
                 "Absolute rect of item `index` (current layout); empty if out of range.");

    auto tabs = nb::class_<Tabs, Widget>(m, "Tabs");
    def_setter(tabs, "set_tabs", &Tabs::set_tabs);
    def_fire_setter(tabs, "set_selected", &Tabs::set_selected);
    def_setter(tabs, "on_change", &Tabs::on_change);

    auto dropdown = nb::class_<Dropdown, Widget>(m, "Dropdown");
    def_setter(dropdown, "set_items", &Dropdown::set_items);
    def_setter(dropdown, "set_placeholder", &Dropdown::set_placeholder);
    def_fire_setter(dropdown, "set_selected", &Dropdown::set_selected);
    def_setter(dropdown, "on_select", &Dropdown::on_select);
    dropdown.def("set_max_visible_items", &Dropdown::set_max_visible_items, nb::arg("n"),
                 nb::rv_policy::reference,
                 "Rows the popup shows before it scrolls (default 12; 0: as many "
                 "as the window fits). Takes effect at the next open.");
    dropdown.def_prop_ro("max_visible_items", &Dropdown::max_visible_items);
    dropdown.def_prop_ro("selected", &Dropdown::selected);
    dropdown.def_prop_ro("popup_list", &Dropdown::popup_list, nb::rv_policy::reference,
                         "The open popup's ListView, or None while closed.");

    auto expander = nb::class_<Expander, Container>(m, "Expander");
    def_fire_setter(expander, "set_open", &Expander::set_open);
    def_setter(expander, "set_title", &Expander::set_title);
    def_setter(expander, "on_toggle", &Expander::on_toggle);
    expander.def_prop_ro("open", &Expander::open);

    auto accordion = nb::class_<Accordion, Column>(m, "Accordion");
    def_setter(accordion, "set_exclusive", &Accordion::set_exclusive);
    accordion.def_prop_ro("exclusive", &Accordion::exclusive)
             .def("add_section",
                  [](Accordion& a, std::string title, bool open) -> Expander& {
                      return a.add_section(std::move(title), open);
                  },
                  nb::arg("title"), nb::arg("open") = false,
                  nb::rv_policy::reference);

    auto splitter = nb::class_<Splitter, Widget>(m, "Splitter");
    splitter.def(nb::init<bool, std::string>(), nb::arg("vertical") = false,
                 nb::arg("id") = "")
        .def("set_fraction",
             [](Splitter& s, float f, bool fire) -> Splitter& { return s.set_fraction(f, fire); },
             nb::arg("fraction"), nb::arg("fire_callback") = false, nb::rv_policy::reference)
        .def("on_change",
             [](Splitter& s, std::function<void(float)> f) -> Splitter& {
                 return s.on_change(std::move(f));
             },
             nb::arg("f"), nb::rv_policy::reference)
        .def_prop_ro("fraction", &Splitter::fraction);
    bind_add(splitter); // splitters host exactly two children

    nb::enum_<Image::Fit>(m, "ImageFit")
        .value("Stretch", Image::Fit::Stretch)
        .value("Contain", Image::Fit::Contain)
        .value("Cover", Image::Fit::Cover);

    auto image = nb::class_<Image, Widget>(m, "Image");
    def_setter(image, "set_fit", &Image::set_fit);
    image.def("set_pixels",
              [](Image& img, nb::ndarray<nb::numpy, const std::uint8_t, nb::ndim<3>> arr) -> Image& {
                  if (arr.shape(2) != 4)
                      throw nb::value_error("set_pixels expects (H, W, 4) uint8 RGBA");
                  return img.set_pixels(static_cast<int>(arr.shape(1)),
                                        static_cast<int>(arr.shape(0)), arr.data());
              },
              nb::arg("pixels"), nb::rv_policy::reference)
         .def("set_file", &Image::set_file, nb::arg("path"))
         .def("set_memory",
              [](Image& img, nb::bytes blob) -> bool {
                  return img.set_memory(
                      reinterpret_cast<const std::uint8_t*>(blob.data()), blob.size());
              },
              nb::arg("data"))
         .def("set_size",
              [](Image& img, float w, float h) -> Image& { return img.set_size(w, h); },
              nb::arg("w"), nb::arg("h"), nb::rv_policy::reference)
         .def_prop_ro("width", &Image::width)
         .def_prop_ro("height", &Image::height);

    // ------------------------------------------------------------------ //
    // Shells (Phase D): dialogs, feedback, browsers, image views
    // ------------------------------------------------------------------ //

    // Shared (H, W, 4) uint8 RGBA argument unpacking for ImageView/CompareView.
    auto px_arg = [](nb::ndarray<nb::numpy, const std::uint8_t, nb::ndim<3>> arr,
                     int& w, int& h) -> const std::uint8_t* {
        if (arr.shape(2) != 4)
            throw nb::value_error("set_pixels expects (H, W, 4) uint8 RGBA");
        w = static_cast<int>(arr.shape(1));
        h = static_cast<int>(arr.shape(0));
        return arr.data();
    };

    auto dialog = nb::class_<Dialog, Panel>(m, "Dialog");
    dialog.def(nb::init<std::string, std::string>(), nb::arg("title"),
               nb::arg("id") = "")
        .def("content", [](Dialog& d) -> Column& { return d.content(); },
             nb::rv_policy::reference,
             "The body column - add widgets here.")
        .def("set_title",
             [](Dialog& d, std::string t) -> Dialog& {
                 return d.set_title(std::move(t));
             },
             nb::arg("title"), nb::rv_policy::reference)
        .def_prop_ro("title",
                     [](Dialog& d) -> const std::string& { return d.title(); })
        .def("set_modal",
             [](Dialog& d, bool mod) -> Dialog& { return d.set_modal(mod); },
             nb::arg("modal"), nb::rv_policy::reference)
        .def_prop_ro("modal", &Dialog::modal)
        .def("set_position",
             [](Dialog& d, Vec2 p) -> Dialog& { return d.set_position(p); },
             nb::arg("pos"), nb::rv_policy::reference)
        .def("request_close", &Dialog::request_close)
        .def("on_close",
             [](Dialog& d, std::function<void()> f) -> Dialog& {
                 return d.on_close(std::move(f));
             },
             nb::arg("callback"), nb::rv_policy::reference)
        .def_prop_ro("close_button",
                     [](Dialog& d) -> IconButton& { return d.close_button(); },
                     nb::rv_policy::reference);

    // Qualified: after <windows.h> (native_file_dialog.hpp) MessageBox is a
    // macro, and a bare MessageBoxA would be ambiguous with the Win32
    // function. slikui::MessageBoxA is an alias of the class (shells.hpp).
    auto messagebox = nb::class_<slikui::MessageBox, Dialog>(m, "MessageBox");
    messagebox.def(nb::init<std::string, std::string, std::string>(),
                   nb::arg("title"), nb::arg("message"), nb::arg("id") = "")
        .def("add_button",
             [](slikui::MessageBox& mb, std::string label, std::function<void()> action) -> Button& {
                 return mb.add_button(std::move(label), std::move(action));
             },
             nb::arg("label"), nb::arg("action"), nb::rv_policy::reference,
             "Right-aligned action button; the callback runs, then the "
             "message box closes.");

    auto groupbox = nb::class_<GroupBox, Panel>(m, "GroupBox");
    bind_add(groupbox);
    groupbox.def(nb::init<std::string, std::string>(), nb::arg("title"),
                 nb::arg("id") = "")
        .def("set_title",
             [](GroupBox& g, std::string t) -> GroupBox& {
                 return g.set_title(std::move(t));
             },
             nb::arg("title"), nb::rv_policy::reference)
        .def_prop_ro("title",
                     [](GroupBox& g) -> const std::string& { return g.title(); });

    auto searchbox = nb::class_<SearchBox, Widget>(m, "SearchBox");
    def_setter(searchbox, "on_change", &SearchBox::on_change);
    def_setter(searchbox, "on_submit", &SearchBox::on_submit);
    searchbox.def(nb::init<std::string>(), nb::arg("id") = "")
        .def("set_text",
             [](SearchBox& b, std::string t, bool fire) -> SearchBox& {
                 return b.set_text(std::move(t), fire);
             },
             nb::arg("text"), nb::arg("fire_callback") = false, nb::rv_policy::reference)
        .def_prop_ro("text",
                     [](SearchBox& b) -> const std::string& { return b.text(); })
        .def("set_placeholder",
             [](SearchBox& b, std::string p) -> SearchBox& {
                 return b.set_placeholder(std::move(p));
             },
             nb::arg("placeholder"), nb::rv_policy::reference)
        .def("field", [](SearchBox& b) -> TextField& { return b.field(); },
             nb::rv_policy::reference)
        .def_prop_ro("clear_button",
                     [](SearchBox& b) -> IconButton& { return b.clear_button(); },
                     nb::rv_policy::reference);

    auto statusbar = nb::class_<StatusBar, Row>(m, "StatusBar");
    bind_add(statusbar); // right-side widgets: bar.add(slikui.ProgressBar, ...)
    statusbar.def(nb::init<std::string>(), nb::arg("id") = "")
        .def("set_text",
             [](StatusBar& s, std::string t) -> StatusBar& {
                 return s.set_text(std::move(t));
             },
             nb::arg("text"), nb::rv_policy::reference)
        .def_prop_ro("text",
                     [](StatusBar& s) -> const std::string& { return s.text(); })
        .def("show_message",
             [](StatusBar& s, std::string msg, double seconds) -> StatusBar& {
                 return s.show_message(std::move(msg), seconds);
             },
             nb::arg("message"), nb::arg("seconds") = 3.0,
             nb::rv_policy::reference,
             "Transient message; the base text returns once it expires.");

    auto logview = nb::class_<LogView, Widget>(m, "LogView");
    nb::enum_<LogView::Level>(logview, "Level")
        .value("Info", LogView::Level::Info)
        .value("Success", LogView::Level::Success)
        .value("Warning", LogView::Level::Warning)
        .value("Error", LogView::Level::Error);
    def_setter(logview, "set_scrollback", &LogView::set_scrollback);
    logview.def_prop_ro("scrollback", &LogView::scrollback,
                        "Lines scrolled back from the newest (0 = following the tail).");
    logview.def(nb::init<std::string>(), nb::arg("id") = "")
        .def("log",
             [](LogView& l, LogView::Level level, std::string text) -> LogView& {
                 return l.log(level, std::move(text));
             },
             nb::arg("level"), nb::arg("text"), nb::rv_policy::reference)
        .def("clear",
             [](LogView& l) -> LogView& { return l.clear(); },
             nb::rv_policy::reference)
        .def_prop_ro("line_count", &LogView::line_count);

    nb::class_<Toast, Widget>(m, "Toast")
        .def(nb::init<std::string, std::string>(), nb::arg("text"),
             nb::arg("id") = "")
        .def("set_icon",
             [](Toast& t, Icon i) -> Toast& { return t.set_icon(i); },
             nb::arg("icon"), nb::rv_policy::reference,
             "Usually pushed with Context.push_toast, which owns the toast.");

    auto filebrowser = nb::class_<FileBrowser, Dialog>(m, "FileBrowser");
    nb::enum_<FileBrowser::Mode>(filebrowser, "Mode")
        .value("Open", FileBrowser::Mode::Open)
        .value("Save", FileBrowser::Mode::Save)
        .value("Folder", FileBrowser::Mode::Folder);
    def_setter(filebrowser, "on_pick", &FileBrowser::on_pick);
    def_setter(filebrowser, "set_filters", &FileBrowser::set_filters);
    def_setter(filebrowser, "set_show_hidden", &FileBrowser::set_show_hidden);
    def_setter(filebrowser, "set_multiple", &FileBrowser::set_multiple);
    def_setter(filebrowser, "on_pick_many", &FileBrowser::on_pick_many);
    filebrowser.def(nb::init<FileBrowser::Mode, std::string, std::string>(),
                    nb::arg("mode"), nb::arg("title") = "", nb::arg("id") = "")
        .def("set_path",
             [](FileBrowser& fb, std::string dir) -> FileBrowser& {
                 return fb.set_path(std::move(dir));
             },
             nb::arg("dir"), nb::rv_policy::reference)
        .def_prop_ro("path", [](FileBrowser& fb) { return fb.path(); })
        .def("selection",
             [](FileBrowser& fb) { return fb.selection(); },
             "path()/selection(): current directory and the picked file ('' "
             "when nothing is chosen).")
        .def("selections",
             [](FileBrowser& fb) { return fb.selections(); },
             "Every chosen path (several with set_multiple); [] when none.")
        .def_prop_ro("multiple", &FileBrowser::multiple)
        .def_prop_ro("filters", [](FileBrowser& fb) { return fb.filters(); })
        .def_prop_ro("show_hidden", &FileBrowser::show_hidden)
        .def_prop_ro("mode", &FileBrowser::mode)
        .def("commit", &FileBrowser::commit,
             "Pick the selection as the Open/Save button does; False when "
             "nothing is chosen (a selected directory is entered instead).")
        .def_prop_ro("list", [](FileBrowser& fb) -> ListView& { return fb.list(); },
                     nb::rv_policy::reference)
        .def_prop_ro("list_scroll",
                     [](FileBrowser& fb) -> ScrollArea& { return fb.list_scroll(); },
                     nb::rv_policy::reference)
        .def_prop_ro("name_field",
                     [](FileBrowser& fb) -> TextField& { return fb.name_field(); },
                     nb::rv_policy::reference)
        .def_prop_ro("open_button",
                     [](FileBrowser& fb) -> Button& { return fb.open_button(); },
                     nb::rv_policy::reference);

    // show_file_dialog with keyword options; filters as FileFilter objects
    // or (name, [globs]) pairs.
    using FilterArg = std::variant<FileFilter, std::pair<std::string, std::vector<std::string>>>;
    m.def("show_file_dialog",
          [](Context& c, std::function<void(std::vector<std::string>)> done, FileDialogMode mode,
             std::string title, std::string start_dir, std::string default_name,
             std::vector<FilterArg> filters, bool multiple) -> FileBrowser* {
              FileDialogOptions o;
              o.mode = mode;
              o.title = std::move(title);
              o.start_dir = std::move(start_dir);
              o.default_name = std::move(default_name);
              o.multiple = multiple;
              for (auto& f : filters) {
                  if (auto* ff = std::get_if<FileFilter>(&f)) o.filters.push_back(std::move(*ff));
                  else {
                      auto& pr = std::get<1>(f);
                      o.filters.push_back({std::move(pr.first), std::move(pr.second)});
                  }
              }
              return show_file_dialog(c, std::move(o), std::move(done));
          },
          nb::arg("ctx"), nb::arg("done").none(), nb::kw_only(),
          nb::arg("mode") = FileDialogMode::Open, nb::arg("title") = "",
          nb::arg("start_dir") = "", nb::arg("default_name") = "",
          nb::arg("filters") = std::vector<FilterArg>{}, nb::arg("multiple") = false,
          nb::rv_policy::reference,
          "Ask for files or a folder: the host's chooser when one is set "
          "(Context.use_native_file_dialogs / attach_services), else a modal "
          "FileBrowser. done(paths) runs once on the UI thread ([] = "
          "cancelled). Returns the FileBrowser when one opened at once, else "
          "None.");

    auto imageview = nb::class_<ImageView, Widget>(m, "ImageView");
    imageview.def(nb::init<std::string>(), nb::arg("id") = "")
        .def("set_pixels",
             [px_arg](ImageView& v,
                      nb::ndarray<nb::numpy, const std::uint8_t, nb::ndim<3>> arr) -> ImageView& {
                 int w = 0, h = 0;
                 const std::uint8_t* px = px_arg(arr, w, h);
                 return v.set_pixels(w, h, px);
             },
             nb::arg("pixels"), nb::rv_policy::reference)
        .def("set_file", &ImageView::set_file, nb::arg("path"))
        .def_prop_ro("zoom", &ImageView::zoom)
        .def_prop_ro("pan", &ImageView::pan)
        .def_prop_ro("width", &ImageView::width)
        .def_prop_ro("height", &ImageView::height);

    auto dropzone = nb::class_<DropZone, Widget>(m, "DropZone",
        "A dashed box to drop files on, or click (Enter / Space) to choose "
        "them with show_file_dialog. on_files(paths) gets at least one path.");
    def_setter(dropzone, "set_title", &DropZone::set_title);
    def_setter(dropzone, "set_hint", &DropZone::set_hint);
    def_setter(dropzone, "set_patterns", &DropZone::set_patterns);
    def_setter(dropzone, "set_multiple", &DropZone::set_multiple);
    def_setter(dropzone, "set_mode", &DropZone::set_mode);
    def_setter(dropzone, "set_dialog_title", &DropZone::set_dialog_title);
    def_setter(dropzone, "on_files", &DropZone::on_files);
    dropzone.def_prop_ro("title", &DropZone::title)
        .def_prop_ro("hint", &DropZone::hint)
        .def_prop_ro("patterns", &DropZone::patterns)
        .def_prop_ro("multiple", &DropZone::multiple)
        .def_prop_ro("mode", &DropZone::mode)
        .def_prop_ro("drag_over", &DropZone::drag_over,
                     "True while files are dragged over it.")
        .def("browse", &DropZone::browse, "Open the chooser, as a click does.");

    auto compareview = nb::class_<CompareView, Widget>(m, "CompareView");
    compareview.def(nb::init<std::string>(), nb::arg("id") = "")
        .def("set_pixels_a",
             [px_arg](CompareView& v,
                      nb::ndarray<nb::numpy, const std::uint8_t, nb::ndim<3>> arr) -> CompareView& {
                 int w = 0, h = 0;
                 const std::uint8_t* px = px_arg(arr, w, h);
                 return v.set_pixels_a(w, h, px);
             },
             nb::arg("pixels"), nb::rv_policy::reference,
             "Both images stretch over the full view; A fills [0, fraction].")
        .def("set_pixels_b",
             [px_arg](CompareView& v,
                      nb::ndarray<nb::numpy, const std::uint8_t, nb::ndim<3>> arr) -> CompareView& {
                 int w = 0, h = 0;
                 const std::uint8_t* px = px_arg(arr, w, h);
                 return v.set_pixels_b(w, h, px);
             },
             nb::arg("pixels"), nb::rv_policy::reference)
        .def("set_fraction",
             [](CompareView& v, float f) -> CompareView& {
                 return v.set_fraction(f);
             },
             nb::arg("fraction"), nb::rv_policy::reference)
        .def_prop_ro("fraction", &CompareView::fraction);

    // ------------------------------------------------------------------ //
    // Theme
    // ------------------------------------------------------------------ //

    nb::class_<Theme>(m, "Theme")
        .def(nb::init<>())
        .def_rw("scale", &Theme::scale)
        .def_rw("background", &Theme::background)
        .def_rw("surface", &Theme::surface)
        .def_rw("surface_alt", &Theme::surface_alt)
        .def_rw("border", &Theme::border)
        .def_rw("text", &Theme::text)
        .def_rw("text_dim", &Theme::text_dim)
        .def_rw("accent", &Theme::accent)
        .def_rw("accent_text", &Theme::accent_text)
        .def_rw("danger", &Theme::danger)
        .def_rw("success", &Theme::success)
        .def_rw("warning", &Theme::warning)
        .def_rw("radius", &Theme::radius)
        .def_rw("border_width", &Theme::border_width)
        .def_rw("gap", &Theme::gap)
        .def_rw("base_font_px", &Theme::base_font_px)
        .def_rw("small_font_px", &Theme::small_font_px)
        .def_rw("large_font_px", &Theme::large_font_px)
        .def("hover", &Theme::hover, nb::arg("base"))
        .def("press", &Theme::press, nb::arg("base"))
        .def("dimmed", &Theme::dimmed, nb::arg("base"))
        .def_static("dark", &Theme::dark)
        .def_static("light", &Theme::light)
        .def_static("nord", &Theme::nord)
        .def_static("dracula", &Theme::dracula)
        .def_static("gruvbox", &Theme::gruvbox)
        .def_static("mocha", &Theme::mocha)
        .def_static("solarized", &Theme::solarized)
        .def_static("phosphor", &Theme::phosphor);

    nb::class_<ThemePreset>(m, "ThemePreset")
        .def_ro("name", &ThemePreset::name)
        .def("make", [](const ThemePreset& p) { return p.make(); });

    m.def("use_theme", &use_theme, nb::arg("into"), nb::arg("preset"));
    m.def("apply_preset", &apply_preset, nb::arg("theme"), nb::arg("index"));
    m.def("theme_presets", [] { return theme_presets(); },
          "Built-in presets in display order.");

    // ------------------------------------------------------------------ //
    // Module functions
    // ------------------------------------------------------------------ //

    // ------------------------------------------------------------------ //
    // Module functions
    // ------------------------------------------------------------------ //

    m.def("shortcut_label",
          [](Key key, unsigned mods, Context* context) {
              return context ? shortcut_label(key, mods, context->font())
                             : shortcut_label(key, mods);
          },
          nb::arg("key"), nb::arg("mods"), nb::arg("context").none() = nb::none(),
          "Menu hint text: \"Ctrl+Shift+S\", \"Cmd+S\", \"Alt+Left\" -- plain ASCII\n"
          "on every platform. ``context`` is accepted for compatibility and unused.");
    m.def("paint_icon", &paint_icon, nb::arg("list"), nb::arg("icon"), nb::arg("area"),
          nb::arg("color"), nb::arg("thickness") = 0.f,
          "Draw built-in `icon` centered in `area` in `color` (thickness 0 = "
          "legible default) - in a custom widget's paint() or an icon painter.");
    m.def("icon_name", [](Icon i) { return std::string(icon_name(i)); }, nb::arg("icon"),
          "The icon's snake_case name, e.g. 'more_horizontal'.");
    m.def("find_system_font", &find_system_font,
          "First system TTF that opens (best-effort; '' if none).");
    m.def("find_system_font_face",
          [](const std::string& role, text::FontStyle style) {
              return find_system_font_face(role, style);
          },
          nb::arg("role") = "sans", nb::arg("style") = text::FontStyle::Regular,
          "Installed font for a role (\"sans\" or \"mono\") and style; falsy if none.\n"
          "Pass it on: ctx.add_font(\"mono\", f.path, style, f.face).");
}
