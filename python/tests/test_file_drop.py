"""Files dragged in from the desktop, from Python: Widget.on_drop_files
(patterns, bubbling), Context.on_files_dropped, drag-over target and
highlight, FileDropEvent through Context.handle. Mirrors
tests/test_file_drop.cpp; hosts are simulated by calling the Context."""

import numpy as np

import slikui

K = slikui.FileDropEvent.Kind


def make_ui():
    ui = slikui.App(320, 240)
    return ui, ui.set_root(slikui.Column, padding=10, gap=10)


def center(w):
    r = w.bounds
    return (r.x + r.w / 2, r.y + r.h / 2)


def test_routing_patterns_and_fallback():
    ui, root = make_ui()
    panel = root.add(slikui.Panel, padding=8)
    btn = panel.add(slikui.Button, "Images")
    plain = root.add(slikui.Button, "Plain")
    ui.tick(0.0, 1 / 60)

    got_btn, got_panel, got_app = [], [], []
    assert btn.on_drop_files(lambda p: got_btn.append(list(p)), ["*.png"]) is btn
    panel.on_drop_files(lambda p: got_panel.append(list(p)))
    assert btn.accepts_file_drops and list(btn.drop_patterns) == ["*.png"]
    assert not plain.accepts_file_drops

    assert ui.drop_files(center(btn), ["/a/x.PNG", "/a/y.txt"])
    assert got_btn == [["/a/x.PNG"]] and not got_panel
    assert ui.ctx.drop_files(slikui.Vec2(*center(btn)), ["/a/y.txt"])  # moves outward
    assert got_panel == [["/a/y.txt"]]
    assert not ui.drop_files(center(plain), ["/a/x.png"])  # nobody takes it

    ui.ctx.on_files_dropped(lambda p, pos: got_app.append((list(p), pos.x, pos.y)))
    assert ui.drop_files(center(plain), ["/b"])
    assert got_app == [(["/b"], *center(plain))]
    ui.ctx.on_files_dropped(None)
    btn.on_drop_files(None)
    assert not btn.accepts_file_drops
    assert ui.drop_files(center(btn), ["/a/x.png"])  # the panel now
    assert got_panel[-1] == ["/a/x.png"]
    ui.close()


def test_drag_over_highlight_and_file_drop_events():
    ui, root = make_ui()
    target = root.add(slikui.Panel, padding=20)
    target.add(slikui.Label, "drop here")
    dropped = []
    target.on_drop_files(lambda p: dropped.append(list(p)))
    ui.tick(0.0, 1 / 60)
    base = ui.render().copy()

    ui.handle(slikui.FileDropEvent(K.Over, center(target)))
    assert ui.ctx.file_drag_active and ui.ctx.file_drag_target is target
    assert not np.array_equal(base, ui.render())  # outlined
    ui.ctx.drop_highlight = False
    assert np.array_equal(base, ui.render())
    ui.ctx.drop_highlight = True

    ui.handle(slikui.FileDropEvent(K.End))
    assert not ui.ctx.file_drag_active and ui.ctx.file_drag_target is None
    assert np.array_equal(base, ui.render())

    ui.ctx.drag_files_over(center(target))
    d = slikui.FileDropEvent(K.Drop, center(target), ["/x/a.txt"])
    assert d.kind == K.Drop and list(d.paths) == ["/x/a.txt"]
    assert "Drop" in repr(d)
    ui.handle(d)
    assert dropped == [["/x/a.txt"]]
    assert ui.ctx.file_drag_target is None
    ui.close()


class OwnHighlight(slikui.Widget):
    def measure(self, c):
        return c.clamp(slikui.Size(120, 50))

    def paints_drop_highlight(self):
        return True


def test_python_widget_paints_its_own_highlight():
    ui, root = make_ui()
    w = OwnHighlight()
    root.add_widget(w)
    w.on_drop_files(lambda p: None)
    ui.tick(0.0, 1 / 60)
    base = ui.render().copy()
    ui.ctx.drag_files_over(center(w))
    assert ui.ctx.file_drag_target is w
    assert np.array_equal(base, ui.render())  # no Context outline
    ui.close()


def test_dropzone_drops_and_browse():
    ui, root = make_ui()
    got = []
    dz = root.add(slikui.DropZone, "Images", patterns=["*.png"], multiple=True,
                  on_files=lambda p: got.append(list(p)))
    assert isinstance(dz, slikui.DropZone)
    assert dz.title == "Images" and dz.hint == "or click to browse"
    assert list(dz.patterns) == ["*.png"] and dz.multiple
    assert dz.mode == slikui.FileDialogMode.Open and dz.paints_drop_highlight()
    ui.tick(0.0, 1 / 60)

    assert ui.drop_files(center(dz), ["/a/1.png", "/a/2.txt", "/a/3.png"])
    assert got == [["/a/1.png", "/a/3.png"]]
    ui.ctx.drag_files_over(center(dz))
    assert dz.drag_over

    seen, dones = [], []

    def host(options, done):
        seen.append(options)
        dones.append(done)
        return True

    ui.ctx.set_file_dialog_host(host)
    dz.set_dialog_title("Pick").browse()
    ui.tick(0.1, 1 / 60)
    assert len(seen) == 1 and seen[0].multiple and seen[0].title == "Pick"
    assert [list(f.patterns) for f in seen[0].filters] == [["*.png"]]
    dones[0](["/p/x.png"])
    ui.tick(0.2, 1 / 60)
    assert got[-1] == ["/p/x.png"]
    dz.set_mode(slikui.FileDialogMode.Folder).set_multiple(False)
    assert dz.mode == slikui.FileDialogMode.Folder and dz.accepts_file_drops
    assert not list(dz.drop_patterns)  # folders: patterns don't apply
    ui.ctx.set_file_dialog_host(None)
    ui.close()
