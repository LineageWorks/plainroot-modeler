#pragma once

#include "canvas.hpp"

#include <plainroot/ui/tree.h>

#include <set>

namespace plainroot::modeler {

class Workspace {
public:
  Workspace(plainroot_ui_context *context,
            const plainroot_toolkit_font_set *fonts, const char *language,
            Model model);
  bool build();
  void attach(plainroot_toolkit_window *window);

private:
  using Action = void (Workspace::*)();
  struct ButtonBinding {
    Workspace *owner;
    Action action;
  };

  plainroot_ui_widget *box(std::uint32_t direction, float spacing,
                           float weight);
  plainroot_ui_widget *label(plainroot_ui_widget *parent, std::string_view text,
                             std::uint32_t typography, float weight = 0);
  plainroot_ui_widget *button(plainroot_ui_widget *parent, const char *text,
                              Action action);
  void redraw();
  void toggle_model();
  void fit();
  void zoom_in();
  void zoom_out();
  void set_view(Id id);
  void select(Id id, bool from_navigator);
  void sync_navigator();
  void set_title();
  void resize(std::uint32_t width);
  static void tree_event(void *data, plainroot_ui_widget *,
                         const plainroot_ui_tree_event_v1 *event);

  plainroot_ui_context *context_;
  plainroot_toolkit_window *window_{};
  DiagramCanvas canvas_;
  Document document_{"model"};
  Id view_{};
  Id selected_{};
  bool compact_{};
  bool model_visible_{true};
  plainroot_ui_widget *navigator_{};
  plainroot_ui_widget *tree_{};
  plainroot_ui_widget *title_{};
  plainroot_ui_widget *selection_{};
  std::set<std::uint64_t> tree_nodes_;
  std::vector<std::unique_ptr<ButtonBinding>> buttons_;
};

} // namespace plainroot::modeler
