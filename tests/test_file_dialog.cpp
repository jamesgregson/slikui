// tests/test_file_dialog.cpp - file choosers: ListView multi-select,
// FileBrowser multi-pick, show_file_dialog (FileBrowser fallback and host
// choosers via a fake host), Context::post, and the native chooser's
// platform-independent parts (command lines, filter specs, the POSIX
// chooser-process runner). The native dialogs themselves are not opened:
// they would wait for a user.
#include "test.hpp"

#include "slikui/backends/software/software.hpp"
#include "slikui/context.hpp"
#include "slikui/platform/native_file_dialog.hpp"
#include "slikui/text/default_font.hpp"
#include "slikui/widgets/all.hpp"

#include <chrono>
#include <cstdio>
#include <future>
#include <filesystem>
#include <memory>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

namespace {

using slikui::FileDialogMode;
using slikui::FileDialogOptions;

struct Fixture {
    slikui::software::Target target{480, 360};
    slikui::software::Sink sink{target};
    slikui::Context ctx{sink};
    bool has_font = false;

    Fixture() {
        ctx.set_frame_size({480, 360});
        has_font = ctx.load_font_memory(slikui::text::default_font_data(),
                                        slikui::text::default_font_size());
    }
    void frame() { ctx.tick(slikui::Time{0.5, 0.016}); ctx.render(); }

    slikui::Event mouse(slikui::Event::Type t, slikui::Vec2 p, std::uint32_t mods = 0) {
        slikui::Event e{};
        e.type = t;
        e.pos = p;
        e.button = slikui::MouseLeft;
        e.mods = mods;
        return e;
    }
    void click(slikui::Vec2 p, std::uint32_t mods = 0) {
        ctx.handle(mouse(slikui::Event::Type::MousePress, p, mods));
        ctx.handle(mouse(slikui::Event::Type::MouseRelease, p, mods));
    }
    void key(slikui::Key k, std::uint32_t mods = 0) {
        slikui::Event e{};
        e.type = slikui::Event::Type::KeyPress;
        e.key = k;
        e.mods = mods;
        ctx.handle(e);
    }
};

slikui::Vec2 row_point(slikui::ListView& l, size_t i) {
    slikui::Rect r = l.row_rect(i);
    return {r.x + 20, r.center().y};
}

bool same_path(const std::string& a, const std::string& b) {
    return std::filesystem::path(a).lexically_normal() ==
           std::filesystem::path(b).lexically_normal();
}

// A temp folder of empty files (and sub/), removed on scope exit.
struct TempDir {
    std::string dir;
    explicit TempDir(const char* name, std::vector<const char*> files) {
        dir = (std::filesystem::temp_directory_path() / name).generic_string();
        std::filesystem::remove_all(dir);
        std::filesystem::create_directories(dir + "/sub");
        for (const char* f : files)
            if (std::FILE* fp = std::fopen((dir + "/" + f).c_str(), "wb")) std::fclose(fp);
    }
    ~TempDir() { std::filesystem::remove_all(dir); }
    std::string operator/(const char* f) const { return dir + "/" + f; }
};

} // namespace

// ---------------------------------------------------------------------------
// ListView multi-select
// ---------------------------------------------------------------------------
TEST(listview_multi_select_mouse) {
    Fixture f;
    auto& root = f.ctx.set_root<slikui::Column>();
    auto& list = root.add<slikui::ListView>();
    list.set_items({"a", "b", "c", "d", "e"}).set_multi_select(true);
    int changes = 0, activations = 0;
    std::vector<size_t> last;
    list.on_selection_change([&](std::vector<size_t> s) { ++changes; last = s; });
    list.on_activate([&](size_t) { ++activations; });
    f.frame();
    REQUIRE(f.has_font);

    f.click(row_point(list, 1));
    CHECK(list.selection() == std::vector<size_t>{1});
    f.click(row_point(list, 3), slikui::ModCtrl); // toggle on
    CHECK(list.selection() == (std::vector<size_t>{1, 3}));
    CHECK(list.selected() == 3);
    CHECK(last == list.selection());
    f.click(row_point(list, 0), slikui::ModShift); // range from 3 (the anchor)
    CHECK(list.selection() == (std::vector<size_t>{0, 1, 2, 3}));
    f.click(row_point(list, 2), slikui::ModSuper); // Cmd toggles off
    CHECK(list.selection() == (std::vector<size_t>{0, 1, 3}));
    CHECK(list.is_selected(1) && !list.is_selected(2));
    // Shift+Ctrl adds the range to what is there: anchor 2 -> 4.
    f.click(row_point(list, 4), slikui::ModShift | slikui::ModCtrl);
    CHECK(list.selection() == (std::vector<size_t>{0, 1, 2, 3, 4}));
    CHECK(changes == 5);
    CHECK(activations == 0); // a modified click never activates

    // A plain click collapses to one row.
    f.click(row_point(list, 2));
    CHECK(list.selection() == std::vector<size_t>{2});
    // Turning multi-select off keeps the lead.
    f.click(row_point(list, 4), slikui::ModCtrl);
    list.set_multi_select(false);
    CHECK(list.selection() == std::vector<size_t>{4});
}

