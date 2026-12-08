# Input & events

Backends translate native events into one `slikui::Event` vocabulary;
`Context::handle` routes them. Your application code rarely constructs events
by hand in C++ - the [window layer](backends.md) does it - but the vocabulary
is the same on every platform and it is exactly what you translate (or
synthesize in tests) yourself.

To react to what the user does with the built-in widgets, you don't need
events at all: use their callbacks (`on_click`, `on_change`, ...), see
[Callbacks](callbacks.md). Events matter when you write your own widget or
host.

## The event vocabulary

Hosts send raw input:

| Event | Carries | Notes |
|-------|---------|-------|
| `MouseMove` | `pos`, `delta`, `mods` | logical points, y-down |
| `MousePress` / `MouseRelease` | `button`, `pos`, `mods`, `clicks` | any button; routed through hit-testing |
| `Scroll` | `pos`, `scroll`, `mods` | wheel ticks |
| `KeyPress` / `KeyRelease` | `key`, `mods`, `repeat` | focus-routed; `repeat` marks auto-repeat presses |
| `TextInput` | `codepoint` | Unicode scalar, to the focused widget |
| `FocusLost` | - | the app lost focus: cancels drags, closes popups |
| `FrameResize` | `pos` = pixel size | converted to the logical frame |

The Context synthesizes these for widgets (hosts never send them):

| Event | When | Delivered to |
|-------|------|--------------|
| `Click` | press + release on the same widget, any button; `clicks` = 1, 2, 3... | the pressed widget, bubbling |
| `DoubleClick` | after the `Click` whose `clicks == 2` | the pressed widget, bubbling |
| `MouseEnter` / `MouseLeave` | the pointer entered / left the widget *and its descendants* | that widget only |
| `FocusGained` / `FocusLost` | keyboard focus moved (or the app lost focus mid-drag) | that widget only |
| `PopupClosed` | this popup or dialog left the screen (click outside, Escape, focus loss, menu action, `close_popups`, ...); sent after the closing event, skipped if it was reopened in the same pass | the popup's root widget only |

`clicks` counts presses of the same button within
`Event::kMultiClickTime` (0.4 s, Python `slikui.Event.MULTI_CLICK_TIME`) and
`kMultiClickSlop` (4 px) of the previous one. Events carry no timestamps, so
the timing is measured on the Context's tick clock: headless tests must
advance ticks between clicks.

=== "C++"

    ```cpp
    // You normally receive these from the window layer; synthesizing works
    // the same way (headless tests do exactly this):
    ctx.handle(slikui::Event::mouse_press({60, 40}));
    ctx.handle(slikui::Event::text_input('h'));
    ```

=== "Python"

    ```python
    ui.handle(slikui.mouse_press((60, 40)))   # click through hit-testing
    ui.handle(slikui.text_input("h"))         # into the focused TextField
    ui.handle(slikui.scroll(pos, (0, -1)))    # wheel, "ctrl+shift" mods supported
    ```

Python event constructors (`slikui.mouse_press`, `text_input`, `scroll`,
`key_press`, ...) build real `Event` values that drive the real dispatch path
- the simulated-input tests use them.

![A synthesized press opens this Dropdown popup - the capture harness drives
exactly these constructors through the real dispatch path](../images/views.png)

## Routing rules

1. **Hit-testing** - the deepest visible widget containing the pointer wins.
2. **Bubble up** - the event dispatches up the parent chain until a widget
   consumes it (widgets return `true` from `on_event`). Enter/Leave,
   FocusGained/FocusLost and PopupClosed never bubble.
3. **Every button** - left, middle and right presses all reach widgets
   (built-ins act on the left button only). A right press on a widget with a
   context menu opens the menu instead; that press and its release are not
   delivered.
4. **Focus** - key/text events go to the focused widget; with nothing
   focused, key events go to the hovered widget. A left click focuses the
   nearest focusable ancestor of the hit; <kbd>Tab</kbd> /
   <kbd>Shift</kbd>+<kbd>Tab</kbd> cycle focusables in tree order;
   <kbd>Escape</kbd> clears focus. Tab, Escape and shortcut chords are
   consumed by the Context. A `KeyRelease` is delivered only for a press the
   tree received.
   The focused widget gets an accent focus ring after keyboard navigation
   (Tab, arrow keys, Home/End, PageUp/PageDown) and none after a click, like
   `:focus-visible` on the web (`Context::focus_visible`). Text widgets
   show focus with their accent border instead. Override
   `Widget::draws_own_focus`, `focus_rect` or `paint_focus_ring` to change
   it. Closing a popup that holds focus returns focus to the widget that
   was focused when it opened.
   While a popup is open and focus is not inside one, `KeyPress` and
   `TextInput` go to the topmost popup's root first (a `Menu` uses them to
   navigate); whatever it doesn't consume continues to the usual target.

