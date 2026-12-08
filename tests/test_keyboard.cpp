// tests/test_keyboard.cpp - keyboard navigation: focus ring visibility,
// focus returning from popups, ListView and Dropdown keys.
#include "test.hpp"

#include "slikui/backends/software/software.hpp"
#include "slikui/context.hpp"
#include "slikui/text/default_font.hpp"
#include "slikui/widgets/all.hpp"

#include <cmath>
#include <memory>
#include <string>
#include <vector>

namespace {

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

    slikui::Event mouse(slikui::Event::Type t, float x, float y) {
        slikui::Event e{};
        e.type = t;
        e.pos = {x, y};
        e.button = slikui::MouseLeft;
        return e;
    }
    void click(slikui::Vec2 p) {
        ctx.handle(mouse(slikui::Event::Type::MousePress, p.x, p.y));
        ctx.handle(mouse(slikui::Event::Type::MouseRelease, p.x, p.y));
    }
    void key(slikui::Key k, std::uint32_t mods = 0) {
        slikui::Event e{};
        e.type = slikui::Event::Type::KeyPress;
        e.key = k;
        e.mods = mods;
        ctx.handle(e);
        e.type = slikui::Event::Type::KeyRelease;
        ctx.handle(e);
    }
    std::uint32_t pixel(float x, float y) {
        return target.data()[std::size_t(int(y)) * target.width() + std::size_t(int(x))];
    }
};

std::vector<std::string> items(int n) {
    std::vector<std::string> v;
    for (int i = 0; i < n; ++i) v.push_back("item " + std::to_string(i));
    return v;
}

} // namespace

// ---------------------------------------------------------------------------
// Focus ring
// ---------------------------------------------------------------------------
TEST(keyboard_focus_ring_shows_after_tab_not_after_click) {
    Fixture f;
    auto& root = f.ctx.set_root<slikui::Column>();
    root.set_padding(20);
    auto& btn = root.add<slikui::Button>("Press");
    f.frame();
    REQUIRE(f.has_font);
    // Just outside the button's left edge, where the ring is drawn.
    const float rx = btn.bounds.x - 2, ry = btn.bounds.center().y;
    const auto bare = f.pixel(rx, ry);

    f.click(btn.bounds.center()); // mouse focus: no ring
    f.frame();
    CHECK(f.ctx.focused() == &btn);
    CHECK(!f.ctx.focus_visible());
    CHECK(f.pixel(rx, ry) == bare);

    f.ctx.set_focus(nullptr);
    f.key(slikui::Key::Tab); // keyboard focus: ring
    f.frame();
    CHECK(f.ctx.focused() == &btn);
    CHECK(f.ctx.focus_visible());
    CHECK(f.pixel(rx, ry) != bare);

    // A mouse press anywhere hides it again.
    f.click({300, 230});
    f.frame();
    CHECK(!f.ctx.focus_visible());
}

TEST(keyboard_text_field_shows_focus_without_ring) {
    Fixture f;
    auto& root = f.ctx.set_root<slikui::Column>();
    root.set_padding(20);
    auto& field = root.add<slikui::TextField>();
    f.frame();
    REQUIRE(f.has_font);
    const float rx = field.bounds.x - 2, ry = field.bounds.center().y;
    const auto bare = f.pixel(rx, ry);
    f.key(slikui::Key::Tab);
    f.frame();
    CHECK(f.ctx.focused() == &field);
    CHECK(f.pixel(rx, ry) == bare); // its accent border is the indicator
}

TEST(keyboard_arrow_keys_after_click_show_the_ring) {
    Fixture f;
    auto& root = f.ctx.set_root<slikui::Column>();
    auto& list = root.add<slikui::ListView>();
    list.set_items(items(3));
    f.frame();
    REQUIRE(f.has_font);
    f.click(list.row_rect(0).center());
    CHECK(f.ctx.focused() == &list);
    CHECK(!f.ctx.focus_visible());
    f.key(slikui::Key::Down);
    CHECK(f.ctx.focus_visible());
    CHECK(list.selected() == 1);
}

// ---------------------------------------------------------------------------
// ListView
// ---------------------------------------------------------------------------
TEST(keyboard_listview_navigation_and_activate) {
    Fixture f;
    auto& root = f.ctx.set_root<slikui::Column>();
    auto& list = root.add<slikui::ListView>();
    list.set_items(items(30));
    std::vector<size_t> selected, activated;
    list.on_select([&](size_t i) { selected.push_back(i); });
    list.on_activate([&](size_t i) { activated.push_back(i); });
    f.frame();
    REQUIRE(f.has_font);

    f.key(slikui::Key::Tab);
    REQUIRE(f.ctx.focused() == &list);
    f.key(slikui::Key::Down); // nothing selected yet: first row
    CHECK(list.selected() == 0);
    f.key(slikui::Key::Up); // already at the top: stays, no on_select
    CHECK(list.selected() == 0);
    f.key(slikui::Key::Down);
    CHECK(list.selected() == 1);
    f.key(slikui::Key::End);
    CHECK(list.selected() == 29);
    f.key(slikui::Key::Home);
    CHECK(list.selected() == 0);
    f.frame();                    // paint records the rows on screen
    f.key(slikui::Key::PageDown); // a page is more than one row
    CHECK(list.selected() > 1);
    CHECK((selected == std::vector<size_t>{0, 1, 29, 0, size_t(list.selected())}));

    f.key(slikui::Key::Enter);
    f.key(slikui::Key::Space);
    CHECK((activated == std::vector<size_t>{size_t(list.selected()),
                                            size_t(list.selected())}));
}

