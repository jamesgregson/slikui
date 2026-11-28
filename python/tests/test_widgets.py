"""M1 tests: full widget surface, callbacks, themes, images."""

import numpy as np
import pytest

import slikui


def make_ui(w=300, h=400, **kw):
    ui = slikui.App(w, h, **kw)
    return ui, ui.set_root(slikui.Column, padding=10, gap=6)


def test_controls_render_and_kwargs():
    ui, root = make_ui()
    row = root.add(slikui.Row, gap=12)
    row.add(slikui.Checkbox, "Sync", checked=True)
    row.add(slikui.Radio, "Wi-Fi", checked=True)
    row.add(slikui.Radio, "Ethernet")
    row.add(slikui.Switch, checked=True)
    root.add(slikui.Slider, 0, 100, value=62)
    root.add(slikui.ProgressBar, value=0.72)
    root.add(slikui.Spinner, speed=180)
    ui.tick(0.0, 1 / 60)
    assert len(np.unique(ui.render())) > 1


def test_callbacks_fire_without_events():
    ui, root = make_ui()
    fired = []
    cb = root.add(slikui.Checkbox, "c", on_change=lambda v: fired.append(v))
    cb.set_checked(True, True)
    assert fired == [True]

    slider = root.add(slikui.Slider, 0, 1, on_change=lambda v: fired.append(("s", round(v, 2))))
    slider.set_value(0.25)  # setters are silent by default
    assert ("s", 0.25) not in fired
    slider.set_value(0.5, True)
    assert ("s", 0.5) in fired
    slider.set_value(0.5, True)  # no change: no callback
    assert fired.count(("s", 0.5)) == 1


def test_inputs():
    ui, root = make_ui()
    got = []
    root.add(slikui.TextField, text="jane@example.com", placeholder="you@host",
             on_change=lambda t: got.append(t))
    root.add(slikui.TextArea, rows=2, text="line one\nline two")
    ui.tick(0.0, 1 / 60)
    assert len(np.unique(ui.render())) > 1
    assert got == []  # programmatic set_text must not fire on_change


def test_views_and_scrollarea_routing():
    ui, root = make_ui(260, 320)
    scroll = root.add(slikui.ScrollArea)
    scroll.content.set_gap(4)
    scroll.add(slikui.Label, "in the content column")  # routed via ScrollArea::add
    scroll.add(slikui.Button, "also content")
    root.add(slikui.ListView, items=["alpha", "beta", "gamma"], selected=1)
    root.add(slikui.Tabs, tabs=["Home", "Edits", "View"], selected=1)
    root.add(slikui.Dropdown, items=["Linear", "Nearest", "Cubic"], placeholder="Filter...")
    ui.tick(0.0, 1 / 60)
    assert len(np.unique(ui.render())) > 1
    assert scroll.content.find("nope") is None


def test_accordion_sections():
    ui, root = make_ui(240, 300)
    acc = root.add(slikui.Accordion, gap=4, exclusive=False)
    shape = acc.add_section("Shape", open=True)
    assert shape.type == "Expander" and shape.open
    shape.set_gap(4)
    shape.add(slikui.Label, "Cube / Sphere / Torus")
    material = acc.add_section("Material")
    material.add(slikui.Slider, 0, 1, value=0.35)
    acc.add_section("Environment")
    assert acc.exclusive is False
    ui.tick(0.0, 1 / 60)
    assert len(np.unique(ui.render())) > 1


def test_panel_divider_image():
    ui, root = make_ui(220, 220)
    panel = root.add(slikui.Panel, padding=10, gap=6, radius=10)
    panel.add(slikui.Label, "Panel")
    panel.add(slikui.Divider)
    panel.add(slikui.Label, "below the rule")
    grad = np.zeros((16, 64, 4), dtype=np.uint8)
    grad[..., 0] = np.arange(64) * 4  # red ramp
    grad[..., 3] = 255
    img = root.add(slikui.Image, "gradient").set_pixels(grad).set_size(128, 32)
    assert (img.width, img.height) == (64, 16)
    ui.tick(0.0, 1 / 60)
    frame = ui.render()
    assert len(np.unique(frame)) > 3  # gradient adds many colors


def test_theme_presets():
    assert len(slikui.theme_presets()) == 8
    names = [p.name for p in slikui.theme_presets()]
    assert names[0] == "Dark" and "Nord" in names

    dark_ui, _ = make_ui(60, 40)
    nord_ui, _ = make_ui(60, 40, theme=slikui.Theme.nord())
    dark_ui.tick(0.0, 0.0), nord_ui.tick(0.0, 0.0)
    bg_dark = dark_ui.render()[0, 0]
    bg_nord = nord_ui.render()[0, 0]
    assert bg_dark != bg_nord

    t = slikui.Theme()
    slikui.apply_preset(t, 99)  # wraps around, still a valid preset
    assert t.background != slikui.Theme.dark().background


