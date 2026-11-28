// tests/test_shells.cpp - Phase D: dialogs (floating layer, modal trap,
// drag, close), MessageBox, GroupBox, SearchBox, StatusBar, Toast, LogView,
// FileBrowser, ImageView, CompareView, cursor-shape requests.
#include "test.hpp"

#include "slikui/backends/software/software.hpp"
#include "slikui/context.hpp"
#include "slikui/text/default_font.hpp"
#include "slikui/widgets/all.hpp"

#include <algorithm>
#include <memory>

namespace {

struct Fixture {
    slikui::software::Target target{320, 240};
    slikui::software::Sink sink{target};
    slikui::Context ctx{sink};
    bool has_font = false;
    std::vector<slikui::Cursor> cursors;

    Fixture() {
        ctx.set_frame_size({320, 240});
        has_font = ctx.load_font_memory(slikui::text::default_font_data(),
                                        slikui::text::default_font_size());
        ctx.set_cursor_host([&](slikui::Cursor c) { cursors.push_back(c); });
    }

    void frame() { ctx.tick(slikui::Time{0.5, 0.016}); ctx.render(); }

    slikui::Event mouse(slikui::Event::Type t, float x, float y,
                        int button = slikui::MouseLeft) {
        slikui::Event e{};
        e.type = t;
        e.pos = {x, y};
        e.button = button;
        return e;
    }
    void click(float x, float y, int button = slikui::MouseLeft) {
        ctx.handle(mouse(slikui::Event::Type::MousePress, x, y, button));
        ctx.handle(mouse(slikui::Event::Type::MouseRelease, x, y, button));
    }
    void move(float x, float y) {
        ctx.handle(mouse(slikui::Event::Type::MouseMove, x, y));
    }
    slikui::Event key(slikui::Key k, std::uint32_t mods = 0) {
        slikui::Event e{};
        e.type = slikui::Event::Type::KeyPress;
        e.key = k;
        e.mods = mods;
        return e;
    }
    slikui::Event text(unsigned cp) {
        slikui::Event e{};
        e.type = slikui::Event::Type::TextInput;
        e.codepoint = cp;
        return e;
    }
    std::uint32_t pixel(float x, float y) const {
        // Software target renders at 1x here (no sink scale).
        int px = int(x), py = int(y);
        return target.data()[std::size_t(py) * target.width() + std::size_t(px)];
    }
};

} // namespace

// ---------------------------------------------------------------------------
// Dialog layer: open/close, below popups, drag, modal trap
// ---------------------------------------------------------------------------
TEST(dialog_open_close_and_layering) {
    Fixture f;
    auto& root = f.ctx.set_root<slikui::Column>();
    root.add<slikui::Button>("app");
    f.frame();
    REQUIRE(f.has_font);

    auto dlg = std::make_unique<slikui::Dialog>("Tools");
    dlg->content().add<slikui::Label>("Body");
    auto& ref = *dlg;
    f.ctx.open_dialog(std::move(dlg));
    f.frame();
    CHECK(f.ctx.dialog_count() == 1);
    CHECK(ref.bounds.w > 60 && ref.bounds.h > 40);
    // Default position is centered.
    CHECK(std::fabs(ref.bounds.center().x - 160.f) < 2.f);

    // The dialog paints ABOVE the app: its body pixel differs from bare bg.
    f.frame();
    CHECK(f.pixel(ref.bounds.x + 6, ref.bounds.y + ref.bounds.h - 6) !=
          f.pixel(5, 235));

    // Escape closes it (dialogs unwind first).
    f.ctx.handle(f.key(slikui::Key::Escape));
    CHECK(f.ctx.dialog_count() == 0);

    // The close X button closes too.
    auto dlg2 = std::make_unique<slikui::Dialog>("Second");
    auto& ref2 = f.ctx.open_dialog(std::move(dlg2));
    f.frame();
    auto& close_btn = *ref2.children[0]->children[2];
    f.click(close_btn.bounds.center().x, close_btn.bounds.center().y);
    CHECK(f.ctx.dialog_count() == 0);
}

