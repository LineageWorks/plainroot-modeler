#include "model.hpp"

#include <jansson.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <set>
#include <stdexcept>
#include <tuple>
#include <utility>

namespace plainroot::modeler {
namespace {

constexpr std::size_t maximum_title_bytes = 512;
constexpr std::size_t maximum_description_bytes = 4096;
constexpr std::size_t maximum_history = 32;
constexpr std::size_t maximum_placements = 16'384;
constexpr std::size_t maximum_routes = 32'768;
constexpr std::size_t maximum_route_points = 262'144;

bool valid_text(const std::string &text, std::size_t limit, bool required) {
  if (text.size() > limit || text.find('\0') != std::string::npos ||
      (required && text.find_first_not_of(" \t\r\n") == std::string::npos))
    return false;
  json_t *checked = json_stringn(text.data(), text.size());
  if (checked == nullptr)
    return false;
  json_decref(checked);
  return true;
}

bool valid_point(Point point) {
  return std::isfinite(point.x) && std::isfinite(point.y) &&
         std::abs(point.x) <= maximum_coordinate &&
         std::abs(point.y) <= maximum_coordinate;
}

bool valid_route(const Route &route) {
  return route.bends.size() <= maximum_bends &&
         valid_point(route.label_offset) &&
         std::ranges::all_of(route.bends, valid_point);
}

template <typename Map, typename Value>
std::optional<Issue> put(Model &model, Map &map, Id id, Value value) {
  if (!map.contains(id)) {
    if (id < model.next_id || id == std::numeric_limits<Id>::max())
      return Issue{Problem::invalid_id, id};
    model.next_id = id + 1;
  }
  map.insert_or_assign(id, std::move(value));
  return std::nullopt;
}

void remove_placement(const Model &model, View &view, Id id) {
  view.placements.erase(id);
  std::erase_if(view.routes, [&](const auto &entry) {
    const auto relationship = model.relationships.find(entry.first);
    return relationship != model.relationships.end() &&
           (relationship->second.source == id ||
            relationship->second.target == id);
  });
}

void remove_model_item(Model &model, Id id) {
  const auto impact = deletion_impact(model, id);
  for (const Id view_id : impact.changed_views) {
    auto &view = model.views.at(view_id);
    std::erase_if(view.placements, [&](const auto &entry) {
      return impact.elements.contains(entry.first);
    });
    std::erase_if(view.routes, [&](const auto &entry) {
      return impact.relationships.contains(entry.first);
    });
  }
  for (const Id view : impact.removed_views)
    model.views.erase(view);
  for (const Id relationship : impact.relationships)
    model.relationships.erase(relationship);
  for (const Id element : impact.elements)
    model.elements.erase(element);
}

struct ApplyCommand {
  Model &model;

