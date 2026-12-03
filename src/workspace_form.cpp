#include "workspace_form.hpp"

#include "strings.hpp"

#include <plainroot/ui/content.h>

#include <algorithm>
#include <utility>

namespace plainroot::modeler {
namespace {

bool add(plainroot_ui_widget *parent, plainroot_ui_widget *child) {
  return child && plainroot_ui_widget_add_child_v1(parent, child) ==
                      PLAINROOT_UI_RESULT_OK;
}

void reveal_list_selection(void *data, plainroot_ui_widget *list) {
  auto *scroll = static_cast<plainroot_ui_widget *>(data);
  std::int32_t value{};
  std::uint32_t selected{};
  const plainroot_ui_widget *option{};
  plainroot_ui_rect_v1 row{sizeof(row), 0, 0, 0, 0};
  plainroot_ui_rect_v1 viewport{sizeof(viewport), 0, 0, 0, 0};
  float x{}, y{};
  if (plainroot_ui_list_box_get_value_v1(list, &value, &selected) !=
          PLAINROOT_UI_RESULT_OK ||
      !selected || value < 0 ||
      plainroot_ui_widget_accessibility_child_at_v1(list, value, &option) !=
          PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_visual_bounds_v1(option, &row) !=
          PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_widget_visual_bounds_v1(scroll, &viewport) !=
          PLAINROOT_UI_RESULT_OK ||
      row.height <= 0 || viewport.height <= 0 ||
      plainroot_ui_scroll_area_get_offset_v1(scroll, &x, &y) !=
          PLAINROOT_UI_RESULT_OK)
    return;
  const float top = row.y - viewport.y;
  const float bottom = top + row.height - viewport.height;
  const float adjustment = top < 0 ? top : std::max(0.0f, bottom);
  if (adjustment != 0)
    plainroot_ui_scroll_area_set_offset_v1(scroll, x,
                                          std::max(0.0f, y + adjustment));
}

} // namespace

std::string Workspace::Form::get(std::size_t index) const {
  const char *value{};
  std::uint32_t size{};
  if (plainroot_ui_text_field_get_text_v1(controls.at(index), &value, &size) !=
          PLAINROOT_UI_RESULT_OK ||
      !size)
    return {};
  return {value, size};
}

Id Workspace::Form::choice(std::size_t index) const {
  std::int32_t value{};
  std::uint32_t selected{};
  auto *control = controls.at(index);
  if (plainroot_ui_dropdown_get_value_v1(control, &value, &selected) !=
      PLAINROOT_UI_RESULT_OK)
    plainroot_ui_list_box_get_value_v1(control, &value, &selected);
  if (!selected || value < 0 ||
      static_cast<std::size_t>(value) >= choices.at(index).size())
    return 0;
  return choices[index][value].id;
}

bool Workspace::Form::fail(const char *message) const {
  plainroot_ui_widget_set_text_v1(error, message, length(message));
  plainroot_ui_context_announce_accessibility_v1(
      owner->context_, error, message, length(message),
      PLAINROOT_UI_ACCESSIBILITY_ANNOUNCEMENT_ASSERTIVE);
  return false;
}

Workspace::~Workspace() {
  if (form_)
    plainroot_ui_context_dismiss_modal_immediately_v1(context_);
  plainroot_toolkit_app_bar_destroy(app_bar_);
}

void Workspace::form(const char *title, std::string_view explanation,
                     const char *confirm,
                     std::initializer_list<FormField> fields, FormSubmit submit,
                     std::vector<AlternateAction> alternates, bool scroll_body,
                     std::optional<AlternateAction> body_action) {
  if (form_)
    return;
  auto state = std::make_shared<Form>();
  state->owner = this;
  state->submit = std::move(submit);
  state->root = plainroot_ui_padding_create_v1(context_, 20, 16, 20, 16, 0);
  if (!state->root)
    return;
  const auto discard = [&] {
    plainroot_ui_widget_destroy_subtree_v1(state->root);
  };
  auto *panel = box(PLAINROOT_UI_AXIS_VERTICAL, 8, 1);
  if (!add(state->root, panel)) {
    discard();
    return;
  }
  if (!label(panel, title, PLAINROOT_UI_LABEL_TITLE_LARGE)) {
    discard();
    return;
  }
  plainroot_ui_widget_set_accessible_name_v1(state->root, title, length(title));
  if (body_action) {
    state->body_action = std::move(body_action->action);
    auto *action = plainroot_ui_button_create_v1(
        context_, body_action->label, length(body_action->label), 0,
        [](void *data, plainroot_ui_widget *) {
          auto &self = *static_cast<Workspace *>(data);
          const auto current = self.form_;
          if (current && current->body_action(*current))
            plainroot_ui_context_dismiss_modal_v1(self.context_);
        },
        this);
    if (!add(panel, action)) {
      discard();
      return;
    }
    plainroot_ui_button_set_style_v1(action, PLAINROOT_UI_BUTTON_STYLE_TEXT);
  }
  auto *stack = panel;
  plainroot_ui_widget *scroll{};
  if (fields.size() != 0 || scroll_body) {
    scroll = plainroot_ui_vertical_scroll_area_create_v1(context_, 0, 0, 1);
    stack = box(PLAINROOT_UI_AXIS_VERTICAL, 8, 0);
    if (!add(panel, scroll) || !add(scroll, stack)) {
      discard();
      return;
    }
  }
  const auto add_explanation = [&](plainroot_ui_widget *parent) {
    if (explanation.empty())
      return true;
    auto *body = plainroot_ui_rich_text_create_v1(context_, 420, 0);
    return add(parent, body) &&
           plainroot_ui_rich_text_append_v1(
               body, explanation.data(), length(explanation),
               PLAINROOT_UI_COLOR_TEXT_PRIMARY, 0, nullptr, 0, nullptr,
               nullptr) == PLAINROOT_UI_RESULT_OK;
  };
  if (!scroll_body && !add_explanation(panel)) {
    discard();
    return;
  }

  plainroot_ui_widget *initial_focus{};
  for (const auto &field : fields) {
    auto *group = plainroot_ui_form_field_create_v1(
        context_, field.caption, length(field.caption), nullptr, 0, 3, 0);
    plainroot_ui_widget *control;
    plainroot_ui_widget *selected_option{};
    if (field.maximum) {
      const std::string_view initial =
          field.coordinate ? std::string_view{} : field.initial;
      control = plainroot_ui_text_field_create_v1(
          context_, initial.data(), length(initial), nullptr, 0, field.maximum,
          0, nullptr, nullptr);
    } else {
      control = field.list
                    ? plainroot_ui_list_box_create_v1(
                          context_, 0, 0, reveal_list_selection, scroll)
                    : plainroot_ui_dropdown_create_v1(
                          context_, field.caption, length(field.caption), 0,
                          nullptr, nullptr);
      if (control) {
        std::int32_t index = 0;
        for (const auto &choice : field.choices) {
          auto *option = plainroot_ui_list_box_option_create_v1(
              context_, choice.name.data(), length(choice.name), index, 0);
          if (!add(control, option)) {
            discard();
            return;
          }
          if (field.list)
            plainroot_ui_widget_set_tooltip_v1(option, choice.name.data(),
                                               length(choice.name));
          if (choice.id == field.chosen) {
            if (field.list) {
              plainroot_ui_list_box_set_value_v1(control, index);
              selected_option = option;
            } else {
              plainroot_ui_dropdown_set_value_v1(control, index);
            }
          }
          ++index;
        }
      }
    }
    if (!add(stack, group) || !add(group, control)) {
      discard();
      return;
    }
    // Shape initial numbers in the same direction as later edits.
    if (field.coordinate &&
        (plainroot_ui_widget_set_text_direction_v1(
             control, PLAINROOT_UI_TEXT_LTR) != PLAINROOT_UI_RESULT_OK ||
         plainroot_ui_widget_set_text_v1(control, field.initial.data(),
                                         length(field.initial)) !=
             PLAINROOT_UI_RESULT_OK)) {
      discard();
      return;
    }
    plainroot_ui_widget_set_accessible_name_v1(control, field.caption,
                                               length(field.caption));
    state->controls.push_back(control);
    state->choices.push_back(field.choices);
    if (field.initial_focus)
      initial_focus = selected_option ? selected_option : control;
  }
  if (scroll_body && !add_explanation(stack)) {
    discard();
    return;
  }
  state->error = label(panel, "", PLAINROOT_UI_LABEL_BODY_SMALL);
  const auto *action_name = _("Dialog actions");
  auto *actions = plainroot_ui_toolbar_create_v1(context_, action_name,
                                                 length(action_name), 0);
  const auto *dismiss_label = confirm || !alternates.empty() || body_action
                                  ? _("Cancel") : _("Close");
  auto *dismiss = plainroot_ui_button_create_v1(
      context_, dismiss_label, length(dismiss_label), 0,
      [](void *data, plainroot_ui_widget *) {
        auto &self = *static_cast<Workspace *>(data);
        plainroot_ui_context_dismiss_modal_v1(self.context_);
      },
      this);
  auto *accept =
      confirm ? plainroot_ui_button_create_v1(
                    context_, confirm, length(confirm), 0,
                    [](void *data, plainroot_ui_widget *) {
                      auto &self = *static_cast<Workspace *>(data);
                      const auto current = self.form_;
                      if (current && current->submit(*current))
                        plainroot_ui_context_dismiss_modal_v1(self.context_);
                    },
                    this)
              : nullptr;
  if (!state->error || !add(panel, actions) || !add(actions, dismiss)) {
    discard();
    return;
  }
  state->alternates.reserve(alternates.size());
  for (auto &alternate : alternates) {
    state->alternates.push_back({this, std::move(alternate.action)});
    auto *secondary = plainroot_ui_button_create_v1(
        context_, alternate.label, length(alternate.label), 0,
        [](void *data, plainroot_ui_widget *) {
          const auto &binding = *static_cast<Form::SecondaryAction *>(data);
          const auto current = binding.owner->form_;
          if (current && binding.action(*current))
            plainroot_ui_context_dismiss_modal_v1(binding.owner->context_);
        },
        &state->alternates.back());
    if (!add(actions, secondary)) {
      discard();
      return;
    }
    plainroot_ui_button_set_style_v1(secondary,
                                     PLAINROOT_UI_BUTTON_STYLE_OUTLINED);
  }
  if (confirm && !add(actions, accept)) {
    discard();
    return;
  }
  state->confirmation = accept;
  plainroot_ui_button_set_style_v1(dismiss, PLAINROOT_UI_BUTTON_STYLE_TEXT);
  const float height = fields.size() == 0
                           ? (scroll_body ? 560.0f : 0.0f)
                           : 212.0f + 78.0f * fields.size() +
                                 (scroll_body ? 104.0f : 0.0f);
  const plainroot_ui_modal_options_v1 options{
      sizeof(options), 1, 0, scroll_body ? 560.0f : 488.0f, height};
  if (plainroot_ui_context_show_modal_v1(
          context_, state->root, &options,
          [](void *data, std::uint32_t) {
            auto &self = *static_cast<Workspace *>(data);
            if (self.form_) {
              auto old = std::exchange(self.form_, nullptr);
              plainroot_ui_widget_destroy_subtree_v1(old->root);
              if (old->after)
                old->after();
            }
          },
          this) != PLAINROOT_UI_RESULT_OK) {
    discard();
    return;
  }
  form_ = std::move(state);
  auto *focus = initial_focus ? initial_focus
                : form_->controls.empty() ? dismiss
                                          : form_->controls.front();
  plainroot_ui_widget_accessibility_perform_action_v1(
      focus, PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS);
  redraw();
}

} // namespace plainroot::modeler