TEST(keyboard_listview_scrolls_selection_into_view) {
    Fixture f;
    auto& root = f.ctx.set_root<slikui::Column>();
    auto& area = root.add<slikui::ScrollArea>();
    area.set_expand(true);
    auto& list = area.content().add<slikui::ListView>();
    list.set_items(items(100));
    f.frame();
    REQUIRE(f.has_font);
    f.key(slikui::Key::Tab);
    REQUIRE(f.ctx.focused() == &list);
    f.key(slikui::Key::End);
    f.frame();
    CHECK(area.scroll_y() > 0);
    CHECK(area.scroll_y() == area.max_scroll());
    f.key(slikui::Key::Home);
    f.frame();
    CHECK(area.scroll_y() == 0);
}

// ---------------------------------------------------------------------------
// Dropdown
// ---------------------------------------------------------------------------
TEST(keyboard_dropdown_steps_while_closed) {
    Fixture f;
    auto& root = f.ctx.set_root<slikui::Column>();
    auto& dd = root.add<slikui::Dropdown>();
    dd.set_items(items(4));
    std::vector<size_t> picked;
    dd.on_select([&](size_t i) { picked.push_back(i); });
    f.frame();
    REQUIRE(f.has_font);

    f.key(slikui::Key::Tab);
    REQUIRE(f.ctx.focused() == &dd);
    f.key(slikui::Key::Down);
    CHECK(dd.selected() == 0);
    f.key(slikui::Key::Down);
    CHECK(dd.selected() == 1);
    f.key(slikui::Key::End);
    CHECK(dd.selected() == 3);
    f.key(slikui::Key::Down); // at the end: stays
    f.key(slikui::Key::Home);
    f.key(slikui::Key::Up);
    CHECK(dd.selected() == 0);
    CHECK((picked == std::vector<size_t>{0, 1, 3, 0}));
    CHECK(f.ctx.popup_count() == 0);
}

TEST(keyboard_dropdown_opens_browses_and_commits) {
    Fixture f;
    auto& root = f.ctx.set_root<slikui::Column>();
    auto& dd = root.add<slikui::Dropdown>();
    dd.set_items(items(4)).set_selected(0);
    std::vector<size_t> picked;
    dd.on_select([&](size_t i) { picked.push_back(i); });
    f.frame();
    REQUIRE(f.has_font);
    f.key(slikui::Key::Tab);
    REQUIRE(f.ctx.focused() == &dd);

    // Space opens with focus in the list; arrows only move the highlight.
    f.key(slikui::Key::Space);
    f.frame();
    REQUIRE(f.ctx.popup_count() == 1);
    slikui::ListView* list = dd.popup_list();
    REQUIRE(list != nullptr);
    CHECK(f.ctx.focused() == list);
    f.key(slikui::Key::Down);
    f.key(slikui::Key::Down);
    CHECK(list->selected() == 2);
    CHECK(dd.selected() == 0);
    CHECK(picked.empty());
    CHECK(f.ctx.popup_count() == 1);

    // Enter commits, closes, and focus is back on the Dropdown.
    f.key(slikui::Key::Enter);
    f.frame();
    CHECK(dd.selected() == 2);
    CHECK((picked == std::vector<size_t>{2}));
    CHECK(f.ctx.popup_count() == 0);
    CHECK(f.ctx.focused() == &dd);
    CHECK(dd.popup_list() == nullptr);

    // Alt+Down opens too; Escape cancels and focus comes back.
    f.key(slikui::Key::Down, slikui::ModAlt);
    f.frame();
    REQUIRE(f.ctx.popup_count() == 1);
    f.key(slikui::Key::Down);
    f.key(slikui::Key::Escape);
    f.frame();
    CHECK(f.ctx.popup_count() == 0);
    CHECK(dd.selected() == 2);
    CHECK(f.ctx.focused() == &dd);
}

TEST(keyboard_dropdown_opened_by_mouse_takes_keys) {
    Fixture f;
    auto& root = f.ctx.set_root<slikui::Column>();
    auto& dd = root.add<slikui::Dropdown>();
    dd.set_items(items(4)).set_selected(1);
    f.frame();
    REQUIRE(f.has_font);

    f.click(dd.bounds.center());
    f.frame();
    REQUIRE(f.ctx.popup_count() == 1);
    CHECK(f.ctx.focused() == &dd);
    f.key(slikui::Key::Down); // the open list takes over
    CHECK(dd.popup_list() != nullptr);
    CHECK(f.ctx.focused() == dd.popup_list());
    CHECK(dd.popup_list()->selected() == 2);
    f.key(slikui::Key::Enter);
    f.frame();
    CHECK(dd.selected() == 2);
    CHECK(f.ctx.focused() == &dd);
}

TEST(keyboard_dropdown_click_on_row_keeps_focus_on_dropdown) {
    Fixture f;
    auto& root = f.ctx.set_root<slikui::Column>();
    auto& dd = root.add<slikui::Dropdown>();
    dd.set_items(items(4));
    f.frame();
    REQUIRE(f.has_font);
    f.click(dd.bounds.center());
    f.frame();
    REQUIRE(dd.popup_list() != nullptr);
    f.click(dd.popup_list()->row_rect(3).center());
    f.frame();
    CHECK(dd.selected() == 3);
    CHECK(f.ctx.popup_count() == 0);
    CHECK(f.ctx.focused() == &dd); // not lost to the closed list
}

TEST(keyboard_dropdown_destroyed_popup_is_not_reached) {
    // The Dropdown only reaches its list through a cell the popup clears
    // when destroyed: closing by other means leaves no dangling list.
    Fixture f;
    auto& root = f.ctx.set_root<slikui::Column>();
    auto& dd = root.add<slikui::Dropdown>();
    dd.set_items(items(3));
    f.frame();
    REQUIRE(f.has_font);
    f.key(slikui::Key::Tab);
    f.key(slikui::Key::Space);
    REQUIRE(dd.popup_list() != nullptr);
    f.ctx.close_popups();
    f.frame(); // destruction point
    CHECK(dd.popup_list() == nullptr);
    f.ctx.set_focus(&dd);
    f.key(slikui::Key::Down); // closed again: steps the selection
    CHECK(dd.selected() == 0);
}