TEST(dialog_drag_moves) {
    Fixture f;
    auto& root = f.ctx.set_root<slikui::Column>();
    auto dlg = std::make_unique<slikui::Dialog>("Tools");
    dlg->content().add<slikui::Label>("Body");
    auto& ref = f.ctx.open_dialog(std::move(dlg));
    f.frame();
    REQUIRE(f.has_font);

    float x0 = ref.bounds.x, y0 = ref.bounds.y;
    auto& bar = *ref.children[0];
    // Press on the title bar (not on the close button at its right end).
    f.ctx.handle(f.mouse(slikui::Event::Type::MousePress, bar.bounds.x + 10,
                         bar.bounds.center().y));
    f.ctx.handle(f.mouse(slikui::Event::Type::MouseMove, bar.bounds.x + 50,
                         bar.bounds.center().y + 20));
    f.ctx.handle(f.mouse(slikui::Event::Type::MouseRelease, bar.bounds.x + 50,
                         bar.bounds.center().y + 20));
    f.frame();
    CHECK(ref.bounds.x == x0 + 40);
    CHECK(ref.bounds.y == y0 + 20);
}

TEST(modal_dialog_traps_presses_and_dims) {
    Fixture f;
    auto& root = f.ctx.set_root<slikui::Column>();
    int clicks = 0;
    root.add<slikui::Button>("app").on_click([&] { clicks++; });
    f.frame();
    REQUIRE(f.has_font);

    auto dlg = std::make_unique<slikui::MessageBox>("Confirm", "Delete item?");
    dlg->set_modal(true);
    int picked = 0;
    dlg->add_button("Delete", [&] { picked = 1; });
    dlg->add_button("Cancel", [&] { picked = 2; });
    auto& ref = f.ctx.open_dialog(std::move(dlg));
    f.frame();

    // Clicking the app button does nothing (trapped by the modal).
    f.click(60, 40);
    CHECK(clicks == 0);

    // Pressing a message-box button runs the action and closes.
    auto& del = *ref.children[1]->children[1]->children[0]; // content>buttons>Delete
    f.click(del.bounds.center().x, del.bounds.center().y);
    CHECK(picked == 1);
    CHECK(clicks == 0);
    CHECK(f.ctx.dialog_count() == 0);
}

// ---------------------------------------------------------------------------
// Popups opened over dialogs (Dropdown in a modal, Escape order, Tab scope)
// ---------------------------------------------------------------------------
namespace {
// A modal dialog holding a Dropdown whose list is taller than the space
// left under the dialog, so it overlaps the dialog AND hangs past its edge.
struct DropdownDialog {
    slikui::Dialog* dialog = nullptr;
    slikui::Dropdown* dropdown = nullptr;
    explicit DropdownDialog(Fixture& f) {
        auto dlg = std::make_unique<slikui::Dialog>("Pick");
        dlg->set_modal(true);
        dropdown = &dlg->content().add<slikui::Dropdown>();
        dropdown->set_items({"one", "two", "three", "four", "five", "six"});
        dlg->content().add<slikui::Label>("below the dropdown");
        dialog = static_cast<slikui::Dialog*>(&f.ctx.open_dialog(std::move(dlg)));
        f.frame();
    }
    void open(Fixture& f) {
        slikui::Vec2 c = dropdown->bounds.center();
        f.click(c.x, c.y);
        f.frame();
    }
};
} // namespace

TEST(dropdown_in_modal_dialog_paints_and_clicks_above_it) {
    Fixture f;
    f.ctx.set_root<slikui::Column>().add<slikui::Button>("app");
    f.frame();
    REQUIRE(f.has_font);
    DropdownDialog d(f);
    const slikui::Rect dlg = d.dialog->bounds;

    // A point covered by both the dialog and (once open) the list.
    // Row 0 is selected, so the list shows the accent highlight there.
    const float px = d.dropdown->bounds.x + 12;
    const float py = d.dropdown->bounds.bottom() + 14;
    REQUIRE(dlg.contains({px, py}));
    d.dropdown->set_selected(0);
    f.frame();
    auto before = f.pixel(px, py);

    d.open(f);
    REQUIRE(f.ctx.popup_count() == 1);
    const slikui::Rect list = f.ctx.popup(0)->bounds;
    REQUIRE(list.contains({px, py}));
    REQUIRE(list.bottom() > dlg.bottom() + 10); // hangs past the dialog

    // The list paints over the dialog (it used to be hidden under it)...
    CHECK(f.pixel(px, py) != before);
    // ...and above the modal dim: its pixels
    // inside the dialog area match its (undimmed) pixels past the dialog's
    // edge. Under a dialog it would show the dialog body there instead.
    CHECK(f.pixel(list.x + 3, list.bottom() - 3) == f.pixel(list.x + 3, py));

    // A row below the dialog's edge is clickable despite the modal trap.
    f.click(list.center().x, list.bottom() - 10);
    CHECK(d.dropdown->selected() == 5);
    CHECK(f.ctx.popup_count() == 0);
    CHECK(f.ctx.dialog_count() == 1);

    // A row over the dialog gets the click too (not the dialog beneath).
    d.open(f);
    const slikui::Rect list2 = f.ctx.popup(0)->bounds;
    f.click(list2.center().x, list2.y + 10);
    CHECK(d.dropdown->selected() == 0);
}

