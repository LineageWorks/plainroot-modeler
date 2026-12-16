#include "workspace.hpp"

#include "strings.hpp"

#include <plainroot/ui/content.h>
#include <plainroot/ui/style.h>
#include <unicode/unistr.h>

#include <algorithm>

namespace plainroot::modeler {
namespace {

constexpr std::uint64_t view_group = std::uint64_t{1} << 32;
constexpr std::uint64_t element_group = view_group + 1;
constexpr std::uint64_t relationship_group = view_group + 2;
constexpr std::size_t rows_per_page = 32;
constexpr std::uint64_t rename_action = 1;
constexpr float navigator_ratio = 0.18f;
constexpr float canvas_ratio = 0.77f;
constexpr float navigator_minimum = 244;
constexpr float canvas_minimum = 344;
constexpr float pane_divider_width = 8;
constexpr std::array node_kinds{ElementKind::person, ElementKind::system,
                                ElementKind::container};

icu::UnicodeString case_fold(std::string_view text) {
  auto result =
      icu::UnicodeString::fromUTF8(icu::StringPiece(text.data(), length(text)));
  return result.foldCase();
}

void set_text(plainroot_ui_widget *widget, std::string_view value) {
  plainroot_ui_widget_set_text_v1(widget, value.data(), length(value));
}

} // namespace

Workspace::Workspace(plainroot_ui_context *context,
                     const plainroot_toolkit_font_set *fonts,
                     const char *language, Model model, std::string path,
                     bool bundled_example, std::string saved_bytes)
    : context_(context), canvas_(context, fonts, language),
      path_(std::move(path)), saved_bytes_(std::move(saved_bytes)),
      bundled_example_(bundled_example) {
  document_.open(std::move(model));
  if (!document_.model().views.empty())
    view_ = document_.model().views.begin()->first;
  // Give Modeler's popup menus precedence over custom canvas input.
  canvas_.pointer_blocked = [this] {
    for (auto *menu : {file_menu_, profile_add_menu(), more_menu_}) {
      std::uint32_t open{};
      if (menu &&
          plainroot_ui_menu_get_open_v1(menu, &open) ==
              PLAINROOT_UI_RESULT_OK &&
          open)
        return true;
    }
    return false;
  };
  canvas_.on_select = [this](Id id) { select(id, false); };
  canvas_.on_place = [this](Point position) {
    return commit_click_move(position);
  };
  canvas_.on_nudge = [this](Point delta) { return nudge_placement(delta); };
  canvas_.on_cancel = [this] {
    return cancel_click_move() || clear_move_preview();
  };
}

bool Workspace::build() {
#ifdef MODELER_UI_LAYOUT_REUSE
  if (plainroot_ui_context_set_layout_reuse_v1(context_, 1) !=
      PLAINROOT_UI_RESULT_OK)
    return false;
#endif
  auto *root = box(PLAINROOT_UI_AXIS_VERTICAL, 0, 1);
  const auto *tools = _("Workspace actions");
  auto *toolbar =
      plainroot_ui_toolbar_create_v1(context_, tools, length(tools), 0);
  auto *file_controls = box(PLAINROOT_UI_AXIS_HORIZONTAL, 8, 0);
  body_ = box(PLAINROOT_UI_AXIS_HORIZONTAL, 1, 1);
  navigator_split_ = plainroot_ui_split_pane_create_v1(
      context_, PLAINROOT_UI_AXIS_HORIZONTAL, navigator_ratio,
      navigator_minimum,
      canvas_minimum + inspector_minimum + pane_divider_width,
      pane_divider_width, 1);
  inspector_split_ = plainroot_ui_split_pane_create_v1(
      context_, PLAINROOT_UI_AXIS_HORIZONTAL, canvas_ratio, canvas_minimum,
      inspector_minimum, pane_divider_width, 1);
  navigator_ = box(PLAINROOT_UI_AXIS_VERTICAL, 4, 0);
  surface_ = box(PLAINROOT_UI_AXIS_VERTICAL, 0, 1);
  auto *viewport_actions = plainroot_ui_wrap_create_v1(context_, 4, 4, 0);
  auto *navigation_scroll = plainroot_ui_vertical_scroll_area_create_v1(
      context_, navigator_minimum, 0, 1);
  auto *footer = box(PLAINROOT_UI_AXIS_VERTICAL, 0, 0);
  auto *padding = plainroot_ui_padding_create_v1(context_, 12, 8, 12, 8, 0);
  toolbar_ = toolbar;
  if (!root || !file_controls || !toolbar ||
      !body_ || !navigator_split_ || !inspector_split_ ||
      !navigator_ || !surface_ || !viewport_actions || !navigation_scroll ||
      !footer || !padding || !canvas_.widget())
    return false;

  const auto *navigator_divider = _("Resize navigator");
  const auto *inspector_divider = _("Resize inspector");
  plainroot_ui_widget_set_accessible_name_v1(
      navigator_split_, navigator_divider, length(navigator_divider));
  plainroot_ui_widget_set_accessible_name_v1(
      inspector_split_, inspector_divider, length(inspector_divider));
  const auto *navigator_name = _("Model & Views");
  tree_ = plainroot_ui_tree_create_v1(
      context_, navigator_name, length(navigator_name), 1, tree_event, this);
  const auto *search_name = _("Search model");
  search_ = plainroot_ui_text_field_create_v1(
      context_, nullptr, 0, search_name, length(search_name), 512, 0,
      [](void *data, plainroot_ui_widget *) {
        auto &self = *static_cast<Workspace *>(data);
        self.page_index_ = 0;
        self.sync_navigator();
      },
      this);
  auto *filters = plainroot_ui_wrap_create_v1(context_, 4, 0, 0);
  const auto *view_filter_name = _("In this view");
  view_filter_ = plainroot_ui_chip_create_v1(
      context_, PLAINROOT_UI_CHIP_FILTER, view_filter_name,
      length(view_filter_name), 0, 0,
      [](void *data, plainroot_ui_widget *chip) {
        auto &self = *static_cast<Workspace *>(data);
        std::uint32_t selected{};
        plainroot_ui_chip_get_selected_v1(chip, &selected);
        self.in_this_view_ = selected;
        self.page_index_ = 0;
        self.sync_navigator(true);
      },
      this);
  const auto *pages = _("Model pages");
  pages_ = plainroot_ui_toolbar_create_v1(context_, pages, length(pages), 0);
  if (!tree_ || !search_ || !filters || !view_filter_ || !pages_)
    return false;
  previous_page_ =
      button(pages_, _("Previous"), &Workspace::previous_model_page);
  page_label_ = label(pages_, "", PLAINROOT_UI_LABEL_BODY_MEDIUM);
  next_page_ = button(pages_, _("Next"), &Workspace::next_model_page);
  if (!previous_page_ || !page_label_ || !next_page_)
    return false;
  plainroot_ui_widget_set_text_direction_v1(page_label_, PLAINROOT_UI_TEXT_LTR);
  plainroot_ui_widget_set_accessible_name_v1(search_, search_name,
                                             length(search_name));
  plainroot_ui_widget_set_minimum_size_v1(navigator_, navigator_minimum, 0);
  plainroot_ui_widget_set_surface_color_role_v1(
      navigator_, PLAINROOT_UI_COLOR_SURFACE_CONTAINER_LOW_V3);
  plainroot_ui_widget_set_surface_color_role_v1(
      toolbar, PLAINROOT_UI_COLOR_SURFACE_CONTAINER_V3);
  if (!build_document_bar(file_controls) || !build_tools(toolbar) ||
      !button(viewport_actions, _("Fit"), &Workspace::fit) ||
      !button(viewport_actions, _("Zoom out"), &Workspace::zoom_out) ||
      !button(viewport_actions, _("Zoom in"), &Workspace::zoom_in))
    return false;

  constexpr std::string_view header_command = "header-command";
  const plainroot_ui_style_rule_v1 foreground{
      sizeof(foreground), PLAINROOT_UI_WIDGET_BUTTON, header_command.data(),
      length(header_command), 0, 0,
      {sizeof(foreground.declarations), PLAINROOT_UI_STYLE_TEXT_COLOR_ROLE,
       PLAINROOT_UI_COLOR_ON_SURFACE_V3, 0}};
  if (plainroot_ui_context_set_style_rules_v1(context_, &foreground, 1) !=
      PLAINROOT_UI_RESULT_OK)
    return false;
  for (auto *action : {file_action_, undo_, redo_})
    if (plainroot_ui_widget_set_style_classes_v1(action, header_command.data(),
                                                length(header_command)) !=
        PLAINROOT_UI_RESULT_OK)
      return false;

  const auto *title = _("Plainroot Modeler");
  const plainroot_toolkit_app_bar_options_v2 header_options{
      sizeof(header_options),
      {sizeof(header_options.base), title, length(title), nullptr, 0},
      nullptr, 0, nullptr, 0, file_controls, toolbar};
  if (plainroot_toolkit_app_bar_create_v2(context_, &header_options, &app_bar_) !=
      PLAINROOT_TOOLKIT_RESULT_OK)
    return false;
  header_ = plainroot_toolkit_app_bar_get_widget_v1(app_bar_);
  document_name_ = plainroot_toolkit_app_bar_get_title_widget_v1(app_bar_);
  document_state_ = plainroot_toolkit_app_bar_get_subtitle_widget_v1(app_bar_);

  auto *heading = box(PLAINROOT_UI_AXIS_VERTICAL, 4, 0);
  if (!heading)
    return false;
  title_ = label(heading, "", PLAINROOT_UI_LABEL_TITLE_MEDIUM);
  view_scope_ = label(heading, "", PLAINROOT_UI_LABEL_BODY_SMALL);
  preview_banner_ = label(heading, _("Proposed move preview"),
                          PLAINROOT_UI_LABEL_BODY_MEDIUM);
  if (!preview_banner_)
    return false;
  plainroot_ui_widget_set_visible_v1(preview_banner_, 0);
  status_ = label(footer, "", PLAINROOT_UI_LABEL_BODY_MEDIUM);
  outline_entry_ = button(heading, _("Diagram outline"), &Workspace::show_outline);
  outline_close_ = button(navigator_, _("Close diagram outline"), &Workspace::close_outline);
  if (!title_ || !view_scope_ || !status_ || !outline_entry_ || !outline_close_)
    return false;
  plainroot_ui_widget_set_visible_v1(outline_close_, 0);
  const auto add = [](auto *parent, auto *child) {
    return plainroot_ui_widget_add_child_v1(parent, child) ==
           PLAINROOT_UI_RESULT_OK;
  };
  if (!add(root, header_) ||
      !add(root, body_) || !add(root, footer) ||
      !add(body_, navigator_) || !add(body_, surface_) ||
      !add(surface_, padding) || !add(padding, heading) ||
      !add(surface_, canvas_.widget()) || !add(surface_, viewport_actions) ||
      !build_legend(surface_) ||
      !add(navigator_, search_) || !add(navigator_, filters) ||
      !add(filters, view_filter_))
    return false;
  navigation_empty_ = label(navigator_, "", PLAINROOT_UI_LABEL_BODY_MEDIUM);
  if (!navigation_empty_ || !add(navigator_, navigation_scroll) ||
      !add(navigation_scroll, tree_) || !add(navigator_, pages_) ||
      !build_inspector(body_) || !arrange_panes(true) ||
      plainroot_ui_context_set_root_v1(context_, root) !=
          PLAINROOT_UI_RESULT_OK)
    return false;
  update_toolbar(false);
  update_panels();
  refresh(true);
  return true;
}

bool Workspace::build_legend(plainroot_ui_widget *parent) {
  const auto add = [](auto *parent, auto *child) {
    return child && plainroot_ui_widget_add_child_v1(parent, child) ==
                        PLAINROOT_UI_RESULT_OK;
  };
  legend_ = plainroot_ui_padding_create_v1(context_, 12, 0, 12, 8, 0);
  auto *entries = plainroot_ui_wrap_create_v1(context_, 14, 4, 0);
  if (!legend_ || !add(parent, legend_) || !add(legend_, entries))
    return false;
  const auto *name = _("Diagram legend");
  plainroot_ui_widget_set_accessible_name_v1(entries, name, length(name));

  const auto entry = [&](const char *caption,
                         std::optional<std::uint32_t> fill_role)
      -> plainroot_ui_widget * {
    auto *item = box(PLAINROOT_UI_AXIS_HORIZONTAL, 5, 0);
    if (!add(entries, item))
      return nullptr;
    if (fill_role) {
      auto *align = plainroot_ui_alignment_create_v1(
          context_, PLAINROOT_UI_ALIGN_CENTER, PLAINROOT_UI_ALIGN_CENTER, 0);
      auto *stroke = plainroot_ui_padding_create_v1(context_, 1, 1, 1, 1, 0);
      auto *fill = box(PLAINROOT_UI_AXIS_VERTICAL, 0, 0);
      if (!add(item, align) || !add(align, stroke) || !add(stroke, fill))
        return nullptr;
      plainroot_ui_widget_set_minimum_size_v1(fill, 18, 11);
      plainroot_ui_widget_set_surface_color_role_v1(
          stroke, PLAINROOT_UI_COLOR_OUTLINE_V3);
      plainroot_ui_widget_set_surface_color_role_v1(fill, *fill_role);
    } else {
      auto *arrow = plainroot_ui_icon_create_v2(
          context_, PLAINROOT_UI_ICON_ARROW_FORWARD, 20,
          PLAINROOT_UI_COLOR_ON_SURFACE_V3, nullptr, 0, 1, 0);
      if (!add(item, arrow))
        return nullptr;
    }
    return label(item, caption, PLAINROOT_UI_LABEL_BODY_SMALL) ? item : nullptr;
  };
  for (std::size_t index = 0; index < node_kinds.size(); ++index) {
    const auto kind = node_kinds[index];
    node_legend_[index] =
        entry(kind_name(kind), DiagramCanvas::node_fill_role(kind));
    if (!node_legend_[index])
      return false;
  }
  boundary_legend_ =
      entry(_("System boundary"), DiagramCanvas::boundary_fill_role);
  relationship_legend_ = entry(_("Directed relationship"), std::nullopt);
  return boundary_legend_ && relationship_legend_;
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

void Workspace::set_brand_image(plainroot_render_image_id image, uint32_t width,
                                uint32_t height) {
  brand_image_ = {image, width, height};
  plainroot_toolkit_app_bar_set_brand_image_v1(app_bar_, wide_ ? image : 0,
                                               width, height);
  redraw();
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
                                       const char *text, Action action,
                                       std::uint32_t icon) {
  auto binding = std::make_unique<ButtonBinding>(ButtonBinding{this, action});
  const auto activate = [](void *data, plainroot_ui_widget *) {
    const auto &binding = *static_cast<ButtonBinding *>(data);
    (binding.owner->*binding.action)();
  };
  auto *item = icon ? plainroot_ui_icon_button_create_v1(
                          context_, icon, text, length(text), 0, activate,
                          binding.get())
                    : plainroot_ui_button_create_v1(
                          context_, text, length(text), 0, activate,
                          binding.get());
  if (!item ||
      plainroot_ui_widget_add_child_v1(parent, item) != PLAINROOT_UI_RESULT_OK)
    return nullptr;
  if (icon)
    plainroot_ui_widget_set_tooltip_v1(item, text, length(text));
  else
    plainroot_ui_button_set_style_v1(item, PLAINROOT_UI_BUTTON_STYLE_TEXT);
  buttons_.push_back(std::move(binding));
  return item;
}

void Workspace::redraw() {
  if (window_)
    plainroot_toolkit_window_request_redraw(window_);
}

void Workspace::show_outline() {
  outline_visible_ = true;
  page_index_ = 0;
  if (wide_)
    wide_model_ = true;
  else
    narrow_pane_ = Pane::model;
  set_panels(true, wide_ && inspector_visible_);
  sync_navigator(true);
  if (tree_nodes_.empty()) {
    plainroot_ui_widget_accessibility_perform_action_v1(
        outline_close_, PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS);
  } else {
    plainroot_ui_tree_focus_node_v1(tree_, tree_nodes_.contains(selected_) ? selected_ : 0);
  }
}

void Workspace::close_outline() {
  if (!outline_visible_)
    return;
  outline_visible_ = false;
  page_index_ = 0;
  sync_navigator(true);
  if (compact_) {
    narrow_pane_ = Pane::diagram;
    set_panels(false, false);
  }
  plainroot_ui_widget_accessibility_perform_action_v1(
      outline_entry_, PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS);
  redraw();
}

void Workspace::toggle_model() {
  if (outline_visible_) {
    close_outline();
    if (compact_) return;
  }
  const bool show = !model_visible_;
  if (wide_)
    wide_model_ = show;
  else
    narrow_pane_ = show ? Pane::model : Pane::diagram;
  set_panels(show, inspector_visible_ && (wide_ || !show));
  if (model_visible_) {
    const auto id = selected_ ? selected_ : view_;
    if (tree_nodes_.empty())
      plainroot_ui_widget_accessibility_perform_action_v1(
          search_, PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS);
    else
      plainroot_ui_tree_focus_node_v1(tree_, tree_nodes_.contains(id) ? id : 0);
  }
}

void Workspace::toggle_inspector() {
  const bool show = !inspector_visible_;
  if (wide_)
    wide_inspector_ = show;
  else
    narrow_pane_ = show ? Pane::inspector : Pane::diagram;
  set_panels(model_visible_ && (wide_ || !show), show);
}

void Workspace::set_panels(bool model, bool inspector) {
  model_visible_ = model;
  inspector_visible_ = inspector;
  update_panels();
}

void Workspace::focus_after_delete(Id id, std::optional<Id> element_parent) {
  if (!model_visible_)
    toggle_model();
  const auto group = element_parent ? element_group : relationship_group;
  const auto parent = !in_this_view_ && element_parent && *element_parent
                          ? *element_parent
                          : group;
  for (auto row = tree_parents_.upper_bound(id); row != tree_parents_.end();
       ++row) {
    if (row->second == parent &&
        plainroot_ui_tree_focus_node_v1(tree_, row->first) ==
            PLAINROOT_UI_RESULT_OK)
      return;
  }
  if (plainroot_ui_tree_focus_node_v1(tree_, parent) != PLAINROOT_UI_RESULT_OK &&
      plainroot_ui_tree_focus_node_v1(tree_, group) != PLAINROOT_UI_RESULT_OK)
    plainroot_ui_widget_accessibility_perform_action_v1(
        search_, PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS);
}

void Workspace::update_panels() {
  const bool show_diagram =
      !compact_ || (!model_visible_ && !inspector_visible_);
  const bool split = wide_ && model_visible_ && inspector_visible_;
  auto *navigator_focus = focused_within(navigator_);
  auto *inspector_focus = focused_within(inspector_);
  auto *canvas_focus = focused_within(surface_);
  plainroot_ui_widget *focus = nullptr;
  if (split != panes_split_) {
    focus = navigator_focus ? navigator_focus
            : inspector_focus ? inspector_focus : canvas_focus;
    if (!arrange_panes(split))
      return;
    if (!split)
      plainroot_ui_menu_set_open_v1(more_menu_, 0);
  }
  if (navigator_focus && !model_visible_)
    focus = model_action_;
  if (inspector_focus && !inspector_visible_)
    focus = inspector_action_;
  if (canvas_focus && !show_diagram)
    focus = model_visible_ ? model_action_ : inspector_action_;
  plainroot_ui_widget_set_visible_v1(navigator_, model_visible_);
  plainroot_ui_widget_set_visible_v1(inspector_, inspector_visible_);
  plainroot_ui_widget_set_visible_v1(surface_, show_diagram);
  plainroot_ui_widget_set_visible_v1(view_item_, split);
  plainroot_ui_icon_button_set_checked_v1(model_action_, model_visible_);
  plainroot_ui_icon_button_set_checked_v1(inspector_action_, inspector_visible_);
  plainroot_ui_widget_set_flex_v1(navigator_, compact_ ? 1 : 0);
  plainroot_ui_widget_set_flex_v1(inspector_, compact_ ? 1 : 0);
  if (focus)
    plainroot_ui_widget_accessibility_perform_action_v1(
        focus, PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS);
  redraw();
}

bool Workspace::arrange_panes(bool split) {
  const auto add = [](auto *parent, auto *child) {
    return plainroot_ui_widget_add_child_v1(parent, child) ==
           PLAINROOT_UI_RESULT_OK;
  };
  const auto remove = [](auto *parent, auto *child) {
    return plainroot_ui_widget_remove_child_v1(parent, child) ==
           PLAINROOT_UI_RESULT_OK;
  };
  if (split) {
    if (!remove(body_, navigator_) || !remove(body_, surface_) ||
        !remove(body_, inspector_) || !add(navigator_split_, navigator_) ||
        !add(inspector_split_, surface_) ||
        !add(inspector_split_, inspector_) ||
        !add(navigator_split_, inspector_split_) ||
        !add(body_, navigator_split_))
      return false;
  } else {
    if (!remove(body_, navigator_split_) ||
        !remove(navigator_split_, navigator_) ||
        !remove(navigator_split_, inspector_split_) ||
        !remove(inspector_split_, surface_) ||
        !remove(inspector_split_, inspector_) || !add(body_, navigator_) ||
        !add(body_, surface_) || !add(body_, inspector_))
      return false;
  }
  panes_split_ = split;
  return true;
}

void Workspace::reset_panes() {
  plainroot_ui_split_pane_set_ratio_v1(navigator_split_, navigator_ratio);
  plainroot_ui_split_pane_set_ratio_v1(inspector_split_, canvas_ratio);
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
  cancel_click_move();
  clear_move_preview();
  view_ = id;
  if (in_this_view_ || outline_visible_) {
    page_index_ = 0;
    sync_navigator();
  }
  canvas_.show(document_.snapshot(), id, false);
  update_view_labels();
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
    plainroot_ui_tree_set_selected_v1(tree_, tree_nodes_.contains(id) ? id : 0);
  update_inspector();
  redraw();
}

void Workspace::update_view_labels() {
  const auto &model = document_.model();
  const auto view = model.views.find(view_);
  const bool active = view != model.views.end();
  set_text(title_, active ? view->second.title : _("No active view"));
  plainroot_ui_widget_set_visible_v1(view_scope_, active);
  if (active) {
    if (model.profile != Profile::c4) {
      set_text(view_scope_, view_name(view->second.kind));
    } else {
      const auto *level = view->second.kind == ViewKind::container
                              ? _("Container view") : _("System context view");
      set_text(view_scope_, std::string(level) + " · " +
                                model.elements.at(view->second.system).name);
    }
  }

  const auto &scene = canvas_.scene();
  for (std::size_t index = 0; index < node_kinds.size(); ++index) {
    const auto kind = node_kinds[index];
    const bool present = std::ranges::any_of(
        scene.nodes, [kind](const Node &node) { return node.kind == kind; });
    plainroot_ui_widget_set_visible_v1(node_legend_[index], present);
  }
  plainroot_ui_widget_set_visible_v1(boundary_legend_, scene.boundary.has_value());
  const bool show_legend = model.profile == Profile::c4 || model.profile == Profile::flowchart;
  const bool directed = show_legend && !scene.edges.empty();
  plainroot_ui_widget_set_visible_v1(relationship_legend_, directed);
  plainroot_ui_widget_set_visible_v1(
      legend_, show_legend && (!scene.nodes.empty() || scene.boundary || directed));
}

void Workspace::resize(std::uint32_t width) {
  const bool compact = width < 700;
  const bool wide = width >= 1050;
  if (compact_ == compact && wide_ == wide)
    return;
  if (compact_ != compact)
    update_toolbar(compact);
  if (wide_ != wide && brand_image_.id != 0)
    plainroot_toolkit_app_bar_set_brand_image_v1(
        app_bar_, wide ? brand_image_.id : 0, brand_image_.width, brand_image_.height);
  compact_ = compact;
  wide_ = wide;
  if (wide) {
    set_panels(wide_model_.value_or(true), wide_inspector_.value_or(true));
  } else {
    const auto pane = narrow_pane_.value_or(compact ? Pane::diagram : Pane::model);
    set_panels(pane == Pane::model, pane == Pane::inspector);
  }
}

void Workspace::tree_event(void *data, plainroot_ui_widget *,
                           const plainroot_ui_tree_event_v1 *event) {
  auto &self = *static_cast<Workspace *>(data);
  if (event->source == PLAINROOT_UI_TREE_SOURCE_PROGRAMMATIC)
    return;
  if (event->kind == PLAINROOT_UI_TREE_EVENT_EXPANSION_CHANGED &&
      !self.outline_visible_) {
    const char *query{};
    std::uint32_t size{};
    plainroot_ui_text_field_get_text_v1(self.search_, &query, &size);
    if (!size) {
      if (event->state)
        self.collapsed_nodes_.erase(event->node_id);
      else
        self.collapsed_nodes_.insert(event->node_id);
    }
  }
  if (event->node_id >= view_group)
    return;
  const auto id = static_cast<Id>(event->node_id);
  if (event->kind == PLAINROOT_UI_TREE_EVENT_ACTION_ACTIVATED &&
      event->action_id == rename_action) {
    if (self.outline_visible_) {
      self.select(id, false);
      self.edit_selection();
    } else {
      self.rename_item(id);
    }
    return;
  }
  if (event->kind == PLAINROOT_UI_TREE_EVENT_SELECTION_CHANGED &&
      event->state && event->source != PLAINROOT_UI_TREE_SOURCE_POINTER)
    self.select(id, true);
  if (event->kind == PLAINROOT_UI_TREE_EVENT_NODE_ACTIVATED) {
    self.select(id, false);
    const bool from_outline = self.outline_visible_;
    if (self.compact_ && self.model_visible_)
      self.toggle_model();
    if (!self.document_.model().views.contains(id)) {
      if ((from_outline || self.in_this_view_) && self.compact_)
        self.reveal_selection();
      else
        self.canvas_.reveal(id);
    }
    self.redraw();
  }
}

void Workspace::sync_navigator(bool reset_tree) {
  const auto &model = document_.model();
  const bool view_only = in_this_view_ || outline_visible_;
  const auto *tree_name = outline_visible_ ? _("Diagram outline") : _("Model & Views");
  plainroot_ui_widget_set_accessible_name_v1(tree_, tree_name, length(tree_name));
  plainroot_ui_widget_set_visible_v1(view_filter_, !outline_visible_);
  plainroot_ui_widget_set_visible_v1(outline_close_, outline_visible_);
  if (outline_visible_) {
    const auto revision = document_.revision();
    const bool reopened = outline_revision_ != revision &&
        !document_.can_undo() && !document_.can_redo();
    if (reopened || outline_view_ != view_ || outline_document_ != model.document_id) {
      reset_tree = true;
      page_index_ = 0;
      outline_document_ = model.document_id;
      outline_view_ = view_;
    }
    outline_revision_ = revision;
  }
  const char *search{};
  std::uint32_t search_length{};
  plainroot_ui_text_field_get_text_v1(search_, &search, &search_length);
  const auto query =
      case_fold(search_length ? std::string_view(search, search_length)
                              : std::string_view{});
  const auto matches = [&](std::string_view name) {
    return query.isEmpty() || case_fold(name).indexOf(query) >= 0;
  };
  const auto active = model.views.find(view_);
  const View *scope = active == model.views.end() ? nullptr : &active->second;
  std::vector<Id> matching;
  if (!view_only)
    for (const auto &[id, view] : model.views)
      if (matches(view.title))
        matching.push_back(id);
  std::set<Id> matching_elements;
  for (const auto &[id, element] : model.elements) {
    if ((!view_only || (scope && scope->placements.contains(id))) &&
        (matches(element.name) || matches(kind_name(element.kind)))) {
      matching_elements.insert(id);
      matching.push_back(id);
    }
  }
  const bool matches_relationship_type = matches(connection_kind(model.profile));
  for (const auto &[id, relationship] : model.relationships)
    if ((!view_only || (scope && scope->routes.contains(id))) &&
        (matches_relationship_type ||
         matches(connection_kind(model.profile, relationship.kind)) ||
         matches(relationship.label) ||
         matching_elements.contains(relationship.source) ||
         matching_elements.contains(relationship.target)))
      matching.push_back(id);

  plainroot_ui_widget_set_visible_v1(tree_, !matching.empty());
  plainroot_ui_widget_set_visible_v1(navigation_empty_, matching.empty());
  if (matching.empty()) {
    const auto *empty = !query.isEmpty() ? _("No matching items")
                        : !view_only ? _("No model items")
                        : scope         ? _("No items in this view")
                                        : _("No active view");
    set_text(navigation_empty_, empty);
  }

  page_count_ = (matching.size() + rows_per_page - 1) / rows_per_page;
  page_index_ = page_count_ ? std::min(page_index_, page_count_ - 1) : 0;
  plainroot_ui_widget_set_visible_v1(pages_, page_count_ > 1);
  plainroot_ui_widget_set_enabled_v1(previous_page_, page_index_ > 0);
  plainroot_ui_widget_set_enabled_v1(next_page_, page_index_ + 1 < page_count_);
  if (page_count_ > 1)
    set_text(page_label_, std::to_string(page_index_ + 1) + " / " +
                              std::to_string(page_count_));
  std::set<Id> page;
  const auto page_start = page_index_ * rows_per_page;
  const auto page_end = std::min(matching.size(), page_start + rows_per_page);
  for (std::size_t index = page_start; index < page_end; ++index) {
    const auto id = matching[index];
    page.insert(id);
    auto element = model.elements.find(id);
    if (!view_only && element != model.elements.end() &&
        element->second.parent)
      page.insert(element->second.parent);
  }
  std::set<std::uint64_t> next_nodes;
  std::vector<plainroot_ui_tree_node_v1> rows;
  std::map<std::uint64_t, std::uint64_t> parents;
  std::vector<std::string> descriptions;
  descriptions.reserve(page.size());
  const auto *rename = outline_visible_ ? _("Edit properties") : _("Rename");
  const plainroot_ui_tree_action_v1 rename_config{
      sizeof(rename_config),
      rename_action,
      nullptr,
      0,
      PLAINROOT_UI_ICON_EDIT,
      rename,
      length(rename),
      nullptr,
      0,
      PLAINROOT_UI_TREE_ACTION_ENABLED | PLAINROOT_UI_TREE_ACTION_VISIBLE};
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
    if (config.selectable) {
      config.actions = &rename_config;
      config.action_count = 1;
    }
    config.can_have_children = expandable;
    config.expanded = expandable &&
                      (outline_visible_ || !query.isEmpty() || !collapsed_nodes_.contains(id));
    config.children_state = PLAINROOT_UI_TREE_CHILDREN_LOADED;
    next_nodes.insert(id);
    parents.emplace(id, parent);
    rows.push_back(config);
  };

  if (!view_only && !matching.empty())
    row(view_group, 0, _("Views"), {}, true);
  for (const auto &[id, view] : model.views)
    if (page.contains(id))
      row(id, view_group, view.title, {}, false);
  if (!matching.empty() &&
      (!view_only || std::ranges::any_of(page, [&](Id id) {
         return model.elements.contains(id);
       })))
    row(element_group, 0, _("Elements"), {}, true);
  for (const auto &[id, element] : model.elements)
    if (page.contains(id)) {
      const auto parent = !view_only && element.parent
                              ? element.parent
                              : element_group;
      row(id, parent, element.name,
          kind_name(element.kind),
          !view_only && element.kind == ElementKind::system);
    }
  if (!matching.empty() &&
      (!view_only || std::ranges::any_of(page, [&](Id id) {
         return model.relationships.contains(id);
       })))
    row(relationship_group, 0, connection_group(model.profile), {}, true);
  std::vector<std::string> transition_names;
  transition_names.reserve(page.size());
  for (const auto &[id, relationship] : model.relationships) {
    if (page.contains(id)) {
      descriptions.push_back(relationship_endpoints(model, relationship));
      std::string_view label = relationship.label;
      if (label.empty()) {
        transition_names.push_back(connection_name(model, relationship));
        label = transition_names.back();
      }
      row(id, relationship_group, label, descriptions.back(), false);
    }
  }
  const bool restore_outline_focus = outline_visible_ && focused_within(tree_) != nullptr;
  std::vector<std::uint64_t> removed;
  for (const auto &[id, parent] : tree_parents_) {
    if (reset_tree ? parent == 0
                   : !next_nodes.contains(id) &&
                         (!parent || next_nodes.contains(parent)))
      removed.push_back(id);
  }
  if ((!removed.empty() && plainroot_ui_tree_remove_nodes_v1(
                               tree_, removed.data(), removed.size()) !=
                               PLAINROOT_UI_RESULT_OK) ||
      (!rows.empty() && plainroot_ui_tree_apply_nodes_v1(
                            tree_, rows.data(), rows.size()) !=
                            PLAINROOT_UI_RESULT_OK))
    return;
  tree_nodes_ = std::move(next_nodes);
  tree_parents_ = std::move(parents);
  const auto selection = selected_ ? selected_ : view_;
  plainroot_ui_tree_set_selected_v1(
      tree_, tree_nodes_.contains(selection) ? selection : 0);
  if (restore_outline_focus && matching.empty()) {
    plainroot_ui_widget_accessibility_perform_action_v1(
        outline_close_, PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS);
  } else if (restore_outline_focus && reset_tree) {
    plainroot_ui_tree_focus_node_v1(tree_, tree_nodes_.contains(selection) ? selection : 0);
  }
}

void Workspace::previous_model_page() {
  if (page_index_ > 0) {
    --page_index_;
    sync_navigator();
  }
}

void Workspace::next_model_page() {
  if (page_index_ + 1 < page_count_) {
    ++page_index_;
    sync_navigator();
  }
}

} // namespace plainroot::modeler
