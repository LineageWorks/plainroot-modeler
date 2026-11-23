#include "test_support.hpp"

#include <cstdio>

plainroot_ui_result_v1 hide_and_defer(
    void *user_data, plainroot_ui_widget *, const plainroot_ui_event_v1 *event,
    uint8_t *handled) {
  if (event->type != PLAINROOT_UI_EVENT_KEY_DOWN)
    return PLAINROOT_UI_RESULT_OK;
  *handled = PLAINROOT_UI_EVENT_HANDLED_NO_DEFAULT_NO_REDRAW;
  return plainroot_ui_widget_set_visible_v1(
      static_cast<plainroot_ui_widget *>(user_data), 0);
}

int main() {
  ui_test::Context context;
  auto *ui = context.get();
  if (!ui) return 2;
  auto *box = plainroot_ui_box_create_v1(ui, PLAINROOT_UI_AXIS_VERTICAL, 2, 0);
  auto *first = plainroot_ui_button_create_v1(ui, "First", 5, 0, nullptr, nullptr);
  auto *second = plainroot_ui_button_create_v1(ui, "Second", 6, 0, nullptr, nullptr);
  const plainroot_ui_rect_v1 viewport{sizeof(viewport), 0, 0, 240, 200};
  if (!box || !first || !second ||
      plainroot_ui_widget_add_child_v1(box, first) != PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_add_child_v1(box, second) != PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_context_set_root_v1(ui, box) != PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_set_input_callbacks_v1(
          second, hide_and_defer, nullptr, nullptr, first) !=
          PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_context_layout_v1(ui, &viewport) != PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_accessibility_perform_action_v1(
          second, PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS) !=
          PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_context_layout_v1(ui, &viewport) != PLAINROOT_UI_RESULT_OK)
    return 2;

  plainroot_ui_rect_v1 before{}, deferred{}, refreshed{};
  before.struct_size = sizeof(before);
  deferred.struct_size = sizeof(deferred);
  refreshed.struct_size = sizeof(refreshed);
  if (plainroot_ui_widget_bounds_v1(second, &before) != PLAINROOT_UI_RESULT_OK)
    return 2;
  auto press =
      ui_test::event(PLAINROOT_UI_EVENT_KEY_DOWN, 0, 0, PLAINROOT_UI_KEY_RIGHT);
  uint8_t handled = PLAINROOT_UI_EVENT_UNHANDLED;
  if (plainroot_ui_context_handle_event_v2(ui, &press, &handled) !=
          PLAINROOT_UI_RESULT_OK ||
      handled != PLAINROOT_UI_EVENT_HANDLED_NO_DEFAULT_NO_REDRAW ||
      plainroot_ui_widget_bounds_v1(second, &deferred) != PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_context_layout_v1(ui, &viewport) != PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_bounds_v1(second, &refreshed) != PLAINROOT_UI_RESULT_OK)
    return 2;

  std::printf("before_y=%.1f deferred_y=%.1f refreshed_y=%.1f\n",
              before.y, deferred.y, refreshed.y);
  return (deferred.y == before.y && refreshed.y < before.y) ? 0 : 1;
}
