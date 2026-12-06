// tests/test_file_drop.cpp - files dragged in from the desktop: routing to
// Widget::on_drop_files handlers (patterns, bubbling, the app fallback),
// popups / modal dialogs / host choosers, the drag-over target and its
// highlight, and the glob helpers. Hosts are simulated by calling
// Context::drop_files / drag_files_over directly.
#include "test.hpp"

#include "slikui/backends/software/software.hpp"
#include "slikui/context.hpp"
#include "slikui/text/default_font.hpp"
#include "slikui/widgets/all.hpp"

#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace {

using Paths = std::vector<std::string>;

struct Fixture {
    slikui::software::Target target{320, 240};
    slikui::software::Sink sink{target};
    slikui::Context ctx{sink};
    bool has_font = false;

    Fixture() {
        ctx.set_frame_size({320, 240});
        has_font = ctx.load_font_memory(slikui::text::default_font_data(),
                                        slikui::text::default_font_size());
    }
    void frame() { ctx.tick(slikui::Time{0.5, 0.016}); ctx.render(); }
    std::uint32_t pixel(float x, float y) {
        return target.data()[std::size_t(int(y)) * target.width() + std::size_t(int(x))];
    }
};

// A fixed-size box to drop on (Panels size to their children).
struct Box : slikui::Widget {
    slikui::Size size;
    explicit Box(float w = 120, float h = 60) : size{w, h} {}
    slikui::Size measure(const slikui::Constraints& c) override { return c.clamp(size); }
    const char* widget_type() const override { return "Box"; }
};

// A Box that paints its own drag-over state.
struct OwnHighlight : Box {
    bool paints_drop_highlight() const override { return true; }
};

} // namespace

TEST(drop_glob_helpers) {
    CHECK(slikui::glob_match("*.png", "a.PNG"));
    CHECK(slikui::glob_match("data_?.csv", "data_1.csv"));
    CHECK(!slikui::glob_match("*.png", "a.png.txt"));
    CHECK(slikui::path_file_name("/a/b/c.png") == "c.png");
    CHECK(slikui::path_file_name("C:\\pics\\d.jpg") == "d.jpg");
    CHECK(slikui::path_file_name("/a/folder/") == "folder");
    CHECK(slikui::path_file_name("name") == "name");
    CHECK(slikui::path_file_name("/") == "/");
    CHECK(slikui::path_matches({}, "/x/anything"));
    CHECK(slikui::path_matches({"*.txt", "*.png"}, "/x/y.png"));
    CHECK(!slikui::path_matches({"*.txt"}, "/x.txt/y.png")); // the name, not the folder
}

TEST(drop_goes_to_nearest_matching_handler_then_the_app) {
    Fixture f;
    auto& root = f.ctx.set_root<slikui::Column>();
    auto& outer = root.add<slikui::Panel>();
    auto& images = outer.add<Box>();
    auto& plain = root.add<Box>();
    f.frame();

    std::vector<Paths> got_images, got_outer, got_app;
    slikui::Vec2 app_pos{-1, -1};
    images.on_drop_files([&](Paths p) { got_images.push_back(p); }, {"*.png", "*.jpg"});
    outer.on_drop_files([&](Paths p) { got_outer.push_back(p); });
    CHECK(images.accepts_file_drops() && !plain.accepts_file_drops());
    CHECK(images.drop_patterns().size() == 2);

    // The nearest handler gets only the paths its patterns match.
    CHECK(f.ctx.drop_files(images.bounds.center(), {"/a/x.png", "/a/notes.txt", "/a/y.JPG"}));
    CHECK(got_images.size() == 1 && (got_images[0] == Paths{"/a/x.png", "/a/y.JPG"}));
    CHECK(got_outer.empty());

    // Nothing matches: the drop moves out to the next handler, whole.
    CHECK(f.ctx.drop_files(images.bounds.center(), {"/a/notes.txt"}));
    CHECK(got_outer.size() == 1 && (got_outer[0] == Paths{"/a/notes.txt"}));

    // No handler under the point and no app handler: not taken.
    CHECK(!f.ctx.drop_files(plain.bounds.center(), {"/a/x.png"}));
    CHECK(!f.ctx.drop_files({-50, -50}, {"/a/x.png"}));

    // The app handler takes what no widget does, with the position.
    f.ctx.on_files_dropped([&](Paths p, slikui::Vec2 pos) {
        got_app.push_back(p);
        app_pos = pos;
    });
    CHECK(f.ctx.drop_files(plain.bounds.center(), {"/a/x.png", "/b"}));
    CHECK(got_app.size() == 1 && (got_app[0] == Paths{"/a/x.png", "/b"}));
    CHECK(app_pos.x == plain.bounds.center().x && app_pos.y == plain.bounds.center().y);
    CHECK(!f.ctx.drop_files(plain.bounds.center(), {})); // nothing dropped
    CHECK(got_app.size() == 1);

    // Disabled widgets take nothing; an empty function stops taking drops.
    images.enabled = false;
    f.ctx.drop_files(images.bounds.center(), {"/a/z.png"});
    CHECK(got_images.size() == 1 && got_outer.size() == 2);
    images.enabled = true;
    outer.on_drop_files(nullptr);
    CHECK(!outer.accepts_file_drops());
    f.ctx.drop_files(images.bounds.center(), {"/a/notes2.txt"});
    CHECK(got_outer.size() == 2 && got_app.size() == 2);
}

