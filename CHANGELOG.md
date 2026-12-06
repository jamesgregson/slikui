# Changelog

## Unreleased

### Added

- **`show_file_dialog(ctx, options, done)`**: one call to ask for files or a
  folder. It uses the host's native chooser when one is installed
  (`Context::set_file_dialog_host`), and a modal `FileBrowser` otherwise.
  `FileDialogOptions` covers mode (`Open`, `Save`, `Folder`), title, start
  folder, a suggested Save name, named filters (`FileFilter`) and multiple
  selection. `done` gets the paths on the UI thread, or none on cancel.
- **Native file chooser on SDL3.** `sdl::attach_services` installs SDL's
  chooser (`sdl::file_dialog_host`), so `show_file_dialog` opens the system
  dialog. The new overload `attach_services(ctx, window)` makes it modal to
  the window; `SdlWindow::attach` uses it. Define
  `SLIKUI_NO_NATIVE_FILE_DIALOGS` to keep the `FileBrowser`.
- `filter_extensions(FileFilter)`: the extensions a filter's globs name, for
  choosers that filter by extension.
- **`slikui/platform/native_file_dialog.hpp`**: the system file chooser
  without SDL. `native::file_dialog_host(parent)` returns a host for
  `Context::set_file_dialog_host`:
  - Windows: `IFileOpenDialog` / `IFileSaveDialog`. COM is loaded at run
    time, so there is nothing extra to link.
  - macOS: `NSOpenPanel` / `NSSavePanel` through the Objective-C runtime.
  - Linux: zenity, or kdialog on KDE, run on a background thread. When
    neither is installed, `show_file_dialog` opens the `FileBrowser`.
- **Native file chooser on GLFW.** `glfw::attach_services` (and
  `GlfwWindow::attach`) installs it, kept over the window on Windows and
  macOS. Each answer calls `glfwPostEmptyEvent()` to wake
  `glfwWaitEvents()`. `glfw::file_dialog_host(window)` builds the host on
  its own.
- **Python**: `slikui.show_file_dialog(ctx, done, *, mode, title, start_dir,
  default_name, filters, multiple)`. Filters are `FileFilter` objects or
  `(name, [globs])` pairs. Also new: `FileDialogMode` (an alias of
  `FileBrowser.Mode`), `FileFilter`, `FileDialogOptions`,
  `filter_extensions`, `Context.post`, `Context.set_file_dialog_host`,
  `Context.use_native_file_dialogs(parent=0)`, `Context.host_dialog_open`,
  the `ListView` multi-select API and `FileBrowser.set_multiple` /
  `selections` / `on_pick_many`. `glfw_input.attach_services` and
  `sdl_input.attach_services` install the native chooser; pass
  `native_file_dialogs=False` to opt out.
- **Files dropped from the desktop.** `Widget::on_drop_files(fn,
  patterns)` takes files dragged onto the widget or anything inside it.
  The nearest widget whose patterns (globs on the file name) match gets
  the matching paths; a drop that matches nothing moves outward, then to
  `Context::on_files_dropped(fn(paths, pos))`. Modal dialogs, popups and
  open file choosers are respected. While files are dragged over the window
  (SDL3), `Context::file_drag_target()` gets an accent outline
  (`set_drop_highlight`). Hosts report drops with `Context::drop_files`,
  `drag_files_over` and `drag_files_end`, or a `FileDropEvent` through
  `Context::handle`.
- **Drops on GLFW and SDL3.** `GlfwInput` installs a drop callback
  (`glfw::drop_event`), and `SdlInput` turns SDL's drop events into one drop
  with every path plus drag positions (`sdl::DropCollector`). Both queue
  `FileDropEvent`s in `drops()` and deliver them in `dispatch`, so
  `GlfwWindow` and `SdlWindow` need no change.
- **`DropZone`**: a dashed box to drop files on, or click to choose them
  with `show_file_dialog`. `set_patterns`, `set_multiple`, `set_mode`
  (files or a folder) and `on_files`. It lights up while files are dragged
  over it. The showcase's Media page and `examples/06_sdl_opengl` have one.
- `glob_match`, `path_file_name` and `path_matches` (in
  `core/file_dialog.hpp`); `FileBrowser` uses the same glob matching.
- **Python**: `Widget.on_drop_files`, `Context.drop_files` /
  `drag_files_over` / `drag_files_end` / `on_files_dropped` /
  `file_drag_target` / `drop_highlight`, `App.drop_files`,
  `slikui.FileDropEvent`, `slikui.DropZone`; `glfw_input` and `sdl_input`
  deliver drops (`drop_event`, `DropCollector`). Python widgets may
  override `paints_drop_highlight`.
- `Context::post(fn)`: run a function on the UI thread at the start of the
  next `tick()`. Safe to call from any thread. If `fn` throws, the
  exception leaves `tick()` and the functions queued after it run at the
  next tick.
- `Context::set_file_dialog_host`, `host_dialog_open()` and
  `start_host_file_dialog` for backends that provide a native chooser.
  While one is open, the app gets no input apart from resizes and focus
  loss.
- **`ListView` multi-select**: `set_multi_select(true)`. Ctrl/Cmd-click
  toggles a row, Shift-click selects a range, Shift with the move keys
  extends it, and Ctrl/Cmd+A selects every row. `selection()`,
  `set_selection(rows)`, `is_selected(row)` and
  `on_selection_change(void(std::vector<size_t>))`, which fires in
  single-select mode too.
- **`FileBrowser` multiple files**: `set_multiple(true)` (Open mode) picks
  several files. The name field lists them quoted (`"a.png" "b.png"`).
  `selections()` and `on_pick_many(void(std::vector<std::string>))`;
  `on_pick` still fires, with the first path.

### Changed

- Apps that call `attach_services` (GLFW or SDL3, C++ or Python) or
  `GlfwWindow::attach` / `SdlWindow::attach` now get the system file chooser
  from `show_file_dialog`. Code that opens a `FileBrowser` directly is
  unaffected.
