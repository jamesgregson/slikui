// slikui/platform/native_file_dialog.hpp - the system file chooser, without
// SDL: a FileDialogHost for Context::set_file_dialog_host.
//
//   ctx.set_file_dialog_host(slikui::native::file_dialog_host(parent));
//
// The GLFW backend's attach_services does this for you (see glfw_input.hpp);
// SDL apps use SDL's own chooser instead (sdl_input.hpp). `parent` is the
// window to keep the chooser over: an HWND on Windows, an NSWindow* on macOS,
// an X11 window id on Linux (cast to void*), or null.
//
//   Windows  IFileOpenDialog / IFileSaveDialog. COM is loaded at run time
//            from ole32.dll, so there is nothing extra to link. Blocks until
//            the user closes it.
//   macOS    NSOpenPanel / NSSavePanel through the Objective-C runtime (no
//            .mm file). The runtime is looked up at run time, so there is
//            nothing extra to link; AppKit must be loaded (GLFW and SDL load
//            it), else the host declines. Blocks until closed; main thread
//            only.
//   Linux    zenity, or kdialog (preferred on KDE), run as a child process
//   (POSIX)  and waited for on a background thread, so the app keeps
//            drawing. Neither installed: the host declines and slikui opens
//            its FileBrowser.
//
// Filters: Windows, zenity and kdialog take the globs as given; macOS
// filters by extension (see filter_extensions), and shows every file when a
// pattern has none.
#pragma once

#include "slikui/core/file_dialog.hpp"

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#if defined(_WIN32)
#  define SLIKUI_NATIVE_DIALOG_WIN32 1
#elif defined(__APPLE__)
#  include <TargetConditionals.h>
#  if TARGET_OS_OSX
#    define SLIKUI_NATIVE_DIALOG_COCOA 1
#  endif
#endif
#if !defined(_WIN32) && (defined(__unix__) || defined(__APPLE__))
#  define SLIKUI_NATIVE_DIALOG_POSIX 1 // the zenity / kdialog runner
#endif

#ifdef SLIKUI_NATIVE_DIALOG_WIN32
// Keep windows.h's min/max macros and rarely used parts out of the app,
// unless the app already asked for them.
#  ifndef NOMINMAX
#    define NOMINMAX
#    define SLIKUI_UNDEF_NOMINMAX_
#  endif
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#    define SLIKUI_UNDEF_LEAN_
#  endif
#  include <windows.h>
#  include <shobjidl.h>
#  ifdef SLIKUI_UNDEF_NOMINMAX_
#    undef NOMINMAX
#    undef SLIKUI_UNDEF_NOMINMAX_
#  endif
#  ifdef SLIKUI_UNDEF_LEAN_
#    undef WIN32_LEAN_AND_MEAN
#    undef SLIKUI_UNDEF_LEAN_
#  endif
#  include <filesystem>
#endif

#ifdef SLIKUI_NATIVE_DIALOG_COCOA
#  include <dlfcn.h>     // the runtime's functions are looked up, not linked
#  include <objc/objc.h> // id, SEL, BOOL (types only)
#endif

#ifdef SLIKUI_NATIVE_DIALOG_POSIX
#  include <cerrno>
#  include <cstdlib>
#  include <fcntl.h>
#  include <spawn.h>
#  include <sys/wait.h>
#  include <thread>
#  include <unistd.h>
#  ifdef __APPLE__
#    include <crt_externs.h> // _NSGetEnviron: `environ` is not linkable from a dylib
#  else
extern char** environ;
#  endif
#endif

