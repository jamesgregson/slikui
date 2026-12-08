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
#include <string_view>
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

// True when `name` matches the glob `pattern`: `*` is any run of
// characters, `?` any one, and letters match case-insensitively (ASCII).
inline bool glob_match(std::string_view pattern, std::string_view name) {
    auto lower = [](char ch) { return (ch >= 'A' && ch <= 'Z') ? char(ch - 'A' + 'a') : ch; };
    size_t p = 0, n = 0, star = std::string_view::npos, mark = 0;
    while (n < name.size()) {
        if (p < pattern.size() && (pattern[p] == '?' || lower(pattern[p]) == lower(name[n]))) {
            ++p;
            ++n;
        } else if (p < pattern.size() && pattern[p] == '*') {
            star = p++;
            mark = n;
        } else if (star != std::string_view::npos) {
            p = star + 1;
            n = ++mark;
        } else {
            return false;
        }
    }
    while (p < pattern.size() && pattern[p] == '*') ++p;
    return p == pattern.size();
}

// The last component of a path ("/a/b.png" -> "b.png", "C:\\d\\" -> "d"),
// split at '/' and '\\'; trailing separators are ignored.
inline std::string_view path_file_name(std::string_view path) {
    while (path.size() > 1 && (path.back() == '/' || path.back() == '\\')) path.remove_suffix(1);
    size_t cut = path.find_last_of("/\\");
    if (cut == std::string_view::npos || path.size() == 1) return path; // "name", "/"
    return path.substr(cut + 1);
}

// True when `path`'s file name matches one of `patterns` (glob_match); an
// empty list matches every path.
inline bool path_matches(const std::vector<std::string>& patterns, std::string_view path) {
    if (patterns.empty()) return true;
    std::string_view name = path_file_name(path);
    for (const auto& p : patterns)
        if (glob_match(p, name)) return true;
    return false;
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
