#pragma once

#include "workspace.hpp"

namespace plainroot::modeler {

struct Workspace::Form {
  Workspace *owner;
  plainroot_ui_widget *root{};
  plainroot_ui_widget *error{};
  plainroot_ui_widget *confirmation{};
  std::vector<plainroot_ui_widget *> controls;
  std::vector<std::vector<Choice>> choices;
  FormSubmit submit;
  struct SecondaryAction {
    Workspace *owner;
    FormSubmit action;
  };
  std::vector<SecondaryAction> alternates;
  FormSubmit body_action;

  std::string get(std::size_t index) const;
  Id choice(std::size_t index) const;
  bool fail(const char *message) const;
  std::function<void()> after;
};

} // namespace plainroot::modeler