namespace {
slikui::ScrollArea* popup_scroll(slikui::Dropdown& dd) {
    slikui::ListView* l = dd.popup_list();
    return l && l->parent ? dynamic_cast<slikui::ScrollArea*>(l->parent->parent) : nullptr;
}
bool shows(const slikui::Rect& outer, const slikui::Rect& r) {
    return r.y >= outer.y - 0.5f && r.bottom() <= outer.bottom() + 0.5f;
}
} // namespace

TEST(dropdown_short_list_does_not_scroll) {
    Fixture f;
    auto& dd = f.ctx.set_root<slikui::Column>().add<slikui::Dropdown>();
    dd.set_items(items(4));
    f.frame();
    REQUIRE(f.has_font);
    f.click(dd.bounds.center());
    f.frame();
    slikui::ScrollArea* sa = popup_scroll(dd);
    REQUIRE(sa != nullptr);
    CHECK(sa->max_scroll() == 0);
    // The list fills the popup as it did without the ScrollArea.
    const slikui::Rect pop = f.ctx.popup(0)->bounds;
    CHECK(std::fabs(dd.popup_list()->bounds.h - (pop.h - 8)) < 0.5f);
    CHECK(std::fabs(dd.popup_list()->bounds.w - (pop.w - 8)) < 0.5f);
}

TEST(dropdown_long_list_fits_the_window_and_scrolls) {
    Fixture f; // 320 x 240: 30 rows do not fit
    auto& dd = f.ctx.set_root<slikui::Column>().add<slikui::Dropdown>();
    dd.set_items(items(30)).set_max_visible_items(0);
    std::vector<size_t> picked;
    dd.on_select([&](size_t i) { picked.push_back(i); });
    f.frame();
    REQUIRE(f.has_font);
    f.click(dd.bounds.center());
    f.frame();
    REQUIRE(f.ctx.popup_count() == 1);
    const slikui::Rect pop = f.ctx.popup(0)->bounds;
    CHECK(pop.y >= 0 && pop.bottom() <= 240.5f);
    slikui::ScrollArea* sa = popup_scroll(dd);
    REQUIRE(sa != nullptr);
    CHECK(sa->max_scroll() > 0);

    // The wheel scrolls the list.
    slikui::Event wheel{};
    wheel.type = slikui::Event::Type::Scroll;
    wheel.pos = pop.center();
    wheel.scroll = {0, -3};
    f.ctx.handle(wheel);
    f.frame();
    CHECK(sa->scroll_y() > 0);

    // End reaches the last row, which scrolls into view and is clickable.
    f.key(slikui::Key::End);
    f.frame();
    slikui::ListView* list = dd.popup_list();
    REQUIRE(list != nullptr);
    CHECK(list->selected() == 29);
    CHECK(sa->scroll_y() == sa->max_scroll());
    const slikui::Rect last = list->row_rect(29);
    REQUIRE(shows(sa->bounds, last));
    f.click(last.center());
    f.frame();
    CHECK(dd.selected() == 29);
    CHECK((picked == std::vector<size_t>{29}));
}

TEST(dropdown_max_visible_items_and_opens_at_selection) {
    Fixture f;
    auto& dd = f.ctx.set_root<slikui::Column>().add<slikui::Dropdown>();
    dd.set_items(items(30)).set_max_visible_items(5).set_selected(20);
    CHECK(dd.max_visible_items() == 5);
    f.frame();
    REQUIRE(f.has_font);
    f.click(dd.bounds.center());
    f.frame();
    slikui::ListView* list = dd.popup_list();
    REQUIRE(list != nullptr);
    slikui::ScrollArea* sa = popup_scroll(dd);
    REQUIRE(sa != nullptr);
    const float row_h = list->row_rect(0).h;
    CHECK(std::fabs(sa->bounds.h - 5 * row_h) < 0.5f);
    // The selected row is in view, and so it was before any tick.
    CHECK(shows(sa->bounds, list->row_rect(20)));
    // Home scrolls back to the top.
    f.key(slikui::Key::Home);
    f.frame();
    CHECK(sa->scroll_y() == 0);
    CHECK(shows(sa->bounds, list->row_rect(0)));
}

TEST(dropdown_opens_scrolled_before_first_paint) {
    Fixture f;
    auto& dd = f.ctx.set_root<slikui::Column>().add<slikui::Dropdown>();
    dd.set_items(items(30)).set_selected(25);
    f.frame();
    REQUIRE(f.has_font);
    // No frame between the open and the check: open_popup lays it out.
    f.key(slikui::Key::Tab);
    f.key(slikui::Key::Space);
    slikui::ListView* list = dd.popup_list();
    REQUIRE(list != nullptr);
    CHECK(shows(popup_scroll(dd)->bounds, list->row_rect(25)));
}

// ---------------------------------------------------------------------------
// Menus
// ---------------------------------------------------------------------------
namespace {
slikui::MenuItem* row(slikui::Menu& m, size_t i) {
    return dynamic_cast<slikui::MenuItem*>(m.children[i].get());
}
} // namespace