TEST(popup_over_modal_closes_on_backdrop_press_and_escape_first) {
    Fixture f;
    int clicks = 0;
    f.ctx.set_root<slikui::Column>().add<slikui::Button>("app").on_click(
        [&] { ++clicks; });
    f.frame();
    REQUIRE(f.has_font);
    DropdownDialog d(f);

    // Pressing the dimmed backdrop closes the list, not the dialog, and
    // does not reach the app.
    d.open(f);
    REQUIRE(f.ctx.popup_count() == 1);
    f.click(3, 3);
    CHECK(f.ctx.popup_count() == 0);
    CHECK(f.ctx.dialog_count() == 1);
    CHECK(clicks == 0);

    // Escape unwinds the list first, then the dialog.
    d.open(f);
    REQUIRE(f.ctx.popup_count() == 1);
    f.ctx.handle(f.key(slikui::Key::Escape));
    CHECK(f.ctx.popup_count() == 0);
    CHECK(f.ctx.dialog_count() == 1);
    f.ctx.handle(f.key(slikui::Key::Escape));
    CHECK(f.ctx.dialog_count() == 0);
}

TEST(opening_or_closing_a_dialog_closes_popups) {
    Fixture f;
    f.ctx.set_root<slikui::Column>().add<slikui::Label>("app");
    f.frame();
    REQUIRE(f.has_font);

    slikui::Menu menu;
    menu.add_item("Open", [] {});
    f.ctx.open_context_menu(menu, {20, 20});
    REQUIRE(f.ctx.popup_count() == 1);
    // A dialog opened while a menu is up would otherwise sit under it.
    f.ctx.open_dialog(std::make_unique<slikui::Dialog>("New"));
    CHECK(f.ctx.popup_count() == 0);
    f.frame();

    // A popup opened from inside the dialog leaves with it.
    f.ctx.close_dialog(*f.ctx.dialog(0));
    DropdownDialog d(f);
    d.open(f);
    REQUIRE(f.ctx.popup_count() == 1);
    f.ctx.close_dialog(*d.dialog);
    CHECK(f.ctx.popup_count() == 0);
    CHECK(f.ctx.dialog_count() == 0);
    f.frame();
}

TEST(modal_dialog_blocks_context_menus_behind_it) {
    Fixture f;
    auto& root = f.ctx.set_root<slikui::Column>();
    slikui::Menu menu;
    menu.add_item("Behind", [] {});
    root.add<slikui::Button>("app").set_context_menu(&menu);
    f.frame();
    REQUIRE(f.has_font);
    auto dlg = std::make_unique<slikui::MessageBox>("Confirm", "Sure?");
    dlg->set_modal(true);
    f.ctx.open_dialog(std::move(dlg));
    f.frame();

    f.click(10, 10, slikui::MouseRight); // the app button, under the dim
    CHECK(f.ctx.popup_count() == 0);
}