TEST(drop_handler_may_remove_its_widget) {
    Fixture f;
    auto& root = f.ctx.set_root<slikui::Column>();
    auto& box = root.add<Box>();
    f.frame();
    int calls = 0;
    std::string seen;
    box.on_drop_files([&, root_ptr = &root, b = &box](Paths p) {
        ++calls;
        root_ptr->remove(*b); // the handler is copied before the call
        seen = p.at(0);
    });
    slikui::Vec2 at = box.bounds.center();
    f.ctx.drag_files_over(at);
    CHECK(f.ctx.drop_files(at, {"/gone.txt"}));
    CHECK(calls == 1 && seen == "/gone.txt");
    CHECK(root.children.empty());
    f.frame();
}

TEST(drop_closes_popups_unless_on_one) {
    Fixture f;
    auto& root = f.ctx.set_root<slikui::Column>();
    auto& dd = root.add<slikui::Dropdown>();
    dd.set_items({"a", "b", "c"});
    auto& box = root.add<Box>();
    int box_drops = 0, popup_drops = 0;
    box.on_drop_files([&](Paths) { ++box_drops; });
    f.frame();
    REQUIRE(f.has_font);

    // Off the popup: it closes and the drop still lands.
    f.ctx.handle([&] {
        slikui::Event e{};
        e.type = slikui::Event::Type::MousePress;
        e.button = slikui::MouseLeft;
        e.pos = dd.bounds.center();
        return e;
    }());
    REQUIRE(f.ctx.popup_count() == 1);
    slikui::Widget* popup = f.ctx.popup(0);
    const slikui::Vec2 on_popup = popup->bounds.center();
    // Find a point on the box that the popup does not cover.
    slikui::Vec2 on_box{box.bounds.right() - 2, box.bounds.bottom() - 2};
    REQUIRE(!popup->bounds.contains(on_box));
    CHECK(f.ctx.drop_files(on_box, {"/f"}));
    CHECK(box_drops == 1);
    CHECK(f.ctx.popup_count() == 0);
    f.frame();

    // On a popup: it stays open and its widgets get the drop.
    f.ctx.handle([&] {
        slikui::Event e{};
        e.type = slikui::Event::Type::MousePress;
        e.button = slikui::MouseLeft;
        e.pos = dd.bounds.center();
        return e;
    }());
    REQUIRE(f.ctx.popup_count() == 1);
    f.ctx.popup(0)->on_drop_files([&](Paths) { ++popup_drops; });
    CHECK(f.ctx.drop_files(on_popup, {"/f"}));
    CHECK(popup_drops == 1 && box_drops == 1);
    CHECK(f.ctx.popup_count() == 1);
}