namespace slikui::native {

// --- platform-independent pieces (tested everywhere) --------------------------------

namespace detail {

inline std::string join(const std::vector<std::string>& parts, const char* sep) {
    std::string out;
    for (const auto& p : parts) out += (out.empty() ? "" : sep) + p;
    return out;
}

// The folder (and, for Save, file name) a chooser starts at: "dir/name",
// "name" or "dir"; empty when the options name neither.
inline std::string start_location(const FileDialogOptions& o) {
    if (o.mode != FileDialogMode::Save || o.default_name.empty()) return o.start_dir;
    if (o.start_dir.empty()) return o.default_name;
    char last = o.start_dir.back();
    return o.start_dir + (last == '/' || last == '\\' ? "" : "/") + o.default_name;
}

// Paths printed one per line (zenity, kdialog): blank lines and trailing
// '\r' dropped.
inline std::vector<std::string> split_lines(const std::string& out) {
    std::vector<std::string> paths;
    size_t p = 0;
    while (p <= out.size()) {
        size_t nl = out.find('\n', p);
        if (nl == std::string::npos) nl = out.size();
        std::string line = out.substr(p, nl - p);
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (!line.empty()) paths.push_back(std::move(line));
        p = nl + 1;
    }
    return paths;
}

// zenity's command line; argv[0] is "zenity".
inline std::vector<std::string> zenity_args(const FileDialogOptions& o) {
    std::vector<std::string> a{"zenity", "--file-selection"};
    if (!o.title.empty()) a.push_back("--title=" + o.title);
    if (o.mode == FileDialogMode::Save) a.push_back("--save");
    if (o.mode == FileDialogMode::Folder) a.push_back("--directory");
    if (o.multiple && o.mode == FileDialogMode::Open) {
        a.push_back("--multiple");
        a.push_back("--separator=\n");
    }
    std::string at = start_location(o);
    if (!at.empty()) {
        // A trailing slash opens the folder rather than selecting it.
        if (o.mode != FileDialogMode::Save || o.default_name.empty())
            if (at.back() != '/') at += '/';
        a.push_back("--filename=" + at);
    }
    if (o.mode != FileDialogMode::Folder)
        for (const auto& f : o.filters) {
            std::string globs = join(f.patterns, " ");
            a.push_back("--file-filter=" + (f.name.empty() ? globs : f.name) + " | " + globs);
        }
    return a;
}

// kdialog's command line; argv[0] is "kdialog". `parent_xid`: an X11
// window id to attach to, or 0.
inline std::vector<std::string> kdialog_args(const FileDialogOptions& o,
                                             std::uint64_t parent_xid = 0) {
    std::vector<std::string> a{"kdialog"};
    if (!o.title.empty()) {
        a.push_back("--title");
        a.push_back(o.title);
    }
    if (parent_xid) {
        a.push_back("--attach");
        a.push_back(std::to_string(parent_xid));
    }
    std::string at = start_location(o);
    if (at.empty()) at = ".";
    switch (o.mode) {
    case FileDialogMode::Open: a.push_back("--getopenfilename"); break;
    case FileDialogMode::Save: a.push_back("--getsavefilename"); break;
    case FileDialogMode::Folder: a.push_back("--getexistingdirectory"); break;
    }
    a.push_back(at);
    if (o.mode != FileDialogMode::Folder && !o.filters.empty()) {
        // KDE's filter syntax: one "globs|label" per line.
        std::vector<std::string> lines;
        for (const auto& f : o.filters) {
            std::string globs = join(f.patterns, " ");
            lines.push_back(globs + "|" + (f.name.empty() ? globs : f.name));
        }
        a.push_back(join(lines, "\n"));
    }
    if (o.multiple && o.mode == FileDialogMode::Open) {
        a.push_back("--multiple");
        a.push_back("--separate-output");
    }
    return a;
}

// IFileDialog::SetFileTypes's list: {label, "*.png;*.jpg"} per filter.
inline std::vector<std::pair<std::string, std::string>> windows_filter_specs(
    const FileDialogOptions& o) {
    std::vector<std::pair<std::string, std::string>> specs;
    if (o.mode == FileDialogMode::Folder) return specs;
    for (const auto& f : o.filters) {
        std::string globs = join(f.patterns, ";");
        if (globs.empty()) continue;
        specs.emplace_back(f.name.empty() ? globs : f.name, globs);
    }
    return specs;
}

// The extension a Save chooser appends when the user types none: the first
// filter's first extension ("" when it allows every file).
inline std::string default_extension(const FileDialogOptions& o) {
    if (o.filters.empty()) return {};
    std::vector<std::string> ext = filter_extensions(o.filters.front());
    return ext.front() == "*" ? std::string{} : ext.front();
}

// Every extension the filters allow, for choosers that take one list (macOS);
// empty when any filter allows every file.
inline std::vector<std::string> all_extensions(const FileDialogOptions& o) {
    std::vector<std::string> out;
    for (const auto& f : o.filters)
        for (auto& e : filter_extensions(f)) {
            if (e == "*") return {};
            bool seen = false;
            for (const auto& x : out) seen = seen || x == e;
            if (!seen) out.push_back(std::move(e));
        }
    return out;
}

} // namespace detail

// --- POSIX: a chooser program on a background thread --------------------------------

#ifdef SLIKUI_NATIVE_DIALOG_POSIX
namespace detail {

// The executable `name` on PATH, or "".
inline std::string find_in_path(const char* name) {
    const char* path = std::getenv("PATH");
    if (!path) return {};
    std::string all = path;
    size_t p = 0;
    while (p <= all.size()) {
        size_t c = all.find(':', p);
        if (c == std::string::npos) c = all.size();
        std::string dir = all.substr(p, c - p);
        if (!dir.empty()) {
            std::string full = dir + "/" + name;
            if (::access(full.c_str(), X_OK) == 0) return full;
        }
        p = c + 1;
    }
    return {};
}

// Starts argv[0] (an absolute path, or a name looked up on PATH) with its
// stdout captured, and returns at once: false when it could not start.
// A background thread waits for it, then calls `done` with the lines it
// printed when it exits with status 0, or with nothing (a cancel).
inline bool run_chooser_process(const std::vector<std::string>& argv, const FileDialogDone& done) {
    if (argv.empty()) return false;
    int fds[2];
    if (::pipe(fds) != 0) return false;
    ::fcntl(fds[0], F_SETFD, FD_CLOEXEC); // no other child inherits them
    ::fcntl(fds[1], F_SETFD, FD_CLOEXEC);
    posix_spawn_file_actions_t fa;
    posix_spawn_file_actions_init(&fa);
    posix_spawn_file_actions_adddup2(&fa, fds[1], 1);                      // stdout -> pipe
    posix_spawn_file_actions_addopen(&fa, 2, "/dev/null", O_WRONLY, 0);    // GTK chatter
    std::vector<char*> args;
    for (const auto& s : argv) args.push_back(const_cast<char*>(s.c_str()));
    args.push_back(nullptr);
#ifdef __APPLE__
    char** env = *_NSGetEnviron();
#else
    char** env = environ;
#endif
    pid_t pid = 0;
    int rc = posix_spawnp(&pid, args[0], &fa, nullptr, args.data(), env);
    posix_spawn_file_actions_destroy(&fa);
    ::close(fds[1]);
    if (rc != 0) {
        ::close(fds[0]);
        return false;
    }
    int fd = fds[0];
    std::thread([pid, fd, done] {
        std::string out;
        char buf[4096];
        for (;;) {
            ssize_t n = ::read(fd, buf, sizeof buf);
            if (n > 0) out.append(buf, size_t(n));
            else if (n < 0 && errno == EINTR) continue;
            else break;
        }
        ::close(fd);
        int status = 0;
        pid_t w;
        do w = ::waitpid(pid, &status, 0);
        while (w < 0 && errno == EINTR);
        // Status unknown (the app reaps children itself): trust the output.
        bool ok = w == pid ? (WIFEXITED(status) && WEXITSTATUS(status) == 0) : !out.empty();
        done(ok ? split_lines(out) : std::vector<std::string>{});
    }).detach();
    return true;
}

inline bool kde_desktop() {
    const char* d = std::getenv("XDG_CURRENT_DESKTOP");
    return d && std::string(d).find("KDE") != std::string::npos;
}

// A host that runs zenity or kdialog (kdialog first on KDE).
inline FileDialogHost subprocess_host(std::uint64_t parent_xid) {
    return [parent_xid](const FileDialogOptions& o, FileDialogDone done) -> bool {
        std::string zenity = find_in_path("zenity"), kdialog = find_in_path("kdialog");
        std::vector<std::vector<std::string>> tries;
        auto add_kdialog = [&] {
            if (kdialog.empty()) return;
            tries.push_back(kdialog_args(o, parent_xid));
            tries.back()[0] = kdialog;
        };
        if (kde_desktop()) add_kdialog();
        if (!zenity.empty()) {
            tries.push_back(zenity_args(o));
            tries.back()[0] = zenity;
        }
        if (!kde_desktop()) add_kdialog();
        for (const auto& argv : tries)
            if (run_chooser_process(argv, done)) return true;
        return false; // no chooser program: the FileBrowser opens
    };
}

} // namespace detail
#endif // SLIKUI_NATIVE_DIALOG_POSIX

// --- Windows: IFileDialog -----------------------------------------------------------

#ifdef SLIKUI_NATIVE_DIALOG_WIN32
namespace detail {

inline std::wstring widen(const std::string& s) {
    if (s.empty()) return {};
    int n = ::MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0);
    std::wstring w(size_t(n > 0 ? n : 0), L'\0');
    if (n > 0) ::MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), w.data(), n);
    return w;
}
inline std::string narrow(const wchar_t* w) {
    int n = ::WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
    if (n <= 1) return {};
    std::string s(size_t(n - 1), '\0');
    ::WideCharToMultiByte(CP_UTF8, 0, w, -1, s.data(), n, nullptr, nullptr);
    return s;
}