TEST(listview_multi_select_keys) {
    Fixture f;
    auto& root = f.ctx.set_root<slikui::Column>();
    auto& list = root.add<slikui::ListView>();
    list.set_items({"a", "b", "c", "d", "e"}).set_multi_select(true);
    f.frame();
    f.ctx.set_focus(&list);

    f.key(slikui::Key::Down); // first row
    f.key(slikui::Key::Down, slikui::ModShift);
    f.key(slikui::Key::Down, slikui::ModShift);
    CHECK(list.selection() == (std::vector<size_t>{0, 1, 2}));
    f.key(slikui::Key::Up, slikui::ModShift); // the range shrinks back
    CHECK(list.selection() == (std::vector<size_t>{0, 1}));
    f.key(slikui::Key::End, slikui::ModShift);
    CHECK(list.selection() == (std::vector<size_t>{0, 1, 2, 3, 4}));
    f.key(slikui::Key::Up); // unmodified: one row
    CHECK(list.selection() == std::vector<size_t>{3});
    f.key(slikui::Key::A, slikui::ModCtrl);
    CHECK(list.selection().size() == 5);
    CHECK(list.selected() == 3);

    // Single-select: Shift+move just moves, Ctrl+A does nothing.
    list.set_multi_select(false);
    f.key(slikui::Key::Down, slikui::ModShift);
    CHECK(list.selection() == std::vector<size_t>{4});
    f.key(slikui::Key::A, slikui::ModCtrl);
    CHECK(list.selection() == std::vector<size_t>{4});
}

TEST(listview_set_selection) {
    slikui::ListView list;
    list.set_items({"a", "b", "c"});
    int changes = 0;
    list.on_selection_change([&](std::vector<size_t>) { ++changes; });
    // Single-select keeps the last row given.
    list.set_selection({0, 2}, true);
    CHECK(list.selection() == std::vector<size_t>{2});
    CHECK(list.selected() == 2);
    CHECK(changes == 1);
    list.set_multi_select(true);
    list.set_selection({0, 2, 9}, true); // 9 is out of range
    CHECK(list.selection() == (std::vector<size_t>{0, 2}));
    CHECK(changes == 2);
    list.set_selection({0, 2}, true); // unchanged: no callback
    CHECK(changes == 2);
    list.set_selected(1); // one row again
    CHECK(list.selection() == std::vector<size_t>{1});
    list.set_selected(-1);
    CHECK(list.selection().empty());
}

