// tests/dist/dist_a.cpp - first translation unit (see CMakeLists.txt).
#include "slikui.hpp"

#ifndef SLIKUI_HAS_GLFW
#error "GLFW headers not found: dist/slikui.hpp compiled its GLFW backend to nothing"
#endif

#ifdef SLIKUI_NO_NATIVE_FILE_DIALOGS
#  if defined(SLIKUI_NATIVE_DIALOG_WIN32) || defined(SLIKUI_NATIVE_DIALOG_COCOA) || \
      defined(SLIKUI_NATIVE_DIALOG_POSIX)
#    error "SLIKUI_NO_NATIVE_FILE_DIALOGS: the native file chooser was included anyway"
#  endif
#  ifdef _WINDOWS_
#    error "SLIKUI_NO_NATIVE_FILE_DIALOGS: <windows.h> was included anyway"
#  endif
#else
static_assert(slikui::native::has_file_dialog_host(), "no native file chooser on this platform");
#endif

// Uses the GLFW services - and with them the file chooser - so they are
// emitted and linked here, as well as in dist_b.cpp.
void wire(slikui::Context& ctx, GLFWwindow* window) {
    slikui::glfw::attach_services(ctx, window);
}