  std::optional<Issue> operator()(const PutElement &command) const {
    return put(model, model.elements, command.id, command.element);
  }
  std::optional<Issue> operator()(const RenameElement &command) const {
    auto element = model.elements.find(command.id);
    if (element == model.elements.end())
      return Issue{Problem::missing_item, command.id};
    element->second.name = command.name;
    return std::nullopt;
  }
  std::optional<Issue> operator()(const DeleteElement &command) const {
    if (!model.elements.contains(command.id))
      return Issue{Problem::missing_item, command.id};
    remove_model_item(model, command.id);
    return std::nullopt;
  }
  std::optional<Issue> operator()(const PutRelationship &command) const {
    return put(model, model.relationships, command.id, command.relationship);
  }
  std::optional<Issue> operator()(const DeleteRelationship &command) const {
    if (!model.relationships.contains(command.id))
      return Issue{Problem::missing_item, command.id};
    remove_model_item(model, command.id);
    return std::nullopt;
  }
  std::optional<Issue> operator()(const PutView &command) const {
    return put(model, model.views, command.id, command.view);
  }
  std::optional<Issue> operator()(const DeleteView &command) const {
    if (model.views.erase(command.id) == 0)
      return Issue{Problem::missing_item, 0, command.id};
    return std::nullopt;
  }
  std::optional<Issue> operator()(const PlaceElement &command) const {
    auto view = model.views.find(command.view);
    if (view == model.views.end() || !model.elements.contains(command.element))
      return Issue{Problem::missing_item, command.element, command.view};
    if (!view->second.placements.emplace(command.element, command.position)
             .second)
      return Issue{Problem::invalid_id, command.element, command.view};
    return std::nullopt;
  }
  std::optional<Issue> operator()(const MovePlacement &command) const {
    auto view = model.views.find(command.view);
    if (view == model.views.end() ||
        !view->second.placements.contains(command.element))
      return Issue{Problem::missing_item, command.element, command.view};
    view->second.placements.at(command.element) = command.position;
    return std::nullopt;
  }
  std::optional<Issue> operator()(const RemovePlacement &command) const {
    auto view = model.views.find(command.view);
    if (view == model.views.end() ||
        !view->second.placements.contains(command.element))
      return Issue{Problem::missing_item, command.element, command.view};
    remove_placement(model, view->second, command.element);
    return std::nullopt;
  }
  std::optional<Issue> operator()(const ShowRelationship &command) const {
    auto view = model.views.find(command.view);
    if (view == model.views.end() ||
        !model.relationships.contains(command.relationship))
      return Issue{Problem::missing_item, command.relationship, command.view};
    view->second.routes.insert_or_assign(command.relationship, command.route);
    return std::nullopt;
  }
  std::optional<Issue> operator()(const HideRelationship &command) const {
    auto view = model.views.find(command.view);
    if (view == model.views.end() ||
        view->second.routes.erase(command.relationship) == 0)
      return Issue{Problem::missing_item, command.relationship, command.view};
    return std::nullopt;
  }
};

} // namespace

DeletionImpact deletion_impact(const Model &model, Id id) {
  DeletionImpact impact;
  if (model.elements.contains(id)) {
    impact.elements.insert(id);
    for (const auto &[element_id, element] : model.elements)
      if (element.parent == id)
        impact.elements.insert(element_id);
    for (const auto &[relationship_id, relationship] : model.relationships)
      if (impact.elements.contains(relationship.source) ||
          impact.elements.contains(relationship.target))
        impact.relationships.insert(relationship_id);
  } else if (model.relationships.contains(id)) {
    impact.relationships.insert(id);
  } else {
    return impact;
  }

  const auto references = [](const auto &entries, const auto &ids) {
    return !ids.empty() && std::ranges::any_of(entries, [&](const auto &entry) {
      return ids.contains(entry.first);
    });
  };
  for (const auto &[view_id, view] : model.views) {
    if (impact.elements.contains(view.system))
      impact.removed_views.insert(view_id);
    else if (references(view.placements, impact.elements) ||
             references(view.routes, impact.relationships))
      impact.changed_views.insert(view_id);
  }
  return impact;
}

const char *profile_key(Profile profile) {
  switch (profile) {
  case Profile::c4: return "c4";
  case Profile::flowchart: return "flowchart";
  case Profile::erd: return "erd";
  case Profile::uml_class: return "uml-class";
  case Profile::bpmn: return "bpmn";
  case Profile::sysml: return "sysml";
  }
  return "";
}

const char *element_kind_key(ElementKind kind) {
  switch (kind) {
  case ElementKind::person: return "person";
  case ElementKind::system: return "system";
  case ElementKind::container: return "container";
  case ElementKind::start: return "start";
  case ElementKind::process: return "process";
  case ElementKind::decision: return "decision";
  case ElementKind::end: return "end";
  case ElementKind::entity: return "entity";
  case ElementKind::uml_class: return "class";
  case ElementKind::start_event: return "start-event";
  case ElementKind::task: return "task";
  case ElementKind::exclusive_gateway: return "exclusive-gateway";
  case ElementKind::end_event: return "end-event";
  case ElementKind::part: return "part";
  case ElementKind::requirement: return "requirement";
  }
  return "";
}

const char *view_kind_key(ViewKind kind) {
  switch (kind) {
  case ViewKind::context: return "context";
  case ViewKind::container: return "container";
  case ViewKind::flowchart: return "flowchart";
  case ViewKind::erd: return "erd";
  case ViewKind::uml_class: return "uml-class";
  case ViewKind::bpmn: return "bpmn";
  case ViewKind::sysml: return "sysml";
  }
  return "";
}

const char *member_kind_key(MemberKind kind) {
  switch (kind) {
  case MemberKind::column: return "column";
  case MemberKind::primary_key: return "primary";
  case MemberKind::foreign_key: return "foreign";
  case MemberKind::primary_foreign_key: return "primary-foreign";
  case MemberKind::attribute: return "attribute";
  case MemberKind::operation: return "operation";
  }
  return "";
}

const char *visibility_key(Visibility visibility) {
  switch (visibility) {
  case Visibility::unspecified: return "unspecified";
  case Visibility::public_: return "public";
  case Visibility::protected_: return "protected";
  case Visibility::private_: return "private";
  case Visibility::package: return "package";
  }
  return "";
}

const char *relationship_kind_key(RelationshipKind kind) {
  switch (kind) {
  case RelationshipKind::link: return "link";
  case RelationshipKind::association: return "association";
  case RelationshipKind::generalization: return "generalization";
  case RelationshipKind::aggregation: return "aggregation";
  case RelationshipKind::composition: return "composition";
  case RelationshipKind::sequence_flow: return "sequence-flow";
  case RelationshipKind::default_sequence_flow: return "default-sequence-flow";
  case RelationshipKind::satisfy: return "satisfy";
  }
  return "";
}

const char *multiplicity_key(Multiplicity value) {
  switch (value) {
  case Multiplicity::unspecified: return "";
  case Multiplicity::zero_or_one: return "0..1";
  case Multiplicity::one: return "1";
  case Multiplicity::zero_or_many: return "0..*";
  case Multiplicity::one_or_many: return "1..*";
  }
  return "";
}

std::string member_signature(const Member &member) {
  std::string text;
  switch (member.kind) {
  case MemberKind::primary_key: text = "PK  "; break;
  case MemberKind::foreign_key: text = "FK  "; break;
  case MemberKind::primary_foreign_key: text = "PK/FK  "; break;
  default: break;
  }
  switch (member.visibility) {
  case Visibility::public_: text += "+ "; break;
  case Visibility::protected_: text += "# "; break;
  case Visibility::private_: text += "- "; break;
  case Visibility::package: text += "~ "; break;
  case Visibility::unspecified: break;
  }
  text += member.name;
  if (member.kind == MemberKind::operation)
    text += "(" + member.parameters + ")";
  if (!member.type.empty())
    text += " : " + member.type;
  return text;
}

namespace {

std::optional<Profile> kind_profile(ElementKind kind) {
  switch (kind) {
  case ElementKind::person:
  case ElementKind::system:
  case ElementKind::container: return Profile::c4;
  case ElementKind::start:
  case ElementKind::process:
  case ElementKind::decision:
  case ElementKind::end: return Profile::flowchart;
  case ElementKind::entity: return Profile::erd;
  case ElementKind::uml_class: return Profile::uml_class;
  case ElementKind::start_event:
  case ElementKind::task:
  case ElementKind::exclusive_gateway:
  case ElementKind::end_event: return Profile::bpmn;
  case ElementKind::part:
  case ElementKind::requirement: return Profile::sysml;
  }
  return std::nullopt;
}

std::optional<Profile> kind_profile(ViewKind kind) {
  switch (kind) {
  case ViewKind::context:
  case ViewKind::container: return Profile::c4;
  case ViewKind::flowchart: return Profile::flowchart;
  case ViewKind::erd: return Profile::erd;
  case ViewKind::uml_class: return Profile::uml_class;
  case ViewKind::bpmn: return Profile::bpmn;
  case ViewKind::sysml: return Profile::sysml;
  }
  return std::nullopt;
}

bool relationship_allowed(Profile profile, RelationshipKind kind) {
  switch (kind) {
  case RelationshipKind::link:
    return profile == Profile::c4 || profile == Profile::flowchart || profile == Profile::erd;
  case RelationshipKind::association:
  case RelationshipKind::generalization:
  case RelationshipKind::aggregation:
  case RelationshipKind::composition:
    return profile == Profile::uml_class;
  case RelationshipKind::sequence_flow:
  case RelationshipKind::default_sequence_flow:
    return profile == Profile::bpmn;
  case RelationshipKind::satisfy:
    return profile == Profile::sysml;
  }
  return false;
}

std::string_view trimmed(std::string_view text) {
  constexpr std::string_view whitespace = " \t\r\n\f\v";
  const auto first = text.find_first_not_of(whitespace);
  if (first == text.npos)
    return {};
  return text.substr(first, text.find_last_not_of(whitespace) - first + 1);
}

std::optional<Problem> validate_members(const std::vector<Member> &members,
                                        Profile profile) {
  if (!has_members(profile) && !members.empty())
    return Problem::invalid_member;
  if (members.size() > maximum_members_per_element)
    return Problem::size_limit;
  using Signature = std::tuple<bool, std::string_view, std::string_view>;
  std::set<Signature> names;
  for (const auto &member : members) {
    const bool entity = profile == Profile::erd;
    const bool operation = member.kind == MemberKind::operation;
    const bool uml_member = operation || member.kind == MemberKind::attribute;
    if (!*member_kind_key(member.kind) || !*visibility_key(member.visibility) ||
        entity == uml_member ||
        (entity && member.visibility != Visibility::unspecified) ||
        (!operation && !member.parameters.empty()) ||
        !valid_text(member.name, maximum_title_bytes, true) ||
        !valid_text(member.type, maximum_title_bytes, false) ||
        !valid_text(member.parameters, maximum_title_bytes, false) ||
        member.name.find_first_of("\r\n\t") != std::string::npos ||
        member.type.find_first_of("\r\n\t") != std::string::npos ||
        member.parameters.find_first_of("\r\n\t") != std::string::npos)
      return Problem::invalid_member;
    if (!names.emplace(operation, member.name, member.parameters).second)
      return Problem::duplicate_member;
    if (member.reference &&
        (member.kind != MemberKind::foreign_key && member.kind != MemberKind::primary_foreign_key))
      return Problem::invalid_key_reference;
  }
  return std::nullopt;
}

// Walk the inheritance graph iteratively so long hierarchies stay bounded.
std::optional<Id> inheritance_cycle(const Model &model) {
  std::map<Id, std::vector<Id>> parents;
  std::map<Id, std::size_t> incoming;
  for (const auto &[id, edge] : model.relationships) {
    if (edge.kind != RelationshipKind::generalization)
      continue;
    parents[edge.source].push_back(edge.target);
    incoming.try_emplace(edge.source, 0);
    ++incoming[edge.target];
  }
  std::vector<Id> pending;
  for (const auto &[node, count] : incoming)
    if (!count)
      pending.push_back(node);
  while (!pending.empty()) {
    const auto node = pending.back();
    pending.pop_back();
    for (auto parent : parents[node])
      if (--incoming.at(parent) == 0)
        pending.push_back(parent);
  }
  for (const auto &[id, edge] : model.relationships)
    if (edge.kind == RelationshipKind::generalization &&
        incoming.at(edge.source) && incoming.at(edge.target))
      return id;
  return std::nullopt;
}

} // namespace

bool in_scope(const View &view, Id id, const Element &element) {
  const auto profile = kind_profile(view.kind);
  if (!profile || kind_profile(element.kind) != profile)
    return false;
  if (*profile != Profile::c4)
    return true;
  if (view.kind == ViewKind::context)
    return element.kind != ElementKind::container;
  return id != view.system && (element.kind != ElementKind::container ||
                               element.parent == view.system);
}

bool references_shared_item(const View &view, Id id) {
  return view.placements.contains(id) || view.routes.contains(id) ||
         (view.kind == ViewKind::container && view.system == id);
}

std::vector<AuthoringWarning> completeness_warnings(const Model &model) {
  const auto blank = [](std::string_view text) { return trimmed(text).empty(); };
  std::vector<AuthoringWarning> result;
  if (model.profile == Profile::flowchart) {
    std::map<Id, std::size_t> outgoing;
    for (const auto &[id, transition] : model.relationships)
      ++outgoing[transition.source];
    for (const auto &[id, node] : model.elements)
      if (node.kind == ElementKind::decision && outgoing[id] < 2)
        result.push_back({id, AuthoringField::decision_branches});
    return result;
  }
  if (model.profile == Profile::bpmn) {
    std::map<Id, std::size_t> outgoing;
    for (const auto &[id, flow] : model.relationships)
      ++outgoing[flow.source];
    for (const auto &[id, flow] : model.relationships) {
      const auto source = model.elements.find(flow.source);
      if (source != model.elements.end() && source->second.kind == ElementKind::exclusive_gateway &&
          outgoing.at(flow.source) > 1 && flow.kind == RelationshipKind::sequence_flow &&
          blank(flow.label))
        result.push_back({id, AuthoringField::gateway_condition});
    }
    return result;
  }
  if (model.profile == Profile::sysml) {
    for (const auto &[id, item] : model.elements)
      if (item.kind == ElementKind::requirement && blank(item.description))
        result.push_back({id, AuthoringField::requirement_text});
    return result;
  }
  if (model.profile != Profile::c4)
    return result;
  for (const auto &[id, element] : model.elements) {
    if (blank(element.description))
      result.push_back({id, AuthoringField::description});
    if (element.kind == ElementKind::container && blank(element.technology))
      result.push_back({id, AuthoringField::technology});
  }
  const auto container = [&model](Id id) {
    const auto element = model.elements.find(id);
    return element != model.elements.end() &&
           element->second.kind == ElementKind::container;
  };
  for (const auto &[id, relationship] : model.relationships)
    if (blank(relationship.technology) &&
        container(relationship.source) && container(relationship.target))
      result.push_back({id, AuthoringField::technology});
  return result;
}

std::optional<Issue> validate(const Model &model) {
  if (!valid_text(model.document_id, 128, true))
    return Issue{Problem::invalid_document};
  if (model.elements.size() > maximum_elements ||
      model.relationships.size() > maximum_relationships ||
      model.views.size() > maximum_views)
    return Issue{Problem::size_limit};
  if (model.next_id == 0)
    return Issue{Problem::invalid_id};
  if (!*profile_key(model.profile))
    return Issue{Problem::invalid_document};
  const bool flowchart = model.profile == Profile::flowchart;

  std::set<Id> ids;
  std::size_t member_count = 0;
  const auto unique_id = [&](Id id) {
    return id != 0 && id < model.next_id && ids.insert(id).second;
  };
  for (const auto &[id, element] : model.elements) {
    if (!unique_id(id))
      return Issue{Problem::invalid_id, id};
    if (!valid_text(element.name, maximum_title_bytes, true) ||
        !valid_text(element.description, maximum_description_bytes, false) ||
        !valid_text(element.technology, maximum_title_bytes, false))
      return Issue{Problem::invalid_text, id};
    if (kind_profile(element.kind) != model.profile)
      return Issue{Problem::invalid_kind, id};
    if (auto problem = validate_members(element.members, model.profile))
      return Issue{*problem, id};
    member_count += element.members.size();
    if (member_count > maximum_members)
      return Issue{Problem::size_limit, id};
    switch (element.kind) {
    case ElementKind::person:
    case ElementKind::system:
    case ElementKind::start:
    case ElementKind::process:
    case ElementKind::decision:
    case ElementKind::end:
    case ElementKind::entity:
    case ElementKind::uml_class:
    case ElementKind::start_event:
    case ElementKind::task:
    case ElementKind::exclusive_gateway:
    case ElementKind::end_event:
    case ElementKind::part:
    case ElementKind::requirement:
      if (element.parent != 0)
        return Issue{Problem::invalid_parent, id};
      break;
    case ElementKind::container: {
      const auto parent = model.elements.find(element.parent);
      if (parent == model.elements.end() ||
          parent->second.kind != ElementKind::system)
        return Issue{Problem::invalid_parent, id};
      break;
    }
    default:
      return Issue{Problem::invalid_kind, id};
    }
  }
  if (model.profile == Profile::erd) {
    for (const auto &[id, element] : model.elements)
      for (const auto &column : element.members) {
        if (!column.reference)
          continue;
        const auto &reference = *column.reference;
        const auto target = model.elements.find(reference.entity);
        if (target == model.elements.end() ||
            !std::ranges::any_of(target->second.members, [&](const Member &key) {
              return key.name == reference.column &&
                     (key.kind == MemberKind::primary_key ||
                      key.kind == MemberKind::primary_foreign_key);
            }))
          return Issue{Problem::invalid_key_reference, id};
      }
  }
  std::map<Id, std::set<std::string_view>> branch_labels;
  std::set<std::pair<Id, Id>> generalizations;
  std::set<Id> default_sources;
  std::set<std::pair<Id, Id>> satisfactions;
  for (const auto &[id, relationship] : model.relationships) {
    if (!unique_id(id))
      return Issue{Problem::invalid_id, id};
    const auto source = model.elements.find(relationship.source);
    const auto target = model.elements.find(relationship.target);
    if (source == model.elements.end() || target == model.elements.end())
      return Issue{Problem::missing_endpoint, id};
    if (!valid_text(relationship.label, maximum_title_bytes,
                    model.profile == Profile::c4) ||
        !valid_text(relationship.technology, maximum_title_bytes, false))
      return Issue{Problem::invalid_text, id};
    const bool uml = model.profile == Profile::uml_class;
    if (!relationship_allowed(model.profile, relationship.kind))
      return Issue{Problem::invalid_kind, id};
    const bool generalization = relationship.kind == RelationshipKind::generalization;
    const auto valid_end = [&](Multiplicity end) {
      if (model.profile == Profile::erd)
        return *multiplicity_key(end) != '\0';
      if (uml && !generalization)
        return end == Multiplicity::unspecified || *multiplicity_key(end);
      return end == Multiplicity::unspecified;
    };
    if (!valid_end(relationship.source_multiplicity) ||
        !valid_end(relationship.target_multiplicity))
      return Issue{Problem::invalid_multiplicity, id};
    if (generalization && !generalizations.emplace(relationship.source,
                                                     relationship.target).second)
      return Issue{Problem::invalid_generalization, id};
    if (flowchart && (source->second.kind == ElementKind::end ||
                      target->second.kind == ElementKind::start))
      return Issue{Problem::invalid_transition, id};
    if (model.profile == Profile::bpmn) {
      const auto source_kind = source->second.kind;
      if (source_kind == ElementKind::end_event || target->second.kind == ElementKind::start_event)
        return Issue{Problem::invalid_sequence_flow, id};
      const bool gateway = source_kind == ElementKind::exclusive_gateway;
      if (relationship.kind == RelationshipKind::default_sequence_flow) {
        if (!gateway || !default_sources.insert(relationship.source).second)
          return Issue{Problem::invalid_default_flow, id};
      } else if (gateway) {
        const auto label = trimmed(relationship.label);
        if (!label.empty() && !branch_labels[relationship.source].insert(label).second)
          return Issue{Problem::duplicate_gateway_condition, id};
      }
    }
    if (model.profile == Profile::sysml &&
        (source->second.kind != ElementKind::part ||
         target->second.kind != ElementKind::requirement ||
         !satisfactions.emplace(relationship.source, relationship.target).second))
      return Issue{Problem::invalid_satisfaction, id};
    if (source->second.kind == ElementKind::decision) {
      auto &labels = branch_labels[relationship.source];
      const auto first = relationship.label.find_first_not_of(" \t\r\n");
      if (first == std::string::npos || labels.size() == 2)
        return Issue{Problem::invalid_decision_branches, id};
      const auto last = relationship.label.find_last_not_of(" \t\r\n");
      if (!labels.insert(std::string_view(relationship.label).substr(first, last - first + 1)).second)
        return Issue{Problem::invalid_decision_branches, id};
    }
  }
  if (!generalizations.empty())
    if (const auto cycle = inheritance_cycle(model))
      return Issue{Problem::invalid_generalization, *cycle};
  std::size_t placement_count = 0;
  std::size_t route_count = 0;
  std::size_t point_count = 0;
  for (const auto &[id, view] : model.views) {
    if (!unique_id(id))
      return Issue{Problem::invalid_id, 0, id};
    if (kind_profile(view.kind) != model.profile)
      return Issue{Problem::invalid_kind, 0, id};
    const auto system = model.elements.find(view.system);
    if (model.profile != Profile::c4 ? view.system != 0
        : system == model.elements.end() || system->second.kind != ElementKind::system)
      return Issue{Problem::invalid_scope, view.system, id};
    if (!valid_text(view.title, maximum_title_bytes, true))
      return Issue{Problem::invalid_text, 0, id};
    placement_count += view.placements.size();
    route_count += view.routes.size();
    if (placement_count > maximum_placements || route_count > maximum_routes)
      return Issue{Problem::size_limit, 0, id};
    for (const auto &[element_id, position] : view.placements) {
      const auto element = model.elements.find(element_id);
      if (element == model.elements.end())
        return Issue{Problem::missing_item, element_id, id};
      if (!in_scope(view, element_id, element->second))
        return Issue{Problem::invalid_scope, element_id, id};
      if (!valid_point(position))
        return Issue{Problem::invalid_position, element_id, id};
    }
    for (const auto &[relationship_id, route] : view.routes) {
      const auto relationship = model.relationships.find(relationship_id);
      if (relationship == model.relationships.end() ||
          !view.placements.contains(relationship->second.source) ||
          !view.placements.contains(relationship->second.target))
        return Issue{Problem::missing_endpoint, relationship_id, id};
      if (!valid_route(route))
        return Issue{Problem::invalid_position, relationship_id, id};
      point_count += route.bends.size();
      if (point_count > maximum_route_points)
        return Issue{Problem::size_limit, relationship_id, id};
    }
  }
  return std::nullopt;
}

Document::Document(std::string document_id) {
  Model model;
  model.document_id = std::move(document_id);
  if (validate(model))
    throw std::invalid_argument("Invalid Modeler document ID");
  current_ = std::make_shared<const Model>(std::move(model));
  saved_ = current_;
}

bool Document::dirty() const {
  return current_ != saved_ && *current_ != *saved_;
}

void Document::record(std::vector<Snapshot> &history,
                      const Snapshot &snapshot) {
  history.push_back(snapshot);
  if (history.size() > maximum_history)
    history.erase(history.begin());
}

std::optional<Issue> Document::apply(const Command &command) {
  return apply(std::span(&command, 1));
}

std::optional<Issue> Document::apply(std::span<const Command> commands,
                                     std::optional<Revision> base) {
  if (base && *base != revision_)
    return Issue{Problem::stale_revision};
  if (commands.empty())
    return std::nullopt;
  Model candidate = *current_;
  candidate.next_id = next_id_;
  for (const auto &command : commands) {
    if (auto issue = std::visit(ApplyCommand{candidate}, command))
      return issue;
  }
  if (candidate.next_id == next_id_)
    candidate.next_id = current_->next_id;
  if (auto issue = validate(candidate))
    return issue;
  if (candidate == *current_)
    return std::nullopt;
  auto snapshot = std::make_shared<const Model>(std::move(candidate));
  record(undo_, current_);
  redo_.clear();
  current_ = std::move(snapshot);
  next_id_ = std::max(next_id_, current_->next_id);
  ++revision_;
  return std::nullopt;
}

std::optional<Issue> Document::open(Model model) {
  if (auto issue = validate(model))
    return issue;
  current_ = std::make_shared<const Model>(std::move(model));
  saved_ = current_;
  next_id_ = current_->next_id;
  undo_.clear();
  redo_.clear();
  ++revision_;
  return std::nullopt;
}

bool Document::undo() {
  if (undo_.empty())
    return false;
  record(redo_, current_);
  current_ = std::move(undo_.back());
  undo_.pop_back();
  ++revision_;
  return true;
}

bool Document::redo() {
  if (redo_.empty())
    return false;
  record(undo_, current_);
  current_ = std::move(redo_.back());
  redo_.pop_back();
  ++revision_;
  return true;
}

} // namespace plainroot::modeler