TEST(keyboard_context_menu_navigates_without_taking_focus) {
    Fixture f;
    auto& root = f.ctx.set_root<slikui::Column>();
    auto& field = root.add<slikui::TextField>();
    f.frame();
    REQUIRE(f.has_font);
    f.ctx.set_focus(&field);

    std::vector<std::string> ran;
    slikui::Menu menu;
    menu.add_item("Cut", [&] { ran.push_back("cut"); }, {}, false); // disabled
    menu.add_item("Copy", [&] { ran.push_back("copy"); });
    menu.add_separator();
    menu.add_item("Paste", [&] { ran.push_back("paste"); });
    menu.add_item("Print", [&] { ran.push_back("print"); });
    f.ctx.open_context_menu(menu, {20, 20});
    f.frame();

    f.key(slikui::Key::Down); // first enabled row (Cut is disabled)
    CHECK(menu.active_item() == row(menu, 1));
    f.key(slikui::Key::Down); // skips the separator
    CHECK(menu.active_item() == row(menu, 3));
    f.key(slikui::Key::End);
    CHECK(menu.active_item() == row(menu, 4));
    f.key(slikui::Key::Down); // wraps, skipping Cut
    CHECK(menu.active_item() == row(menu, 1));
    f.key(slikui::Key::Up); // wraps the other way
    CHECK(menu.active_item() == row(menu, 4));
    f.key(slikui::Key::P); // letter: next row starting with P
    {
        slikui::Event t{}; // backends follow a letter's KeyPress with text
        t.type = slikui::Event::Type::TextInput;
        t.codepoint = 'p';
        f.ctx.handle(t);
    }
    CHECK(menu.active_item() == row(menu, 3));
    f.key(slikui::Key::P);
    CHECK(menu.active_item() == row(menu, 4));
    CHECK(field.text().empty()); // the open menu swallowed the keys

    f.key(slikui::Key::Enter);
    f.frame();
    CHECK((ran == std::vector<std::string>{"print"}));
    CHECK(f.ctx.popup_count() == 0);
    CHECK(f.ctx.focused() == &field); // focus never moved
}

TEST(keyboard_submenu_right_opens_left_closes) {
    Fixture f;
    f.ctx.set_root<slikui::Column>();
    f.frame();
    REQUIRE(f.has_font);
    int ran = 0;
    slikui::Menu menu;
    menu.add_item("New", [] {});
    auto& sub = menu.add_submenu("Recent", std::make_unique<slikui::Menu>());
    sub.add_item("a.txt", [&] { ++ran; });
    sub.add_item("b.txt", [&] { ran += 10; });
    f.ctx.open_context_menu(menu, {20, 20});
    f.frame();

    f.key(slikui::Key::Down);
    f.key(slikui::Key::Down);
    REQUIRE(menu.active_item() == row(menu, 1));
    f.key(slikui::Key::Right); // opens the submenu, first row lit
    f.frame();
    CHECK(f.ctx.popup_count() == 2);
    CHECK(sub.active_item() == row(sub, 0));
    f.key(slikui::Key::Down);
    CHECK(sub.active_item() == row(sub, 1));
    f.key(slikui::Key::Left); // back to the parent, its row still lit
    f.frame();
    CHECK(f.ctx.popup_count() == 1);
    CHECK(menu.active_item() == row(menu, 1));
    f.key(slikui::Key::Enter); // Enter on a submenu row opens it too
    f.frame();
    CHECK(f.ctx.popup_count() == 2);
    f.key(slikui::Key::Escape); // Escape unwinds one level
    CHECK(f.ctx.popup_count() == 1);
    f.key(slikui::Key::Right);
    f.key(slikui::Key::Down);
    f.key(slikui::Key::Space);
    CHECK(ran == 10);
    CHECK(f.ctx.popup_count() == 0);
}

TEST(keyboard_menubar_is_one_tab_stop_with_arrow_keys) {
    Fixture f;
    auto& root = f.ctx.set_root<slikui::Column>();
    auto& bar = root.add<slikui::MenuBar>();
    std::vector<std::string> ran;
    bar.add_menu("File").add_item("Open", [&] { ran.push_back("open"); });
    auto& edit = bar.add_menu("Edit");
    edit.add_item("Undo", [&] { ran.push_back("undo"); });
    edit.add_item("Redo", [&] { ran.push_back("redo"); });
    auto& view = bar.add_menu("View");
    view.add_item("Zoom", [&] { ran.push_back("zoom"); });
    auto& after = root.add<slikui::Button>("after");
    f.frame();
    REQUIRE(f.has_font);
    slikui::Widget* file_t = bar.children[0].get();
    slikui::Widget* edit_t = bar.children[1].get();
    slikui::Widget* view_t = bar.children[2].get();

    f.key(slikui::Key::Tab);
    CHECK(f.ctx.focused() == file_t);
    f.key(slikui::Key::Tab); // one stop for the whole bar
    CHECK(f.ctx.focused() == &after);
    f.key(slikui::Key::Tab, slikui::ModShift);
    CHECK(f.ctx.focused() == file_t);

    f.key(slikui::Key::Right); // title to title
    CHECK(f.ctx.focused() == edit_t);
    f.key(slikui::Key::Left);
    f.key(slikui::Key::Left); // wraps
    CHECK(f.ctx.focused() == view_t);
    f.key(slikui::Key::Right);
    f.key(slikui::Key::Right);
    CHECK(f.ctx.focused() == edit_t);

    f.key(slikui::Key::Down); // opens with the first row lit
    f.frame();
    REQUIRE(f.ctx.popup_count() == 1);
    CHECK(f.ctx.popup(0) == &edit);
    CHECK(edit.active_item() == row(edit, 0));
    f.key(slikui::Key::Right); // next menu, focus follows the title
    f.frame();
    CHECK(f.ctx.popup(0) == &view);
    CHECK(view.active_item() == row(view, 0));
    CHECK(f.ctx.focused() == view_t);
    f.key(slikui::Key::Left);
    f.frame();
    CHECK(f.ctx.popup(0) == &edit);
    f.key(slikui::Key::Down);
    f.key(slikui::Key::Enter);
    f.frame();
    CHECK((ran == std::vector<std::string>{"redo"}));
    CHECK(f.ctx.popup_count() == 0);
    CHECK(f.ctx.focused() == edit_t);

    // The Tab stop remembers the last title used.
    f.key(slikui::Key::Tab);
    CHECK(f.ctx.focused() == &after);
    f.key(slikui::Key::Tab, slikui::ModShift);
    CHECK(f.ctx.focused() == edit_t);

    // Up opens with the last row lit; Escape closes, focus stays.
    f.key(slikui::Key::Up);
    CHECK(edit.active_item() == row(edit, 1));
    f.key(slikui::Key::Escape);
    CHECK(f.ctx.popup_count() == 0);
    CHECK(f.ctx.focused() == edit_t);
}