def test_first_frame_is_complete():
    # Glyphs cached during paint (TextField metrics) are uploaded before the
    # frame reaches the sink, so the first frame already matches the next.
    ui, root = make_ui()
    root.add(slikui.TextField, text="jane@example.com")
    root.add(slikui.TextArea, rows=2, text="no GPU, no window - U, j, @, x")
    frames = []
    for i in range(3):
        ui.tick(i / 60, 1 / 60)
        frames.append(ui.render().copy())
    assert np.array_equal(frames[0], frames[1])
    assert np.array_equal(frames[1], frames[2])


def test_unknown_kwarg_raises():
    ui, root = make_ui()
    with pytest.raises(AttributeError):
        root.add(slikui.Label, "x", bogus_property=1)


def test_hidscale_framebuffer():
    ui = slikui.App(80, 50, scale=2.0)
    ui.set_root(slikui.Column)
    ui.tick(0.0, 0.0)
    frame = ui.render()
    assert frame.shape == (100, 160)  # logical 80x50 at 2x


def test_setters_are_silent_unless_asked():
    """Every setter for a value a callback reports takes fire_callback,
    default False, and fires only when the value changes."""
    ui, root = make_ui()
    got = []
    log = lambda tag: (lambda *a: got.append((tag,) + a))
    cases = [
        (root.add(slikui.Checkbox, "c", on_change=log("check")), "set_checked", (True,)),
        (root.add(slikui.Switch, on_change=log("switch")), "set_checked", (True,)),
        (root.add(slikui.Slider, 0, 10, on_change=log("slider")), "set_value", (3,)),
        (root.add(slikui.DragValue, 0.0, on_change=log("drag")), "set_value", (2,)),
        (root.add(slikui.Vec2Pad, on_change=log("pad")), "set_value", (slikui.Vec2(0.1, 0.2),)),
        (root.add(slikui.ColorEdit, on_change=log("color")), "set_color", (slikui.Color(1, 2, 3),)),
        (root.add(slikui.Segmented, items=["a", "b"], on_select=log("seg")), "set_selected", (1,)),
        (root.add(slikui.Tabs, tabs=["a", "b"], on_change=log("tabs")), "set_selected", (1,)),
        (root.add(slikui.ListView, items=["a", "b"], on_select=log("list")), "set_selected", (1,)),
        (root.add(slikui.Dropdown, items=["a", "b"], on_select=log("dd")), "set_selected", (1,)),
        (root.add(slikui.TextField, on_change=log("field")), "set_text", ("hi",)),
        (root.add(slikui.TextArea, on_change=log("area")), "set_text", ("hi",)),
        (root.add(slikui.SearchBox, on_change=log("search")), "set_text", ("hi",)),
        (root.add(slikui.Expander, "e", on_toggle=log("exp")), "set_open", (False,)),
    ]
    for w, name, args in cases:
        getattr(w, name)(*args)
    assert got == [], got  # silent by default

    for w, name, args in cases:
        getattr(w, name)(*args, True)  # same value again: still silent
    assert got == [], got

    expected = []
    for w, name, args in cases:
        before = len(got)
        # a different value, fired
        alt = {"set_checked": (False,), "set_value": None, "set_color": (slikui.Color(9, 9, 9),),
               "set_selected": (0,), "set_text": ("yo",), "set_open": (True,)}[name]
        if alt is None:
            alt = (slikui.Vec2(0.5, 0.5),) if isinstance(w, slikui.Vec2Pad) else (5,)
        getattr(w, name)(*alt, True)
        assert len(got) == before + 1, (name, got[before:])


def test_tuple_kwargs_spread_across_setter_arguments():
    ui, root = make_ui()
    slider = root.add(slikui.Slider, range=(0, 100), value=40)
    assert slider.value == 40  # in range only if set_range(0, 100) ran
    slider.set_value(250)
    assert slider.value == 100
    # A setter taking one sequence still gets the tuple whole, not spread.
    lv = root.add(slikui.ListView, items=("a", "b", "c"))
    ui.tick(0.0, 1 / 60)
    assert lv.row_rect(2).h > 0 and lv.row_rect(3).h == 0  # exactly three rows
    # Neither form fits: the plain call's error is reported.
    import pytest
    with pytest.raises(TypeError):
        root.add(slikui.Slider, range=(1, 2, 3))
