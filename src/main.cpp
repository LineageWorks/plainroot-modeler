#include "mcp_local.hpp"
#include "model_file.hpp"
#include "notes_example.hpp"
#include "strings.hpp"
#include "workspace.hpp"
#include "window_options.hpp"

#include <plainroot/core/log.hpp>

#include <array>
#include <cstdio>
#include <cstdlib>

namespace {

using namespace plainroot::modeler;

int run(Model model, std::string path, std::string saved_bytes,
        const char *socket_path) {
  const auto *language = plainroot_i18n_language_tag_v1();
  plainroot_toolkit_font_resolver_options_v1 font_options{};
  font_options.struct_size = sizeof(font_options);
  font_options.language = language;
  const std::unique_ptr<plainroot_toolkit_font_set,
                        decltype(&plainroot_toolkit_font_set_destroy)>
      fonts(plainroot_toolkit_font_set_create_v1(&font_options),
            plainroot_toolkit_font_set_destroy);
  if (!fonts) {
    std::fprintf(stderr, "%s\n",
                 _("Could not load fonts for Plainroot Modeler."));
    return 1;
  }
  plainroot_ui_context_options_v5 ui_options{};
  ui_options.struct_size = sizeof(ui_options);
  ui_options.base.struct_size = sizeof(ui_options.base);
  ui_options.base.base.struct_size = sizeof(ui_options.base.base);
  ui_options.base.base.base.struct_size = sizeof(ui_options.base.base.base);
  auto &base = ui_options.base.base.base.base;
  base.struct_size = sizeof(base);
  base.language = language;
  base.text_direction = plainroot_i18n_get_layout_direction_v1() ==
                                PLAINROOT_I18N_LAYOUT_DIRECTION_RTL
                            ? PLAINROOT_UI_TEXT_RTL
                            : PLAINROOT_UI_TEXT_LTR;
  const std::unique_ptr<plainroot_ui_context,
                        decltype(&plainroot_ui_context_destroy)>
      context(plainroot_toolkit_ui_context_create_with_fonts_v1(fonts.get(),
                                                                &ui_options),
              plainroot_ui_context_destroy);
  if (!context) {
    std::fprintf(stderr, "%s\n", _("Could not create the modeling workspace."));
    return 1;
  }
  const bool bundled_example = path.empty();
  Workspace workspace(context.get(), fonts.get(), language, std::move(model),
                      std::move(path), bundled_example, std::move(saved_bytes));
  if (!workspace.build()) {
    std::fprintf(stderr, "%s\n", _("Could not create the modeling workspace."));
    return 1;
  }

  std::array<char, 512> error{};
  plainroot_toolkit_application_options_v1 app_options{};
  app_options.struct_size = sizeof(app_options);
  const std::unique_ptr<plainroot_toolkit_application,
                        decltype(&plainroot_toolkit_application_destroy)>
      app(plainroot_toolkit_application_create_v1(&app_options, error.data(),
                                                  error.size()),
          plainroot_toolkit_application_destroy);
  if (!app) {
    std::fprintf(stderr, "%s\n", error.data());
    return 1;
  }
  plainroot_toolkit_window_options_v1 options{};
  options.struct_size = sizeof(options);
  options.title = _("Plainroot Modeler");
  options.app_id = "org.plainroot.modeler";
  options.initial_width = 1152;
  options.initial_height = 768;
  options.minimum_width = 320;
  options.minimum_height = 420;
  options.ui_context = context.get();
  plainroot_toolkit_window *window{};
  if (create_modeler_window(
          app.get(), options, Workspace::close_requested, &workspace, &window,
          error.data(), error.size()) != PLAINROOT_TOOLKIT_RESULT_OK) {
    std::fprintf(stderr, "%s\n", error.data());
    return 1;
  }
  workspace.attach(window);
  std::unique_ptr<LocalMcp> agent;
  if (socket_path) {
    agent = std::make_unique<LocalMcp>(socket_path, app.get(),
                                       [&workspace](std::string_view message) {
                                         return workspace.agent_tool(message);
                                       });
    if (!agent->ready()) {
      std::fprintf(stderr, "%s\n",
                   _("Could not start the local Modeler MCP session."));
      plainroot_toolkit_window_destroy(window);
      return 1;
    }
  }
  const auto result = plainroot_toolkit_application_run_v1(
      app.get(), error.data(), error.size());
  agent.reset();
  plainroot_toolkit_window_destroy(window);
  if (result != PLAINROOT_TOOLKIT_RESULT_OK)
    std::fprintf(stderr, "%s\n", error.data());
  return result == PLAINROOT_TOOLKIT_RESULT_OK ? 0 : 1;
}

} // namespace

int main(int argc, char **argv) {
  std::string log_error;
  if (plainroot::core::logging::configure(
          {"plainroot-modeler", PLAINROOT_LOG_LEVEL_INFO}, &log_error) !=
      PLAINROOT_LOG_RESULT_OK) {
    std::fprintf(stderr, "%s\n", log_error.c_str());
    return 1;
  }
  struct Logging {
    ~Logging() { plainroot::core::logging::shutdown(); }
  } logging;
  std::array<char, 512> error{};
  const char *catalog_dir = std::getenv("PLAINROOT_I18N_LOCALE_DIR");
  if (catalog_dir == nullptr || *catalog_dir == '\0')
    catalog_dir = MODELER_LOCALE_DIR;
  const plainroot_i18n_options_v1 i18n_options{sizeof(i18n_options), nullptr,
                                               "en"};
  if (plainroot_i18n_initialize_v1(&i18n_options, error.data(), error.size()) !=
          PLAINROOT_I18N_RESULT_OK ||
      plainroot_i18n_bind_domain_v1("plainroot-modeler", catalog_dir,
                                    error.data(),
                                    error.size()) != PLAINROOT_I18N_RESULT_OK) {
    std::fprintf(stderr, "%s\n", error.data());
    return 1;
  }
  if (argc == 3 && std::string_view(argv[1]) == "--mcp-stdio")
    return mcp_stdio(argv[2]);
  const char *socket_path{};
  int first = 1;
  if (argc >= 3 && std::string_view(argv[1]) == "--agent-socket") {
    socket_path = argv[2];
    first = 3;
  }
  const std::string_view option = argc > first ? argv[first] : "";
  if (argc > first + 1 || option.starts_with('-')) {
    const bool help =
        first == 1 && argc == 2 && (option == "--help" || option == "-h");
    std::fprintf(help ? stdout : stderr, "%s\n",
                 _("Usage: plainroot-modeler [--agent-socket PATH] [MODEL]\n"
                   "       plainroot-modeler --mcp-stdio PATH"));
    return help ? 0 : 2;
  }
  std::string path = argc > first ? argv[first] : "";
  std::string saved_bytes;
  auto model = argc > first
                   ? read_model(path, &saved_bytes)
                   : decode(notes_example).transform_error([](Issue issue) {
                       return FileError{PLAINROOT_CORE_FS_OK, issue};
                     });
  if (!model) {
    std::fprintf(stderr, "%s\n", _("Could not open the model document."));
    return 1;
  }
  return run(std::move(*model), std::move(path), std::move(saved_bytes),
             socket_path);
}