TEST(tab_focus_cycles_inside_modal_dialog) {
    Fixture f;
    auto& root = f.ctx.set_root<slikui::Column>();
    auto& behind = root.add<slikui::TextField>();
    f.frame();
    REQUIRE(f.has_font);
    // Focus targets visited by `n` Tabs (dialogs also hold their close X).
    auto tabs = [&](int n, std::uint32_t mods = 0) {
        std::vector<slikui::Widget*> seen;
        for (int i = 0; i < n; ++i) {
            f.ctx.handle(f.key(slikui::Key::Tab, mods));
            seen.push_back(f.ctx.focused());
        }
        return seen;
    };
    auto has = [](const std::vector<slikui::Widget*>& v, slikui::Widget* w) {
        return std::find(v.begin(), v.end(), w) != v.end();
    };

    // Non-modal: Tab reaches the tree and the dialog.
    auto dlg = std::make_unique<slikui::Dialog>("Fields");
    auto& a = dlg->content().add<slikui::TextField>();
    auto& ref = f.ctx.open_dialog(std::move(dlg));
    f.frame();
    auto seen = tabs(6);
    CHECK(has(seen, &behind));
    CHECK(has(seen, &a));
    f.ctx.close_dialog(ref);
    f.ctx.set_focus(&behind);

    // Modal: Tab (and Shift+Tab) stays inside the dialog.
    auto dlg2 = std::make_unique<slikui::Dialog>("Modal");
    dlg2->set_modal(true);
    auto& c = dlg2->content().add<slikui::TextField>();
    auto& e = dlg2->content().add<slikui::TextField>();
    auto& modal = f.ctx.open_dialog(std::move(dlg2));
    f.frame();
    seen = tabs(6);
    CHECK(has(seen, &c));
    CHECK(has(seen, &e));
    CHECK(!has(seen, &behind));
    for (auto* w : seen) {
        bool in_modal = false;
        for (auto* p = w; p; p = p->parent) in_modal |= p == &modal;
        CHECK(in_modal);
    }
    seen = tabs(6, slikui::ModShift);
    CHECK(!has(seen, &behind));
    CHECK(has(seen, &c));
}

// ---------------------------------------------------------------------------
// Toasts
// ---------------------------------------------------------------------------
TEST(toast_shows_and_expires) {
    Fixture f;
    auto& root = f.ctx.set_root<slikui::Column>();
    root.add<slikui::Label>("app");
    f.frame();
    REQUIRE(f.has_font);

    auto toast = std::make_unique<slikui::Toast>("Screenshot saved");
    toast->set_icon(slikui::Icon::Camera);
    f.ctx.push_toast(std::move(toast), 0.2); // expiry measured from the last tick
    f.frame();
    CHECK(f.ctx.toast_count() == 1);
    CHECK(f.ctx.popup_count() == 0); // toasts are their own layer
    // Toast sits in the bottom-right corner.
    auto& t = *f.ctx.toast(0);
    CHECK(t.bounds.right() > 290.f && t.bounds.bottom() > 220.f); // 12 px margin

    // After the expiry time it is gone (tick at now=1.0 > 0.5+0.2).
    f.ctx.tick(slikui::Time{1.0, 0.016});
    CHECK(f.ctx.toast_count() == 0);
}

TEST(toasts_stack_and_let_clicks_through) {
    Fixture f;
    auto& root = f.ctx.set_root<slikui::Column>();
    auto& under = root.add<slikui::Button>("under the toast");
    int clicks = 0;
    under.on_click([&] { ++clicks; });
    f.frame();
    REQUIRE(f.has_font);
    f.ctx.push_toast(std::make_unique<slikui::Toast>("first"), 5.0);
    f.ctx.push_toast(std::make_unique<slikui::Toast>("second"), 5.0);
    f.frame();
    REQUIRE(f.ctx.toast_count() == 2);
    // Newest at the bottom, older ones above it, no overlap.
    CHECK(f.ctx.toast(0)->bounds.bottom() <= f.ctx.toast(1)->bounds.y);

    // A click elsewhere reaches its widget and leaves the toasts alone.
    slikui::Vec2 c = under.bounds.center();
    f.ctx.handle(f.mouse(slikui::Event::Type::MousePress, c.x, c.y));
    f.ctx.handle(f.mouse(slikui::Event::Type::MouseRelease, c.x, c.y));
    CHECK(clicks == 1);
    CHECK(f.ctx.toast_count() == 2);

    // A click ON a toast passes through to what is under it.
    slikui::Rect tb = f.ctx.toast(1)->bounds;
    auto& host = f.ctx.set_root<slikui::Button>("fills the frame");
    int host_clicks = 0;
    host.on_click([&] { ++host_clicks; });
    f.frame();
    f.ctx.handle(f.mouse(slikui::Event::Type::MousePress, tb.center().x, tb.center().y));
    f.ctx.handle(f.mouse(slikui::Event::Type::MouseRelease, tb.center().x, tb.center().y));
    CHECK(host_clicks == 1);
}