// ---------------------------------------------------------------------------
// FileBrowser multi-pick
// ---------------------------------------------------------------------------
TEST(filebrowser_multiple_picks) {
    TempDir t("slikui_fd_multi", {"a.png", "b.png", "c.txt"});
    slikui::FileBrowser fb(slikui::FileBrowser::Mode::Open);
    fb.set_path(t.dir).set_multiple(true);
    CHECK(fb.multiple());
    // entries: "..", "sub/", "a.png", "b.png", "c.txt"
    // The field follows the list at the next tick or read (as single-select).
    auto field = [&] {
        (void)fb.selections();
        return fb.name_field().text();
    };
    fb.list().set_selection({1, 2, 4}); // a folder and two files
    CHECK(field() == "\"a.png\" \"c.txt\"");
    auto sel = fb.selections();
    REQUIRE(sel.size() == 2);
    CHECK(same_path(sel[0], t / "a.png"));
    CHECK(same_path(sel[1], t / "c.txt"));
    CHECK(same_path(fb.selection(), t / "a.png")); // the first

    // One file: unquoted. Only folders: the list's names go away.
    fb.list().set_selection({3});
    CHECK(field() == "b.png");
    fb.list().set_selection({1});
    CHECK(field().empty());
    CHECK(fb.selections().empty());

    // Typed quoted names count too.
    fb.name_field().set_text("\"b.png\" \"new one.png\"");
    sel = fb.selections();
    REQUIRE(sel.size() == 2);
    CHECK(same_path(sel[1], t / "new one.png"));

    std::vector<std::string> many;
    std::string one;
    fb.on_pick_many([&](std::vector<std::string> p) { many = std::move(p); });
    fb.on_pick([&](std::string p) { one = std::move(p); });
    fb.list().set_selection({2, 3});
    CHECK(fb.commit());
    CHECK(many.size() == 2);
    CHECK(same_path(one, t / "a.png"));

    // Multiple applies to Open only.
    slikui::FileBrowser save(slikui::FileBrowser::Mode::Save);
    save.set_multiple(true);
    CHECK(!save.multiple());
    CHECK(!save.list().multi_select());
}

TEST(filebrowser_multiple_mouse) {
    Fixture f;
    TempDir t("slikui_fd_multi_mouse", {"a.png", "b.png", "c.png"});
    f.ctx.set_root<slikui::Column>();
    auto fb = std::make_unique<slikui::FileBrowser>(slikui::FileBrowser::Mode::Open);
    fb->set_path(t.dir).set_multiple(true);
    auto& ref = static_cast<slikui::FileBrowser&>(f.ctx.open_dialog(std::move(fb)));
    f.frame();
    REQUIRE(f.has_font);
    auto& list = ref.list();
    auto show = [&](size_t i) {
        ref.list_scroll().scroll_to(list.row_rect(i));
        f.frame();
    };
    show(2);
    f.click(row_point(list, 2));
    CHECK(ref.name_field().text() == "a.png");
    show(4);
    f.click(row_point(list, 4), slikui::ModCtrl);
    CHECK(ref.name_field().text() == "\"a.png\" \"c.png\"");
    show(3);
    f.click(row_point(list, 3), slikui::ModShift); // anchor 4 -> 3
    CHECK(ref.name_field().text() == "\"b.png\" \"c.png\"");
    // Ctrl-clicking a file off leaves the other.
    f.click(row_point(list, 3), slikui::ModCtrl);
    CHECK(ref.name_field().text() == "c.png");
}

// ---------------------------------------------------------------------------
// show_file_dialog: the FileBrowser fallback
// ---------------------------------------------------------------------------
TEST(show_file_dialog_without_host_opens_filebrowser) {
    Fixture f;
    TempDir t("slikui_fd_fallback", {"a.png", "b.jpg", "c.txt"});
    f.ctx.set_root<slikui::Column>();
    int calls = 0;
    std::vector<std::string> got{"sentinel"};
    FileDialogOptions o;
    o.title = "Pick images";
    o.start_dir = t.dir;
    o.filters = {{"Images", {"*.png", "*.jpg"}}};
    o.multiple = true;
    slikui::FileBrowser* fb = slikui::show_file_dialog(f.ctx, o, [&](std::vector<std::string> p) {
        ++calls;
        got = std::move(p);
    });
    REQUIRE(fb != nullptr);
    CHECK(f.ctx.dialog_count() == 1);
    CHECK(fb->modal());
    CHECK(fb->title() == "Pick images");
    CHECK(same_path(fb->path(), t.dir));
    CHECK(fb->filters() == (std::vector<std::string>{"*.png", "*.jpg"}));
    CHECK(fb->multiple());
    f.frame();

    // Cancelling (the X) answers with nothing, once.
    f.click(fb->close_button().bounds.center());
    f.frame();
    CHECK(calls == 1);
    CHECK(got.empty());
    CHECK(f.ctx.dialog_count() == 0);

    // Picking answers with the paths, once (the close after it is silent).
    calls = 0;
    fb = slikui::show_file_dialog(f.ctx, o, [&](std::vector<std::string> p) {
        ++calls;
        got = std::move(p);
    });
    REQUIRE(fb != nullptr);
    fb->list().set_selection({2, 3}); // "..", "sub/", "a.png", "b.jpg"
    CHECK(fb->commit());
    f.frame();
    CHECK(calls == 1);
    REQUIRE(got.size() == 2);
    CHECK(same_path(got[0], t / "a.png"));
    CHECK(same_path(got[1], t / "b.jpg"));

    // Save: the suggested name is in the field.
    FileDialogOptions s;
    s.mode = FileDialogMode::Save;
    s.start_dir = t.dir;
    s.default_name = "out.png";
    fb = slikui::show_file_dialog(f.ctx, s, nullptr); // a null callback is fine
    REQUIRE(fb != nullptr);
    CHECK(fb->name_field().text() == "out.png");
    CHECK(same_path(fb->selection(), t / "out.png"));
    CHECK(fb->commit());
}

