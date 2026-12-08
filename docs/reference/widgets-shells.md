# Shells & dialogs

Floating shells live on their own layer above the tree and below popups (so
a dropdown list inside a dialog shows over it): dialogs and message boxes,
toasts, the status bar, the log console, and the image viewers.
`GroupBox` and `SearchBox` are pictured here too - they are simple composites
(a titled `Panel` and a `TextField` with magnifier/clear) that share the
family's capture.

## Dialog and MessageBox

`Dialog` has a draggable title bar with a close button and a `content()`
column. `MessageBox` adds an action-button row. A **modal** dialog dims the
app and traps presses outside it. Escape or the X button closes.

=== "C++"

    ```cpp
    auto mb = std::make_unique<slikui::MessageBox>("Delete", "Remove 'dragon.obj'?");
    mb->set_modal(true);
    mb->add_button("Delete", [&] { remove_item(); });
    mb->add_button("Cancel", nullptr);
    ctx.open_dialog(std::move(mb));   // owned; or open_dialog(mb) to borrow
    ```

=== "Python"

    ```python
    mb = slikui.MessageBox("Delete", "Remove 'dragon.obj'?")
    mb.set_modal(True)
    mb.add_button("Delete", lambda: remove_item())
    mb.add_button("Cancel", lambda: None)
    ui.ctx.open_dialog(mb)            # kept alive by the context while open
    ```

![A modal MessageBox - the app behind it dims and presses outside are trapped](../images/dialog.png)

| API | Signature |
|-----|-----------|
| `set_title` | `(std::string)` |
| `set_modal` | `(bool)` |
| `set_position` | `(Vec2)` |
| `on_close` | `(std::function<void()>)` - once per close, however it closes (X, Escape, `close_dialog`), after the closing event |
| `add_button` | MessageBox - `(label, fn)` |

On Windows, `<windows.h>` defines `MessageBox` as a macro, and slikui
includes it for the system file chooser. Write `slikui::MessageBox`: it
works whichever header comes first. A bare `MessageBox` under
`using namespace slikui;` is ambiguous with the Win32 function there.

## Toast

Auto-dismissing corner notices: `ctx.push_toast(std::make_unique<Toast>("Saved"), 3.0)`
- the second argument is the lifetime in seconds. `set_icon(Icon)` adds a
procedural icon. Toasts never take input: clicks pass through to whatever is
under them, and open menus/popups are unaffected. Several stack upward.

=== "Python"

    ```python
    ui.ctx.push_toast("Saved", 3.0)
    ```

![Toast with a procedural icon, posted for 60 s in the capture](../images/toast.png)

## GroupBox

A titled panel - a `Panel` with a caption, for grouping related controls.

=== "C++"

    ```cpp
    auto& gb = left.add<slikui::GroupBox>("Light");
    gb.add<slikui::Checkbox>("Enabled", true);
    gb.add<slikui::Slider>(0.f, 1.f);
    ```

=== "Python"

    ```python
    gb = left.add(slikui.GroupBox, "Light")
    gb.add(slikui.Checkbox, "Enabled", True)
    gb.add(slikui.Slider, 0, 1)
    ```

![groupbox](../images/groupbox.png)

## SearchBox

The magnifier is decorative and not a Tab stop. If you give `icon_button()` an action, call `set_focusable(true)` on it.

A `TextField` with a magnifier icon and a clear button. `on_change` fires on
every edit, `on_submit` on Enter.

=== "C++"

    ```cpp
    left.add<slikui::SearchBox>().set_placeholder("Search assets...");
    ```

=== "Python"

    ```python
    left.add(slikui.SearchBox, placeholder="Search assets...")
    ```

![searchbox](../images/searchbox.png)

## LogView

Scrollback: the wheel scrolls, and so do Up/Down (a line), PageUp/PageDown (a page), Home (the oldest line) and End (back to the newest) while the log is focused or hovered. At the newest line the view follows new entries; scrolled back, it holds its place. `scrollback()` / `set_scrollback(lines)`.

A severity-colored autoscrolling console - pair it with `StatusBar` for
feedback, or feed it event logs from demo panels (the showcase does exactly
this).

=== "C++"

    ```cpp
    auto& log = top.add<slikui::LogView>();
    log.log(slikui::LogView::Level::Info, "loaded scene.dragon (24 ms)");
    log.log(slikui::LogView::Level::Warning, "missing texture: bark_d");
    log.log(slikui::LogView::Level::Error, "shader compile failed");
    log.log(slikui::LogView::Level::Success, "thumbnail bake complete");
    ```