// COM entry points, looked up at run time: nothing to link (ole32/uuid).
struct Com {
    using CoInitializeExFn = HRESULT(WINAPI*)(LPVOID, DWORD);
    using CoUninitializeFn = void(WINAPI*)();
    using CoCreateInstanceFn = HRESULT(WINAPI*)(REFCLSID, LPUNKNOWN, DWORD, REFIID, LPVOID*);
    using CoTaskMemFreeFn = void(WINAPI*)(LPVOID);
    using CreateItemFn = HRESULT(WINAPI*)(PCWSTR, IBindCtx*, REFIID, void**);
    CoInitializeExFn init = nullptr;
    CoUninitializeFn uninit = nullptr;
    CoCreateInstanceFn create = nullptr;
    CoTaskMemFreeFn task_free = nullptr;
    CreateItemFn item_from_path = nullptr; // shell32: SHCreateItemFromParsingName
    bool ok() const { return init && uninit && create && task_free; }

    static const Com& get() {
        static const Com com = [] {
            Com c;
            if (HMODULE ole = ::LoadLibraryW(L"ole32.dll")) {
                c.init = reinterpret_cast<CoInitializeExFn>(
                    reinterpret_cast<void*>(::GetProcAddress(ole, "CoInitializeEx")));
                c.uninit = reinterpret_cast<CoUninitializeFn>(
                    reinterpret_cast<void*>(::GetProcAddress(ole, "CoUninitialize")));
                c.create = reinterpret_cast<CoCreateInstanceFn>(
                    reinterpret_cast<void*>(::GetProcAddress(ole, "CoCreateInstance")));
                c.task_free = reinterpret_cast<CoTaskMemFreeFn>(
                    reinterpret_cast<void*>(::GetProcAddress(ole, "CoTaskMemFree")));
            }
            if (HMODULE shell = ::LoadLibraryW(L"shell32.dll"))
                c.item_from_path = reinterpret_cast<CreateItemFn>(reinterpret_cast<void*>(
                    ::GetProcAddress(shell, "SHCreateItemFromParsingName")));
            return c;
        }();
        return com;
    }
};

