// tests/dist/dist_b.cpp - second translation unit (see CMakeLists.txt): the
// same inline code again, so duplicate definitions fail the link.
//
// On Windows <windows.h> comes FIRST here, as in many apps - the whole of it
// (no WIN32_LEAN_AND_MEAN), so its MessageBox and `small` macros are live
// while slikui is read.
#ifdef _WIN32
#  define NOMINMAX
#  include <windows.h>
#endif

#include "slikui.hpp"

#include <cstdio>
#include <memory>

void wire(slikui::Context& ctx, GLFWwindow* window);
std::unique_ptr<slikui::Dialog> make_message_box(); // dist_a.cpp

int main() {
    // No window: the services are installed on a headless Context and the
    // chooser is never opened (it would wait for a user). Running at all
    // shows the executable loads (GLFW found, nothing else needed).
    slikui::software::Target target(64, 64);
    slikui::software::Sink sink(target);
    slikui::Context ctx(sink);
    slikui::glfw::attach_services(ctx, nullptr);
    wire(ctx, nullptr);
#ifdef SLIKUI_NO_NATIVE_FILE_DIALOGS
    const bool want_host = false;
#else
    const bool want_host = true;
#endif
    // slikui::MessageBox under either include order (see the top).
    ctx.open_dialog(std::make_unique<slikui::MessageBox>("dist", "b"));
    ctx.open_dialog(make_message_box());
    const bool ok = bool(ctx.file_dialog_host()) == want_host && ctx.dialog_count() == 2;
    std::printf("%s dist/slikui.hpp: file chooser host %s\n", ok ? " ok " : "FAIL",
                ctx.file_dialog_host() ? "installed" : "absent");
    return ok ? 0 : 1;
}