// ---------------------------------------------------------------------------
// StatusBar / LogView / SearchBox / GroupBox
// ---------------------------------------------------------------------------
TEST(statusbar_transient_message) {
    Fixture f;
    auto& root = f.ctx.set_root<slikui::Column>();
    auto& bar = root.add<slikui::StatusBar>();
    bar.set_text("Ready");
    bar.add<slikui::ProgressBar>().set_value(.5f);
    f.frame();
    REQUIRE(f.has_font);
    CHECK(bar.bounds.h >= 20.f);

    bar.show_message("Rendering...", 1.0);
    f.frame();
    CHECK(bar.text() == "Ready"); // getter holds the base text

    // After the transient window passes, tick restores it (via the label).
    f.ctx.tick(slikui::Time{2.0, 0.016});
    f.frame();
    // Indirect check: show + expire + show again works without crash.
    bar.show_message("Done", 0.1);
    f.ctx.tick(slikui::Time{3.0, 0.016});
    f.ctx.tick(slikui::Time{3.2, 0.016});
    CHECK(bar.text() == "Ready");
}

TEST(logview_levels_and_tail) {
    Fixture f;
    auto& root = f.ctx.set_root<slikui::Column>();
    auto& log = root.add<slikui::LogView>();
    for (int i = 0; i < 40; ++i)
        log.log(i % 3 == 0 ? slikui::LogView::Level::Warning
                           : slikui::LogView::Level::Info,
                "line " + std::to_string(i));
    f.frame();
    REQUIRE(f.has_font);
    CHECK(log.line_count() == 40);
    CHECK(log.bounds.h >= 100.f);

    // The tail is visible: bright text ink exists somewhere in the view
    // (info lines render in the near-white text color over the dark bg).
    int bright = 0;
    for (int py = int(log.bounds.y); py < int(log.bounds.bottom()); ++py)
        for (int px2 = int(log.bounds.x); px2 < int(log.bounds.right()); ++px2)
            if ((f.pixel(float(px2), float(py)) & 0xFF) > 100) ++bright;
    CHECK(bright > 10);

    log.clear();
    CHECK(log.line_count() == 0);
}

TEST(searchbox_typing_and_clear) {
    Fixture f;
    auto& root = f.ctx.set_root<slikui::Column>();
    std::vector<std::string> changes;
    auto& box = root.add<slikui::SearchBox>();
    box.set_placeholder("Filter...");
    box.on_change([&](std::string_view t) { changes.push_back(std::string(t)); });
    f.frame();
    REQUIRE(f.has_font);

    auto& field = box.field();
    f.click(field.bounds.center().x, field.bounds.center().y); // focus the field
    for (char ch : std::string("cube")) f.ctx.handle(f.text(unsigned(ch)));
    CHECK(box.text() == "cube");
    CHECK(changes.size() == 4);
    CHECK(field.visible); // sanity
    // The clear button is visible now and resets the text. Lay out first so
    // the just-revealed button has bounds to click.
    f.frame();
    auto& clear_btn = *box.children[2];
    CHECK(clear_btn.visible);
    f.click(clear_btn.bounds.center().x, clear_btn.bounds.center().y);
    CHECK(box.text() == "");
    CHECK(changes.size() == 5);
}

TEST(groupbox_title_and_children) {
    Fixture f;
    auto& root = f.ctx.set_root<slikui::Column>();
    auto& box = root.add<slikui::GroupBox>("Light");
    box.add<slikui::Checkbox>("Enabled", true);
    box.add<slikui::Slider>(0.f, 1.f);
    f.frame();
    REQUIRE(f.has_font);
    CHECK(box.bounds.h > 50.f);
    // Title label sits above the children.
    CHECK(box.children[0]->bounds.bottom() <= box.children[1]->bounds.y + 1.f);
}

// ---------------------------------------------------------------------------
// ImageView / CompareView
// ---------------------------------------------------------------------------
TEST(imageview_pan_zoom) {
    Fixture f;
    auto& root = f.ctx.set_root<slikui::Column>();
    auto& view = root.add<slikui::ImageView>();
    std::vector<std::uint8_t> px(32 * 32 * 4, 200);
    view.set_pixels(32, 32, px.data());
    f.frame();
    REQUIRE(f.has_font);
    // Fit: 32px image in a >=150px viewport -> initial zoom > 1.
    CHECK(view.zoom() > 1.f);

    float z0 = view.zoom();
    // Wheel up zooms in.
    slikui::Event e{};
    e.type = slikui::Event::Type::Scroll;
    e.pos = view.bounds.center();
    e.scroll = {0, 2};
    f.ctx.handle(e);
    CHECK(view.zoom() > z0);

    // Drag pans.
    float px0 = view.pan().x;
    f.ctx.handle(f.mouse(slikui::Event::Type::MousePress,
                         view.bounds.center().x, view.bounds.center().y));
    f.ctx.handle(f.mouse(slikui::Event::Type::MouseMove,
                         view.bounds.center().x + 25, view.bounds.center().y));
    f.ctx.handle(f.mouse(slikui::Event::Type::MouseRelease,
                         view.bounds.center().x + 25, view.bounds.center().y));
    CHECK(view.pan().x == px0 + 25.f);
}