// The class and interface ids, defined here so uuid.lib is not needed.
inline constexpr GUID kClsidFileOpenDialog = {
    0xDC1C5A9C, 0xE88A, 0x4DDE, {0xA5, 0xA1, 0x60, 0xF8, 0x2A, 0x20, 0xAE, 0xF7}};
inline constexpr GUID kClsidFileSaveDialog = {
    0xC0B4E2F3, 0xBA21, 0x4773, {0x8D, 0xBA, 0x33, 0x5E, 0xC9, 0x46, 0xEB, 0x8B}};
inline constexpr GUID kIidFileOpenDialog = {
    0xD57C7288, 0xD4AD, 0x4768, {0xBE, 0x02, 0x9D, 0x96, 0x95, 0x32, 0xD9, 0x60}};
inline constexpr GUID kIidFileSaveDialog = {
    0x84BCCD23, 0x5FDE, 0x4CDB, {0xAE, 0xA4, 0xAF, 0x64, 0xB8, 0x3D, 0x78, 0xAB}};
inline constexpr GUID kIidShellItem = {
    0x43826D1E, 0xE718, 0x42EE, {0xBC, 0x55, 0xA1, 0xE2, 0x61, 0xC3, 0x7B, 0xFE}};

// Shows the chooser and waits. False when COM or the dialog is unavailable.
inline bool show_windows_dialog(const FileDialogOptions& o, HWND parent,
                                std::vector<std::string>& paths) {
    const Com& com = Com::get();
    if (!com.ok()) return false;
    HRESULT init = com.init(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    // S_OK / S_FALSE: ours to balance. RPC_E_CHANGED_MODE: the thread is
    // already in another apartment; the dialog works there too.
    const bool uninit = SUCCEEDED(init);
    const bool save = o.mode == FileDialogMode::Save;
    IFileDialog* dlg = nullptr;
    HRESULT hr = com.create(save ? kClsidFileSaveDialog : kClsidFileOpenDialog, nullptr,
                            CLSCTX_INPROC_SERVER, save ? kIidFileSaveDialog : kIidFileOpenDialog,
                            reinterpret_cast<void**>(&dlg));
    if (FAILED(hr) || !dlg) {
        if (uninit) com.uninit();
        return false;
    }

    FILEOPENDIALOGOPTIONS opts = 0;
    dlg->GetOptions(&opts);
    opts |= FOS_FORCEFILESYSTEM;
    if (o.mode == FileDialogMode::Open) {
        opts |= FOS_FILEMUSTEXIST | FOS_PATHMUSTEXIST;
        if (o.multiple) opts |= FOS_ALLOWMULTISELECT;
    }
    if (o.mode == FileDialogMode::Folder) opts |= FOS_PICKFOLDERS | FOS_PATHMUSTEXIST;
    if (save) opts |= FOS_OVERWRITEPROMPT;
    dlg->SetOptions(opts);
    if (!o.title.empty()) dlg->SetTitle(widen(o.title).c_str());

    // The spec strings must outlive Show().
    std::vector<std::pair<std::wstring, std::wstring>> wspecs;
    for (const auto& s : windows_filter_specs(o)) wspecs.emplace_back(widen(s.first), widen(s.second));
    std::vector<COMDLG_FILTERSPEC> specs;
    for (const auto& s : wspecs) specs.push_back({s.first.c_str(), s.second.c_str()});
    if (!specs.empty()) {
        dlg->SetFileTypes(UINT(specs.size()), specs.data());
        dlg->SetFileTypeIndex(1);
    }
    if (save) {
        std::string ext = default_extension(o);
        if (!ext.empty()) dlg->SetDefaultExtension(widen(ext).c_str());
        if (!o.default_name.empty()) dlg->SetFileName(widen(o.default_name).c_str());
    }
    if (!o.start_dir.empty() && com.item_from_path) {
        std::error_code ec;
        std::wstring dir = std::filesystem::absolute(widen(o.start_dir), ec).wstring();
        IShellItem* folder = nullptr;
        if (!ec && SUCCEEDED(com.item_from_path(dir.c_str(), nullptr, kIidShellItem,
                                                reinterpret_cast<void**>(&folder))) && folder) {
            dlg->SetFolder(folder);
            folder->Release();
        }
    }

    auto item_path = [&](IShellItem* item) {
        PWSTR w = nullptr;
        if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &w)) && w) {
            paths.push_back(narrow(w));
            com.task_free(w);
        }
    };
    hr = dlg->Show(parent); // HRESULT_FROM_WIN32(ERROR_CANCELLED) on cancel
    if (SUCCEEDED(hr)) {
        if (o.mode == FileDialogMode::Open && o.multiple) {
            IShellItemArray* items = nullptr;
            if (SUCCEEDED(static_cast<IFileOpenDialog*>(dlg)->GetResults(&items)) && items) {
                DWORD n = 0;
                items->GetCount(&n);
                for (DWORD i = 0; i < n; ++i) {
                    IShellItem* item = nullptr;
                    if (SUCCEEDED(items->GetItemAt(i, &item)) && item) {
                        item_path(item);
                        item->Release();
                    }
                }
                items->Release();
            }
        } else {
            IShellItem* item = nullptr;
            if (SUCCEEDED(dlg->GetResult(&item)) && item) {
                item_path(item);
                item->Release();
            }
        }
    }
    dlg->Release();
    if (uninit) com.uninit();
    return true;
}

} // namespace detail
#endif // SLIKUI_NATIVE_DIALOG_WIN32