// ---------------------------------------------------------------------------
// show_file_dialog: host choosers
// ---------------------------------------------------------------------------
TEST(context_post_runs_in_tick) {
    Fixture f;
    f.ctx.set_root<slikui::Column>();
    std::vector<int> order;
    f.ctx.post([&] {
        order.push_back(1);
        f.ctx.post([&] { order.push_back(2); }); // same tick
    });
    std::thread([&] { f.ctx.post([&] { order.push_back(3); }); }).join();
    CHECK(order.empty());
    f.frame();
    CHECK(order == (std::vector<int>{1, 3, 2}));
    f.frame();
    CHECK(order.size() == 3); // ran once
}

TEST(context_post_survives_a_throwing_function) {
    Fixture f;
    f.ctx.set_root<slikui::Column>();
    std::vector<int> order;
    f.ctx.post([&] { order.push_back(1); });
    f.ctx.post([] { throw std::runtime_error("boom"); });
    f.ctx.post([&] { order.push_back(3); });
    bool threw = false;
    try {
        f.frame();
    } catch (const std::runtime_error&) {
        threw = true;
    }
    CHECK(threw);
    CHECK(order == std::vector<int>{1});
    f.frame(); // the rest runs now
    CHECK(order == (std::vector<int>{1, 3}));
}

// A host that throws: the error leaves tick, and the request is a cancel.
TEST(show_file_dialog_host_throws) {
    Fixture f;
    f.ctx.set_root<slikui::Column>();
    f.ctx.set_file_dialog_host([](const FileDialogOptions&, slikui::FileDialogDone) -> bool {
        throw std::runtime_error("host bug");
    });
    int calls = 0;
    std::vector<std::string> got{"x"};
    slikui::show_file_dialog(f.ctx, {}, [&](std::vector<std::string> p) {
        ++calls;
        got = std::move(p);
    });
    bool threw = false;
    try {
        f.frame();
    } catch (const std::runtime_error&) {
        threw = true;
    }
    CHECK(threw);
    CHECK(!f.ctx.host_dialog_open());
    f.frame();
    CHECK(calls == 1);
    CHECK(got.empty());
    f.frame();
    CHECK(calls == 1);
}