TEST(compareview_divider_drag) {
    Fixture f;
    auto& root = f.ctx.set_root<slikui::Column>();
    auto& view = root.add<slikui::CompareView>();
    std::vector<std::uint8_t> a(16 * 16 * 4, 0);
    std::vector<std::uint8_t> b(16 * 16 * 4, 0);
    for (size_t i = 0; i < a.size(); i += 4) {
        a[i] = 255; // red A
        a[i + 3] = 255;
        b[i + 2] = 255; // blue B
        b[i + 3] = 255;
    }
    view.set_pixels_a(16, 16, a.data());
    view.set_pixels_b(16, 16, b.data());
    f.frame();
    REQUIRE(f.has_font);
    CHECK(view.fraction() == .5f);

    // Drag the divider right.
    float mid = view.bounds.center().x;
    f.ctx.handle(f.mouse(slikui::Event::Type::MousePress, mid, view.bounds.center().y));
    f.ctx.handle(f.mouse(slikui::Event::Type::MouseMove, mid + 40, view.bounds.center().y));
    f.ctx.handle(f.mouse(slikui::Event::Type::MouseRelease, mid + 40, view.bounds.center().y));
    CHECK(view.fraction() > .6f);

    // A-side pixel is red, B-side is blue at 1x framebuffer... sample at 2x.
    std::uint32_t left = f.pixel(view.bounds.x + 10, view.bounds.center().y);
    std::uint32_t right = f.pixel(view.bounds.right() - 10, view.bounds.center().y);
    CHECK((left & 0xFF) > 100 && ((left >> 16) & 0xFF) < 100);  // red-ish left
    CHECK(((right >> 16) & 0xFF) > 100 && (right & 0xFF) < 100); // blue-ish right
}

// ---------------------------------------------------------------------------
// Cursor requests
// ---------------------------------------------------------------------------
TEST(cursor_shape_requests) {
    Fixture f;
    auto& root = f.ctx.set_root<slikui::Column>();
    root.set_padding(6); // a dead margin so a corner hit resolves to the root
    auto& field = root.add<slikui::TextField>();
    auto& view = root.add<slikui::ImageView>();
    view.set_pixels(8, 8, std::vector<std::uint8_t>(8 * 8 * 4, 128).data());
    f.frame();
    REQUIRE(f.has_font);

    f.cursors.clear();
    f.move(field.bounds.center().x, field.bounds.center().y);
    CHECK(!f.cursors.empty() && f.cursors.back() == slikui::Cursor::IBeam);

    f.cursors.clear();
    f.move(view.bounds.center().x, view.bounds.center().y);
    CHECK(!f.cursors.empty() && f.cursors.back() == slikui::Cursor::Grab);

    f.cursors.clear();
    f.move(2, 237); // dead margin -> back to arrow
    CHECK(!f.cursors.empty() && f.cursors.back() == slikui::Cursor::Arrow);
}

// ---------------------------------------------------------------------------
// FileBrowser (real temp directory)
// ---------------------------------------------------------------------------
// FileBrowser hands back native paths (backslashes on Windows), so the
// tests compare them as paths, not strings, and work under the system temp
// directory rather than a hard-coded /tmp.
static bool same_path(const std::string& a, const std::string& b) {
    return std::filesystem::path(a).lexically_normal() ==
           std::filesystem::path(b).lexically_normal();
}
static std::string fb_temp(const char* name) {
    return (std::filesystem::temp_directory_path() / name).generic_string();
}

