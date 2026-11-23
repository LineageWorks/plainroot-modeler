#include "workspace_form.hpp"

#include "strings.hpp"

#include <plainroot/ui/content.h>

#include <utility>

namespace plainroot::modeler {
namespace {

bool add(plainroot_ui_widget *parent, plainroot_ui_widget *child) {
  return child && plainroot_ui_widget_add_child_v1(parent, child) ==
                      PLAINROOT_UI_RESULT_OK;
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
  plainroot_ui_dropdown_get_value_v1(controls.at(index), &value, &selected);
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
}

void Workspace::form(const char *title, std::string_view explanation,
                     const char *confirm,
                     std::initializer_list<FormField> fields, FormSubmit submit,
                     std::optional<AlternateAction> alternate, bool scroll_body,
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
  if (fields.size() != 0 || scroll_body) {
    auto *scroll =
        plainroot_ui_vertical_scroll_area_create_v1(context_, 0, 0, 1);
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

  for (const auto &field : fields) {
    auto *group = plainroot_ui_form_field_create_v1(
        context_, field.caption, length(field.caption), nullptr, 0, 3, 0);
    plainroot_ui_widget *control;
    if (field.maximum) {
      const std::string_view initial =
          field.coordinate ? std::string_view{} : field.initial;
      control = plainroot_ui_text_field_create_v1(
          context_, initial.data(), length(initial), nullptr, 0, field.maximum,
          0, nullptr, nullptr);
    } else {
      control = plainroot_ui_dropdown_create_v1(
          context_, field.caption, length(field.caption), 0, nullptr, nullptr);
      if (control) {
        std::int32_t index = 0;
        for (const auto &choice : field.choices) {
          auto *option = plainroot_ui_list_box_option_create_v1(
              context_, choice.name.data(), length(choice.name), index, 0);
          if (!add(control, option)) {
            discard();
            return;
          }
          if (choice.id == field.chosen)
            plainroot_ui_dropdown_set_value_v1(control, index);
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
  }
  if (scroll_body && !add_explanation(stack)) {
    discard();
    return;
  }
  state->error = label(panel, "", PLAINROOT_UI_LABEL_BODY_SMALL);
  const auto *action_name = _("Dialog actions");
  auto *actions = plainroot_ui_toolbar_create_v1(context_, action_name,
                                                 length(action_name), 0);
  const auto *cancel = _("Cancel");
  auto *dismiss = plainroot_ui_button_create_v1(
      context_, cancel, length(cancel), 0,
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
  plainroot_ui_widget *secondary{};
  if (alternate) {
    state->alternate = std::move(alternate->action);
    secondary = plainroot_ui_button_create_v1(
        context_, alternate->label, length(alternate->label), 0,
        [](void *data, plainroot_ui_widget *) {
          auto &self = *static_cast<Workspace *>(data);
          const auto current = self.form_;
          if (current && current->alternate(*current))
            plainroot_ui_context_dismiss_modal_v1(self.context_);
        },
        this);
  }
  if (!state->error || !add(panel, actions) || !add(actions, dismiss) ||
      (alternate && !add(actions, secondary)) ||
      (confirm && !add(actions, accept))) {
    discard();
    return;
  }
  if (secondary)
    plainroot_ui_button_set_style_v1(secondary,
                                     PLAINROOT_UI_BUTTON_STYLE_OUTLINED);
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
  auto *focus = form_->controls.empty() ? dismiss : form_->controls.front();
  plainroot_ui_widget_accessibility_perform_action_v1(
      focus, PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS);
  redraw();
}

} // namespace plainroot::modeler