TEST(drop_respects_modal_dialogs_and_host_choosers) {
    Fixture f;
    auto& root = f.ctx.set_root<slikui::Column>();
    auto& box = root.add<Box>();
    int box_drops = 0, dlg_drops = 0, app_drops = 0;
    box.on_drop_files([&](Paths) { ++box_drops; });
    f.ctx.on_files_dropped([&](Paths, slikui::Vec2) { ++app_drops; });
    f.frame();

    auto dlg = std::make_unique<slikui::Dialog>("Modal");
    dlg->set_modal(true);
    auto& inner = dlg->content().add<Box>(80, 40);
    inner.on_drop_files([&](Paths) { ++dlg_drops; });
    slikui::Widget& d = f.ctx.open_dialog(std::move(dlg));
    f.frame();
    REQUIRE(!d.bounds.contains(box.bounds.center()));

    // Behind the modal: blocked, and the app handler does not run either.
    CHECK(!f.ctx.drop_files(box.bounds.center(), {"/f"}));
    f.ctx.drag_files_over(box.bounds.center());
    CHECK(f.ctx.file_drag_active() && f.ctx.file_drag_target() == nullptr);
    CHECK(box_drops == 0 && app_drops == 0);
    // On the dialog: taken there.
    f.ctx.drag_files_over(inner.bounds.center());
    CHECK(f.ctx.file_drag_target() == &inner);
    CHECK(f.ctx.drop_files(inner.bounds.center(), {"/f"}));
    CHECK(dlg_drops == 1);
    f.ctx.close_dialog(d);
    f.frame();

    // A host file chooser is open: no drops at all.
    std::vector<slikui::FileDialogDone> pending;
    f.ctx.set_file_dialog_host([&](const slikui::FileDialogOptions&, slikui::FileDialogDone done) {
        pending.push_back(std::move(done));
        return true;
    });
    slikui::show_file_dialog(f.ctx, {}, [](Paths) {});
    f.frame();
    REQUIRE(f.ctx.host_dialog_open());
    CHECK(!f.ctx.drop_files(box.bounds.center(), {"/f"}));
    f.ctx.drag_files_over(box.bounds.center());
    CHECK(f.ctx.file_drag_target() == nullptr);
    CHECK(box_drops == 0 && app_drops == 0);
    pending.at(0)({});
    f.frame();
    CHECK(f.ctx.drop_files(box.bounds.center(), {"/f"}));
    CHECK(box_drops == 1);
}

TEST(drag_over_sets_target_and_highlight) {
    Fixture f;
    auto& root = f.ctx.set_root<slikui::Column>();
    auto& outer = root.add<slikui::Panel>().set_padding(10);
    auto& inner = outer.add<Box>();
    auto& own = root.add<OwnHighlight>();
    auto& plain = root.add<Box>();
    outer.on_drop_files([](Paths) {}, {"*.png"});
    own.on_drop_files([](Paths) {});
    f.frame();

    // A point on the outline (inset 1, width 2) and one inside it.
    auto edge = [](const slikui::Widget& w) {
        return slikui::Vec2{w.bounds.x + 2, w.bounds.center().y};
    };
    const slikui::Vec2 e_outer = edge(outer), e_own = edge(own);
    const auto before_outer = f.pixel(e_outer.x, e_outer.y);
    const auto before_own = f.pixel(e_own.x, e_own.y);
    CHECK(!f.ctx.file_drag_active());

    // Over a child without a handler: its nearest ancestor with one. File
    // names are unknown while dragging, so the patterns don't matter yet.
    f.ctx.drag_files_over(inner.bounds.center());
    CHECK(f.ctx.file_drag_active());
    CHECK(f.ctx.file_drag_target() == &outer);
    f.frame();
    CHECK(f.pixel(e_outer.x, e_outer.y) != before_outer);

    // A widget that paints its own state gets no outline.
    f.ctx.drag_files_over(own.bounds.center());
    CHECK(f.ctx.file_drag_target() == &own);
    f.frame();
    CHECK(f.pixel(e_own.x, e_own.y) == before_own);
    CHECK(f.pixel(e_outer.x, e_outer.y) == before_outer);

    // Nowhere to drop: no target, still dragging.
    f.ctx.drag_files_over(plain.bounds.center());
    CHECK(f.ctx.file_drag_active() && f.ctx.file_drag_target() == nullptr);

    // The highlight can be turned off.
    CHECK(f.ctx.drop_highlight());
    f.ctx.set_drop_highlight(false);
    f.ctx.drag_files_over(inner.bounds.center());
    f.frame();
    CHECK(f.pixel(e_outer.x, e_outer.y) == before_outer);
    f.ctx.set_drop_highlight(true);
    f.frame();
    CHECK(f.pixel(e_outer.x, e_outer.y) != before_outer);

    // Leaving ends it; so does a drop.
    f.ctx.drag_files_end();
    CHECK(!f.ctx.file_drag_active() && f.ctx.file_drag_target() == nullptr);
    f.frame();
    CHECK(f.pixel(e_outer.x, e_outer.y) == before_outer);
    f.ctx.drag_files_over(inner.bounds.center());
    f.ctx.drop_files(inner.bounds.center(), {"/x.txt"}); // not a png: nobody takes it
    CHECK(!f.ctx.file_drag_active() && f.ctx.file_drag_target() == nullptr);
}

