#include "workspace.hpp"

#include "strings.hpp"

#include <plainroot/ui/style.h>

namespace plainroot::modeler {
namespace {

constexpr std::uint64_t view_group = std::uint64_t{1} << 32;
constexpr std::uint64_t element_group = view_group + 1;
constexpr std::uint64_t relationship_group = view_group + 2;

void set_text(plainroot_ui_widget *widget, std::string_view value) {
  plainroot_ui_widget_set_text_v1(widget, value.data(), length(value));
}

} // namespace

Workspace::Workspace(plainroot_ui_context *context,
                     const plainroot_toolkit_font_set *fonts,
                     const char *language, Model model, std::string path)
    : context_(context), canvas_(context, fonts, language),
      path_(std::move(path)) {
  document_.open(std::move(model));
  if (!document_.model().views.empty())
    view_ = document_.model().views.begin()->first;
  canvas_.on_select = [this](Id id) { select(id, false); };
}

bool Workspace::build() {
  auto *root = box(PLAINROOT_UI_AXIS_VERTICAL, 0, 1);
  const auto *tools = _("Workspace actions");
  auto *toolbar =
      plainroot_ui_toolbar_create_v1(context_, tools, length(tools), 0);
  auto *body = box(PLAINROOT_UI_AXIS_HORIZONTAL, 1, 1);
  navigator_ = box(PLAINROOT_UI_AXIS_VERTICAL, 4, 0);
  surface_ = box(PLAINROOT_UI_AXIS_VERTICAL, 0, 1);
  auto *viewport_actions = box(PLAINROOT_UI_AXIS_HORIZONTAL, 4, 0);
  auto *footer = box(PLAINROOT_UI_AXIS_VERTICAL, 0, 0);
  auto *padding = plainroot_ui_padding_create_v1(context_, 12, 8, 12, 8, 0);
  if (!root || !toolbar || !body || !navigator_ || !surface_ ||
      !viewport_actions || !footer || !padding || !canvas_.widget())
    return false;

  const auto *navigator_name = _("Model & Views");
  tree_ = plainroot_ui_tree_create_v1(
      context_, navigator_name, length(navigator_name), 1, tree_event, this);
  if (!tree_)
    return false;
  plainroot_ui_widget_set_minimum_size_v1(navigator_, 244, 0);
  plainroot_ui_widget_set_surface_color_role_v1(
      navigator_, PLAINROOT_UI_COLOR_SURFACE_CONTAINER_LOW_V3);
  plainroot_ui_widget_set_surface_color_role_v1(
      toolbar, PLAINROOT_UI_COLOR_SURFACE_CONTAINER_V3);
  if (!build_tools(toolbar) ||
      !button(viewport_actions, _("Fit"), &Workspace::fit) ||
      !button(viewport_actions, _("Zoom out"), &Workspace::zoom_out) ||
      !button(viewport_actions, _("Zoom in"), &Workspace::zoom_in))
    return false;

  title_ = label(padding, "", PLAINROOT_UI_LABEL_TITLE_MEDIUM);
  status_ = label(footer, "", PLAINROOT_UI_LABEL_BODY_MEDIUM);
  if (!title_ || !status_)
    return false;
  const auto add = [](auto *parent, auto *child) {
    return plainroot_ui_widget_add_child_v1(parent, child) ==
           PLAINROOT_UI_RESULT_OK;
  };
  if (!add(root, toolbar) || !add(root, body) || !add(root, footer) ||
      !add(body, navigator_) || !add(body, surface_) ||
      !add(surface_, padding) || !add(surface_, canvas_.widget()) ||
      !add(surface_, viewport_actions) || !add(navigator_, tree_) ||
      !build_inspector(body) ||
      plainroot_ui_context_set_root_v1(context_, root) !=
          PLAINROOT_UI_RESULT_OK)
    return false;
  refresh(true);
  return true;
}

void Workspace::attach(plainroot_toolkit_window *window) {
  window_ = window;
  install_shortcuts();
  plainroot_toolkit_window_set_resize_callback_v1(
      window,
      [](void *data, plainroot_toolkit_window *,
         const plainroot_toolkit_window_state_v1 *,
         const plainroot_ui_rect_v1 *bounds) {
        static_cast<Workspace *>(data)->resize(
            static_cast<std::uint32_t>(bounds->width));
      },
      this);
}

plainroot_ui_widget *Workspace::box(std::uint32_t direction, float spacing,
                                    float weight) {
  return plainroot_ui_box_create_v1(context_, direction, spacing, weight);
}

plainroot_ui_widget *Workspace::label(plainroot_ui_widget *parent,
                                      std::string_view text,
                                      std::uint32_t typography, float weight) {
  auto *item =
      plainroot_ui_label_create_v1(context_, text.data(), length(text),
                                   PLAINROOT_UI_COLOR_TEXT_PRIMARY, weight);
  if (item && plainroot_ui_widget_add_child_v1(parent, item) ==
                  PLAINROOT_UI_RESULT_OK) {
    plainroot_ui_label_set_typography_v1(item, typography);
    plainroot_ui_label_set_overflow_tooltip_v1(item, 1);
    return item;
  }
  return nullptr;
}

plainroot_ui_widget *Workspace::button(plainroot_ui_widget *parent,
                                       const char *text, Action action) {
  auto binding = std::make_unique<ButtonBinding>(ButtonBinding{this, action});
  auto *item = plainroot_ui_button_create_v1(
      context_, text, length(text), 0,
      [](void *data, plainroot_ui_widget *) {
        const auto &binding = *static_cast<ButtonBinding *>(data);
        (binding.owner->*binding.action)();
      },
      binding.get());
  if (!item ||
      plainroot_ui_widget_add_child_v1(parent, item) != PLAINROOT_UI_RESULT_OK)
    return nullptr;
  plainroot_ui_button_set_style_v1(item, PLAINROOT_UI_BUTTON_STYLE_TEXT);
  buttons_.push_back(std::move(binding));
  return item;
}

void Workspace::redraw() {
  if (window_)
    plainroot_toolkit_window_request_redraw(window_);
}

void Workspace::toggle_model() {
  model_visible_ = !model_visible_;
  if (!wide_ && model_visible_)
    inspector_visible_ = false;
  update_panels();
  if (model_visible_)
    plainroot_ui_tree_focus_node_v1(tree_, selected_ ? selected_ : view_);
}

void Workspace::toggle_inspector() {
  inspector_visible_ = !inspector_visible_;
  if (!wide_ && inspector_visible_)
    model_visible_ = false;
  update_panels();
}

void Workspace::update_panels() {
  plainroot_ui_widget_set_visible_v1(navigator_, model_visible_);
  plainroot_ui_widget_set_visible_v1(inspector_, inspector_visible_);
  const bool show_diagram =
      (!compact_ || !model_visible_) && (wide_ || !inspector_visible_);
  plainroot_ui_widget_set_visible_v1(surface_, show_diagram);
  plainroot_ui_widget_set_flex_v1(navigator_, compact_ ? 1 : 0);
  plainroot_ui_widget_set_flex_v1(inspector_, wide_ ? 0 : 1);
  redraw();
}

void Workspace::fit() {
  canvas_.fit();
  redraw();
}

void Workspace::zoom_in() {
  canvas_.zoom(1.25);
  redraw();
}

void Workspace::zoom_out() {
  canvas_.zoom(0.8);
  redraw();
}

void Workspace::set_view(Id id) {
  if (view_ == id || !document_.model().views.contains(id))
    return;
  view_ = id;
  set_title();
  canvas_.show(document_.model(), id, true);
  update_inspector();
  redraw();
}

void Workspace::select(Id id, bool from_navigator) {
  const auto &model = document_.model();
  if (model.views.contains(id)) {
    set_view(id);
    return;
  }
  selected_ = id;
  canvas_.select(id);
  if (!from_navigator)
    plainroot_ui_tree_set_selected_v1(tree_, id);
  update_inspector();
  redraw();
}

void Workspace::set_title() {
  const auto &model = document_.model();
  const auto view = model.views.find(view_);
  set_text(title_, view == model.views.end() ? _("No active view")
                                             : view->second.title);
}

void Workspace::resize(std::uint32_t width) {
  const bool compact = width < 700;
  const bool wide = width >= 1050;
  if (compact_ == compact && wide_ == wide)
    return;
  compact_ = compact;
  wide_ = wide;
  model_visible_ = !compact;
  inspector_visible_ = wide;
  update_panels();
  canvas_.fit();
}

void Workspace::tree_event(void *data, plainroot_ui_widget *,
                           const plainroot_ui_tree_event_v1 *event) {
  auto &self = *static_cast<Workspace *>(data);
  if (event->node_id >= view_group ||
      event->source == PLAINROOT_UI_TREE_SOURCE_PROGRAMMATIC)
    return;
  const auto id = static_cast<Id>(event->node_id);
  if (event->kind == PLAINROOT_UI_TREE_EVENT_SELECTION_CHANGED &&
      event->state) {
    self.select(id, true);
    if (self.compact_ && self.model_visible_ &&
        event->source == PLAINROOT_UI_TREE_SOURCE_POINTER)
      self.toggle_model();
  }
  if (event->kind == PLAINROOT_UI_TREE_EVENT_NODE_ACTIVATED) {
    self.select(id, true);
    if (!self.document_.model().views.contains(id))
      self.canvas_.reveal(id);
    if (self.compact_ && self.model_visible_)
      self.toggle_model();
    self.redraw();
  }
}

void Workspace::sync_navigator() {
  const auto &model = document_.model();
  std::set<std::uint64_t> next_nodes;
  std::vector<plainroot_ui_tree_node_v1> rows;
  const auto row = [&](std::uint64_t id, std::uint64_t parent,
                       std::string_view label, std::string_view description,
                       bool expandable) {
    plainroot_ui_tree_node_v1 config{};
    config.struct_size = sizeof(config);
    config.id = id;
    config.parent_id = parent;
    config.sibling_order = rows.size();
    config.label_utf8 = label.data();
    config.label_length = length(label);
    config.description_utf8 = description.data();
    config.description_length = length(description);
    config.enabled = 1;
    config.visible = 1;
    config.selectable = id < view_group;
    config.can_have_children = expandable;
    config.expanded = expandable;
    if (expandable && tree_nodes_.contains(id)) {
      plainroot_ui_tree_node_info_v1 previous{};
      previous.struct_size = sizeof(previous);
      if (plainroot_ui_tree_get_node_info_v1(tree_, id, &previous) ==
          PLAINROOT_UI_RESULT_OK)
        config.expanded = previous.expanded;
    }
    config.children_state = PLAINROOT_UI_TREE_CHILDREN_LOADED;
    next_nodes.insert(id);
    rows.push_back(config);
  };

  row(view_group, 0, _("Views"), {}, true);
  for (const auto &[id, view] : model.views)
    row(id, view_group, view.title, {}, false);
  row(element_group, 0, _("Elements"), {}, true);
  for (const auto &[id, element] : model.elements)
    row(id, element.parent ? element.parent : element_group, element.name,
        kind_name(element.kind), element.kind == ElementKind::system);
  row(relationship_group, 0, _("Relationships"), {}, true);
  for (const auto &[id, relationship] : model.relationships)
    row(id, relationship_group, relationship.label, {}, false);
  std::vector<std::uint64_t> removed;
  for (const auto id : tree_nodes_)
    if (!next_nodes.contains(id))
      removed.push_back(id);
  if (!removed.empty())
    plainroot_ui_tree_remove_nodes_v1(tree_, removed.data(), removed.size());
  if (plainroot_ui_tree_apply_nodes_v1(tree_, rows.data(), rows.size()) ==
      PLAINROOT_UI_RESULT_OK)
    tree_nodes_ = std::move(next_nodes);
}

} // namespace plainroot::modeler