TEST(keyboard_menu_opened_by_click_takes_arrow_keys) {
    Fixture f;
    auto& root = f.ctx.set_root<slikui::Column>();
    auto& bar = root.add<slikui::MenuBar>();
    int ran = 0;
    auto& file = bar.add_menu("File");
    file.add_item("Open", [&] { ++ran; });
    file.add_item("Save", [&] { ran += 10; });
    f.frame();
    REQUIRE(f.has_font);
    f.click(bar.children[0]->bounds.center());
    f.frame();
    REQUIRE(f.ctx.popup_count() == 1);
    CHECK(file.active_item() == nullptr); // nothing lit until a key
    f.key(slikui::Key::Down);
    CHECK(file.active_item() == row(file, 0));
    f.key(slikui::Key::Down);
    f.key(slikui::Key::Enter);
    CHECK(ran == 10);
}

// ---------------------------------------------------------------------------
// Tabs, Segmented, TreeView, Table
// ---------------------------------------------------------------------------
TEST(keyboard_tabs_and_segmented_arrow_keys) {
    Fixture f;
    auto& root = f.ctx.set_root<slikui::Column>();
    auto& tabs = root.add<slikui::Tabs>();
    tabs.set_tabs({"One", "Two", "Three"});
    std::vector<size_t> tab_changes;
    tabs.on_change([&](size_t i) { tab_changes.push_back(i); });
    auto& seg = root.add<slikui::Segmented>();
    seg.set_items({"L", "C", "R"});
    std::vector<size_t> seg_changes;
    seg.on_select([&](size_t i) { seg_changes.push_back(i); });
    f.frame();
    REQUIRE(f.has_font);

    f.key(slikui::Key::Tab);
    REQUIRE(f.ctx.focused() == &tabs);
    f.key(slikui::Key::Right);
    f.key(slikui::Key::Right);
    f.key(slikui::Key::Right); // wraps
    f.key(slikui::Key::Left);  // wraps back
    f.key(slikui::Key::End);
    f.key(slikui::Key::End); // no change: no callback
    f.key(slikui::Key::Home);
    CHECK((tab_changes == std::vector<size_t>{1, 2, 0, 2, 0}));

    f.key(slikui::Key::Tab);
    REQUIRE(f.ctx.focused() == &seg);
    f.key(slikui::Key::Right); // nothing selected: first
    CHECK(seg.selected() == 0);
    f.key(slikui::Key::Left); // wraps
    CHECK(seg.selected() == 2);
    f.key(slikui::Key::Home);
    CHECK((seg_changes == std::vector<size_t>{0, 2, 0}));
}

TEST(keyboard_treeview_arrows_expand_collapse_and_parent) {
    Fixture f;
    auto& root = f.ctx.set_root<slikui::Column>();
    auto& tree = root.add<slikui::TreeView>();
    using R = slikui::TreeView::Row;
    tree.set_rows({R{"src", 0, true, false},   // 0 (closed)
                   R{"main.cpp", 1},           // 1
                   R{"util", 1, true, true},   // 2 (open)
                   R{"str.cpp", 2},            // 3
                   R{"docs", 0, true, true},   // 4 (open)
                   R{"index.md", 1}});         // 5
    std::vector<std::pair<size_t, bool>> toggles;
    tree.on_toggle([&](size_t i, bool open) { toggles.push_back({i, open}); });
    std::vector<size_t> activated;
    tree.on_activate([&](size_t i) { activated.push_back(i); });
    f.frame();
    REQUIRE(f.has_font);
    REQUIRE(tree.visible_count() == 3); // src, docs, index.md

    f.key(slikui::Key::Tab);
    REQUIRE(f.ctx.focused() == &tree);
    f.key(slikui::Key::Down);
    CHECK(tree.selected() == 0);
    f.key(slikui::Key::Down); // skips src's hidden children
    CHECK(tree.selected() == 4);
    f.key(slikui::Key::Up);
    f.key(slikui::Key::Right); // closed: opens
    CHECK(tree.expanded(0));
    CHECK(tree.selected() == 0);
    f.key(slikui::Key::Right); // open: first child
    CHECK(tree.selected() == 1);
    f.key(slikui::Key::Down);
    f.key(slikui::Key::Right); // util is open: into str.cpp
    CHECK(tree.selected() == 3);
    f.key(slikui::Key::Right); // a leaf: nothing
    CHECK(tree.selected() == 3);
    f.key(slikui::Key::Left); // leaf: to its parent
    CHECK(tree.selected() == 2);
    f.key(slikui::Key::Left); // open: closes
    CHECK(!tree.expanded(2));
    f.key(slikui::Key::Left); // closed: to the parent
    CHECK(tree.selected() == 0);
    f.key(slikui::Key::End);
    CHECK(tree.selected() == 5);
    f.key(slikui::Key::Enter);
    CHECK((activated == std::vector<size_t>{5}));
    CHECK((toggles == std::vector<std::pair<size_t, bool>>{{0, true}, {2, false}}));
}

TEST(keyboard_treeview_hidden_selection_continues_from_its_ancestor) {
    Fixture f;
    auto& root = f.ctx.set_root<slikui::Column>();
    auto& tree = root.add<slikui::TreeView>();
    using R = slikui::TreeView::Row;
    tree.set_rows({R{"a", 0, true, true}, R{"a1", 1}, R{"b", 0}});
    f.frame();
    REQUIRE(f.has_font);
    tree.set_selected(1);
    tree.set_expanded(0, false); // hides the selection
    f.ctx.set_focus(&tree);
    f.key(slikui::Key::Down); // from "a" (its visible ancestor) to "b"
    CHECK(tree.selected() == 2);
}

