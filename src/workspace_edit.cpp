#include "workspace_form.hpp"

#include "strings.hpp"

#include <plainroot/ui/content.h>
#include <plainroot/ui/style.h>

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <utility>

namespace plainroot::modeler {
namespace {

constexpr Id add_bend = maximum_bends + 1;
constexpr Id label_offset = add_bend + 1;

bool add(plainroot_ui_widget *parent, plainroot_ui_widget *child) {
  return child && plainroot_ui_widget_add_child_v1(parent, child) ==
                      PLAINROOT_UI_RESULT_OK;
}

void text(plainroot_ui_widget *widget, std::string_view value) {
  plainroot_ui_widget_set_text_v1(widget, value.data(), length(value));
}

void enabled(plainroot_ui_widget *widget, bool value) {
  plainroot_ui_widget_set_enabled_v1(widget, value);
}

const char *problem_message(Problem problem) {
  switch (problem) {
  case Problem::invalid_text:
    return _("Enter a nonempty name or label within the allowed length.");
  case Problem::invalid_scope:
    return _("This item is outside the scope of the selected view.");
  case Problem::missing_endpoint:
    return _("Both endpoints must exist and be visible in the view.");
  case Problem::invalid_transition:
    return _("A transition cannot enter a start or leave an end.");
  case Problem::invalid_decision_branches:
    return _("A decision can have at most two branches with different labels.");
  case Problem::invalid_member:
    return _("Enter a valid member name and use a single line per field.");
  case Problem::duplicate_member:
    return _("This name or operation signature already exists on the item.");
  case Problem::invalid_key_reference:
    return _("A foreign-key reference must point to an existing primary-key column.");
  case Problem::invalid_multiplicity:
    return _("Choose a valid multiplicity for each end.");
  case Problem::invalid_generalization:
    return _("Generalizations must be unique and cannot form an inheritance cycle.");
  case Problem::invalid_sequence_flow:
    return _("A sequence flow cannot enter a start event or leave an end event.");
  case Problem::invalid_default_flow:
    return _("Only an exclusive gateway can have a default flow, and it can have only one.");
  case Problem::duplicate_gateway_condition:
    return _("Give each outgoing branch from the gateway a different condition.");
  case Problem::invalid_satisfaction:
    return _("A Satisfy link must connect a part to a requirement. Each pair can be linked once.");
  case Problem::invalid_parent:
    return _("Choose a software system for this container.");
  case Problem::invalid_position:
    return _("Enter finite coordinates from −1,000,000 to 1,000,000.");
  case Problem::missing_item:
    return _("The selected item no longer exists.");
  case Problem::size_limit:
    return _("The model exceeds the supported document limits.");
  case Problem::stale_revision:
    return _("The model changed before this edit was applied.");
  default:
    return _("This edit would produce an invalid model.");
  }
}

const char *warning_message(AuthoringField field) {
  switch (field) {
  case AuthoringField::description: return _("Add a description");
  case AuthoringField::technology: return _("Specify technology");
  case AuthoringField::decision_branches: return _("Add two labeled branches");
  case AuthoringField::gateway_condition: return _("Add a gateway branch condition");
  case AuthoringField::requirement_text: return _("Add requirement text");
  }
  return "";
}

std::optional<double> coordinate(std::string_view value) {
  double coordinate;
  const auto result =
      std::from_chars(value.data(), value.data() + value.size(), coordinate);
  if (result.ec != std::errc() || result.ptr != value.data() + value.size() ||
      !std::isfinite(coordinate))
    return std::nullopt;
  return coordinate;
}

std::string position_string(double value) {
  std::array<char, 64> buffer{};
  const auto result =
      std::to_chars(buffer.data(), buffer.data() + buffer.size(), value);
  return {buffer.data(), result.ptr};
}

bool shows_item(const View &view, Id id) {
  return view.placements.contains(id) || view.routes.contains(id);
}

std::string describe_shared_edit(const Model &model, Id id) {
  std::string views;
  for (const auto &[view_id, view] : model.views) {
    if (!references_shared_item(view, id))
      continue;
    auto title = view.title;
    std::ranges::replace_if(
        title, [](char c) { return c == '\n' || c == '\r' || c == '\t'; },
        ' ');
    views += "\n• " + title + " #" + std::to_string(view_id);
  }
  std::string report = _("Changes apply to the shared model.");
  report += "\n\n";
  report += views.empty() ? _("No views currently use this item.")
                          : _("Affected views");
  return report + views;
}

const Route *find_route(const Model &model, Id view_id, Id relationship) {
  const auto view = model.views.find(view_id);
  if (view == model.views.end())
    return nullptr;
  const auto route = view->second.routes.find(relationship);
  return route == view->second.routes.end() ? nullptr : &route->second;
}

std::string describe_deletion(const Model &model, Id id) {
  const auto impact = deletion_impact(model, id);
  std::string report =
      _("This deletes items from the shared model. Undo restores them.");
  const auto section = [&](const char *heading, const std::set<Id> &ids,
                           const auto &items, auto label) {
    if (ids.empty())
      return;
    constexpr std::size_t visible_names = 6;
    report += "\n\n";
    report += heading;
    report += " (" + std::to_string(ids.size()) + ")";
    std::size_t listed = 0;
    const auto append = [&](Id item) {
      auto name = std::invoke(label, items.at(item));
      std::ranges::replace_if(
          name, [](char c) { return c == '\n' || c == '\r' || c == '\t'; },
          ' ');
      report += "\n• " + name + " #" + std::to_string(item);
      ++listed;
    };
    if (ids.contains(id))
      append(id);
    for (const Id item : ids) {
      if (listed == visible_names)
        break;
      if (item != id)
        append(item);
    }
    if (ids.size() > visible_names) {
      report += "\n";
      report += _("Additional items are included in the total above.");
    }
  };
  section(_("Elements to delete"), impact.elements, model.elements,
          &Element::name);
  section(_("Relationships to delete"), impact.relationships,
          model.relationships, [&model](const Relationship &relationship) {
            return connection_name(model, relationship);
          });
  section(_("Views to delete"), impact.removed_views, model.views,
          &View::title);
  section(_("Views to update"), impact.changed_views, model.views,
          &View::title);
  return report;
}

} // namespace

plainroot_ui_widget *Workspace::menu_item(plainroot_ui_widget *menu,
                                          const char *title, Action action) {
  auto binding = std::make_unique<ButtonBinding>(ButtonBinding{this, action});
  auto *item = plainroot_ui_menu_item_create_v1(
      context_, title, length(title), 0,
      [](void *data, plainroot_ui_widget *) {
        const auto &binding = *static_cast<ButtonBinding *>(data);
        (binding.owner->*binding.action)();
      },
      binding.get());
  if (!add(menu, item))
    return nullptr;
  buttons_.push_back(std::move(binding));
  return item;
}

bool Workspace::build_tools(plainroot_ui_widget *toolbar) {
  auto *add_button = button(toolbar, _("Add"), &Workspace::show_add_menu,
                            PLAINROOT_UI_ICON_ADD);
  const auto model = std::string_view(_("Model & Views"));
  model_action_ = plainroot_ui_toggle_icon_button_create_v1(
      context_, PLAINROOT_UI_ICON_START_PANEL, model.data(), length(model), 1,
      0, [](void *data, plainroot_ui_widget *button) {
        auto &self = *static_cast<Workspace *>(data);
        std::uint32_t checked{};
        if (plainroot_ui_icon_button_get_checked_v1(button, &checked) ==
                PLAINROOT_UI_RESULT_OK && bool(checked) != self.model_visible_)
          self.toggle_model();
      }, this);
  const auto inspector = std::string_view(_("Inspector"));
  inspector_action_ = plainroot_ui_toggle_icon_button_create_v1(
      context_, PLAINROOT_UI_ICON_END_PANEL, inspector.data(), length(inspector),
      1, 0, [](void *data, plainroot_ui_widget *button) {
        auto &self = *static_cast<Workspace *>(data);
        std::uint32_t checked{};
        if (plainroot_ui_icon_button_get_checked_v1(button, &checked) ==
                PLAINROOT_UI_RESULT_OK && bool(checked) != self.inspector_visible_)
          self.toggle_inspector();
      }, this);
  if (!add_button || !add(toolbar, model_action_) ||
      !add(toolbar, inspector_action_))
    return false;
  plainroot_ui_widget_set_tooltip_v1(model_action_, model.data(), length(model));
  plainroot_ui_widget_set_tooltip_v1(inspector_action_, inspector.data(),
                                     length(inspector));
  undo_ = button(toolbar, _("Undo"), &Workspace::undo);
  redo_ = button(toolbar, _("Redo"), &Workspace::redo);
  more_action_ = button(toolbar, _("More actions"), &Workspace::show_more_menu,
                        PLAINROOT_UI_ICON_MORE);
  if (!undo_ || !redo_ || !more_action_ ||
      plainroot_ui_toolbar_set_end_slot_v1(toolbar, 1) != PLAINROOT_UI_RESULT_OK)
    return false;
  more_menu_ = plainroot_ui_menu_create_v1(context_, more_action_, 0);
  add_menu_ = plainroot_ui_menu_create_v1(context_, add_button, 0);
  flowchart_add_menu_ = plainroot_ui_menu_create_v1(context_, add_button, 0);
  erd_add_menu_ = plainroot_ui_menu_create_v1(context_, add_button, 0);
  uml_add_menu_ = plainroot_ui_menu_create_v1(context_, add_button, 0);
  bpmn_add_menu_ = plainroot_ui_menu_create_v1(context_, add_button, 0);
  sysml_add_menu_ = plainroot_ui_menu_create_v1(context_, add_button, 0);
  if (!more_menu_ || !add_menu_ || !flowchart_add_menu_ || !erd_add_menu_ ||
      !uml_add_menu_ || !bpmn_add_menu_ || !sysml_add_menu_)
    return false;
  undo_item_ = menu_item(more_menu_, _("Undo"), &Workspace::undo);
  redo_item_ = menu_item(more_menu_, _("Redo"), &Workspace::redo);
  problems_ = menu_item(more_menu_, _("Problems"), &Workspace::show_problem);
  proposals_action_ =
      menu_item(more_menu_, _("Proposals"), &Workspace::show_proposals);
  const auto view = std::string_view(_("View"));
  view_item_ = plainroot_ui_menu_item_create_v1(
      context_, view.data(), length(view), 0, nullptr, nullptr);
  auto *view_menu = plainroot_ui_menu_create_v1(context_, nullptr, 0);
  if (!view_menu || !add(more_menu_, view_item_) ||
      plainroot_ui_menu_item_set_submenu_v1(view_item_, view_menu) !=
          PLAINROOT_UI_RESULT_OK)
    return false;
  reset_panes_action_ =
      menu_item(view_menu, _("Reset pane sizes"), &Workspace::reset_panes);
  return undo_item_ && redo_item_ && problems_ && proposals_action_ &&
         reset_panes_action_ &&
         menu_item(add_menu_, _("Person"), &Workspace::add_person) &&
         menu_item(add_menu_, _("Software system"), &Workspace::add_system) &&
         menu_item(add_menu_, _("Container"), &Workspace::add_container) &&
         menu_item(add_menu_, _("Relationship"), &Workspace::add_relationship) &&
         menu_item(add_menu_, _("Context view"), &Workspace::add_context_view) &&
         menu_item(add_menu_, _("Container view"), &Workspace::add_container_view) &&
         menu_item(flowchart_add_menu_, _("Start"), &Workspace::add_start) &&
         menu_item(flowchart_add_menu_, _("Process step"), &Workspace::add_process) &&
         menu_item(flowchart_add_menu_, _("Decision"), &Workspace::add_decision) &&
         menu_item(flowchart_add_menu_, _("End"), &Workspace::add_end) &&
         menu_item(flowchart_add_menu_, _("Transition"), &Workspace::add_relationship) &&
         menu_item(flowchart_add_menu_, view_name(ViewKind::flowchart),
                   &Workspace::add_standalone_view) &&
         menu_item(erd_add_menu_, kind_name(ElementKind::entity), &Workspace::add_entity) &&
         menu_item(erd_add_menu_, _("Relationship"), &Workspace::add_relationship) &&
         menu_item(erd_add_menu_, view_name(ViewKind::erd), &Workspace::add_standalone_view) &&
         menu_item(uml_add_menu_, kind_name(ElementKind::uml_class), &Workspace::add_class) &&
         menu_item(uml_add_menu_, _("Association"), &Workspace::add_association) &&
         menu_item(uml_add_menu_, _("Generalization"), &Workspace::add_generalization) &&
         menu_item(uml_add_menu_, view_name(ViewKind::uml_class),
                   &Workspace::add_standalone_view) &&
         menu_item(bpmn_add_menu_, kind_name(ElementKind::start_event), &Workspace::add_start_event) &&
         menu_item(bpmn_add_menu_, kind_name(ElementKind::task), &Workspace::add_task) &&
         menu_item(bpmn_add_menu_, kind_name(ElementKind::exclusive_gateway),
                   &Workspace::add_exclusive_gateway) &&
         menu_item(bpmn_add_menu_, kind_name(ElementKind::end_event), &Workspace::add_end_event) &&
         menu_item(bpmn_add_menu_, connection_kind(Profile::bpmn), &Workspace::add_relationship) &&
         menu_item(bpmn_add_menu_, view_name(ViewKind::bpmn), &Workspace::add_standalone_view) &&
         menu_item(sysml_add_menu_, kind_name(ElementKind::part), &Workspace::add_part) &&
         menu_item(sysml_add_menu_, kind_name(ElementKind::requirement), &Workspace::add_requirement) &&
         menu_item(sysml_add_menu_, connection_kind(Profile::sysml), &Workspace::add_relationship) &&
         menu_item(sysml_add_menu_, view_name(ViewKind::sysml), &Workspace::add_standalone_view);
}

void Workspace::update_toolbar(bool compact) {
  const bool move_focus = compact && (focused_within(undo_) || focused_within(redo_));
  plainroot_ui_menu_set_open_v1(more_menu_, 0);
  plainroot_ui_widget_set_visible_v1(undo_, !compact);
  plainroot_ui_widget_set_visible_v1(redo_, !compact);
  plainroot_ui_widget_set_visible_v1(undo_item_, compact);
  plainroot_ui_widget_set_visible_v1(redo_item_, compact);
  if (move_focus)
    plainroot_ui_widget_accessibility_perform_action_v1(
        more_action_, PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS);
}

bool Workspace::build_inspector(plainroot_ui_widget *body) {
  inspector_ = plainroot_ui_padding_create_v1(context_, 12, 8, 12, 8, 0);
  auto *scroll =
      plainroot_ui_vertical_scroll_area_create_v1(context_, 235, 0, 1);
  auto *panel = box(PLAINROOT_UI_AXIS_VERTICAL, 6, 0);
  if (!inspector_ || !scroll || !panel || !add(body, inspector_) ||
      !add(inspector_, scroll) || !add(scroll, panel))
    return false;
  plainroot_ui_widget_set_minimum_size_v1(inspector_, inspector_minimum, 0);
  plainroot_ui_widget_set_surface_color_role_v1(
      inspector_, PLAINROOT_UI_COLOR_SURFACE_CONTAINER_LOW_V3);
  label(panel, _("Model properties"), PLAINROOT_UI_LABEL_TITLE_MEDIUM);
  selection_ = label(panel, "", PLAINROOT_UI_LABEL_BODY_MEDIUM);
  kind_ = label(panel, "", PLAINROOT_UI_LABEL_BODY_SMALL);
  endpoints_ = plainroot_ui_rich_text_create_v1(context_, 235, 0);
  if (!add(panel, endpoints_))
    return false;
  edit_ = button(panel, _("Edit properties"), &Workspace::edit_selection);
  delete_ = button(panel, _("Delete from model"), &Workspace::delete_selection);
  label(panel, _("This view"), PLAINROOT_UI_LABEL_TITLE_MEDIUM);
  view_state_ = label(panel, "", PLAINROOT_UI_LABEL_BODY_MEDIUM);
  place_ = button(panel, _("Show in view"), &Workspace::place_selection);
  reveal_ = button(panel, _("Reveal on canvas"), &Workspace::reveal_selection);
  find_in_views_ = button(panel, _("Find item in views"),
                          &Workspace::find_selection_in_views);
  move_ = button(panel, _("Set position"), &Workspace::move_selection);
  move_click_ = button(panel, _("Move here"), &Workspace::move_by_click);
  route_ = button(panel, _("Edit route"), &Workspace::edit_route);
  remove_ = button(panel, _("Remove from view"), &Workspace::remove_selection);
  return selection_ && kind_ && edit_ && delete_ && view_state_ && place_ &&
         move_ && move_click_ && route_ && remove_ && reveal_ && find_in_views_;
}

void Workspace::update_inspector() {
  const auto &model = document_.model();
  const auto element = model.elements.find(selected_);
  const auto relationship = model.relationships.find(selected_);
  const auto view = model.views.find(view_);
  const bool is_element = element != model.elements.end();
  const bool is_relationship = relationship != model.relationships.end();
  bool shown = false;
  bool can_place = false;
  text(selection_, _("Select a model item"));
  text(kind_, "");
  plainroot_ui_widget_set_visible_v1(endpoints_, is_relationship);
  if (is_element) {
    text(selection_, element->second.name);
    text(kind_, kind_name(element->second.kind));
    if (view != model.views.end()) {
      shown = view->second.placements.contains(selected_);
      can_place = in_scope(view->second, selected_, element->second);
    }
  }
  if (is_relationship) {
    text(selection_, connection_name(model, relationship->second));
    text(kind_, connection_kind(model.profile, relationship->second.kind));
    const auto endpoints = relationship_endpoints(model, relationship->second);
    plainroot_ui_rich_text_clear_v1(endpoints_);
    plainroot_ui_rich_text_append_v1(
        endpoints_, endpoints.data(), length(endpoints),
        PLAINROOT_UI_COLOR_TEXT_PRIMARY, 0, nullptr, 0, nullptr, nullptr);
    if (view != model.views.end()) {
      shown = view->second.routes.contains(selected_);
      can_place =
          view->second.placements.contains(relationship->second.source) &&
          view->second.placements.contains(relationship->second.target);
    }
  }
  text(view_state_, shown                           ? _("Visible in this view")
                    : can_place                     ? _("Hidden in this view")
                    : is_element || is_relationship ? _("Outside this view")
                                                    : "");
  enabled(edit_, is_element || is_relationship);
  enabled(delete_, is_element || is_relationship);
  enabled(place_, !shown && can_place);
  enabled(reveal_, shown);
  plainroot_ui_widget_set_visible_v1(
      find_in_views_,
      !shown && (is_element || is_relationship) &&
          std::ranges::any_of(model.views, [this](const auto &entry) {
            return shows_item(entry.second, selected_);
          }));
  for (auto *action : {move_, move_click_}) {
    plainroot_ui_widget_set_visible_v1(action, !is_relationship);
    enabled(action, shown && is_element);
  }
  plainroot_ui_widget_set_visible_v1(route_, shown && is_relationship);
  enabled(remove_, shown);
  enabled(undo_, document_.can_undo());
  enabled(redo_, document_.can_redo());
  enabled(undo_item_, document_.can_undo());
  enabled(redo_item_, document_.can_redo());
  enabled(problems_, issue_.has_value() || !warnings_.empty());
}

void Workspace::refresh(bool refit) {
  clear_move_preview();
  update_document_bar();
  const auto &model = document_.model();
  warnings_ = completeness_warnings(model);
  if (!model.views.contains(view_))
    view_ = model.views.empty() ? 0 : model.views.begin()->first;
  if (!model.elements.contains(selected_) &&
      !model.relationships.contains(selected_))
    selected_ = 0;
  sync_navigator();
  canvas_.select(selected_);
  canvas_.show(document_.snapshot(), view_, refit);
  update_view_labels();
  update_inspector();
  redraw();
}

void Workspace::status(const char *message) {
  text(status_, message);
  if (*message)
    plainroot_ui_context_announce_accessibility_v1(
        context_, status_, message, length(message),
        PLAINROOT_UI_ACCESSIBILITY_ANNOUNCEMENT_POLITE);
  redraw();
}

bool Workspace::apply(std::span<const Command> commands) {
  issue_ = document_.apply(commands);
  if (issue_) {
    const auto *message = problem_message(issue_->problem);
    if (form_) {
      // The submitting form announces this validation error assertively.
      text(status_, message);
      redraw();
    } else {
      status(message);
    }
    enabled(problems_, true);
    return false;
  }
  status("");
  refresh();
  return true;
}

plainroot_ui_widget *Workspace::profile_add_menu() const {
  switch (document_.model().profile) {
  case Profile::c4: return add_menu_;
  case Profile::flowchart: return flowchart_add_menu_;
  case Profile::erd: return erd_add_menu_;
  case Profile::uml_class: return uml_add_menu_;
  case Profile::bpmn: return bpmn_add_menu_;
  case Profile::sysml: return sysml_add_menu_;
  }
  return nullptr;
}

void Workspace::show_add_menu() {
  plainroot_ui_menu_set_open_v1(profile_add_menu(), 1);
  redraw();
}

void Workspace::show_more_menu() {
  plainroot_ui_menu_set_open_v1(more_menu_, 1);
  redraw();
}

void Workspace::show_problem() {
  if (!issue_) {
    show_warnings();
    return;
  }
  const auto item = *issue_;
  std::vector<AlternateAction> actions;
  if (!warnings_.empty())
    actions.push_back({_("Authoring warnings"), [this](Form &input) {
                         input.after = [this] { show_warnings(); };
                         return true;
                       }});
  form(_("Edit rejected"), problem_message(item.problem), _("Reveal item"),
       {}, [this, item](Form &) {
         if (item.view)
           set_view(item.view);
         select(item.item, false);
         canvas_.reveal(item.item);
         return true;
       },
       std::move(actions));
}

void Workspace::show_warnings(std::size_t page) {
  constexpr std::size_t warnings_per_page = 12;
  const auto start = page * warnings_per_page;
  if (start >= warnings_.size())
    return;
  const auto end = std::min(start + warnings_per_page, warnings_.size());
  const auto &model = document_.model();
  std::vector<Choice> choices;
  for (auto index = start; index < end; ++index) {
    const auto warning = warnings_[index];
    const auto element = model.elements.find(warning.item);
    const auto name = element != model.elements.end()
                          ? element_reference(warning.item, element->second)
                          : connection_name(model, model.relationships.at(warning.item)) + " #" +
                                std::to_string(warning.item);
    choices.push_back({static_cast<Id>(index + 1),
                       std::string(warning_message(warning.field)) + " · " + name});
  }
  std::array<char, 160> heading{};
  std::snprintf(heading.data(), heading.size(), _("Warnings %zu–%zu of %zu"),
                start + 1, end, warnings_.size());
  const auto page_action = [this](const char *label, std::size_t target) {
    return AlternateAction{label, [this, target](Form &input) {
                             input.after = [this, target] {
                               show_warnings(target);
                             };
                             return true;
                           }};
  };
  std::vector<AlternateAction> actions;
  if (page > 0)
    actions.push_back(page_action(_("Previous"), page - 1));
  if (end < warnings_.size())
    actions.push_back(page_action(_("Next"), page + 1));
  const bool flowchart = model.profile == Profile::flowchart;
  form(_("Authoring warnings"), "", flowchart ? _("Add transition") : _("Edit field"),
       {{.caption = heading.data(),
         .initial = "",
         .maximum = 0,
         .choices = std::move(choices),
         .chosen = static_cast<Id>(start + 1),
         .list = true,
         .initial_focus = true}},
       [this, revision = document_.revision()](Form &input) {
         const auto choice = input.choice(0);
         if (revision != document_.revision() || !choice ||
             choice > warnings_.size())
           return input.fail(problem_message(Problem::stale_revision));
         const auto warning = warnings_[choice - 1];
         input.after = [this, warning] {
           select(warning.item, false);
           if (warning.field == AuthoringField::decision_branches)
             add_relationship();
           else
             edit_properties(warning.field);
         };
         return true;
       },
       std::move(actions), true);
}

std::vector<Workspace::Choice>
Workspace::element_choices(std::optional<ElementKind> kind) const {
  std::vector<Choice> result;
  for (const auto &[id, element] : document_.model().elements)
    if (!kind || *kind == element.kind)
      result.push_back({id, element_reference(id, element)});
  return result;
}

void Workspace::add_person() { add_element(ElementKind::person); }
void Workspace::add_system() { add_element(ElementKind::system); }
void Workspace::add_container() { add_element(ElementKind::container); }
void Workspace::add_start() { add_element(ElementKind::start); }
void Workspace::add_process() { add_element(ElementKind::process); }
void Workspace::add_decision() { add_element(ElementKind::decision); }
void Workspace::add_end() { add_element(ElementKind::end); }
void Workspace::add_entity() { add_element(ElementKind::entity); }
void Workspace::add_class() { add_element(ElementKind::uml_class); }
void Workspace::add_start_event() { add_element(ElementKind::start_event); }
void Workspace::add_task() { add_element(ElementKind::task); }
void Workspace::add_exclusive_gateway() { add_element(ElementKind::exclusive_gateway); }
void Workspace::add_end_event() { add_element(ElementKind::end_event); }
void Workspace::add_part() { add_element(ElementKind::part); }
void Workspace::add_requirement() { add_element(ElementKind::requirement); }

void Workspace::add_element(ElementKind kind) {
  const auto create = [this, kind](Form &input) {
    const auto parent = kind == ElementKind::container ? input.choice(2) : 0;
    const auto id = document_.next_id();
    Element item{kind, parent, input.get(0), input.get(1), {}};
    std::vector<Command> commands{PutElement{id, item}};
    const auto view = document_.model().views.find(view_);
    if (view != document_.model().views.end() &&
        in_scope(view->second, id, item))
      commands.emplace_back(PlaceElement{view_, id, introduction_point()});
    if (!apply(commands))
      return input.fail(problem_message(issue_->problem));
    select(id, false);
    return true;
  };
  const FormField name{_("Name"), "", 512};
  const FormField description{
      kind == ElementKind::requirement ? _("Requirement text") : _("Description"), "", 4096};
  if (kind == ElementKind::container)
    form(kind_name(kind), {}, _("Create"),
         {name,
          description,
          {_("Parent system"), "", 0, element_choices(ElementKind::system),
           selected_}},
         create);
  else
    form(kind_name(kind), {}, _("Create"), {name, description}, create);
}

void Workspace::add_context_view() { add_view(ViewKind::context); }
void Workspace::add_container_view() { add_view(ViewKind::container); }

void Workspace::add_standalone_view() {
  const auto kind = standalone_view_kind(document_.model().profile);
  if (!kind)
    return;
  form(view_name(*kind), {}, _("Create"), {{_("Title"), "", 512}},
       [this, kind = *kind](Form &input) {
         const auto id = document_.next_id();
         if (!apply(PutView{id, {kind, 0, input.get(0), {}, {}}}))
           return input.fail(problem_message(issue_->problem));
         set_view(id);
         plainroot_ui_tree_set_selected_v1(tree_, id);
         return true;
       });
}

void Workspace::add_view(ViewKind kind) {
  form(kind == ViewKind::context ? _("Context view") : _("Container view"), {},
       _("Create"),
       {{_("Title"), "", 512},
        {_("Software system"), "", 0, element_choices(ElementKind::system),
         selected_}},
       [this, kind](Form &input) {
         const auto id = document_.next_id();
         const auto system = input.choice(1);
         View view{kind, system, input.get(0), {}, {}};
         if (kind == ViewKind::context)
           view.placements.emplace(system, Point{0, 0});
         if (!apply(PutView{id, std::move(view)}))
           return input.fail(problem_message(issue_->problem));
         set_view(id);
         plainroot_ui_tree_set_selected_v1(tree_, id);
         return true;
       });
}

void Workspace::add_relationship() {
  const auto profile = document_.model().profile;
  if (profile == Profile::erd) {
    edit_structural_relationship(std::nullopt, RelationshipKind::link);
    return;
  }
  if (profile == Profile::bpmn || profile == Profile::sysml) {
    edit_process_relationship(std::nullopt);
    return;
  }
  const auto choices = element_choices();
  const auto create = [this, profile](Form &input) {
    return save_relationship(input, std::nullopt,
        {input.choice(0), input.choice(1), input.get(2),
         profile == Profile::c4 ? input.get(3) : ""});
  };
  const FormField source{_("Source"), "", 0, choices, selected_};
  const FormField target{_("Target"), "", 0, choices};
  const FormField label{connection_label(profile), "", 512};
  if (profile == Profile::flowchart)
    form(connection_kind(profile), _("Give each branch from a decision a different label."),
         _("Create"), {source, target, label}, create);
  else
    form(connection_kind(profile), {}, _("Create"),
         {source, target, label, {_("Technology"), "", 512}}, create);
}

bool Workspace::save_relationship(Form &input, std::optional<Id> id,
                                  Relationship relationship) {
  const auto item = id.value_or(document_.next_id());
  std::vector<Command> commands{PutRelationship{item, relationship}};
  const auto view = document_.model().views.find(view_);
  if (!id && view != document_.model().views.end() &&
      view->second.placements.contains(relationship.source) &&
      view->second.placements.contains(relationship.target))
    commands.emplace_back(ShowRelationship{view_, item, {}});
  if (!apply(commands))
    return input.fail(problem_message(issue_->problem));
  select(item, false);
  return true;
}

void Workspace::edit_process_relationship(std::optional<Id> id,
                                          std::optional<AuthoringField> focus) {
  const auto &model = document_.model();
  const auto profile = model.profile;
  const bool bpmn = profile == Profile::bpmn;
  Relationship relationship{selected_, 0, {}, {},
      bpmn ? RelationshipKind::sequence_flow : RelationshipKind::satisfy};
  if (id)
    relationship = model.relationships.at(*id);
  const auto endpoint_choices = [&](bool source) {
    if (!bpmn)
      return element_choices(source ? ElementKind::part : ElementKind::requirement);
    auto choices = element_choices();
    const auto invalid_kind = source ? ElementKind::end_event : ElementKind::start_event;
    std::erase_if(choices, [&](const Choice &choice) {
      return model.elements.at(choice.id).kind == invalid_kind;
    });
    return choices;
  };
  const FormField source{bpmn ? _("Source") : _("Part"), "", 0,
                         id ? std::vector<Choice>{} : endpoint_choices(true), relationship.source};
  const FormField target{bpmn ? _("Target") : _("Requirement"), "", 0,
                         id ? std::vector<Choice>{} : endpoint_choices(false), relationship.target};
  const FormField label{.caption = connection_label(profile), .initial = relationship.label,
                        .maximum = 512, .initial_focus = focus == AuthoringField::gateway_condition};
  const FormField type{_("Flow type"), "", 0,
      {{static_cast<Id>(RelationshipKind::sequence_flow), _("Sequence flow")},
       {static_cast<Id>(RelationshipKind::default_sequence_flow), _("Default sequence flow")}},
      static_cast<Id>(relationship.kind)};
  const auto save = [this, id, relationship, bpmn, revision = document_.revision()](Form &input) {
    if (document_.revision() != revision)
      return input.fail(problem_message(Problem::stale_revision));
    auto updated = relationship;
    if (!id) {
      updated.source = input.choice(0);
      updated.target = input.choice(1);
    }
    const std::size_t label_index = id ? 0 : 2;
    updated.label = input.get(label_index);
    if (bpmn)
      updated.kind = static_cast<RelationshipKind>(input.choice(label_index + 1));
    return save_relationship(input, id, std::move(updated));
  };
  const auto *title = connection_kind(profile);
  const auto *action = id ? _("Apply") : _("Create");
  if (id && bpmn)
    form(title, describe_shared_edit(model, *id), action, {label, type}, save, {}, true);
  else if (id)
    form(title, describe_shared_edit(model, *id), action, {label}, save, {}, true);
  else if (bpmn)
    form(title, _("An exclusive gateway can have one default flow."), action,
         {source, target, label, type}, save, {}, true);
  else
    form(title, {}, action, {source, target, label}, save);
}

void Workspace::add_association() {
  edit_structural_relationship(std::nullopt, RelationshipKind::association);
}

void Workspace::add_generalization() {
  edit_structural_relationship(std::nullopt, RelationshipKind::generalization);
}

void Workspace::edit_structural_relationship(std::optional<Id> id,
                                              RelationshipKind kind) {
  const auto profile = document_.model().profile;
  const bool erd = profile == Profile::erd;
  const bool inheritance = kind == RelationshipKind::generalization;
  Relationship current{selected_, 0, {}, {}, kind};
  if (id)
    current = document_.model().relationships.at(*id);
  else if (erd) {
    current.source_multiplicity = Multiplicity::one;
    current.target_multiplicity = Multiplicity::zero_or_many;
  }

  const auto multiplicities = [&] {
    std::vector<Choice> result;
    if (!erd)
      result.push_back({1, _("Unspecified")});
    for (auto value : {Multiplicity::zero_or_one, Multiplicity::one,
                       Multiplicity::zero_or_many, Multiplicity::one_or_many})
      result.push_back({static_cast<Id>(value) + 1, multiplicity_key(value)});
    return result;
  }();
  const auto nodes = element_choices();
  const FormField source{inheritance ? _("Subclass") : _("Source"), "", 0,
                         nodes, current.source};
  const FormField target{inheritance ? _("Superclass") : _("Target"), "", 0,
                         nodes, current.target};
  const FormField label{_("Relationship label"), current.label, 512};
  const FormField source_end{erd ? _("Source cardinality") : _("Source multiplicity"),
                             "", 0, multiplicities,
                             static_cast<Id>(current.source_multiplicity) + 1};
  const FormField target_end{erd ? _("Target cardinality") : _("Target multiplicity"),
                             "", 0, multiplicities,
                             static_cast<Id>(current.target_multiplicity) + 1};
  const FormField relation_type{_("Relationship type"), "", 0,
      {{static_cast<Id>(RelationshipKind::association), _("Association")},
       {static_cast<Id>(RelationshipKind::aggregation), _("Aggregation")},
       {static_cast<Id>(RelationshipKind::composition), _("Composition")}},
      static_cast<Id>(kind)};
  const auto submit = [this, id, current, inheritance, erd,
                       revision = document_.revision()](Form &input) {
    if (document_.revision() != revision)
      return input.fail(problem_message(Problem::stale_revision));
    auto relationship = current;
    if (!id) {
      relationship.source = input.choice(0);
      relationship.target = input.choice(1);
    }
    std::size_t field = id ? 0 : 2;
    relationship.label = input.get(field++);
    if (!inheritance) {
      relationship.source_multiplicity = static_cast<Multiplicity>(input.choice(field++) - 1);
      relationship.target_multiplicity = static_cast<Multiplicity>(input.choice(field++) - 1);
      if (!erd && input.choice(field))
        relationship.kind = static_cast<RelationshipKind>(input.choice(field));
    }
    return save_relationship(input, id, std::move(relationship));
  };
  const auto *title = connection_kind(profile, kind);
  const auto *action = id ? _("Apply") : _("Create");
  const std::string explanation = id ? describe_shared_edit(document_.model(), *id)
      : erd || inheritance ? "" : _("For aggregation or composition, choose the whole as the source.");
  if (id && inheritance)
    form(title, explanation, action, {label}, submit, {}, true);
  else if (inheritance)
    form(title, explanation, action, {source, target, label}, submit);
  else if (id && erd)
    form(title, explanation, action, {label, source_end, target_end}, submit, {}, true);
  else if (erd)
    form(title, explanation, action, {source, target, label, source_end, target_end}, submit);
  else if (id)
    form(title, explanation, action, {label, source_end, target_end, relation_type}, submit,
         {}, true);
  else
    form(title, explanation, action, {source, target, label, source_end, target_end, relation_type},
         submit, {}, true);
}

void Workspace::show_members(Id id) {
  const auto &model = document_.model();
  const auto element = model.elements.find(id);
  if (element == model.elements.end() || !has_members(model.profile))
    return;
  const bool erd = model.profile == Profile::erd;
  const auto *title = erd ? _("Columns") : _("Class members");
  constexpr Id first_member = 3;
  std::vector<Choice> choices{{1, erd ? _("Add column") : _("Add attribute")}};
  if (!erd)
    choices.push_back({2, _("Add operation")});
  const auto &members = element->second.members;
  for (std::size_t index = 0; index < members.size(); ++index)
    choices.push_back({static_cast<Id>(index) + first_member, member_signature(members[index])});
  form(title, element->second.name, _("Continue"),
       {{.caption = title, .initial = "", .maximum = 0, .choices = std::move(choices),
         .chosen = 1, .list = true, .initial_focus = true}},
       [this, id, erd, revision = document_.revision()](Form &input) {
         if (document_.revision() != revision)
           return input.fail(problem_message(Problem::stale_revision));
         const auto choice = input.choice(0);
         if (!choice)
           return input.fail(_("Choose a member or an add action."));
         input.after = [this, id, erd, choice] {
           if (choice < first_member)
             edit_member(id, std::nullopt, choice == 2 ? MemberKind::operation
                                           : erd ? MemberKind::column : MemberKind::attribute);
           else {
             const auto index = choice - first_member;
             edit_member(id, index, document_.model().elements.at(id).members.at(index).kind);
           }
         };
         return true;
       }, {}, true);
}

void Workspace::edit_member(Id id, std::optional<std::size_t> index, MemberKind kind) {
  const auto &model = document_.model();
  const bool erd = model.profile == Profile::erd;
  const bool operation = kind == MemberKind::operation;
  const auto &element = model.elements.at(id);
  const Member member = index ? element.members.at(*index) : Member{kind, {}, {}, {}, {}};
  const auto *title = erd ? _("Column") : operation ? _("Operation") : _("Attribute");
  const auto revision = document_.revision();
  const auto update = [this, id, index, revision](Form &input, std::optional<Member> value) {
    if (document_.revision() != revision)
      return input.fail(problem_message(Problem::stale_revision));
    auto changed = document_.model().elements.at(id);
    if (index && value)
      changed.members.at(*index) = std::move(*value);
    else if (index)
      changed.members.erase(changed.members.begin() + *index);
    else
      changed.members.push_back(std::move(*value));
    if (!apply(PutElement{id, std::move(changed)}))
      return input.fail(problem_message(issue_->problem));
    input.after = [this, id] { show_members(id); };
    return true;
  };
  const auto save = [update, erd, operation, kind](Form &input) {
    Member value{kind, input.get(0), input.get(1), Visibility::unspecified, {}};
    if (erd) {
      value.kind = static_cast<MemberKind>(input.choice(2) - 1);
      const auto target = input.choice(3);
      auto column = input.get(4);
      if (target || !column.empty())
        value.reference = ColumnReference{target, std::move(column)};
    } else {
      value.visibility = static_cast<Visibility>(input.choice(2) - 1);
      if (operation)
        value.parameters = input.get(3);
    }
    return update(input, std::move(value));
  };
  std::vector<AlternateAction> actions;
  if (index)
    actions.push_back({_("Remove"), [update](Form &input) {
      return update(input, std::nullopt);
    }});
  const FormField name{_("Name"), member.name, 512};
  const FormField type{operation ? _("Return type") : _("Data type"), member.type, 512};
  if (erd) {
    auto entities = element_choices(ElementKind::entity);
    entities.insert(entities.begin(), {0, _("None")});
    const auto target = member.reference ? member.reference->entity : 0;
    const auto column = member.reference ? member.reference->column : std::string{};
    form(title, {}, _("Apply"),
         {name, type, {_("Key"), "", 0,
          {{1, _("None")}, {2, _("Primary key")}, {3, _("Foreign key")},
           {4, _("Primary and foreign key")}}, static_cast<Id>(member.kind) + 1},
          {_("Referenced entity"), "", 0, std::move(entities), target},
          {_("Referenced column"), column, 512}},
         save, std::move(actions));
  } else {
    const FormField visibility{_("Visibility"), "", 0,
        {{1, _("Unspecified")}, {2, _("Public")}, {3, _("Protected")},
         {4, _("Private")}, {5, _("Package")}}, static_cast<Id>(member.visibility) + 1};
    if (operation)
      form(title, {}, _("Apply"), {name, type, visibility, {_("Parameters"), member.parameters, 512}},
           save, std::move(actions));
    else
      form(title, {}, _("Apply"), {name, type, visibility}, save, std::move(actions));
  }
}

void Workspace::edit_selection() { edit_properties(std::nullopt); }

void Workspace::edit_properties(std::optional<AuthoringField> focus) {
  const auto &model = document_.model();
  const bool flowchart = model.profile == Profile::flowchart;
  const bool structural = has_members(model.profile);
  const auto id = selected_;
  const auto revision = document_.revision();
  if (const auto item = model.elements.find(id); item != model.elements.end()) {
    const auto &element = item->second;
    const FormField name{_("Name"), element.name, 512};
    const FormField description{.caption = element.kind == ElementKind::requirement
                                              ? _("Requirement text") : _("Description"),
                                .initial = element.description,
                                .maximum = 4096,
                                .initial_focus = focus == AuthoringField::description ||
                                                 focus == AuthoringField::requirement_text};
    const auto save = [this, id, element, revision, c4 = model.profile == Profile::c4](Form &input) {
      if (document_.revision() != revision)
        return input.fail(problem_message(Problem::stale_revision));
      auto updated = element;
      updated.name = input.get(0);
      updated.description = input.get(1);
      if (c4)
        updated.technology = input.get(2);
      return apply(PutElement{id, std::move(updated)}) ||
             input.fail(problem_message(issue_->problem));
    };
    const auto explanation = describe_shared_edit(model, id);
    if (structural) {
      const auto label = model.profile == Profile::erd ? _("Edit columns") : _("Edit members");
      form(_("Model properties"), explanation, _("Apply"),
           {name, description}, save, {}, true, AlternateAction{label, [this, id, revision](Form &input) {
             if (document_.revision() != revision)
               return input.fail(problem_message(Problem::stale_revision));
             input.after = [this, id] { show_members(id); };
             return true;
           }});
    } else if (model.profile != Profile::c4)
      form(_("Model properties"), explanation, _("Apply"), {name, description}, save, {}, true);
    else
      form(_("Model properties"), explanation, _("Apply"),
           {name, description, {.caption = _("Technology"),
                                .initial = element.technology,
                                .maximum = 512,
                                .initial_focus = focus == AuthoringField::technology}},
           save, {}, true);
  } else if (const auto relation = model.relationships.find(id);
             relation != model.relationships.end()) {
    auto relationship = relation->second;
    if (model.profile == Profile::bpmn || model.profile == Profile::sysml) {
      edit_process_relationship(id, focus);
      return;
    }
    if (structural) {
      edit_structural_relationship(id, relationship.kind);
      return;
    }
    if (flowchart) {
      rename_item(id);
      return;
    }
    form(_("Model properties"), describe_shared_edit(model, id), _("Apply"),
         {{_("Relationship label"), relationship.label, 512},
          {.caption = _("Technology"),
           .initial = relationship.technology,
           .maximum = 512,
           .initial_focus = focus == AuthoringField::technology}},
         [this, id, relationship, revision](Form &input) mutable {
           if (document_.revision() != revision)
             return input.fail(problem_message(Problem::stale_revision));
           relationship.label = input.get(0);
           relationship.technology = input.get(1);
           return apply(PutRelationship{id, relationship}) ||
                  input.fail(problem_message(issue_->problem));
         },
         {}, true);
  }
}

void Workspace::rename_item(Id id) {
  const auto &model = document_.model();
  const char *caption = _("Name");
  std::string name;
  bool shared = true;
  if (const auto element = model.elements.find(id);
      element != model.elements.end()) {
    name = element->second.name;
  } else if (const auto relation = model.relationships.find(id);
             relation != model.relationships.end()) {
    caption = connection_label(model.profile);
    name = relation->second.label;
  } else if (const auto view = model.views.find(id);
             view != model.views.end()) {
    caption = _("Title");
    name = view->second.title;
    shared = false;
  } else {
    return;
  }

  form(_("Rename"), shared ? describe_shared_edit(model, id) : "", _("Apply"),
       {{caption, std::move(name), 512}},
       [this, id, revision = document_.revision()](Form &input) {
         if (document_.revision() != revision)
           return input.fail(problem_message(Problem::stale_revision));
         const auto &current = document_.model();
         const auto name = input.get(0);
         Command command = RenameElement{id, name};
         if (const auto relation = current.relationships.find(id);
             relation != current.relationships.end()) {
           auto updated = relation->second;
           updated.label = name;
           command = PutRelationship{id, std::move(updated)};
         } else if (const auto view = current.views.find(id);
                    view != current.views.end()) {
           auto updated = view->second;
           updated.title = name;
           command = PutView{id, std::move(updated)};
         }
         if (!apply(command))
           return input.fail(problem_message(issue_->problem));
         input.after = [this, id] {
           plainroot_ui_tree_focus_node_v1(tree_,
                                           tree_nodes_.contains(id) ? id : 0);
         };
         return true;
       },
       {}, shared);
}

void Workspace::edit_route() {
  const auto *route = find_route(document_.model(), view_, selected_);
  if (!route)
    return;
  std::vector<Choice> parts;
  for (Id index = 1; index <= route->bends.size(); ++index) {
    std::array<char, 96> name{};
    std::snprintf(name.data(), name.size(), _("Bend %u"),
                  static_cast<unsigned>(index));
    parts.push_back({index, name.data()});
  }
  if (route->bends.size() < maximum_bends)
    parts.push_back({add_bend, _("Add bend")});
  parts.push_back({label_offset, _("Label offset")});
  const auto first = parts.front().id;
  form(_("Edit route"), _("Only this view changes."), _("Continue"),
       {{_("Route position"), "", 0, std::move(parts), first}},
       [this, view = view_, relationship = selected_](Form &input) {
         const auto part = input.choice(0);
         if (!part)
           return input.fail(_("Choose a route position."));
         input.after = [this, view, relationship, part] {
           edit_route_position(view, relationship, part);
         };
         return true;
       });
}

void Workspace::edit_route_position(Id view, Id relationship, Id part) {
  const auto &model = document_.model();
  const auto *route = find_route(model, view, relationship);
  if (!route)
    return;
  const bool adding = part == add_bend;
  const bool offset = part == label_offset;
  const auto index = static_cast<std::ptrdiff_t>(part) - 1;
  const auto count = std::ssize(route->bends);
  if ((adding && route->bends.size() >= maximum_bends) ||
      (!adding && !offset && (index < 0 || index >= count)))
    return;
  Point initial;
  if (offset) {
    initial = route->label_offset;
  } else if (adding) {
    const auto point = canvas_.bend_insertion_point(relationship);
    if (!point)
      return;
    initial = *point;
  } else {
    initial = route->bends.at(index);
  }
  const auto save = [this, view, relationship, before = *route](Form &input,
                                                                Route updated) {
    const auto *current = find_route(document_.model(), view, relationship);
    if (!current)
      return input.fail(problem_message(Problem::missing_item));
    if (*current != before)
      return input.fail(problem_message(Problem::stale_revision));
    if (!apply(ShowRelationship{view, relationship, std::move(updated)}))
      return input.fail(problem_message(issue_->problem));
    return true;
  };
  std::vector<AlternateAction> remove;
  if (!adding && !offset) {
    remove.push_back(AlternateAction{
        _("Remove bend"), [save, route = *route, index](Form &input) {
          auto updated = route;
          updated.bends.erase(updated.bends.begin() + index);
          return save(input, std::move(updated));
        }});
  }
  form(
      offset   ? _("Label offset")
      : adding ? _("Add bend")
               : _("Move bend"),
      offset ? _("Offset from the default label position in this view.")
             : _("Only this view changes."),
      _("Apply"),
      {{.caption = offset ? _("Horizontal offset") : _("X coordinate"),
        .initial = position_string(initial.x),
        .maximum = 32,
        .coordinate = true},
       {.caption = offset ? _("Vertical offset") : _("Y coordinate"),
        .initial = position_string(initial.y),
        .maximum = 32,
        .coordinate = true}},
      [save, route = *route, adding, offset, index](Form &input) {
        const auto x = coordinate(input.get(0));
        const auto y = coordinate(input.get(1));
        if (!x || !y)
          return input.fail(problem_message(Problem::invalid_position));
        auto updated = route;
        const Point position{*x, *y};
        if (offset)
          updated.label_offset = position;
        else if (adding)
          updated.bends.push_back(position);
        else
          updated.bends.at(index) = position;
        return save(input, std::move(updated));
      },
      std::move(remove));
}

void Workspace::move_selection() {
  const auto view = document_.model().views.find(view_);
  if (view == document_.model().views.end() ||
      !view->second.placements.contains(selected_))
    return;
  const auto position = view->second.placements.at(selected_);
  form(_("Set position"), _("Only this view changes."), _("Apply"),
       {{.caption = _("X coordinate"),
         .initial = position_string(position.x),
         .maximum = 32,
         .coordinate = true},
        {.caption = _("Y coordinate"),
         .initial = position_string(position.y),
         .maximum = 32,
         .coordinate = true}},
       [this, view_id = view_, item = selected_](Form &input) {
         const auto x = coordinate(input.get(0));
         const auto y = coordinate(input.get(1));
         if (!x || !y)
           return input.fail(problem_message(Problem::invalid_position));
         if (!apply(MovePlacement{view_id, item, {*x, *y}}))
           return input.fail(problem_message(issue_->problem));
         canvas_.reveal(item);
         return true;
       });
}

void Workspace::move_by_click() {
  if (!compact_ && !wide_ && model_visible_)
    set_panels(false, inspector_visible_);
  if (compact_ && inspector_visible_) {
    narrow_pane_ = Pane::diagram;
    set_panels(model_visible_, false);
  }
  click_move_ = std::pair{view_, selected_};
  const auto *message =
      _("Click a new position on the canvas. Escape cancels.");
  status(message);
  plainroot_ui_widget_accessibility_perform_action_v1(
      canvas_.widget(), PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS);
}

bool Workspace::commit_click_move(Point position) {
  if (!click_move_)
    return false;
  const auto [view, element] = *click_move_;
  click_move_.reset();
  apply(MovePlacement{view, element, position});
  return true;
}

bool Workspace::nudge_placement(Point delta) {
  const auto view = document_.model().views.find(view_);
  if (view == document_.model().views.end() ||
      !view->second.placements.contains(selected_))
    return false;
  const auto position = view->second.placements.at(selected_);
  apply(MovePlacement{
      view_, selected_, {position.x + delta.x, position.y + delta.y}});
  return true;
}

bool Workspace::cancel_click_move() {
  if (!click_move_)
    return false;
  click_move_.reset();
  status("");
  return true;
}

void Workspace::focus_next_region() { focus_region(false); }
void Workspace::focus_previous_region() { focus_region(true); }

plainroot_ui_widget *Workspace::focused_within(plainroot_ui_widget *widget) {
  plainroot_ui_accessibility_info_v1 info{};
  info.struct_size = sizeof(info);
  if (plainroot_ui_widget_accessibility_v1(widget, &info) ==
          PLAINROOT_UI_RESULT_OK &&
      (info.state & PLAINROOT_UI_WIDGET_STATE_FOCUSED) &&
      info.role != PLAINROOT_UI_WIDGET_TREE_ITEM &&
      info.role != PLAINROOT_UI_WIDGET_TREE_ROW)
    return widget;
  std::size_t count{};
  plainroot_ui_widget_accessibility_child_count_v1(widget, &count);
  for (std::size_t i = 0; i < count; ++i) {
    const plainroot_ui_widget *child{};
    if (plainroot_ui_widget_accessibility_child_at_v1(widget, i, &child) ==
        PLAINROOT_UI_RESULT_OK) {
      if (auto *focus =
              focused_within(const_cast<plainroot_ui_widget *>(child)))
        return focus;
    }
  }
  return nullptr;
}

void Workspace::focus_region(bool backwards) {
  struct Region {
    plainroot_ui_widget *root;
    plainroot_ui_widget *entry;
  };
  const std::array regions{
      Region{header_, file_action_}, Region{navigator_, search_},
      Region{surface_, canvas_.widget()}, Region{inspector_, edit_}};
  std::size_t index = backwards ? 0 : regions.size() - 1;
  for (std::size_t i = 0; i < regions.size(); ++i) {
    if (focused_within(regions[i].root)) {
      index = i;
      break;
    }
  }
  for (std::size_t attempt = 0; attempt < regions.size(); ++attempt) {
    index = (index + (backwards ? regions.size() - 1 : 1)) % regions.size();
    std::uint8_t visible{};
    plainroot_ui_widget_get_visible_v1(regions[index].root, &visible);
    if (visible &&
        plainroot_ui_widget_accessibility_perform_action_v1(
            regions[index].entry, PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS) ==
            PLAINROOT_UI_RESULT_OK)
      return;
  }
}

void Workspace::reveal_selection() {
  if (compact_ && inspector_visible_) {
    narrow_pane_ = Pane::diagram;
    set_panels(model_visible_, false);
  }
  canvas_.reveal(selected_);
  plainroot_ui_widget_accessibility_perform_action_v1(
      canvas_.widget(), PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS);
  redraw();
}

void Workspace::find_selection_in_views() {
  const auto id = selected_;
  std::vector<Choice> choices;
  for (const auto &[view_id, view] : document_.model().views)
    if (shows_item(view, id))
      choices.push_back({view_id, view.title});
  if (choices.empty())
    return;
  const auto first = choices.front().id;
  form(_("Show views containing this item"), "", _("Open"),
       {{_("View"), "", 0, std::move(choices), first}},
       [this, id](Form &input) {
         const auto target = input.choice(0);
         const auto &views = document_.model().views;
         const auto view = views.find(target);
         if (view == views.end() || !shows_item(view->second, id))
           return input.fail(_("The selected item is no longer in this view."));
         input.after = [this, id, target] {
           set_view(target);
           select(id, false);
           reveal_selection();
         };
         return true;
       });
}

Point Workspace::introduction_point() const {
  const auto &view = document_.model().views.at(view_);
  if (view.placements.empty())
    return {0, 0};
  const auto near = canvas_.near_center();
  Point position = near;
  while (std::ranges::any_of(view.placements, [&](const auto &placement) {
    return std::abs(placement.second.x - position.x) < 240 &&
           std::abs(placement.second.y - position.y) < 120;
  })) {
    position.y += 128;
  }
  if (std::abs(position.x) > 1'000'000 || std::abs(position.y) > 1'000'000)
    return {0, 0};
  return position;
}

void Workspace::place_selection() {
  const auto &model = document_.model();
  if (model.elements.contains(selected_))
    apply(PlaceElement{view_, selected_, introduction_point()});
  else if (model.relationships.contains(selected_))
    apply(ShowRelationship{view_, selected_, {}});
}

void Workspace::remove_selection() {
  const auto &model = document_.model();
  if (model.elements.contains(selected_))
    apply(RemovePlacement{view_, selected_});
  else if (model.relationships.contains(selected_))
    apply(HideRelationship{view_, selected_});
}

void Workspace::delete_selection() {
  const auto id = selected_;
  const auto &model = document_.model();
  const auto element = model.elements.find(id);
  const auto parent = element == model.elements.end()
                          ? std::nullopt
                          : std::optional<Id>{element->second.parent};
  if (!parent && !model.relationships.contains(id))
    return;
  form(
      _("Delete from model"), describe_deletion(model, id),
      _("Delete from model"), {},
      [this, id, parent, revision = document_.revision()](Form &input) {
        if (revision != document_.revision())
          return input.fail(_("The model changed. Reopen this confirmation "
                              "to review the affected items."));
        if (!apply(parent ? Command{DeleteElement{id}}
                          : Command{DeleteRelationship{id}}))
          return input.fail(problem_message(issue_->problem));
        input.after = [this, id, parent] { focus_after_delete(id, parent); };
        return true;
      },
      {}, true);
}

void Workspace::undo() {
  if (document_.undo()) {
    status("");
    issue_.reset();
    refresh();
  }
}

void Workspace::redo() {
  if (document_.redo()) {
    status("");
    issue_.reset();
    refresh();
  }
}

} // namespace plainroot::modeler