TEST(show_file_dialog_host_is_deferred_and_blocks_input) {
    Fixture f;
    auto& root = f.ctx.set_root<slikui::Column>();
    auto& field = root.add<slikui::TextField>();
    auto& open = root.add<slikui::Button>("Open");
    std::vector<FileDialogOptions> seen;
    slikui::FileDialogDone host_done;
    f.ctx.set_file_dialog_host([&](const FileDialogOptions& o, slikui::FileDialogDone d) {
        seen.push_back(o);
        host_done = std::move(d); // answered later
        return true;
    });
    int calls = 0, clicks = 0;
    std::vector<std::string> got;
    open.on_click([&] {
        ++clicks;
        FileDialogOptions o;
        o.mode = FileDialogMode::Save;
        o.default_name = "x.txt";
        o.filters = {{"Text", {"*.txt"}}};
        slikui::FileBrowser* fb = slikui::show_file_dialog(f.ctx, o, [&](std::vector<std::string> p) {
            ++calls;
            got = std::move(p);
        });
        CHECK(fb == nullptr); // a host: nothing opened here
    });
    f.frame();
    f.ctx.set_focus(&field);

    // Clicked inside handle(): the host is not called yet.
    f.click(open.bounds.center());
    CHECK(clicks == 1);
    CHECK(seen.empty());
    CHECK(!f.ctx.host_dialog_open());
    f.frame();
    REQUIRE(seen.size() == 1);
    CHECK(seen[0].mode == FileDialogMode::Save);
    CHECK(seen[0].default_name == "x.txt");
    CHECK(seen[0].filters.size() == 1 && seen[0].filters[0].patterns[0] == "*.txt");
    CHECK(f.ctx.dialog_count() == 0); // no FileBrowser
    // The chooser took the user: input state reset, app input blocked.
    CHECK(f.ctx.host_dialog_open());
    CHECK(f.ctx.focused() == nullptr);
    CHECK(f.ctx.wants_keyboard());
    CHECK(f.ctx.wants_mouse({1, 1}));
    f.click(open.bounds.center());
    CHECK(clicks == 1);

    // Answered: delivered at the next tick, then input flows again.
    host_done({"/tmp/x.txt"});
    host_done({"/tmp/again.txt"}); // a second answer is ignored
    CHECK(calls == 0);
    f.frame();
    CHECK(calls == 1);
    CHECK(got == std::vector<std::string>{"/tmp/x.txt"});
    CHECK(!f.ctx.host_dialog_open());
    f.click(open.bounds.center());
    CHECK(clicks == 2);
    f.frame();
    CHECK(seen.size() == 2);
    host_done = nullptr; // dropped uncalled: a cancel
    f.frame();
    CHECK(calls == 2);
    CHECK(got.empty());
    CHECK(!f.ctx.host_dialog_open());
}

TEST(show_file_dialog_host_answers_synchronously_or_from_a_thread) {
    Fixture f;
    f.ctx.set_root<slikui::Column>();
    bool threaded = false;
    f.ctx.set_file_dialog_host([&](const FileDialogOptions&, slikui::FileDialogDone d) {
        if (threaded) std::thread([d] { d({"/from/thread"}); }).join();
        else d({"/blocking"}); // a blocking chooser answers before returning
        return true;
    });
    std::vector<std::string> got;
    slikui::show_file_dialog(f.ctx, {}, [&](std::vector<std::string> p) { got = std::move(p); });
    f.frame(); // runs the host and delivers in the same tick
    CHECK(got == std::vector<std::string>{"/blocking"});
    CHECK(!f.ctx.host_dialog_open());
    threaded = true;
    slikui::show_file_dialog(f.ctx, {}, [&](std::vector<std::string> p) { got = std::move(p); });
    f.frame();
    CHECK(got == std::vector<std::string>{"/from/thread"});
}

TEST(show_file_dialog_host_declines_falls_back) {
    Fixture f;
    TempDir t("slikui_fd_decline", {"a.png"});
    f.ctx.set_root<slikui::Column>();
    int asked = 0;
    f.ctx.set_file_dialog_host([&](const FileDialogOptions&, slikui::FileDialogDone d) {
        ++asked;
        (void)d; // declined: never called, and no cancel is delivered
        return false;
    });
    int calls = 0;
    FileDialogOptions o;
    o.start_dir = t.dir;
    CHECK(slikui::show_file_dialog(f.ctx, o, [&](std::vector<std::string>) { ++calls; }) == nullptr);
    f.frame();
    CHECK(asked == 1);
    CHECK(f.ctx.dialog_count() == 1); // the FileBrowser
    CHECK(!f.ctx.host_dialog_open());
    f.frame();
    CHECK(calls == 0);
    f.key(slikui::Key::Escape); // closes the topmost dialog
    f.frame();
    CHECK(calls == 1);
}