TEST(keyboard_table_rows_and_activate) {
    Fixture f;
    auto& root = f.ctx.set_root<slikui::Column>();
    auto& area = root.add<slikui::ScrollArea>();
    area.set_expand(true);
    auto& table = area.content().add<slikui::Table>();
    table.set_columns({{"Name"}, {"Size", 0, true}});
    std::vector<std::vector<std::string>> rows;
    for (int i = 0; i < 40; ++i) rows.push_back({"file" + std::to_string(i), "1 KB"});
    table.set_rows(rows);
    std::vector<size_t> activated;
    table.on_activate([&](size_t i) { activated.push_back(i); });
    f.frame();
    REQUIRE(f.has_font);

    f.key(slikui::Key::Tab);
    REQUIRE(f.ctx.focused() == &table);
    f.key(slikui::Key::Down);
    CHECK(table.selected() == 0);
    f.key(slikui::Key::End);
    f.frame();
    CHECK(table.selected() == 39);
    CHECK(area.scroll_y() == area.max_scroll());
    f.key(slikui::Key::PageUp);
    CHECK(table.selected() < 39);
    CHECK(table.selected() >= 28); // about one screen (9 rows here)
    f.key(slikui::Key::Home);
    f.frame();
    CHECK(table.selected() == 0);
    CHECK(area.scroll_y() == 0); // header back in view
    f.key(slikui::Key::Enter);
    CHECK((activated == std::vector<size_t>{0}));

    // Double-click activates too.
    slikui::Vec2 c = table.row_rect(2).center();
    f.click(c);
    f.click(c);
    CHECK((activated == std::vector<size_t>{0, 2}));
}

// ---------------------------------------------------------------------------
// Smaller widgets: Switch, Expander, Slider, SearchBox, Splitter, Vec2Pad,
// ColorEdit, ScrollArea, LogView
// ---------------------------------------------------------------------------
TEST(keyboard_switch_and_expander_take_enter) {
    Fixture f;
    auto& root = f.ctx.set_root<slikui::Column>();
    auto& sw = root.add<slikui::Switch>("Wi-Fi");
    auto& ex = root.add<slikui::Expander>("More");
    auto& inside = ex.add<slikui::Label>("body text");
    f.frame();
    REQUIRE(f.has_font);
    const bool open0 = ex.open();

    f.key(slikui::Key::Tab);
    REQUIRE(f.ctx.focused() == &sw);
    f.key(slikui::Key::Enter);
    CHECK(sw.checked());
    f.key(slikui::Key::Space);
    CHECK(!sw.checked());

    f.key(slikui::Key::Tab);
    REQUIRE(f.ctx.focused() == &ex);
    f.key(slikui::Key::Enter);
    CHECK(ex.open() != open0);
    f.key(slikui::Key::Enter);
    CHECK(ex.open() == open0);

    // A click in the body doesn't focus the Expander (only its header does).
    ex.set_open(true);
    f.frame();
    f.ctx.set_focus(nullptr);
    f.click(inside.bounds.center());
    CHECK(f.ctx.focused() == nullptr);
}

TEST(keyboard_slider_page_keys) {
    Fixture f;
    auto& root = f.ctx.set_root<slikui::Column>();
    auto& sl = root.add<slikui::Slider>();
    sl.set_range(0, 100).set_value(50);
    f.frame();
    REQUIRE(f.has_font);
    f.key(slikui::Key::Tab);
    REQUIRE(f.ctx.focused() == &sl);
    f.key(slikui::Key::PageUp);
    CHECK(std::fabs(sl.value() - 60.f) < 1e-3f);
    f.key(slikui::Key::PageDown);
    f.key(slikui::Key::PageDown);
    CHECK(std::fabs(sl.value() - 40.f) < 1e-3f);
}

TEST(keyboard_searchbox_magnifier_is_not_a_tab_stop) {
    Fixture f;
    auto& root = f.ctx.set_root<slikui::Column>();
    auto& sb = root.add<slikui::SearchBox>();
    f.frame();
    REQUIRE(f.has_font);
    f.key(slikui::Key::Tab);
    CHECK(f.ctx.focused() == &sb.field());
}

TEST(keyboard_splitter_moves_divider_and_ignores_pane_clicks) {
    Fixture f;
    auto& root = f.ctx.set_root<slikui::Column>();
    auto& sp = root.add<slikui::Splitter>();
    sp.set_expand(true);
    auto& left = sp.add<slikui::Label>("left");
    sp.add<slikui::Label>("right");
    std::vector<float> changes;
    sp.on_change([&](float v) { changes.push_back(v); });
    f.frame();
    REQUIRE(f.has_font);

    f.key(slikui::Key::Tab);
    REQUIRE(f.ctx.focused() == &sp);
    const float x0 = left.bounds.right();
    f.key(slikui::Key::Right);
    f.frame();
    CHECK(std::fabs(left.bounds.right() - (x0 + 10.f)) < 0.6f);
    f.key(slikui::Key::Left, slikui::ModShift);
    f.frame();
    CHECK(std::fabs(left.bounds.right() - (x0 - 40.f)) < 0.6f);
    f.key(slikui::Key::Up); // across the split: not ours
    f.key(slikui::Key::Home);
    f.frame();
    CHECK(sp.fraction() == 0.f);
    CHECK(left.bounds.w >= 23.f); // arrange keeps the pane minimum
    CHECK(changes.size() == 3);

    // Clicking a pane does not focus the Splitter; the divider does.
    f.ctx.set_focus(nullptr);
    f.click(left.bounds.center());
    CHECK(f.ctx.focused() == nullptr);
}

