// slikui/core/file_dialog.hpp - file chooser request types.
//
// Apps ask for a file with slikui::show_file_dialog (widgets/shells.hpp).
// The request goes to the host's native chooser when one is installed
// (Context::set_file_dialog_host - the SDL3 and GLFW backends do this in
// attach_services), and to the in-UI FileBrowser otherwise:
//
//   slikui::show_file_dialog(ctx,
//       {.mode = slikui::FileDialogMode::Open,
//        .filters = {{"Images", {"*.png", "*.jpg"}}}},
//       [](std::vector<std::string> paths) { /* empty: cancelled */ });
#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace slikui {

enum class FileDialogMode : std::uint8_t { Open, Save, Folder };

// A named group of glob patterns, e.g. {"Images", {"*.png", "*.jpg"}}.
// Patterns use `*` and `?` and match case-insensitively. Native choosers
// mostly filter by extension: a pattern that is not "*.ext" (or "*") may be
// shown as "all files" there.
struct FileFilter {
    std::string name;
    std::vector<std::string> patterns;
};

struct FileDialogOptions {
    FileDialogMode mode = FileDialogMode::Open;
    std::string title;        // empty: the chooser's default ("Open", ...)
    std::string start_dir;    // empty: the chooser's default
    std::string default_name; // Save: the suggested file name
    std::vector<FileFilter> filters; // empty: every file
    bool multiple = false;    // Open: allow picking several files
};

// The extensions a filter names, for native choosers that filter by
// extension: "*.png" -> "png", "*.tar.gz" -> "tar.gz", and patterns such as
// "data_*.csv" or "notes.txt" widen to "csv" / "txt". A pattern with no
// usable extension ("*", "*.*", "Makefile", "*.?pp") makes the whole filter
// {"*"}, every file: showing too much beats hiding what the app asked for.
// Duplicates are dropped.
inline std::vector<std::string> filter_extensions(const FileFilter& f) {
    auto wild = [](const std::string& s) { return s.find_first_of("*?") != std::string::npos; };
    std::vector<std::string> out;
    for (const std::string& p : f.patterns) {
        size_t dot = p.find('.');
        if (dot == std::string::npos) return {"*"};
        std::string ext = p.substr(dot + 1);              // "tar.gz"
        if (wild(ext)) ext = p.substr(p.rfind('.') + 1); // "a.b*.c" -> "c"
        if (ext.empty() || wild(ext)) return {"*"};
        bool seen = false;
        for (const auto& e : out) seen = seen || e == ext;
        if (!seen) out.push_back(std::move(ext));
    }
    if (out.empty()) out.push_back("*");
    return out;
}

// Receives the chosen paths; empty when the user cancelled.
using FileDialogDone = std::function<void(std::vector<std::string>)>;

// A host's native chooser. Return false to decline (no chooser available),
// and slikui falls back to its own FileBrowser. Return true to take the
// request: then call `done` exactly once, from any thread, now or later.
// slikui delivers the result to the app on the UI thread during
// Context::tick, and treats a `done` destroyed uncalled as a cancel.
using FileDialogHost = std::function<bool(const FileDialogOptions&, FileDialogDone)>;

} // namespace slikui
