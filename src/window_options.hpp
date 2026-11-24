#pragma once

#include <plainroot/toolkit/toolkit.h>

namespace plainroot::modeler {

inline plainroot_toolkit_result_v1 create_modeler_window(
    plainroot_toolkit_application *app,
    const plainroot_toolkit_window_options_v1 &options,
    plainroot_toolkit_window_close_fn close_requested, void *user_data,
    plainroot_toolkit_window **window, char *error, size_t error_size,
    [[maybe_unused]] bool prefer_direct = true) {
#ifdef MODELER_TOOLKIT_DIRECT_PRESENTATION
  if (prefer_direct) {
    plainroot_toolkit_window_options_v2 direct{};
    direct.struct_size = sizeof(direct);
    direct.base = options;
    direct.presentation = PLAINROOT_TOOLKIT_WINDOW_PRESENTATION_PREFER_DIRECT;
    return plainroot_toolkit_window_create_v2(
        app, &direct, close_requested, user_data, window, error, error_size);
  }
#endif
  return plainroot_toolkit_window_create_v1(
      app, &options, close_requested, user_data, window, error, error_size);
}

} // namespace plainroot::modeler