TEST(keyboard_vec2pad_arrows_nudge) {
    Fixture f;
    auto& root = f.ctx.set_root<slikui::Column>();
    auto& pad = root.add<slikui::Vec2Pad>();
    pad.set_range({0, 0}, {100, 100}).set_value({50, 50});
    f.frame();
    REQUIRE(f.has_font);
    f.key(slikui::Key::Tab);
    REQUIRE(f.ctx.focused() == &pad);
    f.key(slikui::Key::Right);
    f.key(slikui::Key::Up, slikui::ModShift);
    CHECK(std::fabs(pad.value().x - 51.f) < 1e-3f);
    CHECK(std::fabs(pad.value().y - 60.f) < 1e-3f);
    for (int i = 0; i < 10; ++i) f.key(slikui::Key::Down, slikui::ModShift);
    CHECK(pad.value().y == 0.f); // clamped
}

TEST(keyboard_coloredit_opens_picker_and_returns_focus) {
    Fixture f;
    auto& root = f.ctx.set_root<slikui::Column>();
    auto& ce = root.add<slikui::ColorEdit>(slikui::Color(10, 20, 30));
    f.frame();
    REQUIRE(f.has_font);
    f.key(slikui::Key::Tab);
    REQUIRE(f.ctx.focused() == &ce);
    f.key(slikui::Key::Space);
    f.frame();
    REQUIRE(f.ctx.popup_count() == 1);
    slikui::Widget* r = f.ctx.focused();
    REQUIRE(r != nullptr);
    CHECK(std::string(r->widget_type()) == "DragValue");
    f.key(slikui::Key::Up); // nudges R
    CHECK(ce.color().r == 11);
    f.key(slikui::Key::Escape);
    f.frame();
    CHECK(f.ctx.popup_count() == 0);
    CHECK(f.ctx.focused() == &ce);
}

TEST(keyboard_scrollarea_scrolls_on_unconsumed_keys) {
    Fixture f;
    auto& root = f.ctx.set_root<slikui::Column>();
    auto& area = root.add<slikui::ScrollArea>();
    area.set_expand(true);
    slikui::Button* first = nullptr;
    for (int i = 0; i < 30; ++i) {
        auto& b = area.content().add<slikui::Button>("button " + std::to_string(i));
        if (!first) first = &b;
    }
    f.frame();
    REQUIRE(f.has_font);
    REQUIRE(area.max_scroll() > 0);
    f.ctx.set_focus(first); // a Button leaves the arrow keys alone

    f.key(slikui::Key::Down);
    f.frame();
    CHECK(area.scroll_y() == 40.f);
    f.key(slikui::Key::PageDown);
    f.frame();
    CHECK(area.scroll_y() > 100.f);
    f.key(slikui::Key::End);
    f.frame();
    CHECK(area.scroll_y() == area.max_scroll());
    f.key(slikui::Key::Home);
    f.frame();
    CHECK(area.scroll_y() == 0.f);
    f.key(slikui::Key::Down, slikui::ModCtrl); // chords pass through
    f.frame();
    CHECK(area.scroll_y() == 0.f);
}

TEST(keyboard_logview_scrollback) {
    Fixture f;
    auto& root = f.ctx.set_root<slikui::Column>();
    auto& log = root.add<slikui::LogView>();
    for (int i = 0; i < 100; ++i) log.log(slikui::LogView::Level::Info, "line " + std::to_string(i));
    f.frame();
    REQUIRE(f.has_font);
    f.key(slikui::Key::Tab);
    REQUIRE(f.ctx.focused() == &log);
    CHECK(log.scrollback() == 0);
    f.key(slikui::Key::Up);
    CHECK(log.scrollback() == 1);
    f.key(slikui::Key::PageUp);
    const size_t back = log.scrollback();
    CHECK(back > 2);
    // Scrolled back, a new line keeps the same lines in view.
    log.log(slikui::LogView::Level::Info, "new");
    f.frame();
    CHECK(log.scrollback() == back + 1);
    f.key(slikui::Key::Home);
    const size_t oldest = log.scrollback();
    CHECK(oldest > back);
    f.key(slikui::Key::Up); // already at the oldest
    CHECK(log.scrollback() == oldest);
    f.key(slikui::Key::End); // back to the tail, which then follows
    CHECK(log.scrollback() == 0);
    log.log(slikui::LogView::Level::Info, "newer");
    CHECK(log.scrollback() == 0);
}

// ---------------------------------------------------------------------------
// F10: menu bar from anywhere
// ---------------------------------------------------------------------------
namespace {
struct BarFixture : Fixture {
    slikui::MenuBar* bar = nullptr;
    slikui::Menu* file = nullptr;
    slikui::Menu* edit = nullptr;
    slikui::TextField* field = nullptr;
    std::vector<std::string> ran;
    BarFixture() {
        auto& root = ctx.set_root<slikui::Column>();
        bar = &root.add<slikui::MenuBar>();
        file = &bar->add_menu("File");
        file->add_item("Open", [this] { ran.push_back("open"); });
        file->add_item("Save", [this] { ran.push_back("save"); });
        edit = &bar->add_menu("Edit");
        edit->add_item("Undo", [this] { ran.push_back("undo"); });
        field = &root.add<slikui::TextField>();
        frame();
        ctx.set_focus(field);
    }
};
} // namespace

TEST(keyboard_f10_opens_menu_bar_and_returns_focus_after_a_command) {
    BarFixture f;
    REQUIRE(f.has_font);
    f.key(slikui::Key::F10);
    f.frame();
    REQUIRE(f.ctx.popup_count() == 1);
    CHECK(f.ctx.popup(0) == f.file);
    CHECK(f.file->active_item() == row(*f.file, 0));
    CHECK(f.ctx.focused() == f.bar->children[0].get());
    CHECK(f.ctx.focus_visible());
    f.key(slikui::Key::Down);
    f.key(slikui::Key::Enter);
    f.frame();
    CHECK((f.ran == std::vector<std::string>{"save"}));
    CHECK(f.ctx.popup_count() == 0);
    CHECK(f.ctx.focused() == f.field); // back where the user was
}