- On Windows, including the GLFW backend now includes `<windows.h>` (with
  `NOMINMAX` and `WIN32_LEAN_AND_MEAN`). Define
  `SLIKUI_NO_NATIVE_FILE_DIALOGS` to leave it out.
- The showcase's File > Open... (C++ and Python) uses `show_file_dialog`
  with multiple selection, so it shows the system chooser. The C++ showcase
  now calls `win.attach`, so it also gets the system clipboard and cursor
  shapes, as the Python one already did.
- `FileBrowser::Mode` is now an alias of `slikui::FileDialogMode`. Code
  that names `FileBrowser::Mode::Open` (and so on) is unaffected.

### Fixed

- **Windows builds with `<windows.h>`.** The native file chooser includes
  it, and its `MessageBox` macro turned later uses of `slikui::MessageBox`
  into the Win32 function `MessageBoxA`, so the Python module did not
  compile on Windows. `MessageBox` is now declared with the macro switched
  off, with `MessageBoxA` / `MessageBoxW` aliases on Windows, so
  `slikui::MessageBox` works whichever header comes first. A local variable
  named `small` (a `<rpcndr.h>` macro) was renamed. The `dist` CI build now
  includes `<windows.h>` both before and after slikui.
- **`Dropdown` lists scroll.** A popup with many items ran off the window
  and the rows past the edge could not be reached. The list now shows up to
  12 rows (`Dropdown::set_max_visible_items`) and scrolls past that, or
  sooner if the window is shorter. It opens with the selected row in view.
  The popup uses the new `ScrollArea::set_fit_content(max_height)`, which
  sizes a `ScrollArea` to its content, up to a maximum height.