TEST(drag_target_forgotten_when_removed) {
    Fixture f;
    auto& root = f.ctx.set_root<slikui::Column>();
    auto& box = root.add<Box>();
    box.on_drop_files([](Paths) {});
    f.frame();
    f.ctx.drag_files_over(box.bounds.center());
    REQUIRE(f.ctx.file_drag_target() == &box);
    root.remove(box);
    f.frame();
    CHECK(f.ctx.file_drag_target() == nullptr);
    CHECK(f.ctx.file_drag_active());
}

TEST(drag_highlight_clipped_to_scroll_area) {
    Fixture f;
    auto& root = f.ctx.set_root<slikui::Column>();
    auto& sa = root.add<slikui::ScrollArea>();
    sa.hint_w_ = 200;
    sa.hint_h_ = 100;
    auto& tall = sa.add<Box>(150, 400);
    tall.on_drop_files([](Paths) {});
    auto& below = root.add<Box>(200, 60);
    f.frame();
    const slikui::Vec2 under{below.bounds.x + 2, below.bounds.center().y};
    const slikui::Vec2 in_view{tall.bounds.x + 2, sa.bounds.center().y};
    const auto before = f.pixel(under.x, under.y);
    const auto before_in_view = f.pixel(in_view.x, in_view.y);
    f.ctx.drag_files_over(sa.bounds.center());
    REQUIRE(f.ctx.file_drag_target() == &tall);
    f.frame();
    // The outline stays inside the ScrollArea, off the widget below it.
    CHECK(f.pixel(under.x, under.y) == before);
    CHECK(f.pixel(in_view.x, in_view.y) != before_in_view);
}

// ---------------------------------------------------------------------------
// DropZone
// ---------------------------------------------------------------------------
namespace {

// A fake host chooser that records each request and keeps its `done`.
struct FakeHost {
    std::vector<slikui::FileDialogOptions> seen;
    std::vector<slikui::FileDialogDone> pending;
    void install(slikui::Context& ctx) {
        ctx.set_file_dialog_host([this](const slikui::FileDialogOptions& o,
                                        slikui::FileDialogDone done) {
            seen.push_back(o);
            pending.push_back(std::move(done));
            return true;
        });
    }
};

void click_at(Fixture& f, slikui::Vec2 p) {
    slikui::Event e{};
    e.type = slikui::Event::Type::MousePress;
    e.button = slikui::MouseLeft;
    e.pos = p;
    f.ctx.handle(e);
    e.type = slikui::Event::Type::MouseRelease;
    f.ctx.handle(e);
}

} // namespace

TEST(dropzone_drops_filter_and_keep_one_unless_multiple) {
    Fixture f;
    auto& root = f.ctx.set_root<slikui::Column>();
    auto& dz = root.add<slikui::DropZone>("Images");
    std::vector<Paths> got;
    dz.set_patterns({"*.png"}).on_files([&](Paths p) { got.push_back(p); });
    f.frame();
    REQUIRE(f.has_font);
    CHECK(dz.title() == "Images" && dz.hint() == "or click to browse");
    CHECK(dz.accepts_file_drops() && dz.paints_drop_highlight() && dz.focusable());
    CHECK(dz.cursor() == slikui::Cursor::Hand);
    CHECK(dz.bounds.w >= 160 && dz.bounds.h > 40);

    const slikui::Vec2 c = dz.bounds.center();
    CHECK(f.ctx.drop_files(c, {"/a/1.png", "/a/2.txt", "/a/3.PNG"}));
    CHECK(got.size() == 1 && (got[0] == Paths{"/a/1.png"}));
    dz.set_multiple(true);
    f.ctx.drop_files(c, {"/a/1.png", "/a/2.txt", "/a/3.PNG"});
    CHECK(got.size() == 2 && (got[1] == Paths{"/a/1.png", "/a/3.PNG"}));
    CHECK(!f.ctx.drop_files(c, {"/a/2.txt"})); // nothing matched: not taken
    CHECK(got.size() == 2);

    // Disabled: no drops, no chooser.
    dz.enabled = false;
    CHECK(!f.ctx.drop_files(c, {"/a/1.png"}));
    FakeHost host;
    host.install(f.ctx);
    click_at(f, c);
    f.frame();
    CHECK(host.seen.empty());
}