### Widget keys

| Widget | Keys (when focused) |
|--------|---------------------|
| Button, IconButton | Enter / Space click |
| Checkbox, Radio | Space toggles |
| Switch, Expander | Space / Enter toggle |
| Slider | arrows a step, PageUp/PageDown a tenth, Home/End the ends |
| DragValue | arrows a step, Enter to type a value, Escape cancels |
| Vec2Pad | arrows 1% (Shift 10%) |
| Tabs, Segmented | Left/Right (wrapping), Home/End |
| ListView, Table | Up/Down, Home/End, PageUp/PageDown; Enter/Space `on_activate` |
| TreeView | as ListView; Right opens / enters, Left closes / goes to the parent |
| Dropdown | Up/Down/Home/End step while closed; Space/Enter/Alt+Down open |
| ColorEdit | Space/Enter open the picker |
| Menu (open) | Up/Down, Home/End, letters, Enter/Space, Right/Left for submenus |
| MenuBar | one Tab stop; Left/Right between titles, Down/Enter/Space/Up open; F10 from anywhere |
| Splitter | arrows along the split 10 px (Shift 50 px), Home/End |
| LogView | Up/Down, PageUp/PageDown, Home/End scroll back (hovered too) |
| ScrollArea | Up/Down, PageUp/PageDown, Home/End that a widget inside left unconsumed |

Escape closes the topmost popup, then the topmost dialog, then clears focus.
F10 opens the menu bar (and closes open popups); focus returns where it was
once the menus close.
   A focused text widget (`TextField`, `SearchBox`, `TextArea`, a
   `DragValue` being typed into) consumes the `KeyPress` of every key that
   types a character: letters, digits, punctuation, Space and keypad keys,
   unless <kbd>Ctrl</kbd>/<kbd>Cmd</kbd> is held. So typing never triggers a
   key handler further up the tree. The character itself arrives as
   `TextInput`. Ctrl/Cmd chords and keys like the F-keys still bubble.
   `is_text_key(key)` tells which keys count.
5. **Popups** - clicking outside a popup dismisses it. Popups are owned by
   the context and destroyed at the end of `handle`, never during dispatch.
6. **Mouse capture** - a widget calls `ctx->capture_mouse(this)` (Python:
   `self.context.capture_mouse(self)`) on press to receive every following
   move and the release, even outside its bounds, and `release_mouse` when
   done. If the app loses focus mid-drag, the capturing widget receives
   `FocusLost` - cancel the drag there.

## Watching events: the shipped EventProbe demo

`slikui.examples.events` is a custom widget whose whole job is narrating
every event it receives into a LogView - enter/leave, press/release/click,
double-click, a captured drag that leaves the widget, scroll, the
right-click context menu, focus gained/lost, focus-routed keys (press and
release) and text. Its `--smoke` pass drives the whole vocabulary
synthetically and asserts each event arrives, in order, exactly where the
routing rules above say it should. The probe is also the reference drag
idiom - capture on press, release on release, cancel on `FocusLost`:

--8<-- "includes/examples/eventprobe.md"

Run it: `python -m slikui.examples.events` (headless screenshot) or
`--smoke` for the scripted pass. For a one-screen summary measured on your
installed build, run `python -m slikui.examples --contract`.

## Menus, context menus and shortcuts

`MenuBar`/`Menu` are built once and opened as borrowed popups; any widget can
carry a right-click menu; global accelerators run before widget dispatch (a
modifier is required, so typing never triggers one). Full details and code:
[Menus & toolbars](../reference/widgets-menus.md).

=== "C++"

    ```cpp
    viewport.set_context_menu(&view_menu);          // right-click
    ctx.add_shortcut(slikui::Key::R, slikui::ModCtrl, render_fn);
    ```

=== "Python"

    ```python
    viewport.set_context_menu(view_menu)            # right-click
    ctx.add_shortcut(slikui.Key.R, slikui.mods("ctrl"), render_fn)
    ```

`Key` names physical keys: letters, top-row digits (`Num0`-`Num9`),
punctuation, and the numeric keypad (`Kp0`-`Kp9`, `KpDecimal`, `KpDivide`,
`KpMultiply`, `KpSubtract`, `KpAdd`, `KpEqual`; keypad Enter arrives as
`Enter`). Bind both `Equal` and `KpAdd` to serve either zoom key.

