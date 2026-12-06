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
  case ElementKind::entity:
    return _("Entity");
  case ElementKind::uml_class:
    return _("Class");
  case ElementKind::start_event:
    return _("Start event");
  case ElementKind::task:
    return _("Task");
  case ElementKind::exclusive_gateway:
    return _("Exclusive gateway");
  case ElementKind::end_event:
    return _("End event");
  case ElementKind::part:
    return _("Part");
  case ElementKind::requirement:
    return _("Requirement");
  }
  return "";
}

inline const char *view_name(ViewKind kind) {
  switch (kind) {
  case ViewKind::context: return _("Context view");
  case ViewKind::container: return _("Container view");
  case ViewKind::flowchart: return _("Flowchart view");
  case ViewKind::erd: return _("ERD view");
  case ViewKind::uml_class: return _("UML class view");
  case ViewKind::bpmn: return _("BPMN view");
  case ViewKind::sysml: return _("SysML view");
  }
  return "";
}

inline const char *connection_kind(Profile profile) {
  switch (profile) {
  case Profile::flowchart: return _("Transition");
  case Profile::bpmn: return _("Sequence flow");
  case Profile::sysml: return _("Satisfy");
  default: return _("Relationship");
  }
}

inline const char *connection_kind(Profile profile, RelationshipKind kind) {
  switch (kind) {
  case RelationshipKind::association: return _("Association");
  case RelationshipKind::generalization: return _("Generalization");
  case RelationshipKind::aggregation: return _("Aggregation");
  case RelationshipKind::composition: return _("Composition");
  case RelationshipKind::sequence_flow: return _("Sequence flow");
  case RelationshipKind::default_sequence_flow: return _("Default sequence flow");
  case RelationshipKind::satisfy: return _("Satisfy");
  case RelationshipKind::link: return connection_kind(profile);
  }
  return "";
}

inline const char *connection_label(Profile profile) {
  switch (profile) {
  case Profile::flowchart: return _("Transition label");
  case Profile::bpmn: return _("Flow label or condition");
  default: return _("Relationship label");
  }
}

inline const char *connection_group(Profile profile) {
  switch (profile) {
  case Profile::flowchart: return _("Transitions");
  case Profile::bpmn: return _("Sequence flows");
  case Profile::sysml: return _("Satisfaction links");
  default: return _("Relationships");
  }
}

inline std::string connection_name(const Model &model,
                                   const Relationship &relationship) {
  if (!relationship.label.empty())
    return relationship.label;
  const char *separator = has_members(model.profile) &&
                                  relationship.kind != RelationshipKind::generalization
                              ? " — " : " → ";
  return model.elements.at(relationship.source).name + separator +
         model.elements.at(relationship.target).name;
}

inline std::string element_reference(Id id, const Element &element) {
  return element.name + " #" + std::to_string(id);
}

inline std::string relationship_endpoints(const Model &model,
                                          const Relationship &relationship) {
  const auto endpoint = [&](const char *caption, Id id, Multiplicity value) {
    auto text = std::string(caption) + "\n" +
                element_reference(id, model.elements.at(id));
    if (value != Multiplicity::unspecified)
      text += "\n" + std::string(multiplicity_key(value));
    return text;
  };
  return endpoint(_("Source"), relationship.source, relationship.source_multiplicity) +
         "\n\n" + endpoint(_("Target"), relationship.target, relationship.target_multiplicity);
}

} // namespace plainroot::modeler