TEST(dropzone_folder_mode_keeps_folders) {
    Fixture f;
    auto& dz = f.ctx.set_root<slikui::Column>().add<slikui::DropZone>("Folder");
    Paths got;
    dz.set_mode(slikui::FileDialogMode::Folder).set_patterns({"*.png"}).set_multiple(true);
    dz.on_files([&](Paths p) { got = p; });
    CHECK(dz.mode() == slikui::FileDialogMode::Folder);
    CHECK(dz.drop_patterns().empty()); // patterns don't apply to folders
    f.frame();
    const std::filesystem::path dir = std::filesystem::temp_directory_path() / "slikui_dz_test";
    std::filesystem::create_directories(dir);
    const std::string folder = dir.string(), missing = (dir / "nope.png").string();
    CHECK(f.ctx.drop_files(dz.bounds.center(), {missing, folder}));
    CHECK((got == Paths{folder}));
    got.clear();
    f.ctx.drop_files(dz.bounds.center(), {missing}); // no folder: nothing
    CHECK(got.empty());
    std::filesystem::remove_all(dir);
    dz.set_mode(slikui::FileDialogMode::Save); // counts as Open
    CHECK(dz.mode() == slikui::FileDialogMode::Open);
    CHECK(dz.drop_patterns().size() == 1);
}

TEST(dropzone_click_and_keys_open_the_chooser) {
    Fixture f;
    auto& root = f.ctx.set_root<slikui::Column>();
    auto& dz = root.add<slikui::DropZone>("Images");
    std::vector<Paths> got;
    dz.set_patterns({"*.png", "*.jpg"}).set_multiple(true).set_dialog_title("Pick images");
    dz.on_files([&](Paths p) { got.push_back(p); });
    FakeHost host;
    host.install(f.ctx);
    f.frame();

    click_at(f, dz.bounds.center());
    f.frame(); // host requests run at the next tick
    REQUIRE(host.seen.size() == 1);
    const slikui::FileDialogOptions& o = host.seen[0];
    CHECK(o.mode == slikui::FileDialogMode::Open && o.multiple);
    CHECK(o.title == "Pick images");
    CHECK(o.filters.size() == 1 && o.filters[0].name == "Images" &&
          (o.filters[0].patterns == Paths{"*.png", "*.jpg"}));
    host.pending[0]({"/p/a.png", "/p/b.png"});
    f.frame();
    CHECK(got.size() == 1 && got[0].size() == 2);

    // Cancelled: nothing.
    f.ctx.set_focus(&dz);
    slikui::Event k{};
    k.type = slikui::Event::Type::KeyPress;
    k.key = slikui::Key::Enter;
    f.ctx.handle(k);
    f.frame();
    REQUIRE(host.seen.size() == 2);
    host.pending[1]({});
    f.frame();
    CHECK(got.size() == 1);

    // The zone is gone before the answer: it is dropped. (An open host
    // chooser took focus away: focus it again.)
    f.ctx.set_focus(&dz);
    k.key = slikui::Key::Space;
    f.ctx.handle(k);
    f.frame();
    REQUIRE(host.seen.size() == 3);
    root.remove(dz);
    f.frame();
    host.pending[2]({"/p/late.png"});
    f.frame();
    CHECK(got.size() == 1);
}

TEST(dropzone_without_host_opens_a_filebrowser) {
    Fixture f;
    auto& dz = f.ctx.set_root<slikui::Column>().add<slikui::DropZone>();
    f.frame();
    REQUIRE(f.has_font);
    dz.browse();
    CHECK(f.ctx.dialog_count() == 1);
}

TEST(dropzone_paints_idle_hover_and_drag_over) {
    Fixture f;
    auto& root = f.ctx.set_root<slikui::Column>().set_padding(10);
    auto& dz = root.add<slikui::DropZone>("Drop");
    f.frame();
    REQUIRE(f.has_font);
    const slikui::Rect r = dz.bounds;
    const slikui::Vec2 fill{r.x + 6, r.y + 6}; // inside, off the text
    const auto idle = f.pixel(fill.x, fill.y);
    // The dashed edge: some pixels along the top edge differ from the fill.
    int edge = 0;
    for (float x = r.x + 10; x < r.right() - 10; x += 1)
        edge += f.pixel(x, r.y) != f.pixel(x, r.y + 6) ? 1 : 0;
    CHECK(edge > 10 && edge < int(r.w - 20)); // dashes, not a solid line

    f.ctx.drag_files_over(dz.bounds.center());
    CHECK(dz.drag_over());
    f.frame();
    CHECK(f.pixel(fill.x, fill.y) != idle); // accent tint
    f.ctx.drag_files_end();
    f.frame();
    CHECK(f.pixel(fill.x, fill.y) == idle);
}
