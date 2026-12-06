// tests/dist/dist_b.cpp - second translation unit (see CMakeLists.txt): the
// same inline code again, so duplicate definitions fail the link.
#include "slikui.hpp"

#include <cstdio>

void wire(slikui::Context& ctx, GLFWwindow* window);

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
    const bool ok = bool(ctx.file_dialog_host()) == want_host;
    std::printf("%s dist/slikui.hpp: file chooser host %s\n", ok ? " ok " : "FAIL",
                ctx.file_dialog_host() ? "installed" : "absent");
    return ok ? 0 : 1;
}