TEST(filebrowser_lists_navigates_picks) {
    Fixture f;
    // Temp dir with two files and one subdir.
    std::string dir = fb_temp("slikui_fbtest");
    std::filesystem::create_directories(dir + "/sub");
    { std::FILE* fp = std::fopen((dir + "/scene.png").c_str(), "wb"); if (fp) std::fclose(fp); }
    { std::FILE* fp = std::fopen((dir + "/mat.png").c_str(), "wb"); if (fp) std::fclose(fp); }

    f.ctx.set_root<slikui::Column>();
    auto fb = std::make_unique<slikui::FileBrowser>(slikui::FileBrowser::Mode::Open);
    fb->set_path(dir);
    std::string picked;
    fb->on_pick([&](std::string p) { picked = p; });
    auto& ref = static_cast<slikui::FileBrowser&>(f.ctx.open_dialog(std::move(fb)));
    f.frame();
    REQUIRE(f.has_font);
    CHECK(f.ctx.dialog_count() == 1);

    // Directory listing: ".." + subdir + 2 files (dirs first). The list
    // pane is short in this small frame: scroll a row into view, then click
    // it (the fixture clock is fixed, so a repeat press is a double-click).
    auto& list = ref.list();
    CHECK(list.bounds.h > 0);
    auto click_row = [&](size_t i) {
        ref.list_scroll().scroll_to(list.row_rect(i));
        f.frame();
        slikui::Rect r = list.row_rect(i);
        f.click(r.x + 30, r.center().y);
    };

    // A single click on the subdir (row 1) only selects it; a double-click
    // enters it.
    click_row(1);
    f.frame();
    CHECK(same_path(ref.path(), dir));
    click_row(1); // second press: clicks == 2
    f.frame();
    CHECK(same_path(ref.path(), dir + "/sub"));
    CHECK(f.ctx.dialog_count() == 1); // still open

    // Back up via ".." (row 0, double-click), then pick a file: click row 2
    // (the first file), then Open.
    click_row(0);
    click_row(0);
    f.frame();
    CHECK(same_path(ref.path(), dir));
    click_row(2);
    f.frame();
    auto& open_btn = ref.open_button();
    f.click(open_btn.bounds.center().x, open_btn.bounds.center().y);
    CHECK(!picked.empty());
    CHECK(picked.find("slikui_fbtest") != std::string::npos);
    CHECK(picked.find(".png") != std::string::npos);
    CHECK(f.ctx.dialog_count() == 0); // commit closes the dialog

    std::filesystem::remove_all(dir);
}

// Mode::Folder (geetar #18): folders only, no name field, Choose picks the
// selected folder - or the one being shown.
TEST(filebrowser_folder_mode_picks_directories) {
    Fixture f;
    std::string dir = fb_temp("slikui_fbtest_folder");
    std::filesystem::create_directories(dir + "/beta");
    std::filesystem::create_directories(dir + "/alpha/inner");
    { std::FILE* fp = std::fopen((dir + "/song.gp5").c_str(), "wb"); if (fp) std::fclose(fp); }

    f.ctx.set_root<slikui::Column>();
    auto fb = std::make_unique<slikui::FileBrowser>(slikui::FileBrowser::Mode::Folder);
    fb->set_path(dir);
    std::vector<std::string> picks;
    fb->on_pick([&](std::string p) { picks.push_back(p); });
    auto& ref = static_cast<slikui::FileBrowser&>(f.ctx.open_dialog(std::move(fb)));
    f.frame();
    REQUIRE(f.has_font);
    CHECK(ref.mode() == slikui::FileBrowser::Mode::Folder);
    CHECK(ref.open_button().text() == "Choose");
    CHECK(!ref.name_field().visible);

    // Only "..", alpha/, beta/ - the file is not listed.
    auto& list = ref.list();
    CHECK(list.row_rect(2).h > 0);
    CHECK(list.row_rect(3).empty());

    // Nothing selected (or ".."): the folder being shown.
    CHECK(same_path(ref.selection(), dir));
    list.set_selected(0);
    CHECK(same_path(ref.selection(), dir));
    // A selected folder is the pick (Choose doesn't enter it).
    list.set_selected(1);
    CHECK(same_path(ref.selection(), dir + "/alpha"));
    f.click(ref.open_button().bounds.center().x, ref.open_button().bounds.center().y);
    REQUIRE(picks.size() == 1);
    CHECK(same_path(picks[0], dir + "/alpha"));
    CHECK(f.ctx.dialog_count() == 0);

    std::filesystem::remove_all(dir);
}