TEST(keyboard_f10_escape_and_f10_again_return_focus) {
    BarFixture f;
    REQUIRE(f.has_font);
    f.key(slikui::Key::F10);
    f.key(slikui::Key::Right); // switching menus keeps the session
    f.frame();
    CHECK(f.ctx.popup(0) == f.edit);
    CHECK(f.ctx.focused() == f.bar->children[1].get());
    f.key(slikui::Key::Escape);
    CHECK(f.ctx.popup_count() == 0);
    CHECK(f.ctx.focused() == f.field);

    // F10 again opens the title used last; F10 while open closes.
    f.key(slikui::Key::F10);
    f.frame();
    CHECK(f.ctx.popup(0) == f.edit);
    f.key(slikui::Key::F10);
    CHECK(f.ctx.popup_count() == 0);
    CHECK(f.ctx.focused() == f.field);
    CHECK(f.ran.empty());

    // A click elsewhere ends it too.
    f.key(slikui::Key::F10);
    f.click({300, 230});
    CHECK(f.ctx.popup_count() == 0);
}

TEST(keyboard_f10_closes_other_popups_and_respects_modal_dialogs) {
    BarFixture f;
    REQUIRE(f.has_font);
    // A context menu open: F10 closes it (open menus pass F-keys on).
    slikui::Menu menu;
    menu.add_item("Copy", [] {});
    f.ctx.open_context_menu(menu, {100, 100});
    f.key(slikui::Key::F10);
    CHECK(f.ctx.popup_count() == 0);

    // Under a modal dialog the app's menu bar is out of reach.
    auto dlg = std::make_unique<slikui::Dialog>("Modal");
    dlg->set_modal(true);
    f.ctx.open_dialog(std::move(dlg));
    f.frame();
    CHECK(!f.ctx.open_menu_bar());
    f.key(slikui::Key::F10);
    CHECK(f.ctx.popup_count() == 0);
}

TEST(keyboard_f10_without_menu_bar_does_nothing) {
    Fixture f;
    auto& root = f.ctx.set_root<slikui::Column>();
    auto& field = root.add<slikui::TextField>();
    f.frame();
    REQUIRE(f.has_font);
    f.ctx.set_focus(&field);
    CHECK(!f.ctx.open_menu_bar());
    f.key(slikui::Key::F10);
    CHECK(f.ctx.focused() == &field);
    CHECK(f.ctx.popup_count() == 0);
}

// ---------------------------------------------------------------------------
// Setters are silent unless asked (fire_callback, default false), and fire
// only when the value changes.
// ---------------------------------------------------------------------------
TEST(setters_fire_callbacks_only_when_asked_and_changed) {
    Fixture f;
    auto& root = f.ctx.set_root<slikui::Column>();
    int n = 0;
    auto bump = [&](auto&&...) { ++n; };

    auto& cb = root.add<slikui::Checkbox>("c");      cb.on_change(bump);
    auto& sw = root.add<slikui::Switch>();           sw.on_change(bump);
    auto& sl = root.add<slikui::Slider>(0.f, 10.f);  sl.on_change(bump);
    auto& dv = root.add<slikui::DragValue>(0.f);     dv.on_change(bump);
    auto& pad = root.add<slikui::Vec2Pad>();         pad.on_change(bump);
    auto& ce = root.add<slikui::ColorEdit>();        ce.on_change(bump);
    auto& seg = root.add<slikui::Segmented>();       seg.set_items({"a", "b"}).on_select(bump);
    auto& tabs = root.add<slikui::Tabs>();           tabs.set_tabs({"a", "b"}).on_change(bump);
    auto& lv = root.add<slikui::ListView>();         lv.set_items({"a", "b"}).on_select(bump);
    auto& dd = root.add<slikui::Dropdown>();         dd.set_items({"a", "b"}).on_select(bump);
    auto& tf = root.add<slikui::TextField>();        tf.on_change(bump);
    auto& ta = root.add<slikui::TextArea>();         ta.on_change(bump);
    auto& sb = root.add<slikui::SearchBox>();        sb.on_change(bump);
    auto& ex = root.add<slikui::Expander>("e");      ex.on_toggle(bump);
    auto& sp = root.add<slikui::Splitter>();         sp.on_change(bump);
    auto& tv = root.add<slikui::TreeView>();
    tv.set_rows({{"a", 0, true, false}, {"b", 1}}).on_select(bump).on_toggle(bump);
    auto& tb = root.add<slikui::Table>();
    tb.set_columns({{"c"}}).set_rows({{"x"}, {"y"}}).on_select(bump);

    auto set_all = [&](bool fire, int k) { // k picks one of two values
        cb.set_checked(k, fire);
        sw.set_checked(k, fire);
        sl.set_value(float(1 + k), fire);
        dv.set_value(float(1 + k), fire);
        pad.set_value({.1f + .1f * k, .2f}, fire);
        ce.set_color(slikui::Color(uint8_t(k), 2, 3), fire);
        seg.set_selected(k, fire);
        tabs.set_selected(size_t(k), fire);
        lv.set_selected(k, fire);
        dd.set_selected(k, fire);
        tf.set_text(k ? "x" : "y", fire);
        ta.set_text(k ? "x" : "y", fire);
        sb.set_text(k ? "x" : "y", fire);
        ex.set_open(k, fire);
        sp.set_fraction(.3f + .2f * k, fire);
        tv.set_selected(k, fire);
        tv.set_expanded(0, k, fire);
        tb.set_selected(k, fire);
    };
    const int setters = 18;
    set_all(false, 1);
    CHECK(n == 0); // silent by default
    set_all(true, 1);
    CHECK(n == 0); // same values again: nothing changed, nothing fires
    set_all(true, 0);
    CHECK(n == setters); // each changed and asked: one call each
}
