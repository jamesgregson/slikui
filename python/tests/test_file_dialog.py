"""File choosers from Python: show_file_dialog (FileBrowser fallback and
host choosers), Context.post, ListView multi-select, FileBrowser multi-pick.
Mirrors tests/test_file_dialog.cpp. Native choosers are never opened: they
would wait for a user."""

import threading
from pathlib import Path

import slikui


def make_ui():
    ui = slikui.App(480, 360)
    return ui, ui.set_root(slikui.Column)


def frame(ui):
    ui.tick(0.5, 1 / 60)


def make_dir(tmp_path, *files):
    (tmp_path / "sub").mkdir()
    for f in files:
        (tmp_path / f).touch()
    return tmp_path


def same(a, b):
    return Path(a).resolve() == Path(b).resolve()


def test_names_and_filter_extensions():
    assert slikui.FileDialogMode is slikui.FileBrowser.Mode
    assert slikui.FileDialogMode.Save == slikui.FileBrowser.Mode.Save
    f = slikui.FileFilter("Images", ["*.png", "*.JPG", "data_*.csv"])
    assert slikui.filter_extensions(f) == ["png", "JPG", "csv"]
    assert slikui.filter_extensions(slikui.FileFilter("All", ["*"])) == ["*"]
    o = slikui.FileDialogOptions()
    assert o.mode == slikui.FileDialogMode.Open and not o.multiple


def test_listview_multi_select():
    _, root = make_ui()
    lv = root.add(slikui.ListView)
    lv.set_items(["a", "b", "c", "d"]).set_multi_select(True)
    changes = []
    lv.on_selection_change(lambda rows: changes.append(list(rows)))
    lv.set_selection([0, 2], fire_callback=True)
    assert lv.multi_select
    assert list(lv.selection) == [0, 2]
    assert lv.selected == 2 and lv.is_selected(0) and not lv.is_selected(1)
    assert changes == [[0, 2]]
    lv.set_multi_select(False)
    assert list(lv.selection) == [2]


def test_filebrowser_multiple(tmp_path):
    d = make_dir(tmp_path, "a.png", "b.png")
    fb = slikui.FileBrowser(slikui.FileBrowser.Mode.Open)
    fb.set_path(str(d)).set_multiple(True)
    assert fb.multiple
    many = []
    fb.on_pick_many(lambda paths: many.append(list(paths)))
    fb.list.set_selection([2, 3])  # "..", "sub/", "a.png", "b.png"
    sel = fb.selections()
    assert len(sel) == 2 and same(sel[0], d / "a.png") and same(sel[1], d / "b.png")
    assert fb.name_field.text == '"a.png" "b.png"'
    assert fb.commit()
    assert len(many) == 1 and len(many[0]) == 2


def test_show_file_dialog_falls_back_to_filebrowser(tmp_path):
    ui, _ = make_ui()
    d = make_dir(tmp_path, "a.png", "b.jpg", "c.txt")
    got = []
    fb = slikui.show_file_dialog(
        ui.ctx, lambda paths: got.append(list(paths)),
        title="Pick", start_dir=str(d), multiple=True,
        filters=[("Images", ["*.png", "*.jpg"]), slikui.FileFilter("Text", ["*.txt"])])
    assert isinstance(fb, slikui.FileBrowser)
    assert ui.ctx.dialog_count == 1 and fb.modal
    assert list(fb.filters) == ["*.png", "*.jpg", "*.txt"]
    frame(ui)
    fb.list.set_selection([2, 4])  # a.png, c.txt
    assert fb.commit()
    frame(ui)
    assert len(got) == 1 and len(got[0]) == 2
    assert same(got[0][0], d / "a.png")
    assert ui.ctx.dialog_count == 0


def test_show_file_dialog_host_deferred_and_threaded():
    ui, root = make_ui()
    clicks = []
    btn = root.add(slikui.Button, "Go")
    btn.on_click(lambda: clicks.append(1))
    seen, dones = [], []

    def host(options, done):
        seen.append(options)
        dones.append(done)
        return True

    ui.ctx.set_file_dialog_host(host)
    got = []
    assert slikui.show_file_dialog(ui.ctx, lambda p: got.append(list(p)),
                                   mode=slikui.FileDialogMode.Save,
                                   default_name="out.txt") is None
    assert not seen  # runs at the next tick
    frame(ui)
    assert len(seen) == 1
    assert seen[0].mode == slikui.FileDialogMode.Save
    assert seen[0].default_name == "out.txt"
    assert ui.ctx.host_dialog_open
    r = btn.bounds
    pos = (r.x + r.w / 2, r.y + r.h / 2)
    ui.handle(slikui.mouse_press(pos))
    ui.handle(slikui.mouse_release(pos))
    assert not clicks  # input blocked while the chooser is open

    # The answer may come from any thread; it reaches done at the next tick.
    t = threading.Thread(target=lambda: dones[0](["/picked/out.txt"]))
    t.start()
    t.join()
    assert not got
    frame(ui)
    assert got == [["/picked/out.txt"]]
    assert not ui.ctx.host_dialog_open
    seen[0].title = "kept"  # the options are Python's own copy

    # A declining host: the FileBrowser opens instead.
    ui.ctx.set_file_dialog_host(lambda options, done: False)
    slikui.show_file_dialog(ui.ctx, lambda p: None)
    frame(ui)
    assert ui.ctx.dialog_count == 1
    ui.ctx.set_file_dialog_host(None)
    ui.close()


def test_post_from_a_thread():
    ui, _ = make_ui()
    order = []
    ui.ctx.post(lambda: order.append("main"))
    t = threading.Thread(target=lambda: ui.ctx.post(lambda: order.append("thread")))
    t.start()
    t.join()
    assert not order
    frame(ui)
    assert order == ["main", "thread"]


def test_use_native_file_dialogs_installs_a_host():
    ui, _ = make_ui()
    assert ui.ctx.use_native_file_dialogs() in (True, False)  # not opened here
    ui.ctx.set_file_dialog_host(None)