// --- macOS: NSOpenPanel / NSSavePanel -----------------------------------------------

#ifdef SLIKUI_NATIVE_DIALOG_COCOA
namespace detail {

// The Objective-C runtime's entry points, found in the running process:
// an app that links only libglfw.dylib has no direct link to libobjc.
struct ObjcRuntime {
    void* msg_send = nullptr; // objc_msgSend, cast per call
    void* (*get_class)(const char*) = nullptr;
    SEL (*sel)(const char*) = nullptr;
    bool ok() const { return msg_send && get_class && sel; }
    static const ObjcRuntime& get() {
        static const ObjcRuntime rt = [] {
            ObjcRuntime r;
            r.msg_send = ::dlsym(RTLD_DEFAULT, "objc_msgSend");
            r.get_class = reinterpret_cast<void* (*)(const char*)>(
                ::dlsym(RTLD_DEFAULT, "objc_getClass"));
            r.sel = reinterpret_cast<SEL (*)(const char*)>(::dlsym(RTLD_DEFAULT, "sel_registerName"));
            return r;
        }();
        return rt;
    }
};

// objc_msgSend, cast to the real signature (required on arm64).
template <class R, class... A>
inline R objc_send(id obj, const char* sel, A... args) {
    using Fn = R (*)(id, SEL, A...);
    const ObjcRuntime& rt = ObjcRuntime::get();
    return reinterpret_cast<Fn>(rt.msg_send)(obj, rt.sel(sel), args...);
}
inline id ns_class(const char* name) {
    const ObjcRuntime& rt = ObjcRuntime::get();
    return rt.ok() ? static_cast<id>(rt.get_class(name)) : nullptr;
}
inline id ns_string(const std::string& s) {
    return objc_send<id>(ns_class("NSString"), "stringWithUTF8String:", s.c_str());
}
inline std::string url_path(id url) {
    id path = url ? objc_send<id>(url, "path") : nullptr;
    const char* c = path ? objc_send<const char*>(path, "UTF8String") : nullptr;
    return c ? std::string(c) : std::string{};
}

// Shows the panel and waits. False off the main thread or without AppKit.
inline bool show_cocoa_panel(const FileDialogOptions& o, id parent,
                             std::vector<std::string>& paths) {
    if (!ns_class("NSOpenPanel")) return false; // no runtime, or AppKit not loaded
    if (!objc_send<BOOL>(ns_class("NSThread"), "isMainThread")) return false;
    id pool = objc_send<id>(objc_send<id>(ns_class("NSAutoreleasePool"), "alloc"), "init");
    objc_send<id>(ns_class("NSApplication"), "sharedApplication");
    const bool save = o.mode == FileDialogMode::Save;
    id panel = save ? objc_send<id>(ns_class("NSSavePanel"), "savePanel")
                    : objc_send<id>(ns_class("NSOpenPanel"), "openPanel");
    if (!save) {
        objc_send<void>(panel, "setCanChooseFiles:", BOOL(o.mode == FileDialogMode::Open));
        objc_send<void>(panel, "setCanChooseDirectories:", BOOL(o.mode == FileDialogMode::Folder));
        objc_send<void>(panel, "setAllowsMultipleSelection:",
                        BOOL(o.multiple && o.mode == FileDialogMode::Open));
    }
    objc_send<void>(panel, "setCanCreateDirectories:", BOOL(YES));
    if (!o.title.empty()) {
        // Panels have no visible title bar: the message line shows it.
        objc_send<void>(panel, "setTitle:", ns_string(o.title));
        objc_send<void>(panel, "setMessage:", ns_string(o.title));
    }
    if (!o.start_dir.empty()) {
        id url = objc_send<id>(ns_class("NSURL"), "fileURLWithPath:isDirectory:",
                               ns_string(o.start_dir), BOOL(YES));
        if (url) objc_send<void>(panel, "setDirectoryURL:", url);
    }
    if (save && !o.default_name.empty())
        objc_send<void>(panel, "setNameFieldStringValue:", ns_string(o.default_name));

    std::vector<std::string> exts = o.mode == FileDialogMode::Folder
                                        ? std::vector<std::string>{}
                                        : all_extensions(o);
    if (!exts.empty()) {
        id list = objc_send<id>(ns_class("NSMutableArray"), "array");
        if (id uttype = ns_class("UTType")) { // macOS 11+
            for (const auto& e : exts)
                if (id t = objc_send<id>(uttype, "typeWithFilenameExtension:", ns_string(e)))
                    objc_send<void>(list, "addObject:", t);
            if (objc_send<unsigned long>(list, "count") > 0)
                objc_send<void>(panel, "setAllowedContentTypes:", list);
        } else {
            for (const auto& e : exts) objc_send<void>(list, "addObject:", ns_string(e));
            objc_send<void>(panel, "setAllowedFileTypes:", list);
        }
    }

    long response = objc_send<long>(panel, "runModal"); // app-modal
    if (response == 1) { // NSModalResponseOK
        if (save) {
            std::string p = url_path(objc_send<id>(panel, "URL"));
            if (!p.empty()) paths.push_back(std::move(p));
        } else {
            id urls = objc_send<id>(panel, "URLs");
            unsigned long n = urls ? objc_send<unsigned long>(urls, "count") : 0;
            for (unsigned long i = 0; i < n; ++i) {
                std::string p = url_path(objc_send<id>(urls, "objectAtIndex:", i));
                if (!p.empty()) paths.push_back(std::move(p));
            }
        }
    }
    if (parent) objc_send<void>(parent, "makeKeyAndOrderFront:", id(nullptr));
    objc_send<void>(pool, "drain");
    return true;
}

} // namespace detail
#endif // SLIKUI_NATIVE_DIALOG_COCOA