![The View menu opened as a borrowed popup over a viewport - the capture calls
`open_context_menu`, which is exactly what a right-click does](../images/contextmenu.png)

## Clipboard

`TextField`/`TextArea` read and write the host clipboard through
`ctx.set_clipboard_source` / `ctx.set_clipboard_sink`. The GLFW backend wires
the system clipboard; without a host the Ctrl/Cmd+A/C/X/V shortcuts are
silent no-ops.

## Files dropped from the desktop

Files dragged from Explorer, Finder or a Linux file manager onto the window
go to the nearest widget under the drop point that takes them. Give a
widget a handler with `on_drop_files(fn, patterns)`. `patterns` are globs
on the file name (`"*.png"`; `*`, `?`, case-insensitive) and empty means
every path, folders included. The handler gets only the paths its patterns
match; when none match, the drop moves on to the next widget outward that
takes drops, and finally to `ctx.on_files_dropped(fn)`, which also gets the
drop position. Disabled widgets take nothing.

=== "C++"

    ```cpp
    canvas.on_drop_files([&](std::vector<std::string> paths) {
        for (auto& p : paths) open_image(p);
    }, {"*.png", "*.jpg"});
    ctx.on_files_dropped([&](std::vector<std::string> paths, slikui::Vec2) {
        status.set_text("can't open " + std::to_string(paths.size()) + " file(s) here");
    });
    ```

=== "Python"

    ```python
    canvas.on_drop_files(lambda paths: [open_image(p) for p in paths],
                         ["*.png", "*.jpg"])
    ui.ctx.on_files_dropped(
        lambda paths, pos: status.set_text(f"can't open {len(paths)} file(s) here"))
    ```

A drop closes open popups unless it lands on one. While a modal dialog is
open, only drops on the dialog (or a popup above it) count; while a native
file chooser is open, none do.

While files are being dragged over the window, `ctx.file_drag_target()` is
the widget that would take them, and it gets an accent outline. Only SDL3
reports the drag; with GLFW the files simply arrive on the drop. File names
are not known until the drop, so every widget with a handler counts while
dragging, whatever its patterns. Turn the outline off with
`ctx.set_drop_highlight(false)`; a widget that draws its own (like
[`DropZone`](../reference/widgets-shells.md#dropzone)) overrides
`paints_drop_highlight()` to return true.

The window backends report drops for you (`GlfwInput`, `SdlInput` and the
window classes built on them). A host of your own calls
`ctx.drop_files(pos, paths)`, and, if it can, `ctx.drag_files_over(pos)` and
`ctx.drag_files_end()`; see
[File drops](backends.md#file-drops).

## Tooltips

Any widget carries a tooltip with `set_tooltip("...")`. It appears after a
~0.6 s hover delay and dismisses on mouse-away or click. Because setters
return `Widget&` (no deducing-this before C++23), base-class setters like
`set_tooltip` must come **last** in a chain.

=== "C++"

    ```cpp
    auto& row = root.add<slikui::Row>();
    row.set_gap(10);
    row.add<slikui::Button>("Save");
    row.add<slikui::Button>("Delete all")
        .set_tooltip("Removes every item - this cannot be undone");
    ```

=== "Python"

    ```python
    row = root.add(slikui.Row, gap=10)
    row.add(slikui.Button, "Save")
    row.add(slikui.Button, "Delete all",
            tooltip="Removes every item - this cannot be undone")
    ```

![tooltip](../images/tooltip.png)

A tooltip that is showing follows changes. Calling `set_tooltip` with new
text swaps it at once, and `""` closes it.

**Different tips for different parts of a widget.** The context asks the
hovered widget for its text at the pointer each tick, through
`tooltip_at(pos)`. It defaults to the `set_tooltip` text. When the answer
changes under a showing tooltip, the tooltip swaps without waiting for the
delay again, so moving down a list reads row after row. The built-ins use
this:

- `TreeView`: a row's own `Row::tooltip`; otherwise its full label when the
  row shows it cut off with "...".
- `ListView` and `Segmented`: the full text of an item or segment drawn
  cut off.
- Otherwise each falls back to the widget's `set_tooltip` text.

A custom widget can override `tooltip_at` (Python too):

```python
class Halves(slikui.Widget):
    def tooltip_at(self, pos):
        return "left" if pos.x < self.bounds.x + self.bounds.w / 2 else "right"
```

## Cursor shapes

Widgets request cursor shapes with `set_cursor(slikui::Cursor::...)` - hosts
map them to system cursors via `ctx.set_cursor_host` (`GlfwWindow::attach`
does this; in Python `ctx.set_cursor_host(fn)`).