- `dist/slikui.hpp` did not compile on Windows: it includes the OpenGL
  backend, which stopped with an `#error` there. `opengl.hpp` now compiles
  to nothing on Windows (`OpenglSink` was never supported there, since
  Windows' system GL is 1.1). `SLIKUI_HAS_OPENGL` is defined where
  `OpenglSink` exists.

## 0.7.0

### Added

- **Keyboard focus ring.** The focused widget draws an accent outline after
  keyboard navigation (Tab, arrow keys, Home/End, PageUp/PageDown), and not
  after a click. `Context::focus_visible()` / `set_focus_visible(bool)`
  (Python `ctx.focus_visible`). Widgets can override `draws_own_focus()`,
  `focus_rect()` and `paint_focus_ring(env)`. TextField, TextArea and
  DragValue keep their accent border instead.
- **`ListView` keyboard navigation.** It is now focusable. Up/Down,
  Home/End and PageUp/PageDown move the selection, scroll it into view and
  fire `on_select`. Enter/Space fire `on_activate`.
  `set_single_click_activate(bool)` makes a single click activate too.
- **`Dropdown` keyboard navigation.** It is now focusable. While closed,
  Up/Down and Home/End step the selection. Space, Enter or Alt+Down open the
  list with focus in it; arrows move the highlight, Enter or a click
  commits, Escape cancels. `Dropdown::popup_list()`.
- `Context::reveal_rect(widget, rect)`: scroll a widget's scrolling
  ancestors so a rect is in view.
- **Menu keyboard navigation.** Up/Down (wrapping, skipping disabled rows
  and separators), Home/End, first-letter jumps, Enter/Space to choose,
  Right/Left to open and close submenus. `Menu::active_item()`,
  `highlight_first()`, `highlight_last()`, `MenuItem::label()` and
  `MenuItem::activate()`.
- **Tabs and Segmented keyboard navigation.** They are now focusable:
  Left/Right select the previous/next item (wrapping), Home/End the
  first/last.
- **TreeView keyboard navigation.** It is now focusable. Up/Down move
  through the visible rows, Home/End and PageUp/PageDown jump. Right opens a
  closed row or steps into an open one's first child; Left closes an open
  row or steps to the parent. New `TreeView::on_activate(fn)`: double-click,
  or Enter/Space.
- **Table keyboard navigation.** It is now focusable. Up/Down, Home/End and
  PageUp/PageDown move the row selection and scroll it into view. New
  `Table::on_activate(fn)` (double-click, Enter/Space) and
  `Table::row_rect(i)`.
- **Keyboard for the remaining widgets.** Switch and Expander also toggle
  on Enter. Slider: PageUp/PageDown move a tenth of the range. Splitter:
  focusable (Tab, or a click on the divider), the arrow keys move the
  divider 10 px (Shift 50 px) and Home/End move it to the ends. Vec2Pad:
  focusable, the arrow keys nudge 1% (Shift 10%). ColorEdit: focusable,
  Space/Enter open the picker with focus on its R field, and Escape returns
  focus to the swatch. ScrollArea scrolls on the Up/Down, PageUp/PageDown
  and Home/End keys a widget inside leaves unconsumed.
- **LogView scrollback.** The wheel, Up/Down, PageUp/PageDown and Home/End
  scroll through older lines. At the newest line it follows new entries;
  scrolled back, it holds its place. `scrollback()` / `set_scrollback(n)`.
- `IconButton::set_focusable(bool)`. `Widget::focus_on_child_click()`: a
  focusable container can decline focus from clicks on its children
  (Splitter and Expander do).
- `Widget::draws_own_focus()` is overridable from Python, for custom widgets
  that paint their own focus indicator.
- **F10 opens the menu bar** of the active window, or of the topmost modal
  dialog if it has one. The title used last opens with its first row lit.
  When the menus close (an item chosen, Escape, a click elsewhere), focus
  returns to where it was. F10 again, or F10 over any other popup, closes
  them. `Context::open_menu_bar()` (Python `ctx.open_menu_bar()`) does the
  same for apps binding other keys; `Widget::activate_menu_bar()` is the
  hook a menu bar implements.
- **MenuBar keyboard navigation.** The bar is one Tab stop (the title last
  used). Left/Right move between titles; Down/Enter/Space open a menu with
  its first row lit, Up with its last. Inside an open bar menu, Left/Right
  switch to the neighbouring menu.

### Changed

- **Setters no longer fire callbacks unless asked.** Every setter for a
  value that a callback reports takes a last `fire_callback` argument,
  default `false`, and runs the callback only when it is `true` and the
  value changed. Before, `Slider::set_value`, `DragValue::set_value`,
  `Vec2Pad::set_value`, `ColorEdit::set_color` and
  `Segmented::set_selected` fired by default; pass `true` to keep that.
  `Checkbox`/`Radio`/`Switch::set_checked` no longer fire when the value
  is unchanged. New `fire_callback` arguments on `TextField`, `TextArea`
  and `SearchBox::set_text`, `ListView`, `Tabs`, `Dropdown`, `TreeView`
  and `Table::set_selected`, `TreeView::set_expanded`, `Expander::set_open`
  and `Splitter::set_fraction`. Python matches (`fire_callback=False`).
- **Popups are now the top layer, above dialogs.** Order from the bottom:
  tree, toasts, modal dim, dialogs, popups (menus, `Dropdown` lists,
  popovers, tooltips). `open_dialog` and `close_dialog` close the popup
  stack. Escape closes the topmost popup before the topmost dialog.
- **New Tab stops.** ListView, Dropdown, Tabs, Segmented, TreeView, Table,
  Splitter, Vec2Pad, ColorEdit, LogView and the MenuBar (one stop for the
  whole bar) now take keyboard focus, so Tab visits them and clicking them
  focuses them. SearchBox's magnifier is no longer a Tab stop.
- Clicking inside an Expander's body no longer focuses the Expander; only
  its header does.
- Closing a popup that holds keyboard focus returns focus to the widget
  focused when it opened (it used to clear focus).
- **An open popup gets key presses and text input first** unless focus is
  already inside a popup, so a menu opened by click or right-click responds
  to the arrow keys. Keys it doesn't consume go to the focused widget as
  before. An open menu swallows typing, so letters no longer reach a
  TextField behind it.
- A click that closes the popup it lands in (a `Dropdown` row) no longer
  moves focus into the closed popup; focus stays where the close put it.

### Fixed

- **Python builder: tuple keywords for multi-argument setters.**
  `root.add(slikui.Slider, range=(0, 100))` used to fail because the
  tuple reached `set_range` as one argument. A tuple that doesn't fit as
  one argument is now spread across the setter's arguments.
- **Labels that exactly fit their width no longer elide or wrap.** A widget
  sized from `text_size()` and drawn back into that width (a `Segmented`
  segment, a fitted `Label`) gets the width back through float round trips
  and could land a few millionths of a pixel short. The text then came out
  as "Libr..." or wrapped its last word, despite the room to spare. Fit
  checks now allow `text::kFitSlack` (0.01 raster px), and `Segmented`
  allows the same slack when deciding whether segments keep their natural
  width.
- **`Dropdown` lists, popovers and tooltips opened inside a dialog showed
  under it** (dimmed, for a modal one), and clicks on them went to the
  dialog. A list hanging past a modal dialog's edge was also blocked by the
  modal trap. A press on the modal backdrop now closes open popups.
- Right-clicking the app behind a modal dialog no longer opens a context
  menu.
- **Tab focus reaches dialogs and respects modality.** Tab and Shift+Tab used
  to skip dialog contents (and, with a modal open, moved focus to the app
  behind it). They now cycle through the tree, dialogs and popups, and a
  modal dialog confines them to itself, the dialogs above it and the popups.

## 0.6.0

### Added

- **Python subclasses of `Panel`, `Column` and `Row`** dispatch overrides
  (`on_event`, `paint`, `measure`, ...) like `slikui.Widget` subclasses, and
  `super()` reaches the built-in behaviour. A `Panel` subclass used as a popup
  root now receives `PopupClosed`. `Column()` / `Row()` gain constructors for
  this.
- `FileBrowser::set_filters(globs)` (case-insensitive `*` / `?`; folders
  always listed), `set_show_hidden(bool)`, `commit()` and `list_scroll()`.
- `FileBrowser::Mode::Folder`: pick a directory. Only folders are listed,
  there is no name field, and Choose picks the selected folder (or the one
  being shown). `FileBrowser::mode()`.
- `IconButton::set_icon_painter(fn(list, area, color))` draws a custom
  icon in the tint a built-in would get. `set_icon` switches back. Python
  also gains `slikui.paint_icon(list, icon, area, color)` and
  `slikui.icon_name(icon)`.
- `Context::hold_while_open(widget, std::shared_ptr<void>)`: keep a token
  alive while a popup or dialog is open; it is released after the widget
  closes.
- **Per-part tooltips**: `Widget::tooltip_at(pos)` (overridable, Python
  too) gives the tooltip text for the pointer position. `TreeView::Row`
  gains `tooltip`, and `TreeView`, `ListView` and `Segmented` show the full
  text of a row, item or segment drawn cut off with "...".
  `Context::tooltip_text()` returns the text showing now.
- `ListView::on_activate(fn)`: double-click on an item.
- **Python: replayable `DrawList`s.** `slikui.DrawList()` can be created
  from Python. `append(other, offset)` replays a recorded list in one call,
  and `extend(array, offset)` appends from a `DRAWCMD_DTYPE` array. Both
  check the commands and reject unbalanced clips. `reserve(n)` and
  `clip_balanced` are also new. C++ gains
  `DrawList::append(const DrawCmd*, n, offset)`, and `append`'s offset now
  defaults to zero.
- `PaintEnv::visible_rect` (Python: `env.visible_rect`): the part of the
  frame a widget's drawing can show through, narrowed by every enclosing
  clip, so `paint()` can skip off-screen parts.
- `TreeView::on_toggle(fn(index, open))` for arrow clicks,
  `Row::expanded` (initial state, default open) and
  `set_natural_width(w)`.
- `Label::set_align(TextAlign)` / `set_valign(TextVAlign)` (Python: enum
  or `"center"` / `"middle"` / ...) place the text inside a label bigger
  than its text. Each wrapped line is aligned on its own. Default left/top
  as before.
- `Segmented::set_fill(bool)`: span the parent (Column width, Row leftover)
  with segments sharing the width evenly; `segment_rect(i)`.
- `MenuBar::set_background(Color)`.
- `TextField::scroll_x()`.
- `is_text_key(Key)`: whether a key types a character (letters, digits,
  punctuation, Space, keypad).
- Python: `TextArea.text` property; until now the text could only be read
  through `on_change`.
- Keypad keys: `Key::Kp0`-`Kp9`, `KpDecimal`, `KpDivide`, `KpMultiply`,
  `KpSubtract`, `KpAdd`, `KpEqual`, mapped by the GLFW and SDL backends (C++
  and Python) and labelled `Num0`, `Num+`, ... by `shortcut_label`.
- `Widget::destroy_hook`: a process-wide callback run from `~Widget` (null by
  default; the Python bindings use it).
- **130 new built-in icons** (156 in all), covering navigation (`ArrowLeft` -
  `ArrowDown`, `Home`, `Menu`, `MoreHorizontal`, `MoreVertical`,
  `ExternalLink`, `Maximize`, `Minimize`), editing (`Edit`, `Cut`, `Paste`,
  `Undo`, `Redo`, `Link`, `Filter`, `Sort`, `DragHandle`), files (`File`,
  `FolderOpen`, `Download`, `Upload`, `Share`, `Print`), view (`ZoomIn`,
  `ZoomOut`, `List`, `EyeOff`, `Image`, `Sidebar`, `Layers`), status
  (`Info`, `Warning`, `Error`, `Help`, `Bell`), marking (`Star`, `Heart`,
  `Pin`, `Bookmark`, `Flag`, `Tag`), media (`FastForward`, `Rewind`,
  `Repeat`, `Shuffle`, `Volume`, `Mute`, `Mic`, `Music`) and misc (`Unlock`,
  `Moon`, `User`, `Mail`, `Calendar`, `Clock`, `Globe`, `Power`, `Code`,
  `Terminal`) and 3D view manipulation (`Pan`, `RotateX`, `RotateY`,
  `RotateZ`, `RotateFree`; zoom uses `ZoomIn` / `ZoomOut` / `Search`) and
  3D editing (`Vertex`, `Edge`, `Face` selection modes; `Cube`, `Sphere`,
  `Cylinder`, `Cone`, `Plane` primitives; `Mesh`, `Wireframe`, `Solid`,
  `Texture`, `Material`, `UV`, `Normal`; `Modifier`, `Light`, `Bone`,
  `Keyframe`, `Curve`, `Extrude`, `Scale`, `Axes`, `Snap`, `Pivot`,
  `Hierarchy`, `Torus`), painting (`Brush`, `Eraser`, `Fill`, `Eyedropper`,
  `Airbrush`, `Select`, `Lasso`, `MagicWand`, `Crop`, `Gradient`, `Palette`,
  `Text`, `Stamp`, `Blur`) and vector drawing (`Pointer`, `DirectSelect`,
  `Pen`, `Rectangle`, `Ellipse`, `Polygon`, `Line`, `Union`, `Subtract`,
  `Intersect`, `AlignLeft` / `AlignCenter` / `AlignRight` / `AlignTop` /
  `AlignMiddle` / `AlignBottom`, `Group`, `Ungroup`, `BringForward`,
  `SendBackward`, `FlipH`, `FlipV`). Existing enum values are unchanged. `icon_count` gives the
  size of the set, and the docs show all icons in one image
  (`docs/images/icons.png`).

### Changed

- `Icon::Folder` and `Icon::Trash` are redrawn to be easier to recognise: a
  single folder outline with its tab, and a lidded bin with a handle.
- **`MenuBar` no longer fills `theme.surface`**: like `Toolbar`, it is
  transparent by default, so the window background shows (in the Light theme
  it used to be a white strip). `set_background` restores a fill.
- **`FileBrowser`: a single click on a folder selects it; double-click enters
  it** (it used to enter on one click). Double-clicking a file picks it, and
  Enter in the name field or Open with a folder selected acts likewise.
  Dotfiles are hidden by default.
- Python: defining a protocol method (`on_event`, `paint`, `measure`, ...) on
  a subclass of a built-in other than `Widget` / `Panel` / `Column` / `Row`
  raises `TypeError` at class creation; such overrides were silently ignored.
- Python: using a wrapper of a built-in widget after the tree destroyed it
  (`remove`, `clear_children`, `App.close()`) raises `TypeError` with a
  nanobind `RuntimeWarning`, instead of reading freed memory.
- **Python: `Context.tick`, `render` and `handle` release the GIL** while the
  C++ work runs, so other Python threads (audio callbacks, workers) keep
  running during a frame. Python overrides, callbacks and Python render sinks
  take the GIL back when called. Because the GIL no longer serialises other
  threads against the frame, touching widgets from a non-UI thread is now a
  real data race. It was never supported.
- Python: a widget passed to `push_popup`, `open_context_menu` or
  `open_dialog` is kept alive by the context while it is open. A temporary
  (`ctx.push_popup(Panel(), ...)`) used to be freed at once, and the next
  frame read freed memory. `set_context_menu` still borrows (keep the
  Menu alive), and now accepts `None` to clear.
- Python: `Context.set_cursor_host` takes a typed callable,
  `Callable[[Cursor], None]`.
- The vendored nanobind carries a small patch (`nb_inst_forget_refs`); see
  `third_party/nanobind/SLIKUI_PATCHES.md`.

### Fixed

- **`TreeView` cost scales with the rows on screen.** It used to draw every
  visible row each frame and measure every label (collapsed or not) on
  `set_rows`. A 40k-row tree's first frame took about 10 s and now takes
  about 20 ms. Paint skips rows outside `visible_rect`, and labels are
  measured lazily as rows become visible. The natural width is now the
  widest *visible* row, so it can change when rows are expanded or
  collapsed. `ListView` and `Table` also skip off-screen rows when
  painting.
- Text measuring slowed down linearly with the number of distinct
  strings: once the layout cache was full, every new string rescanned it.
  New strings now cost the same no matter how many have been seen.
- A focused `TextField`, `SearchBox`, `TextArea` or a `DragValue` being
  typed into now consumes the `KeyPress` of the characters it types. Before,
  the press bubbled up, so app shortcuts handled in an ancestor's
  `on_event` fired while the user typed (typing "g" ran a G shortcut).
  Ctrl/Cmd chords and keys like the F-keys still bubble.
- A showing tooltip ignored `set_tooltip` (new text or `""`) until the
  pointer left the widget. It now swaps or closes at once, and moving
  between rows of a list swaps per-row tips without the hover delay.
  Closing a tooltip no longer closes the app's other popups with it.
- `TextField` and `TextArea` typed two spaces per Space keystroke: one from
  the `KeyPress` and one from the `TextInput` the backends also send. Space
  is now inserted from `TextInput` only.
- `TextField` / `SearchBox`: text is clipped to the field. A long placeholder
  elides with an ellipsis instead of drawing over neighbouring widgets, and typed text
  wider than the field scrolls horizontally to keep the caret visible.
  Password fields place the caret and selection by the shown `*` glyphs.
- `Slider` and `Switch` no longer animate from the minimum / off position to
  their initial state: state set before the first tick snaps (a `tick(dt=0)`
  snapshot shows the real value). Later changes still animate.
- `FileBrowser` in a big folder grew past the window and hid the name field
  and Open/Cancel; the list now scrolls inside a dialog that fits the window.
  `list().set_selected(i)` now updates `selection()`.
- Python: `.children` (and any other widget-returning call) could hand back a
  stale wrapper of a different type when a new widget reused a destroyed
  one's address.
- `Context::handle_event` raised a `-Wswitch` warning on Clang/GCC (no
  `PopupClosed` case). No behaviour change.
- The `FileBrowser` tests failed on Windows: they compared paths as strings
  with `/` separators against native `\` paths, and used a hard-coded `/tmp`.
- The `DrawList` replay speed test could fail on busy CI runners: it now
  takes the best of several runs and asks for a 3x (not 10x) speedup.

## 0.5.0

### Added

- **Custom widgets draw text** (C++ and Python): `env.text(pos, str, opts)`
  and `env.text_in(rect, str, opts)` draw in the theme font, size and color
  unless told otherwise, and return the rect the text occupies. Options
  (`TextOpts`) cover font family, size, color, bold, italic, underline,
  strikethrough, alignment, vertical anchor (top/middle/baseline/bottom),
  wrapping and overflow (clip/ellipsis). Python takes them as keyword
  arguments. Layouts are cached by the context, so per-frame calls are cheap.
- `Context::text_size`, `text_metrics` and `text_layout` (a kept
  `TextBlock` with `hit_test`, `caret_rect` and `selection_rects`, drawn with
  `env.draw`).
- **Font families**: `Context::add_font(family, path, style, face)` /
  `add_font_memory`, with roles `"body"`, `"heading"`, `"mono"` and custom
  names. Missing bold/italic faces are synthesized. `.ttc` collections load
  any face (`face = -1` picks it by style). `find_system_font_face(role,
  style)` finds installed sans/mono faces.
- `Label::set_bold`, `set_italic`, `set_underline`, `set_strike` and
  `set_font(family)`.
- `utf8_encode` / `utf8_append` in `core/utf8.hpp`.
- Text examples: `python -m slikui.examples.text` and its C++ twin
  `examples/07_text` (Label styles, font families, text-drawing custom
  widgets, drag-to-select on a `TextBlock`).

- `Widget::theme_changed()` (Python: override `theme_changed`): called on
  every widget on the tick after `Context::theme()` changed - UI scale,
  preset, palette or metrics. `Theme` gains `operator==`.
- `Context::toast_count()` / `toast(i)` (Python: `ctx.toast_count`,
  `ctx.toast(i)`); `push_toast` returns the toast widget.
- **`Widget::remove(child)` / `clear_children()`** (C++ and Python): destroy a
  subtree. Safe from event handlers and callbacks - a widget can remove
  itself in its own `on_click`; focus, hover, capture, press targets and
  popup anchors are dropped at once and destruction waits for the running
  `handle()`/`tick()`. `ScrollArea` forwards both to its content.
- **`Widget::set_expand(bool)`** (builder: `expand=True`): any widget shares
  leftover main-axis space like `Spacer` - e.g. a `ScrollArea` or `Splitter`
  filling the rest of a `Column`.
- **ScrollArea scroll API**: `scroll_y()`, `max_scroll()`, `set_scroll_y`,
  `scroll_to_top`, `scroll_to_bottom`, `scroll_to(rect)` /
  `scroll_to(widget)`; `TreeView::row_rect(i)` and `ListView::row_rect(i)`
  to reveal a row.
- `Key::Equal`, `LeftBracket`, `RightBracket`, `Backslash`, `Semicolon`,
  `Grave` (appended; existing values unchanged), mapped by the GLFW and SDL
  backends (C++ and Python). `shortcut_label` now names punctuation keys
  (`Ctrl+=`, `Ctrl+]`, ...) and `Insert`.
- Python builder: custom widget classes receive the kwargs their `__init__`
  names (`row.add(Knob, value=3, tooltip="t")` calls `Knob(value=3)`, then
  `set_tooltip`); previously every kwarg was treated as a setter.
- `Color::from_float(r, g, b, a = 1)` (Python `Color.from_float`) and
  Python `Constraints(min, max)`.
- Python `Container.set_padding(left, top, right, bottom)` (per side).
- **`Event::Type::PopupClosed`**: a popup's (or dialog's) root widget is told
  when it leaves the screen, whatever closed it - click outside, Escape,
  focus loss, a menu action, `close_popups`/`close_dialog`. Delivered after
  the closing event (reopening from the handler is safe) and skipped when the
  popup was reopened within the same pass. Owned popups are destroyed only
  after their notification.
- `Menu::on_close(fn)` (Python `Menu.on_close`), pairing `on_open`. Closed
  menus also drop their rows' hover highlight, so a reopened menu doesn't
  flash the last-hovered row.

### Changed

- **Toasts are their own passive layer** (above popups, below dialogs) instead
  of entries on the popup stack. They are never hit-tested, so clicks, hover
  and wheel reach whatever is under them, and they neither close nor are
  closed by popups (a press outside a menu, Escape, focus loss). Several
  toasts stack upward from the bottom-right corner, 12 px from the edges.
  `popup_count()` no longer counts toasts - use `toast_count()`.
- `Segmented` fits its frame: segments keep their natural width when there is
  room; otherwise short labels stay whole and the long ones shrink, eliding
  with "...".
- `TreeView` and `ListView` elide row labels that don't fit the frame.
- **Tighter `ScrollArea` spacing**: content sits 2 px inside the viewport
  (was 8) and 6 px from the scrollbar thumb (was 12), so scrolled content
  lines up with its siblings and highlights run close to the bar.
  `set_content_insets(left, right)` restores more room where wanted.

### Fixed

- **`Dialog::on_close` fires for every way a dialog closes**: Escape and
  `Context::close_dialog` skipped it (only the X button / `request_close`
  fired it). It now runs once, after the closing event.
- **An open toast no longer swallows clicks**: the first press anywhere
  outside it closed the toast and was dropped (the press never reached its
  widget, so no Click either).
- **Text widgets follow runtime UI-scale changes** (zoom): Button, Checkbox,
  Radio, Slider, Segmented, Tabs, Dropdown, Expander, DragValue, TreeView,
  ListView, Table, Plot, LogView, Menu/MenuBar, Toast and tooltips kept text
  laid out at the scale of their first layout, so their sizes and text
  drifted after a zoom.
- `Segmented` text no longer runs past the control (and its click targets
  past its frame) when it is narrower than its labels.
- `TreeView` / `ListView` row text no longer runs past the widget; `TreeView`
  no longer under-measures its width at UI scales above 1 (the indent part
  was divided by the scale).
- **Glyphs no longer vanish when the font atlas fills**: the atlas grows by
  512x512 pages (each its own texture) instead of silently dropping glyphs.
- Font sizes that differed by less than 1 px (e.g. 15.2 and 15.6) shared one
  glyph raster; the cache now keys on 1/4-px size steps. Text at fractional
  HiDPI scales can shift by up to 1/8 px as a result.
- `utf8_next` rejects overlong encodings, surrogates, values above U+10FFFF
  and sequences truncated at the end of the string (all decode as U+FFFD).
- **Single-line `Label`s no longer wrap at high UI scale** (about 2.5x and
  up): `measure` reported the ink width, but wrapping decides on the advance
  width, which is several raster px wider at large sizes, so the last word
  dropped onto a second line outside the label's frame.
- **`TreeView::set_rows` re-labels rows**: after the first layout, rows kept
  their old text, and growing the row count read past the end of the label
  cache.
- `TreeView` chevrons point down when a row is expanded (both states drew
  `>`).
- **`CrossMode::Center` centers every child**: children whose
  `stretch_cross()` is false (Button, Switch, most custom widgets) were
  top-aligned regardless of the cross mode.
- **Children added to an attached widget join its context immediately.**
  Widgets that build children lazily (e.g. in `measure`) work inside popups
  and dialogs - their labels never drew there - and draw on their first frame
  everywhere. Popups and dialogs are also re-attached every tick, like the
  root tree.
- `Menu` items and `MenuBar` titles clear their hover highlight when the
  pointer leaves (several items could show hover at once).
- **Menu rows share the menu's width**: each item used to be only as wide as
  its own text, so hover highlights had different widths and shortcut hints
  didn't line up. Labels sit 12 px in, keeping the 32 px checkmark gutter
  only in menus that have a checkable item; a hint on a submenu row no
  longer overlaps its chevron.
- The software renderers (`software::Sink`, `CanvasSink`) clip lines: lines
  bled a pixel past clip edges, and a line entirely outside the clip could
  paint a full row or column along its edge at fractional scales.

## 0.4.1

### Fixed

- **Clipped content is no longer pickable.** Hit-testing now honors
  `clip_rect()`: widgets scrolled out of a `ScrollArea` (e.g. behind a tab
  header) no longer steal clicks, hover, tooltips or context menus from what
  is actually drawn there.
- **Tab focus scrolls into view.** Moving keyboard focus with Tab/Shift+Tab
  scrolls every enclosing `ScrollArea` so the focused widget is visible.
- **Hover highlights clear on leave** in `ListView`, `Tabs`, `TreeView`,
  `Table`, `Segmented` and the `Splitter` divider.
- **`Splitter` clips each pane**: content overflowing a squeezed pane no longer
  paints or picks over the divider or the other pane.

### Added

- `Widget::child_clip_rect(child)` (per-child clip, honored by painting and
  hit-testing) and `Widget::scroll_into_view(rect)` hooks.

### Removed

- `Widget::dispatch(Event)`: an unused broadcast helper that ignored pointer
  position and clipping. Route events through `Context::handle`.

## 0.4.0

Added OpenGL renderer support in python. Batcher collects draw calls and is
reused across most renderers. Split input from windowing with GLFW. Added 
SDL3 support. Miscellaneous bug fixes.

### Added

- **`IRenderSink::release(id)`** (optional, default no-op): called when an
  `Image`, `ImageView` or `CompareView` is destroyed, so sinks can free its
  texture. Previously every image widget leaked its texture for the life of
  the sink. The software and OpenGL sinks implement it (OpenGL defers the
  `glDeleteTextures` to the next `render()`).
- **`Context::release_texture(id)`** and **`Context::invalidate_textures()`**
  (re-upload the font atlas and every live widget texture after a sink lost
  them).
- Python: **`DrawList.as_array()`** - zero-copy read-only structured view of
  the frame's commands (`slikui.DRAWCMD_DTYPE`), ~18x cheaper than iterating
  `DrawCmd` objects. **`RenderSink.release()`** is overridable;
  `Sink.texture_count` / `CanvasSink.texture_count` for leak checks.
- **`GpuBatcher`** (`render/batcher.hpp`, API-agnostic): DrawList -> one
  20-float instance per drawable command + scissor/texture batches, with
  reference GLSL 330 shaders matching the software rasterizer's coverage.
- Python: **`slikui.GLSink`** (PyOpenGL `RenderSink` on `GpuBatcher`) and
  **`slikui.GlApp`** (App-like shell over it): the UI draws straight into
  your GL context. ~0.5 ms/frame on the gallery vs ~3 ms for the C++
  software sink (~55 ms for `CanvasSink`). Also `slikui.GpuBatcher`,
  `GpuKind`, `GPU_VERTEX_SHADER` / `GPU_FRAGMENT_SHADER`,
  `read_framebuffer()`.
- Python: **`slikui.ModernGLSink`** - the same sink over a
  `moderngl.Context` (~0.36 ms/frame on the gallery).
- **GLFW input without the window**: `backends/glfw/glfw_input.hpp` -
  event builders (`mouse_button_event`, `cursor_pos_event`, `key_event`,
  ...), `map_button`, `GlfwInput` (installs slikui's callbacks on YOUR
  `GLFWwindow*`, chaining to existing ones and restoring them on
  destruction, without touching the user pointer) and `attach_services`
  (clipboard + cursors). `GlfwWindow` is now window creation on top of it
  (same API, plus `input()`). Python twin: `slikui.glfw_input` /
  `slikui.GlfwInput`.
- **SDL3 backend** (`backends/sdl/`, SDL 3.2+), same layering as GLFW:
  `sdl_input.hpp` - `translate()` (SDL_Event -> slikui events), `SdlInput`
  (one window's events, text input, queue/dispatch), `attach_services`;
  `sdl_window.hpp` - `SdlWindow` (window + GL 3.3 context + input).
  Python: `slikui.sdl_input` / `slikui.SdlInput` (PySDL3). New
  `examples/06_sdl_opengl`, `python/examples/sdl_demo.py`; tests
  `slikui_sdl_input` (SDL's real event queue, dummy video driver) and
  `slikui_sdl_gl_parity`.
- **`Context::wants_mouse(pos)` / `wants_keyboard()`** for hosts that share
  input with their own scene, and `Widget::mouse_transparent()` (true for
  `Column`, `Row`, `Spacer`; overridable, also from Python).
  `python/examples/glfw_demo.py` uses them instead of its own panel test,
  so its hint box now counts as UI.
- `tests/gl_parity.cpp` (ctest `slikui_gl_parity`, built when GLFW is
  found; skips without a display): `OpenglSink` vs software sink offscreen,
  2/255 per channel.
- `python/benchmarks/bench_render.py`: ms/frame per sink on the gallery.

### Changed

- **`shortcut_label` is plain ASCII on every platform**: "Cmd+Shift+S",
  "Ctrl+S", "Alt+Left" (Apple used the symbol form with the command,
  option and arrow glyphs). Digit keys now label as "Ctrl+1".
  `fit_shortcut_label` always spells such symbols out (the font argument is
  unused); menu hints written with them render as text.
- **The repository is ASCII-only** - sources, tests, examples, docs and
  generated files (`dist/slikui.hpp`, the type stub). Example and showcase
  labels/transcripts use "-", "->", "..." instead of typographic symbols.
  `python/tests/test_ascii.py` enforces it.
- **`OpenglSink` rewritten on `GpuBatcher`**: instanced quads (80 bytes per
  command instead of 6 x 68-byte vertices), one draw per batch, blending
  via `glBlendFuncSeparate` so destination alpha is correct when rendering
  into a transparent FBO. RGBA images now sample `GL_NEAREST` (as the
  software sink does; was `GL_LINEAR`). New `shutdown()`; disables
  depth/cull/stencil in `render()`.
- Python `--window` examples and `python/examples/glfw_demo.py` draw the UI
  with `GlApp`; `--software` keeps the CPU rasterizer + texture blit.
- Python: **`TexUpload.pixels` is a zero-copy read-only ndarray view**
  (`(H, W)` uint8 for Alpha8, `(H, W, 4)` for Rgba8) instead of `bytes`.
  `bytes(up.pixels)` still works; the view is valid only during `upload()`.

### Fixes

- **Software sink (and `CanvasSink`): glyph/image quads cover pixels by
  center.** They looped from `int(x)`/`int(y)`, so a fractionally placed
  glyph also painted the row/column whose center lies outside it, sampling
  past its atlas cell - faint dots from the neighbouring glyph above some
  letters (e.g. G, C). Text now matches the GPU sinks to 2/255. Text pixels
  at glyph edges shift slightly in software output.
- **GLFW mouse buttons: right and middle were swapped.** GLFW numbers them
  LEFT=0, RIGHT=1, MIDDLE=2; slikui uses MouseLeft=0, MouseMiddle=1,
  MouseRight=2. `GlfwWindow` passed GLFW's number through unmapped, as did
  the Python `--window` host and `python/examples/showcase.py` - a right
  click arrived as a middle click and vice versa, so context menus opened
  on middle-click and never on right-click. `python/examples/glfw_demo.py` was already correct.
- `GlfwWindow` dropped the modifier state of mouse presses/releases
  (Shift-click arrived without Shift).
- `python/examples/showcase.py` only forwarded a handful of keys and only
  vertical scroll; it now uses `GlfwInput` like the other hosts.
- Images inside a `Dialog` are now uploaded (dialogs were skipped when
  collecting texture uploads, so they drew nothing).
- A texture widget moved to another `Context` re-uploads its pixels under
  its new id (it was never marked dirty, so it drew nothing).
- `OpenglSink` drew nothing for zero-length lines; the software sink draws
  a dot, and now both do.
- `python/examples/glfw_demo.py` (software UI path): translucent panels
  accumulated alpha frame over frame until opaque (the UI target was never
  cleared), and the blit multiplied alpha twice.

## 0.3.0

The input model now delivers what custom widgets expect, and the Python
package documents itself.

### Behavior changes (C++ and Python)

- **Every mouse button reaches widgets.** Middle and right presses are now
  dispatched (previously only left presses were; right *releases* already
  were, unpaired). Built-in widgets act on the left button only, so a
  right- or middle-click no longer activates buttons, drags sliders, etc.
  A right press on a widget with a context menu still opens the menu; that
  press and its release are not delivered.
- **`KeyRelease` is dispatched** to the focused widget (else the hovered
  one), only for presses the tree received - no orphan releases for Tab,
  Escape or shortcut chords.
- **Key presses with nothing focused** go to the hovered widget instead of
  hit-testing the event's unset position.
- **`FocusLost` reaches widgets**: the widget losing focus receives it, and
  so does the mouse-capture widget when the app loses focus (cancel drags
  there). Previously it only reset Context state.
- **`Button` and the toolbar's `IconButton` fire on `Click`** and un-hover /
  disarm on `MouseLeave` (previously the hover highlight and pressed state
  could stick after the pointer left).
- **Shift+Tab** now moves focus backwards (it re-selected the current
  widget).

### Fixes

- **Text at 1x no longer picks up slivers of neighboring glyphs.** The
  software renderers (C++ and Python) sampled glyphs half a texel off, which
  also softened all text slightly; they now sample at texel centers like
  the OpenGL backend.
- **Text laid out during paint shows on its first frame.** The font atlas
  was uploaded before painting, so glyphs first needed in `paint` (the
  Slider's value, TextField metrics) were missing for a frame, and a
  Slider's value text vanished on frames that showed new digits.
- **Shortcut hints never show missing-glyph boxes.** Menus spell out any
  symbol the font lacks (`CtrlShiftS` -> `Ctrl+Shift+S`, `<-` -> `Left`).
- Software renderer: RGBA image sampling clamped the row against the
  texture's width instead of its height.

### New

- Event types `Click`, `DoubleClick`, `MouseEnter`, `MouseLeave`,
  `FocusGained` (appended: existing enum values are unchanged).
- `Event::clicks` - consecutive-click count on press/release/click
  (`kMultiClickTime` 0.4 s on the tick clock, `kMultiClickSlop` 4 px);
  `Event::repeat` for auto-repeat key presses.
- `Key::Num0` ... `Key::Num9` (appended).
- `Widget::paint_over` - drawn after the children, for decorations.
- Destroyed widgets are dropped from the Context's focus / hover / capture
  / press state (no dispatch into freed widgets); widgets that outlive their
  Context are safe to destroy. `Context` has a destructor and is
  non-copyable.
- `Context::hovered()`.
- `Font::has_glyph(cp)`; `fit_shortcut_label(font, label)` and
  `shortcut_label(key, mods, font)`.
- `TextField`: double-click selects a word, triple-click selects all.
- GLFW backend: digit keys; auto-repeat is a press with `repeat` set (it
  was translated as a release); mouse move and scroll events carry the
  current modifiers.

### Python

- Mouse capture: `Context.capture_mouse(w)` / `release_mouse(w)`;
  `Widget.context`, `Widget.focused`, `Widget.request_focus()`,
  `Widget.set_cursor(...)`; `Context.set_focus`, `.focused`, `.hovered`,
  `.root`.
- Python overrides for `paint_over`, `clip_rect` and `attached`.
- `Event.clicks`, `.repeat`, `.super`, `.shortcut_mod`;
  `Event.MULTI_CLICK_TIME` / `MULTI_CLICK_SLOP`; `key_press(..., repeat=)`.
- **Custom widgets can keep references to their own children**
  (`self.slider = self.add(slikui.Slider)`, callbacks capturing them)
  without leaking. Widget-returning methods on widgets no longer keep
  their host's wrapper alive (a link the garbage collector could not
  see); wrappers are views, valid until the tree drops the widget.
- `shortcut_label(key, mods, context)` spells out symbols the context's
  font lacks.
- Every example file runs when copied out of the package, and every
  snippet the docs quote is self-contained (imports included).
- `slikui.Event` is exported (it was listed in `__all__` but missing, which
  broke `from slikui import *`).
- `EventType` is arithmetic (`int(e.type)` works); readable `repr()` for
  `Event`, `Rect`, `Vec2`, `Size`; `Label.text` and `Button.text` getters.
- Type stubs: `slikui/_slikui.pyi` ships in the wheel (generated by
  `tools/gen_stubs.py`, drift-checked by the test suite). Docstrings on the
  `Widget` protocol methods describe event delivery.
- Shipped examples: new `controls`, `keyboard`, `renderer` and `window`;
  `events` and `paint` rewritten for the new model.
  `python -m slikui.examples --where` and `--contract` (the event contract,
  measured live); a `slikui-examples` command. The wheel CI runs every
  example's smoke pass.