TEST(show_file_dialog_host_outlives_context) {
    slikui::FileDialogDone late;
    int calls = 0;
    {
        Fixture f;
        f.ctx.set_root<slikui::Column>();
        f.ctx.set_file_dialog_host([&](const FileDialogOptions&, slikui::FileDialogDone d) {
            late = std::move(d);
            return true;
        });
        slikui::show_file_dialog(f.ctx, {}, [&](std::vector<std::string>) { ++calls; });
        f.frame();
        CHECK(f.ctx.host_dialog_open());
        f.ctx.clear_tree(); // drops the app callback
        CHECK(!f.ctx.host_dialog_open());
    }
    late({"/too/late"}); // the Context is gone: nothing happens
    late = nullptr;
    CHECK(calls == 0);
}

// ---------------------------------------------------------------------------
// filter_extensions (native choosers filter by extension)
// ---------------------------------------------------------------------------
TEST(file_filter_extensions) {
    using V = std::vector<std::string>;
    auto ext = [](std::vector<std::string> pats) {
        return slikui::filter_extensions({"x", std::move(pats)});
    };
    CHECK(ext({"*.png", "*.jpg"}) == (V{"png", "jpg"}));
    CHECK(ext({"*.png", "*.png"}) == V{"png"});            // deduplicated
    CHECK(ext({"*.tar.gz"}) == V{"tar.gz"});
    CHECK(ext({"data_*.csv", "notes.txt"}) == (V{"csv", "txt"})); // widened
    CHECK(ext({"a.b*.c"}) == V{"c"});
    CHECK(ext({"*.png", "*"}) == V{"*"});   // any pattern meaning every file
    CHECK(ext({"*.*"}) == V{"*"});
    CHECK(ext({"Makefile"}) == V{"*"});
    CHECK(ext({"*.?pp"}) == V{"*"});
    CHECK(ext({"*."}) == V{"*"});
    CHECK(ext({}) == V{"*"});
}

// ---------------------------------------------------------------------------
// native_file_dialog.hpp: the parts that need no user
// ---------------------------------------------------------------------------
namespace {
FileDialogOptions native_opts(FileDialogMode m) {
    FileDialogOptions o;
    o.mode = m;
    o.title = "Pick";
    o.start_dir = "/data";
    o.filters = {{"Images", {"*.png", "*.jpg"}}, {"", {"*.txt"}}};
    return o;
}
} // namespace

TEST(native_dialog_zenity_args) {
    using V = std::vector<std::string>;
    namespace d = slikui::native::detail;
    auto o = native_opts(FileDialogMode::Open);
    o.multiple = true;
    CHECK(d::zenity_args(o) == (V{"zenity", "--file-selection", "--title=Pick", "--multiple",
                                  "--separator=\n", "--filename=/data/",
                                  "--file-filter=Images | *.png *.jpg",
                                  "--file-filter=*.txt | *.txt"}));
    auto s = native_opts(FileDialogMode::Save);
    s.default_name = "out.png";
    CHECK(d::zenity_args(s) == (V{"zenity", "--file-selection", "--title=Pick", "--save",
                                  "--filename=/data/out.png",
                                  "--file-filter=Images | *.png *.jpg",
                                  "--file-filter=*.txt | *.txt"}));
    auto f = native_opts(FileDialogMode::Folder);
    f.multiple = true; // Open only
    CHECK(d::zenity_args(f) ==
          (V{"zenity", "--file-selection", "--title=Pick", "--directory", "--filename=/data/"}));
    CHECK(d::zenity_args({}) == (V{"zenity", "--file-selection"}));
}

TEST(native_dialog_kdialog_args) {
    using V = std::vector<std::string>;
    namespace d = slikui::native::detail;
    auto o = native_opts(FileDialogMode::Open);
    o.multiple = true;
    CHECK(d::kdialog_args(o, 0x2a00005) ==
          (V{"kdialog", "--title", "Pick", "--attach", "44040197", "--getopenfilename", "/data",
             "*.png *.jpg|Images\n*.txt|*.txt", "--multiple", "--separate-output"}));
    auto s = native_opts(FileDialogMode::Save);
    s.default_name = "out.png";
    s.title.clear();
    s.filters.clear();
    CHECK(d::kdialog_args(s) == (V{"kdialog", "--getsavefilename", "/data/out.png"}));
    CHECK(d::kdialog_args(native_opts(FileDialogMode::Folder)) ==
          (V{"kdialog", "--title", "Pick", "--getexistingdirectory", "/data"}));
    CHECK(d::kdialog_args({}) == (V{"kdialog", "--getopenfilename", "."}));
}