=== "Python"

    ```python
    log = top.add(slikui.LogView)
    log.log(slikui.LogView.Level.Info, "loaded scene.dragon (24 ms)")
    log.log(slikui.LogView.Level.Warning, "missing texture: bark_d")
    log.log(slikui.LogView.Level.Error, "shader compile failed")
    log.log(slikui.LogView.Level.Success, "thumbnail bake complete")
    ```

![logview](../images/logview.png)

## StatusBar

Status text with transient messages plus right-side widgets - a typical home
for `Spinner`s or scale indicators.

=== "C++"

    ```cpp
    root.add<slikui::StatusBar>().set_text("60 fps | 1,440 objects");
    ```

=== "Python"

    ```python
    root.add(slikui.StatusBar).set_text("60 fps | 1,440 objects")
    ```

![statusbar](../images/statusbar.png)

## show_file_dialog

The simplest way to ask for a file or folder. It uses the host's native
chooser when the backend installed one (`Context::set_file_dialog_host`),
and a modal `FileBrowser` otherwise. Either way `done` runs once, on the UI
thread, with the chosen paths, or with none when the user cancels.

=== "C++"

    ```cpp
    slikui::show_file_dialog(ctx,
        {.mode = slikui::FileDialogMode::Open,
         .filters = {{"Images", {"*.png", "*.jpg"}}},
         .multiple = true},
        [](std::vector<std::string> paths) {
            for (auto& p : paths) load_file(p);
        });
    ```

=== "Python"

    ```python
    def done(paths):
        for p in paths:
            load_file(p)

    slikui.show_file_dialog(ui.ctx, done, mode=slikui.FileDialogMode.Open,
                            filters=[("Images", ["*.png", "*.jpg"])],
                            multiple=True)
    ```

A native chooser runs at the start of the next `tick()`, outside event
handling, because it may block until the user closes it. While it is open
the app gets no input. `show_file_dialog` returns the `FileBrowser` when it
opened one at once (no host), else `nullptr`.

| `FileDialogOptions` field | Meaning |
|-----|-----------|
| `mode` | `FileDialogMode::Open`, `Save` or `Folder` |
| `title` | window title; empty: the chooser's default |
| `start_dir` | folder to start in; empty: the chooser's default |
| `default_name` | Save: the suggested file name |
| `filters` | `std::vector<FileFilter>`, each `{name, {globs...}}`; empty: every file. Native choosers filter by extension, so prefer `*.ext` patterns |
| `multiple` | Open: allow several files |