// Regression: a big folder grew the dialog past the window, pushing the name
// field and Open/Cancel off-screen. The list now scrolls inside the dialog.
TEST(filebrowser_big_folder_keeps_buttons_on_screen) {
    Fixture f; // 320x240 frame
    std::string dir = fb_temp("slikui_fbtest_big");
    std::filesystem::create_directories(dir);
    for (int i = 0; i < 150; ++i) {
        std::string name = dir + "/file" + std::to_string(1000 + i) + ".txt";
        if (std::FILE* fp = std::fopen(name.c_str(), "wb")) std::fclose(fp);
    }
    f.ctx.set_root<slikui::Column>();
    auto fb = std::make_unique<slikui::FileBrowser>(slikui::FileBrowser::Mode::Open);
    fb->set_path(dir);
    std::string picked;
    fb->on_pick([&](std::string p) { picked = p; });
    auto& ref = static_cast<slikui::FileBrowser&>(f.ctx.open_dialog(std::move(fb)));
    f.frame();
    f.frame();
    REQUIRE(f.has_font);
    CHECK(ref.bounds.bottom() <= 240.f);
    CHECK(ref.open_button().bounds.bottom() <= ref.bounds.bottom());
    CHECK(ref.open_button().bounds.h > 0);
    CHECK(ref.name_field().bounds.bottom() <= ref.open_button().bounds.y);
    CHECK(ref.list_scroll().max_scroll() > 0); // the list scrolls instead

    // Double-clicking a file picks it.
    slikui::Rect row = ref.list().row_rect(1); // the first file (row 0 is "..")
    f.click(row.x + 30, row.center().y);
    f.click(row.x + 30, row.center().y);
    CHECK(!picked.empty());
    CHECK(f.ctx.dialog_count() == 0);
    std::filesystem::remove_all(dir);
}

// Regression: list().set_selected() did not reach selection().
TEST(filebrowser_programmatic_selection) {
    Fixture f;
    std::string dir = fb_temp("slikui_fbtest_sel");
    std::filesystem::create_directories(dir + "/sub");
    for (const char* n : {"/a.gp5", "/b.mid"})
        if (std::FILE* fp = std::fopen((dir + n).c_str(), "wb")) std::fclose(fp);
    slikui::FileBrowser fb(slikui::FileBrowser::Mode::Open);
    fb.set_path(dir);
    // entries: "..", "sub/", "a.gp5", "b.mid"
    CHECK(fb.selection().empty());
    fb.list().set_selected(3);
    CHECK(same_path(fb.selection(), dir + "/b.mid"));
    CHECK(fb.name_field().text() == "b.mid");
    fb.list().set_selected(1); // a directory: the chosen file stays
    CHECK(same_path(fb.selection(), dir + "/b.mid"));
    std::string picked;
    fb.on_pick([&](std::string p) { picked = p; });
    CHECK(fb.commit());
    CHECK(same_path(picked, dir + "/b.mid"));
    std::filesystem::remove_all(dir);
}

TEST(filebrowser_filters_and_hidden_files) {
    std::string dir = fb_temp("slikui_fbtest_filter");
    std::filesystem::create_directories(dir + "/sub");
    std::filesystem::create_directories(dir + "/.git");
    for (const char* n : {"/song.GP5", "/tune.mid", "/notes.txt", "/.DS_Store"})
        if (std::FILE* fp = std::fopen((dir + n).c_str(), "wb")) std::fclose(fp);
    slikui::FileBrowser fb(slikui::FileBrowser::Mode::Open);
    fb.set_path(dir);
    // Hidden entries are off by default: "..", "sub/", then "notes.txt"
    // (".DS_Store" would sort first).
    fb.list().set_selected(2);
    CHECK(same_path(fb.selection(), dir + "/notes.txt"));
    fb.set_filters({"*.gp5", "*.mid"});
    fb.list().set_selected(2); // "..", "sub/", then filtered files
    CHECK(same_path(fb.selection(), dir + "/song.GP5")); // case-insensitive match
    fb.list().set_selected(3);
    CHECK(same_path(fb.selection(), dir + "/tune.mid"));
    fb.list().set_selected(4); // notes.txt filtered out: no row 4
    CHECK(same_path(fb.selection(), dir + "/tune.mid"));
    fb.set_show_hidden(true);
    fb.list().set_selected(1); // ".git/" now sorts before "sub/"
    fb.list().set_selected(3);
    CHECK(same_path(fb.selection(), dir + "/song.GP5"));
    std::filesystem::remove_all(dir);
}