// --- the host -------------------------------------------------------------------------

// True when this platform has a native chooser here (an empty host is
// returned otherwise, and show_file_dialog uses the FileBrowser).
inline constexpr bool has_file_dialog_host() {
#if defined(SLIKUI_NATIVE_DIALOG_WIN32) || defined(SLIKUI_NATIVE_DIALOG_COCOA) || \
    defined(SLIKUI_NATIVE_DIALOG_POSIX)
    return true;
#else
    return false;
#endif
}

// The system chooser as a FileDialogHost, kept over `parent` (see the top
// of this file). Windows and macOS answer before returning; Linux answers
// from a background thread. Install it with Context::set_file_dialog_host.
inline FileDialogHost file_dialog_host(void* parent = nullptr) {
#if defined(SLIKUI_NATIVE_DIALOG_WIN32)
    HWND hwnd = static_cast<HWND>(parent);
    return [hwnd](const FileDialogOptions& o, FileDialogDone done) -> bool {
        std::vector<std::string> paths;
        if (!detail::show_windows_dialog(o, hwnd, paths)) return false;
        done(std::move(paths));
        return true;
    };
#elif defined(SLIKUI_NATIVE_DIALOG_COCOA)
    id window = static_cast<id>(parent);
    return [window](const FileDialogOptions& o, FileDialogDone done) -> bool {
        std::vector<std::string> paths;
        if (!detail::show_cocoa_panel(o, window, paths)) return false;
        done(std::move(paths));
        return true;
    };
#elif defined(SLIKUI_NATIVE_DIALOG_POSIX)
    return detail::subprocess_host(std::uint64_t(reinterpret_cast<std::uintptr_t>(parent)));
#else
    (void)parent;
    return {};
#endif
}

} // namespace slikui::native