The GLFW and SDL backends' `attach_services` install the system chooser
(see [Native file chooser](../guide/backends.md#native-file-chooser)).
`ctx.use_native_file_dialogs()` does the same by hand. A backend can provide
its own chooser with `ctx.set_file_dialog_host(host)`, where
`host` is `bool(const FileDialogOptions&, FileDialogDone done)`. Return
`false` to decline (slikui opens a `FileBrowser`), or `true` and call `done`
once, from any thread. A `done` destroyed without being called counts as a
cancel.

## DropZone

A dashed box that takes files dragged in from the desktop, or opens
`show_file_dialog` when clicked (or on Enter / Space when focused). Both
routes end in `on_files`, always with at least one path: a cancelled
chooser, or a drop where nothing matched, calls nothing. While files are
dragged over it (SDL3 reports the drag; GLFW only the drop) it fills with
the accent colour.

=== "C++"

    ```cpp
    panel.add<slikui::DropZone>("Drop images here")
        .set_patterns({"*.png", "*.jpg"})
        .set_multiple(true)
        .on_files([](std::vector<std::string> paths) {
            for (auto& p : paths) load_image(p);
        });
    ```

=== "Python"

    ```python
    panel.add(slikui.DropZone, "Drop images here",
              patterns=["*.png", "*.jpg"], multiple=True,
              on_files=lambda paths: [load_image(p) for p in paths])
    ```

| API | Signature |
|-----|-----------|
| `DropZone(title)` | default `"Drop files here"` |
| `set_title` / `set_hint` | `(std::string)` - the two lines; the hint defaults to `"or click to browse"`, `""` hides it |
| `set_patterns` | `(std::vector<std::string>)` - globs on the file name: which dropped files count, and the chooser's filter. Empty: every file |
| `set_multiple` | `(bool)` - several files per drop or pick; otherwise only the first is kept |
| `set_mode` | `(FileDialogMode)` - `Open` (files, the default) or `Folder`: the chooser picks a folder and drops keep only folders. `Save` counts as `Open` |
| `set_dialog_title` | `(std::string)` - the chooser's title; empty: the zone's title |
| `on_files` | `(std::function<void(std::vector<std::string>)>)` |
| `browse` | `()` - open the chooser now, as a click does. An answer that arrives after the zone is gone is dropped |
| `drag_over` | `() -> bool` - files are being dragged over it now |

`DropZone` takes drops through `Widget::on_drop_files` (see
[Files dropped from the desktop](../guide/input-events.md#files-dropped-from-the-desktop)),
so calling `on_drop_files` on it yourself replaces its handler.

## FileBrowser

Lists real directories for Open/Save flows. `set_path` starts it somewhere;
`on_pick(path)` receives the result. Click a file to choose it; double-click
a file to pick it at once, or a folder to enter it (Enter in the name field
picks too). The list scrolls inside the dialog, which shrinks to fit the
window, so the buttons stay reachable in big folders.

`Mode::Folder` picks a directory instead. Only folders are listed, there is
no name field, and the button reads **Choose**. Double-clicking a folder still
enters it. Choose picks the selected folder, or the folder being shown when
nothing (or `..`) is selected, so it always picks something.

`set_multiple(true)` lets Open pick several files with Ctrl/Cmd-click and
Shift-click. The name field then lists them quoted (`"a.png" "b.png"`), and
`on_pick_many` receives every path.

=== "C++"

    ```cpp
    auto fb = std::make_unique<slikui::FileBrowser>(slikui::FileBrowser::Mode::Open);
    fb->on_pick([](const std::string& path) { load_file(path); });
    ctx.open_dialog(std::move(fb));
    ```

=== "Python"

    ```python
    fb = slikui.FileBrowser(slikui.FileBrowser.Mode.Open)
    fb.on_pick(lambda path: load_file(path))
    ui.ctx.open_dialog(fb)
    ```

![The FileBrowser dialog open on the shell layer over real directories](../images/browser.png)

| API | Signature |
|-----|-----------|
| `set_path` / `path` | `(std::string)` / `() -> std::string` |
| `set_filters` | `(std::vector<std::string>)` - globs (`*`, `?`, case-insensitive) a file must match one of; empty = all. Folders always show |
| `set_show_hidden` | `(bool)` - dotfiles are hidden by default |
| `selection` | `() -> std::string` - chosen file, `""` if none; follows `list().set_selected(i)` too. Folder mode: the chosen folder (never empty) |
| `set_multiple` / `multiple` | `(bool)` / `() -> bool` - Open mode only: pick several files |
| `selections` | `() -> std::vector<std::string>` - every chosen path; `selection()` is the first |
| `commit` | `() -> bool` - pick the selection, as the Open/Save/Choose button does |
| `mode` | `() -> Mode` - `Open`, `Save` or `Folder` |
| `on_pick` | `(std::function<void(std::string)>)` - with `set_multiple`, the first path |
| `on_pick_many` | `(std::function<void(std::vector<std::string>)>)` |
| `list` / `list_scroll` / `name_field` / `open_button` | the parts |

## ImageView and CompareView

`ImageView` pans/zooms RGBA bitmaps over a checkerboard; `CompareView` splits
two images with a draggable divider (`set_fraction`). Both take pixels via
`set_pixels` / `set_pixels_a` / `set_pixels_b`.

=== "C++"

    ```cpp
    auto& views = root.add<slikui::Row>();
    views.set_gap(10);
    views.add<slikui::ImageView>().set_pixels(64, 48, grad.data());
    auto& cv = views.add<slikui::CompareView>();
    cv.set_pixels_a(64, 48, grad.data());
    cv.set_pixels_b(64, 48, grad2.data());
    cv.set_fraction(.62f);
    ```

=== "Python"

    ```python
    views = root.add(slikui.Row, gap=10)
    views.add(slikui.ImageView).set_pixels(64, 48, grad)
    cv = views.add(slikui.CompareView)
    cv.set_pixels_a(64, 48, grad)
    cv.set_pixels_b(64, 48, grad_rb)
    cv.set_fraction(0.62)
    ```

![ImageView over its checkerboard; CompareView splitting two gradients at 62%](../images/imageviews.png)

## As pictured

Every image on this site is real output from `tools/components_capture.cpp`
(`gradient_rgba()` there builds a small RGBA test bitmap). The capture opens
the MessageBox dialog and posts a toast, so both appear over the panel:

=== "C++"

    ```cpp
    auto grad = gradient_rgba();                       // helper in the capture tool
    std::vector<std::uint8_t> grad2 = grad;
    for (std::size_t i = 0; i < grad2.size(); i += 4)
        std::swap(grad2[i], grad2[i + 2]);             // R/B swapped for image B

    auto& top = root.add<slikui::Row>();
    top.set_gap(10);
    auto& left = top.add<slikui::Column>();
    left.set_gap(8);
    auto& gb = left.add<slikui::GroupBox>("Light");
    gb.add<slikui::Checkbox>("Enabled", true);
    gb.add<slikui::Slider>(0.f, 1.f);
    left.add<slikui::SearchBox>().set_placeholder("Search assets...");
    auto& log = top.add<slikui::LogView>();
    log.log(slikui::LogView::Level::Info, "loaded scene.dragon (24 ms)");
    log.log(slikui::LogView::Level::Warning, "missing texture: bark_d");
    log.log(slikui::LogView::Level::Error, "shader compile failed");
    log.log(slikui::LogView::Level::Success, "thumbnail bake complete");

    auto mb = std::make_unique<slikui::MessageBox>("Export", "Render 128 frames at 4K?");
    mb->add_button("Export", nullptr);
    mb->add_button("Cancel", nullptr);
    mb->set_position({300, 26});
    ctx.open_dialog(std::move(mb));
    auto toast = std::make_unique<slikui::Toast>("Screenshot saved");
    toast->set_icon(slikui::Icon::Camera);
    ctx.push_toast(std::move(toast), 60.0);

    auto& views = root.add<slikui::Row>();
    views.set_gap(10);
    views.add<slikui::ImageView>().set_pixels(64, 48, grad.data());
    auto& cv = views.add<slikui::CompareView>();
    cv.set_pixels_a(64, 48, grad.data());
    cv.set_pixels_b(64, 48, grad2.data());
    cv.set_fraction(.62f);
    root.add<slikui::StatusBar>().set_text("60 fps | 1,440 objects");
    ```

=== "Python"

    ```python
    grad, grad_rb = ...  # small RGBA gradients - see slikui/examples/gallery.py
                         # (python -m slikui.examples.gallery)

    top = root.add(slikui.Row, gap=10)
    left = top.add(slikui.Column, gap=8)
    gb = left.add(slikui.GroupBox, "Light")
    gb.add(slikui.Checkbox, "Enabled", True)
    gb.add(slikui.Slider, 0, 1)
    left.add(slikui.SearchBox, placeholder="Search assets...")
    log = top.add(slikui.LogView)
    log.log(slikui.LogView.Level.Info, "loaded scene.dragon (24 ms)")
    log.log(slikui.LogView.Level.Warning, "missing texture: bark_d")
    log.log(slikui.LogView.Level.Error, "shader compile failed")
    log.log(slikui.LogView.Level.Success, "thumbnail bake complete")

    mb = slikui.MessageBox("Export", "Render 128 frames at 4K?")
    mb.add_button("Export", lambda: None)
    mb.add_button("Cancel", lambda: None)
    mb.set_position(slikui.Vec2(300, 26))
    ui.ctx.open_dialog(mb)
    ui.ctx.push_toast("Screenshot saved", 60.0)   # icon: Toast.set_icon in C++

    views = root.add(slikui.Row, gap=10)
    views.add(slikui.ImageView).set_pixels(64, 48, grad)
    cv = views.add(slikui.CompareView)
    cv.set_pixels_a(64, 48, grad)
    cv.set_pixels_b(64, 48, grad_rb)
    cv.set_fraction(0.62)
    root.add(slikui.StatusBar).set_text("60 fps | 1,440 objects")
    ```

![shells](../images/shells.png)

!!! tip

    Widgets can request cursor shapes via `set_cursor` - hosts map them to
    system cursors (`GlfwWindow::attach` does this). See
    [Input & events](../guide/input-events.md#cursor-shapes).