TEST(native_dialog_filters_and_paths) {
    namespace d = slikui::native::detail;
    using V = std::vector<std::string>;
    auto o = native_opts(FileDialogMode::Open);
    auto specs = d::windows_filter_specs(o);
    REQUIRE(specs.size() == 2);
    CHECK(specs[0].first == "Images" && specs[0].second == "*.png;*.jpg");
    CHECK(specs[1].first == "*.txt" && specs[1].second == "*.txt");
    CHECK(d::windows_filter_specs(native_opts(FileDialogMode::Folder)).empty());
    CHECK(d::default_extension(o) == "png");
    CHECK(d::all_extensions(o) == (V{"png", "jpg", "txt"}));
    o.filters.push_back({"All", {"*"}});
    CHECK(d::all_extensions(o).empty()); // any file: no restriction
    CHECK(d::default_extension(FileDialogOptions{}).empty());

    auto s = native_opts(FileDialogMode::Save);
    CHECK(d::start_location(s) == "/data");
    s.default_name = "a.txt";
    CHECK(d::start_location(s) == "/data/a.txt");
    s.start_dir = "C:\\work\\";
    CHECK(d::start_location(s) == "C:\\work\\a.txt");
    s.start_dir.clear();
    CHECK(d::start_location(s) == "a.txt");

    CHECK(d::split_lines("/a b\n/c\r\n\n") == (V{"/a b", "/c"}));
    CHECK(d::split_lines("").empty());
    CHECK(d::split_lines("/one") == V{"/one"});
    CHECK(slikui::native::has_file_dialog_host());
}

#ifdef SLIKUI_NATIVE_DIALOG_POSIX
// The zenity/kdialog runner, with /bin/sh standing in for the chooser.
TEST(native_dialog_chooser_process) {
    namespace d = slikui::native::detail;
    using V = std::vector<std::string>;
    CHECK(!d::find_in_path("sh").empty());
    CHECK(d::find_in_path("slikui-no-such-program").empty());
    auto run = [](V argv, V* out) {
        auto got = std::make_shared<std::promise<V>>();
        bool started = d::run_chooser_process(argv, [got](V p) { got->set_value(std::move(p)); });
        if (!started) return false;
        auto f = got->get_future();
        if (f.wait_for(std::chrono::seconds(10)) != std::future_status::ready) return false;
        *out = f.get();
        return true;
    };
    V out;
    CHECK(run({"/bin/sh", "-c", "printf '/a b\\n/c\\n'; echo noise >&2"}, &out));
    CHECK(out == (V{"/a b", "/c"}));
    CHECK(run({"sh", "-c", "echo /x; exit 1"}, &out)); // looked up on PATH
    CHECK(out.empty()); // a non-zero exit is a cancel
    CHECK(!d::run_chooser_process({"/no/such/chooser"}, [](V) {}));
    CHECK(!d::run_chooser_process({}, [](V) {}));
}

// End to end: a host answering from its own thread, through the Context.
TEST(native_dialog_process_host_through_context) {
    namespace d = slikui::native::detail;
    Fixture f;
    f.ctx.set_root<slikui::Column>();
    f.ctx.set_file_dialog_host([](const FileDialogOptions&, slikui::FileDialogDone done) {
        return d::run_chooser_process({"/bin/sh", "-c", "echo /picked/file"}, done);
    });
    std::vector<std::string> got;
    bool answered = false;
    slikui::show_file_dialog(f.ctx, {}, [&](std::vector<std::string> p) {
        answered = true;
        got = std::move(p);
    });
    for (int i = 0; i < 1000 && !answered; ++i) {
        f.frame();
        if (!answered) std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    CHECK(answered);
    CHECK(got == std::vector<std::string>{"/picked/file"});
    CHECK(!f.ctx.host_dialog_open());
}
#endif
