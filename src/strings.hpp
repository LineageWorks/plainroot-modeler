#pragma once

#include "model.hpp"

#include <plainroot/i18n/i18n.h>

#include <string_view>

#define _(message) plainroot_i18n_gettext_v1("plainroot-modeler", message)

namespace plainroot::modeler {

inline std::uint32_t length(std::string_view text) {
  return static_cast<std::uint32_t>(text.size());
}

inline const char *kind_name(ElementKind kind) {
  switch (kind) {
  case ElementKind::person:
    return _("Person");
  case ElementKind::container:
    return _("Container");
  case ElementKind::system:
    return _("Software system");
  case ElementKind::start:
    return _("Start");
  case ElementKind::process:
    return _("Process step");
  case ElementKind::decision:
    return _("Decision");
  case ElementKind::end:
    return _("End");
  }
  return "";
}

inline const char *connection_kind(Profile profile) {
  return profile == Profile::flowchart ? _("Transition") : _("Relationship");
}

inline const char *connection_label(Profile profile) {
  return profile == Profile::flowchart ? _("Transition label") : _("Relationship label");
}

inline std::string connection_name(const Model &model,
                                   const Relationship &relationship) {
  if (!relationship.label.empty())
    return relationship.label;
  return model.elements.at(relationship.source).name + " → " +
         model.elements.at(relationship.target).name;
}

inline std::string element_reference(Id id, const Element &element) {
  return element.name + " #" + std::to_string(id);
}

inline std::string relationship_endpoints(const Model &model,
                                          const Relationship &relationship) {
  return std::string(_("Source")) + "\n" +
         element_reference(relationship.source,
                           model.elements.at(relationship.source)) +
         "\n\n" + _("Target") + "\n" +
         element_reference(relationship.target,
                           model.elements.at(relationship.target));
}

} // namespace plainroot::modeler
