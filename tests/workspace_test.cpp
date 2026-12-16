#include "mcp.hpp"
#include "model_file.hpp"
#include "strings.hpp"
#include "workspace_form.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <iostream>

namespace plainroot::modeler {
namespace {

void check(bool result, const char *message) {
  if (!result) {
    std::cerr << message << '\n';
    std::exit(1);
  }
}

void event(plainroot_ui_context *ui, std::uint32_t type, std::uint32_t key,
           float x = 0, float y = 0, std::uint32_t modifiers = 0) {
  const plainroot_ui_event_v1 event{sizeof(event), type, key, modifiers, x, y};
  check(plainroot_ui_context_handle_event_v1(ui, &event) ==
            PLAINROOT_UI_RESULT_OK,
        "event dispatch");
}

plainroot_ui_accessibility_info_v1
semantics(const plainroot_ui_widget *widget) {
  plainroot_ui_accessibility_info_v1 info{};
  info.struct_size = sizeof(info);
  check(plainroot_ui_widget_accessibility_v1(widget, &info) ==
            PLAINROOT_UI_RESULT_OK,
        "read widget semantics");
  return info;
}

bool focused(const plainroot_ui_widget *widget) {
  return (semantics(widget).state & PLAINROOT_UI_WIDGET_STATE_FOCUSED) != 0;
}

const plainroot_ui_widget *named_child(const plainroot_ui_widget *parent,
                                       std::string_view name) {
  std::size_t count{};
  plainroot_ui_widget_accessibility_child_count_v1(parent, &count);
  for (std::size_t i = 0; i < count; ++i) {
    const plainroot_ui_widget *child{};
    if (plainroot_ui_widget_accessibility_child_at_v1(parent, i, &child) !=
        PLAINROOT_UI_RESULT_OK)
      continue;
    const auto info = semantics(child);
    if (info.name_utf8 &&
        std::string_view(info.name_utf8, info.name_length) == name)
      return child;
  }
  return nullptr;
}

const plainroot_ui_widget *find_role(const plainroot_ui_widget *widget,
                                     std::uint32_t role,
                                     std::string_view name = {}) {
  const auto info = semantics(widget);
  if (info.role == role &&
      (name.empty() ||
       (info.name_utf8 &&
        std::string_view(info.name_utf8, info.name_length) == name)))
    return widget;
  std::size_t count{};
  plainroot_ui_widget_accessibility_child_count_v1(widget, &count);
  for (std::size_t i = 0; i < count; ++i) {
    const plainroot_ui_widget *child{};
    if (plainroot_ui_widget_accessibility_child_at_v1(widget, i, &child) ==
        PLAINROOT_UI_RESULT_OK) {
      if (const auto *found = find_role(child, role, name))
        return found;
    }
  }
  return nullptr;
}

const plainroot_ui_widget *rename_action(const plainroot_ui_widget *row) {
  const auto *actions = find_role(row, PLAINROOT_UI_WIDGET_TREE_ACTION_GROUP);
  return actions ? named_child(actions, "Rename") : nullptr;
}

} // namespace

struct WorkspaceTest {
  Workspace &workspace;
  plainroot_ui_context *ui;
  plainroot_ui_rect_v1 bounds{sizeof(bounds), 0, 0, 1366, 768};

  void layout() {
    const auto laid_out = plainroot_ui_context_layout_v1(ui, &bounds);
    if (laid_out != PLAINROOT_UI_RESULT_OK)
      std::cerr << "layout result " << laid_out << " at " << bounds.width << "×"
                << bounds.height << '\n';
    check(laid_out == PLAINROOT_UI_RESULT_OK, "layout workspace");
    const std::unique_ptr<plainroot_render_command_list_v2,
                          decltype(&plainroot_render_command_list_v2_destroy)>
        commands(plainroot_render_command_list_v2_create(),
                 plainroot_render_command_list_v2_destroy);
    const auto emitted = plainroot_ui_context_emit_v1(ui, commands.get());
    if (emitted != PLAINROOT_UI_RESULT_OK)
      std::cerr << "emit result " << emitted << " at " << bounds.width << "×"
                << bounds.height << ", modal " << bool(workspace.form_) << '\n';
    check(commands && emitted == PLAINROOT_UI_RESULT_OK, "emit workspace");
    check(plainroot_render_command_list_v2_count(commands.get()) > 10,
          "visible workspace");
  }

  void size(std::uint32_t width, std::uint32_t height) {
    workspace.resize(width);
    bounds.width = static_cast<float>(width);
    bounds.height = static_cast<float>(height);
    layout();
  }

  plainroot_ui_rect_v1 visual_bounds(const plainroot_ui_widget *widget) {
    check(widget != nullptr, "pointer target exists");
    plainroot_ui_rect_v1 item{};
    item.struct_size = sizeof(item);
    check(plainroot_ui_widget_visual_bounds_v1(widget, &item) ==
                  PLAINROOT_UI_RESULT_OK &&
              item.width > 0 && item.height > 0,
          "pointer target has bounds");
    return item;
  }

  const plainroot_ui_widget *in_more(const plainroot_ui_widget *widget) {
    if (workspace.compact_ && widget == workspace.undo_)
      return workspace.undo_item_;
    if (workspace.compact_ && widget == workspace.redo_)
      return workspace.redo_item_;
    if (widget == workspace.problems_ || widget == workspace.proposals_action_ ||
        widget == workspace.reset_panes_action_)
      return widget;
    return nullptr;
  }

  void click(const plainroot_ui_widget *widget) {
    if (const auto *item = in_more(widget)) {
      click(workspace.more_action_);
      if (item == workspace.reset_panes_action_)
        click(workspace.view_item_);
      widget = item;
    }
    layout();
    const auto item = visual_bounds(widget);
    const auto x = item.x + item.width / 2;
    const auto y = item.y + item.height / 2;
    event(ui, PLAINROOT_UI_EVENT_POINTER_MOVE, 0, x, y);
    event(ui, PLAINROOT_UI_EVENT_POINTER_DOWN, 0, x, y);
    event(ui, PLAINROOT_UI_EVENT_POINTER_UP, 0, x, y);
  }

  void key(std::uint32_t id, std::uint32_t modifiers = 0) {
    event(ui, PLAINROOT_UI_EVENT_KEY_DOWN, id, 0, 0, modifiers);
    event(ui, PLAINROOT_UI_EVENT_KEY_UP, id, 0, 0, modifiers);
  }

  void activate(const plainroot_ui_widget *widget) {
    if (const auto *item = in_more(widget)) {
      tab_to(workspace.more_action_);
      key(PLAINROOT_UI_KEY_ENTER);
      if (item == workspace.reset_panes_action_) {
        focus_menu_item(workspace.view_item_);
        key(PLAINROOT_UI_KEY_ENTER);
      }
      focus_menu_item(item);
      key(PLAINROOT_UI_KEY_ENTER);
      return;
    }
    tab_to(widget);
    key(PLAINROOT_UI_KEY_ENTER);
  }

  void focus_menu_item(const plainroot_ui_widget *widget) {
    key(PLAINROOT_UI_KEY_HOME);
    for (int attempt = 0; attempt < 8 && !focused(widget); ++attempt)
      key(PLAINROOT_UI_KEY_DOWN);
    check(focused(widget), "keyboard reaches the action in More");
  }

  void tab_to(const plainroot_ui_widget *widget) {
    check(widget != nullptr, "keyboard target exists");
    layout();
    for (int attempt = 0; attempt < 64 && !focused(widget); ++attempt)
      key(PLAINROOT_UI_KEY_TAB);
    check(focused(widget), "keyboard reaches target by Tab");
  }

  void focus_model_row(Id id) {
    if (!workspace.model_visible_)
      activate(workspace.model_action_);
    tab_to(workspace.tree_);
    key(PLAINROOT_UI_KEY_HOME);
    for (int attempt = 0; attempt < 16 && !navigator_focused(id); ++attempt)
      key(PLAINROOT_UI_KEY_DOWN);
    check(navigator_focused(id), "keyboard navigation focuses the model row");
  }

  void select_reader() {
    focus_model_row(1);
    key(PLAINROOT_UI_KEY_ENTER);
    check(workspace.selected_ == 1, "keyboard selected Reader from model tree");
  }

  bool navigator_focused(std::uint64_t id) const {
    plainroot_ui_tree_node_info_v1 row{};
    row.struct_size = sizeof(row);
    return plainroot_ui_tree_get_node_info_v1(workspace.tree_, id, &row) ==
               PLAINROOT_UI_RESULT_OK &&
           row.focused && focused(workspace.tree_);
  }

  void add_from_keyboard(int menu_steps) {
    activate(named_child(workspace.toolbar_, _("Add")));
    key(PLAINROOT_UI_KEY_HOME);
    for (int i = 0; i < menu_steps; ++i)
      key(PLAINROOT_UI_KEY_DOWN);
    key(PLAINROOT_UI_KEY_ENTER);
  }

  void add_from_pointer(std::string_view name) {
    click(named_child(workspace.toolbar_, _("Add")));
    const auto *menu = workspace.profile_add_menu();
    std::uint32_t open{};
    check(plainroot_ui_menu_get_open_v1(menu, &open) ==
                  PLAINROOT_UI_RESULT_OK &&
              open,
          "click opens the Add menu");
    click(named_child(menu, name));
  }

  void enter(plainroot_ui_widget *widget, std::string_view value) {
    tab_to(widget);
    key(PLAINROOT_UI_KEY_SELECT_ALL);
    if (value.empty()) {
      key(PLAINROOT_UI_KEY_BACKSPACE);
      return;
    }
    check(plainroot_ui_context_insert_text_v1(ui, value.data(), value.size()) ==
              PLAINROOT_UI_RESULT_OK,
          "enter text in focused field");
  }

  void verify_view_navigation() {
    const auto &document = workspace.document_;
    const auto revision = document.revision();
    const auto bytes = encode(document.model());
    const auto close = [](Point a, Point b) {
      return std::hypot(a.x - b.x, a.y - b.y) < 0.001;
    };
    workspace.select(4, false);
    workspace.zoom_in();
    workspace.canvas_.pan({75, 40});
    const auto context_center = workspace.canvas_.near_center();
    workspace.canvas_.pan({25, 0});
    const auto context_panned = workspace.canvas_.near_center();
    workspace.canvas_.pan({-25, 0});
    activate(workspace.find_in_views_);
    check(workspace.form_ && workspace.form_->choices[0].size() == 1 &&
              workspace.form_->choice(0) == 9,
          "view finder lists only views containing the selected item");
    activate(workspace.form_->confirmation);
    layout();
    check(workspace.view_ == 9 && workspace.selected_ == 4 &&
              focused(workspace.canvas_.widget()),
          "opening a matching view retains selection and focuses the canvas");
    const auto storage = workspace.canvas_.near_center();
    check(std::abs(storage.x - 380) < 0.001 && storage.y > 275 &&
              storage.y < 370,
          "first visit reveals Note storage after fitting");
    workspace.zoom_out();
    workspace.canvas_.pan({40, -55});
    const auto container_center = workspace.canvas_.near_center();
    size(768, 1024);
    workspace.set_view(8);
    layout();
    check(workspace.selected_ == 4 &&
              close(workspace.canvas_.near_center(), context_center),
          "returning to the context view preserves pan and selection at a new "
          "size");
    workspace.canvas_.pan({25, 0});
    check(close(workspace.canvas_.near_center(), context_panned),
          "returning to the context view preserves zoom");
    workspace.canvas_.pan({-25, 0});
    workspace.set_view(9);
    layout();
    check(close(workspace.canvas_.near_center(), container_center),
          "the container view retains its own camera");
    size(390, 844);
    workspace.select(5, false);
    if (!workspace.inspector_visible_)
      click(named_child(workspace.toolbar_, "Inspector"));
    click(workspace.find_in_views_);
    check(workspace.form_ && workspace.form_->choice(0) == 8,
          "the compact inspector can find a relationship in another view");
    click(workspace.form_->confirmation);
    layout();
    check(workspace.view_ == 8 && workspace.selected_ == 5 &&
              !workspace.inspector_visible_ &&
              focused(workspace.canvas_.widget()),
          "a compact pointer jump reveals the relationship and focuses the "
          "canvas");
    size(1366, 768);
    workspace.fit();
    layout();
    check(revision == document.revision() && bytes == encode(document.model()),
          "navigation leaves the revision and native document unchanged");
  }

  void verify_compact_delete() {
    const auto bytes = encode(workspace.document_.model());
    size(390, 844);
    workspace.select(4, false);
    if (!workspace.inspector_visible_)
      click(named_child(workspace.toolbar_, "Inspector"));
    click(workspace.delete_);
    check(workspace.form_ != nullptr, "compact deletion asks for confirmation");
    click(workspace.form_->confirmation);
    layout();
    check(workspace.model_visible_ && !workspace.inspector_visible_ &&
              navigator_focused(2),
          "when there is no next sibling, deletion focuses the parent");
    click(workspace.undo_);
    check(bytes == encode(workspace.document_.model()),
          "compact undo restores the full model");
    size(1366, 768);
  }

  std::string_view impact_text() {
    check(workspace.form_ != nullptr, "deletion opens confirmation");
    const auto *body =
        find_role(workspace.form_->root, PLAINROOT_UI_WIDGET_RICH_TEXT);
    check(body != nullptr, "the impact is exposed in the semantic tree");
    const auto info = semantics(body);
    return {info.name_utf8, info.name_length};
  }

  void verify_delete_impact() {
    const auto &doc = workspace.document_;
    const auto baseline = encode(doc.model());
    const auto revision = doc.revision();
    size(768, 1024);
    workspace.select(2, false);
    if (!workspace.inspector_visible_)
      activate(named_child(workspace.toolbar_, "Inspector"));
    activate(workspace.delete_);
    const auto preview = impact_text();
    check(
        preview.find("Elements to delete (3)") != std::string_view::npos &&
            preview.find("Notes service #2") != std::string_view::npos &&
            preview.find("Note storage #4") != std::string_view::npos &&
            preview.find("Relationships to delete (3)") !=
                std::string_view::npos &&
            preview.find("Views to delete (2)") != std::string_view::npos &&
            preview.find("Notes service containers #9") !=
                std::string_view::npos &&
            preview.find("Views to update") == std::string_view::npos,
        "a system deletion names containers, relationships and removed views");
    check(doc.revision() == revision && encode(doc.model()) == baseline,
          "opening the confirmation does not edit the model");
    key(PLAINROOT_UI_KEY_ESCAPE);
    check(!workspace.form_ && focused(workspace.delete_),
          "cancel returns focus to the deletion action");
    activate(workspace.delete_);
    check(workspace.apply(RenameElement{1, "Edited in the meantime"}),
          "simulate an edit after the impact was read");
    const auto changed = encode(doc.model());
    activate(workspace.form_->confirmation);
    check(workspace.form_ && encode(doc.model()) == changed &&
              doc.model().elements.contains(2),
          "confirmation stops if the reviewed revision has changed");
    key(PLAINROOT_UI_KEY_ESCAPE);
    activate(workspace.undo_);
    check(encode(doc.model()) == baseline,
          "the intervening change remains independently undoable");
    std::string long_name = "Storage";
    for (int i = 0; i < 28; ++i)
      long_name += " associated data";
    check(workspace.apply(RenameElement{4, std::move(long_name)}),
          "use a long model name in the impact report");
    size(390, 844);
    if (!workspace.inspector_visible_)
      activate(named_child(workspace.toolbar_, "Inspector"));
    activate(workspace.delete_);
    const auto *summary =
        find_role(workspace.form_->root, PLAINROOT_UI_WIDGET_RICH_TEXT);
    const auto *scroll =
        find_role(workspace.form_->root, PLAINROOT_UI_WIDGET_SCROLL_AREA);
    check(summary && scroll, "long confirmation uses a scrollable report");
    tab_to(summary);
    key(PLAINROOT_UI_KEY_PAGE_DOWN);
    float x{}, y{};
    check(plainroot_ui_scroll_area_get_offset_v1(scroll, &x, &y) ==
                  PLAINROOT_UI_RESULT_OK &&
              y > 0,
          "read lower impact sections using the keyboard");
    key(PLAINROOT_UI_KEY_ESCAPE);
    activate(workspace.undo_);
    check(encode(doc.model()) == baseline, "restore the original fixture");
    size(1366, 768);
  }

  void verify_route_editing() {
    const auto &doc = workspace.document_;
    const auto baseline = encode(doc.model());
    const auto other_view = doc.next_id();
    auto comparison = doc.model().views.at(8);
    comparison.title = "Comparison context";
    check(workspace.apply(PutView{other_view, comparison}),
          "use one relationship in two views");
    const auto before = encode(doc.model());
    const auto active_route = [&]() -> const Route & {
      return doc.model().views.at(8).routes.at(5);
    };
    const auto original_route = active_route();
    const auto original_relationship = doc.model().relationships.at(5);
    workspace.select(5, false);

    size(390, 844);
    if (!workspace.inspector_visible_)
      click(named_child(workspace.toolbar_, "Inspector"));
    click(workspace.route_);
    check(workspace.form_ && workspace.form_->choices[0].size() == 2 &&
              workspace.form_->choices[0][0].name == "Add bend",
          "click the route action for an automatic connector");
    click(workspace.form_->confirmation);
    check(workspace.form_ && workspace.form_->controls.size() == 2,
          "open bend coordinates without dragging");
    check(std::stod(workspace.form_->get(0)) > 212 &&
              std::stod(workspace.form_->get(0)) < 320 &&
              std::stod(workspace.form_->get(1)) > 110,
          "the default bend lies on the visible connector between cards");
    enter(workspace.form_->controls[0], "2000000");
    enter(workspace.form_->controls[1], "-19.5");
    const auto revision = doc.revision();
    click(workspace.form_->confirmation);
    check(workspace.form_ && workspace.issue_ &&
              workspace.issue_->problem == Problem::invalid_position &&
              doc.revision() == revision && encode(doc.model()) == before,
          "reject an out-of-range bend before altering the route or history");
    enter(workspace.form_->controls[0], "140.25");
    click(workspace.form_->confirmation);
    check(!workspace.form_ && focused(workspace.route_) &&
              active_route().bends == std::vector<Point>{{140.25, -19.5}},
          "add one bend by coordinates and restore focus to the route action");

    size(768, 1024);
    if (!workspace.inspector_visible_)
      activate(named_child(workspace.toolbar_, "Inspector"));
    activate(workspace.route_);
    check(workspace.form_ && workspace.form_->choice(0) == 1,
          "keyboard opens the editor at the first bend");
    activate(workspace.form_->confirmation);
    check(workspace.form_ && workspace.form_->get(0) == "140.25",
          "edit an existing bend using its current coordinate");
    enter(workspace.form_->controls[0], "171");
    activate(workspace.form_->confirmation);
    check(active_route().bends == std::vector<Point>{{171, -19.5}},
          "keyboard moves the selected bend");

    size(1366, 768);
    click(workspace.route_);
    check(workspace.form_ && workspace.form_->controls.size() == 1,
          "route chooser is visible at the wide size");
    auto *positions = workspace.form_->controls[0];
    click(positions);
    click(named_child(positions, "Label offset"));
    click(workspace.form_->confirmation);
    check(workspace.form_ && workspace.form_->get(1) == "-14",
          "label offset opens with the saved values");
    enter(workspace.form_->controls[0], "12");
    enter(workspace.form_->controls[1], "24");
    click(workspace.form_->confirmation);
    const auto edited = encode(doc.model());
    check(active_route().label_offset == Point{12, 24} && edited &&
              decode(*edited) == doc.model(),
          "save label offsets and bends in the native format");
    check(doc.model().views.at(other_view) == comparison &&
              doc.model().relationships.at(5) == original_relationship,
          "route edits preserve the shared relationship and the other view");

    activate(workspace.route_);
    activate(workspace.form_->confirmation);
    check(workspace.form_ && !workspace.form_->alternates.empty(),
          "editing a bend offers removal");
    tab_to(workspace.form_->confirmation);
    key(PLAINROOT_UI_KEY_TAB, PLAINROOT_UI_MODIFIER_SHIFT);
    key(PLAINROOT_UI_KEY_ENTER);
    check(!workspace.form_ && active_route().bends.empty() &&
              active_route().label_offset == Point{12, 24},
          "remove a bend by keyboard while retaining its label offset");
    activate(workspace.undo_);
    check(encode(doc.model()) == edited, "undo restores the removed bend");
    activate(workspace.redo_);
    check(active_route().bends.empty(), "redo removes the bend again");
    for (int i = 0; i < 4; ++i)
      activate(workspace.undo_);
    check(active_route() == original_route && encode(doc.model()) == before,
          "all four route edits have independent undo steps");
    activate(workspace.undo_);
    check(encode(doc.model()) == baseline,
          "undo comparison-view setup and restore the original fixture");
  }

  void verify_model_row_actions() {
    const auto &document = workspace.document_;
    const auto baseline = encode(document.model());
    const auto *tree = workspace.tree_;
    size(390, 844);
    workspace.select(1, false);
    if (!workspace.model_visible_)
      activate(named_child(workspace.toolbar_, "Model & Views"));
    focus_model_row(5);
    const auto *relationship =
        find_role(tree, PLAINROOT_UI_WIDGET_TREE_ITEM, "Manages notes");
    check(relationship, "relationship retains its verb as the row name");
    const auto info = semantics(relationship);
    const std::string_view endpoints(info.description_utf8,
                                     info.description_length);
    check(endpoints == "Source\nReader #1\n\nTarget\nNotes service #2",
          "row semantics describe source and target with stable identity");
    const auto *rename = rename_action(relationship);
    key(PLAINROOT_UI_KEY_F2);
    check(rename && focused(rename) && !workspace.form_,
          "F2 enters rename action mode on the focused relationship");
    key(PLAINROOT_UI_KEY_ENTER);
    check(workspace.form_ && workspace.form_->get(0) == "Manages notes" &&
              workspace.selected_ == 1 && workspace.model_visible_,
          "the row action opens the focused item while preserving selection");
    enter(workspace.form_->controls[0], "Organizes notes");
    activate(workspace.form_->confirmation);
    check(!workspace.form_ && navigator_focused(5) &&
              document.model().relationships.at(5).label == "Organizes notes",
          "rename the relationship and return focus to its row");
    click(workspace.undo_);
    check(encode(document.model()) == baseline,
          "undo restores the verb, endpoints, and layouts");

    size(768, 1024);
    focus_model_row(9);
    key(PLAINROOT_UI_KEY_F2);
    key(PLAINROOT_UI_KEY_ENTER);
    check(workspace.form_ &&
              workspace.form_->get(0) == "Notes service containers",
          "keyboard rename is also available for a diagram title");
    enter(workspace.form_->controls[0], "Application and storage");
    activate(workspace.form_->confirmation);
    check(workspace.view_ == 8 && navigator_focused(9) &&
              document.model().views.at(9).title == "Application and storage",
          "rename another diagram without switching the active one");
    activate(workspace.undo_);

    size(1366, 768);
    const auto *person =
        find_role(tree, PLAINROOT_UI_WIDGET_TREE_ITEM, "Reader");
    check(person, "the model navigator includes the Reader");
    click(rename_action(person));
    check(workspace.form_ && workspace.form_->get(0) == "Reader",
          "the same action opens a person rename with a click");
    enter(workspace.form_->controls[0], "Subscriber");
    click(workspace.form_->confirmation);
    workspace.select(5, false);
    layout();
    const auto inspector = semantics(workspace.endpoints_);
    check(std::string_view(inspector.name_utf8, inspector.name_length) ==
              "Source\nSubscriber #1\n\nTarget\nNotes service #2",
          "the inspector exposes the renamed endpoint while keeping its ID");
    activate(workspace.undo_);
    check(encode(document.model()) == baseline,
          "undo restores the original shared model");
  }

  void verify_view_filter() {
    const auto &document = workspace.document_;
    const auto revision = document.revision();
    const auto baseline = encode(document.model());
    const auto selected = [&] {
      const auto info = semantics(workspace.view_filter_);
      check(info.role == PLAINROOT_UI_WIDGET_CHIP &&
                std::string_view(info.name_utf8, info.name_length) ==
                    "In this view",
            "the view scope has a named filter chip");
      return (info.state & PLAINROOT_UI_WIDGET_STATE_CHECKED) != 0;
    };

    size(390, 844);
    if (!workspace.model_visible_)
      click(named_child(workspace.toolbar_, "Model & Views"));
    check(!selected() && workspace.tree_nodes_.contains(9),
          "the navigator initially includes all diagrams");
    click(workspace.view_filter_);
    check(selected() && workspace.tree_nodes_.contains(5) &&
              !workspace.tree_nodes_.contains(6) &&
              !workspace.tree_nodes_.contains(9),
          "the context filter includes only placed items and visible routes");
    enter(workspace.search_, "mANAGES");
    check(workspace.tree_nodes_.size() == 2 &&
              workspace.tree_nodes_.contains(5),
          "find the visible relationship by verb");
    layout();
    click(find_role(workspace.tree_, PLAINROOT_UI_WIDGET_TREE_ITEM,
                    "Manages notes"));
    check(workspace.selected_ == 5 && !workspace.model_visible_ &&
              focused(workspace.canvas_.widget()),
          "one click reveals the relationship and focuses the compact canvas");

    size(768, 1024);
    workspace.set_view(9);
    check(selected() && workspace.tree_nodes_.empty(),
          "switching views keeps the filter and reapplies shared search");
    if (!workspace.model_visible_)
      click(workspace.model_action_);
    layout();
    const auto empty = semantics(workspace.navigation_empty_);
    check(std::string_view(empty.name_utf8, empty.name_length) ==
              "No matching items",
          "an empty scoped search gives readable feedback");
    enter(workspace.search_, "container");
    check(workspace.tree_nodes_.contains(3) &&
              workspace.tree_nodes_.contains(4) &&
              !workspace.tree_nodes_.contains(2),
          "a scoped type search finds containers without an unplaced parent");
    enter(workspace.search_, "STORAGE");
    check(workspace.tree_nodes_.contains(4) &&
              workspace.tree_nodes_.contains(7),
          "scoped search matches an element and the visible relationship to it");
    focus_model_row(7);
    key(PLAINROOT_UI_KEY_ENTER);
    check(workspace.selected_ == 7 && navigator_focused(7),
          "keyboard activation reveals a route without leaving the tablet tree");

    size(1366, 768);
    activate(workspace.view_filter_);
    check(!selected() && workspace.tree_nodes_.contains(2) &&
              workspace.tree_parents_.at(4) == 2,
          "clearing the scope restores the matched container's ancestor");
    enter(workspace.search_, "");
    focus_model_row(2);
    key(PLAINROOT_UI_KEY_LEFT);
    const auto system_expanded = [&] {
      plainroot_ui_tree_node_info_v1 node{};
      node.struct_size = sizeof(node);
      check(plainroot_ui_tree_get_node_info_v1(workspace.tree_, 2, &node) ==
                PLAINROOT_UI_RESULT_OK,
            "read system expansion state");
      return node.expanded != 0;
    };
    check(!system_expanded(), "the unfiltered branch starts collapsed");
    enter(workspace.search_, "storage");
    check(system_expanded(), "search expands the matching item's ancestor");
    enter(workspace.search_, "");
    check(!system_expanded(), "clearing search restores the prior expansion");
    focus_model_row(2);
    key(PLAINROOT_UI_KEY_RIGHT);
    workspace.set_view(8);
    check(document.revision() == revision && encode(document.model()) == baseline,
          "scoped search, selection, and reveal leave the document untouched");
  }

  void verify_shared_edit_scope() {
    auto &document = workspace.document_;
    const auto baseline = encode(document.model());
    const auto revision = document.revision();
    const auto report = [&] {
      check(workspace.form_ != nullptr, "shared edit opens a dialog");
      const auto *body =
          find_role(workspace.form_->root, PLAINROOT_UI_WIDGET_RICH_TEXT);
      check(body != nullptr, "scope is in the dialog's semantic tree");
      const auto info = semantics(body);
      return std::string_view(info.name_utf8, info.name_length);
    };

    size(390, 844);
    if (!workspace.inspector_visible_)
      click(named_child(workspace.toolbar_, "Inspector"));
    workspace.select(1, false);
    click(workspace.edit_);
    const auto person = report();
    check(person.find("Changes apply to the shared model.") != person.npos &&
              person.find("Notes service system context #8") != person.npos &&
              person.find("Notes service containers #9") != person.npos &&
              focused(workspace.form_->controls.front()),
          "the property dialog names both Reader views with input focus");
    key(PLAINROOT_UI_KEY_ESCAPE);
    check(focused(workspace.edit_), "cancel returns to Edit properties");
    check(document.revision() == revision && encode(document.model()) == baseline,
          "opening and canceling a shared edit preserves the document");

    size(768, 1024);
    focus_model_row(2);
    key(PLAINROOT_UI_KEY_F2);
    key(PLAINROOT_UI_KEY_ENTER);
    const auto system = report();
    check(system.find("Notes service system context #8") != system.npos &&
              system.find("Notes service containers #9") != system.npos &&
              !document.model().views.at(9).placements.contains(2),
          "the system's rename includes the view where it owns the boundary");
    key(PLAINROOT_UI_KEY_ESCAPE);
    check(navigator_focused(2) ||
              focused(rename_action(find_role(workspace.tree_,
                                              PLAINROOT_UI_WIDGET_TREE_ITEM,
                                              "Notes service"))),
          "the rename dialog returns focus to the invoking row or action");

    size(1366, 768);
    workspace.select(5, false);
    activate(workspace.edit_);
    const auto relationship = report();
    check(relationship.find("Notes service system context #8") !=
                  relationship.npos &&
              relationship.find("Notes service containers #9") ==
                  relationship.npos,
          "a relationship edit lists its routed view only");
    key(PLAINROOT_UI_KEY_ESCAPE);

    const Id unplaced_id = document.next_id();
    const Element unplaced{ElementKind::person, 0, "Unplaced reader", "", ""};
    std::vector<Command> setup{PutElement{unplaced_id, unplaced}};
    const auto context = document.model().views.at(8);
    for (Id offset = 1; offset <= 24; ++offset) {
      auto view = context;
      view.title = "Study copy\nwith a duplicate title";
      setup.emplace_back(PutView{unplaced_id + offset, std::move(view)});
    }
    check(workspace.apply(setup), "prepare unplaced item and long view list");
    workspace.select(unplaced_id, false);
    activate(workspace.edit_);
    check(report().find("No views currently use this item.") !=
              std::string_view::npos,
          "the dialog still explains the shared scope for a hidden item");
    key(PLAINROOT_UI_KEY_ESCAPE);

    size(390, 844);
    if (!workspace.inspector_visible_)
      click(named_child(workspace.toolbar_, "Inspector"));
    workspace.select(1, false);
    click(workspace.edit_);
    const auto last_id = unplaced_id + 24;
    check(report().find("Study copy with a duplicate title #" +
                        std::to_string(last_id)) != std::string_view::npos,
          "all view names remain available and duplicate titles carry IDs");
    const auto *scope =
        find_role(workspace.form_->root, PLAINROOT_UI_WIDGET_RICH_TEXT);
    const auto *scroll =
        find_role(workspace.form_->root, PLAINROOT_UI_WIDGET_SCROLL_AREA);
    tab_to(scope);
    key(PLAINROOT_UI_KEY_PAGE_DOWN);
    float x{}, y{};
    check(plainroot_ui_scroll_area_get_offset_v1(scroll, &x, &y) ==
                  PLAINROOT_UI_RESULT_OK &&
              y > 0,
          "the long scope list scrolls by keyboard from the compact editor");
    check(workspace.apply(RemovePlacement{last_id, 1}),
          "simulate a layout change while the scope is visible");
    const auto changed = encode(document.model());
    enter(workspace.form_->controls.front(), "Stale rename");
    activate(workspace.form_->confirmation);
    check(workspace.form_ && encode(document.model()) == changed &&
              document.model().elements.at(1).name == "Reader",
          "a changed revision prevents application of the reviewed edit");
    key(PLAINROOT_UI_KEY_ESCAPE);
    activate(workspace.undo_);
    activate(workspace.undo_);
    check(encode(document.model()) == baseline,
          "undo restores the model after the intervening edit and setup");
    size(1366, 768);
  }

  void verify_pane_sizes() {
    const auto revision = workspace.document_.revision();
    const auto bytes = encode(workspace.document_.model());
    size(1366, 768);
    const auto original_nav = visual_bounds(workspace.navigator_);
    const auto original_inspector = visual_bounds(workspace.inspector_);
    const auto surface = visual_bounds(workspace.surface_);
    const bool rtl = original_nav.x > surface.x;
    const auto *nav_split = workspace.navigator_split_;
    const auto *inspector_split = workspace.inspector_split_;
    check(std::string_view(semantics(nav_split).name_utf8) ==
                  "Resize navigator" &&
              std::string_view(semantics(inspector_split).name_utf8) ==
                  "Resize inspector",
          "both keyboard-operable dividers have semantic names");
    const auto x = rtl ? (surface.x + surface.width + original_nav.x) / 2
                       : (original_nav.x + original_nav.width + surface.x) / 2;
    const auto y = surface.y + surface.height / 2;
    const auto moved = x + (rtl ? -78.0f : 78.0f);
    workspace.canvas_.pan({71, -23});
    workspace.zoom_in();
    const auto center = workspace.canvas_.near_center();
    event(ui, PLAINROOT_UI_EVENT_POINTER_MOVE, 0, x, y);
    event(ui, PLAINROOT_UI_EVENT_POINTER_DOWN, 0, x, y);
    event(ui, PLAINROOT_UI_EVENT_POINTER_MOVE, 0, moved, y);
    event(ui, PLAINROOT_UI_EVENT_POINTER_UP, 0, moved, y);
    layout();
    const auto expanded_nav = visual_bounds(workspace.navigator_);
    check(expanded_nav.width > original_nav.width + 60,
          "drag the navigator divider in either direction");
    const auto before_key = visual_bounds(workspace.inspector_);
    tab_to(inspector_split);
    key(rtl ? PLAINROOT_UI_KEY_RIGHT : PLAINROOT_UI_KEY_LEFT);
    for (int i = 0; i < 3; ++i)
      key(rtl ? PLAINROOT_UI_KEY_RIGHT : PLAINROOT_UI_KEY_LEFT);
    layout();
    const auto expanded_inspector = visual_bounds(workspace.inspector_);
    check(expanded_inspector.width > before_key.width + 18 &&
              visual_bounds(workspace.surface_).width >= 344,
          "keyboard resizes the inspector and preserves canvas space");

    focus_model_row(1);
    size(768, 1024);
    check(!workspace.panes_split_ && navigator_focused(1),
          "tablet uses a single supporting pane and retains navigator focus");
    size(1366, 768);
    check(workspace.panes_split_ && navigator_focused(1) &&
              visual_bounds(workspace.navigator_).width == expanded_nav.width &&
              visual_bounds(workspace.inspector_).width ==
                  expanded_inspector.width,
          "returning to wide restores divider sizes and the focused row");
    const auto new_center = workspace.canvas_.near_center();
    check(std::hypot(center.x - new_center.x, center.y - new_center.y) < 0.001,
          "pane sizes and responsive layout preserve the diagram center");
    size(390, 844);
    check(!workspace.panes_split_ &&
              visual_bounds(workspace.surface_).width == 390,
          "phone opens the full-width canvas");
    size(1366, 768);
    activate(workspace.reset_panes_action_);
    layout();
    check(visual_bounds(workspace.navigator_).width == original_nav.width &&
              visual_bounds(workspace.inspector_).width ==
                  original_inspector.width,
          "reset restores both original widths");
    check(revision == workspace.document_.revision() &&
              bytes == encode(workspace.document_.model()),
          "workspace adjustment leaves the model and history unchanged");
    workspace.fit();
    layout();
  }

  void verify_header() {
    const auto baseline = encode(workspace.document_.model());
    size(1366, 768);
    check(workspace.apply(RenameElement{1, "Header check"}), "enable Undo");
    tab_to(workspace.undo_);
    size(390, 844);
    const auto *add = named_child(workspace.toolbar_, "Add");
    const auto first = visual_bounds(add);
    for (const auto *action : {workspace.model_action_, workspace.inspector_action_,
                               workspace.more_action_}) {
      const auto target = visual_bounds(action);
      check(target.y == first.y && target.x >= 0 &&
                target.x + target.width <= bounds.width,
            "compact header keeps the pane controls and More on the Add row");
    }
    check(focused(workspace.more_action_),
          "focus follows Undo into More when the header narrows");
    key(PLAINROOT_UI_KEY_ENTER);
    focus_menu_item(workspace.undo_item_);
    size(768, 1024);
    std::uint32_t open{};
    check(plainroot_ui_menu_get_open_v1(workspace.more_menu_, &open) ==
                  PLAINROOT_UI_RESULT_OK && !open && focused(workspace.more_action_),
          "resize dismisses the old menu and restores a visible focus target");
    size(390, 844);
    activate(workspace.undo_);
    check(encode(workspace.document_.model()) == baseline,
          "Undo in More invokes the same document command");

    click(workspace.inspector_action_);
    size(768, 1024);
    check((semantics(workspace.inspector_action_).state &
           PLAINROOT_UI_WIDGET_STATE_CHECKED) && !workspace.model_visible_,
          "the narrow inspector remains chosen at tablet width");
    size(1366, 768);
    click(workspace.model_action_);
    size(390, 844);
    check(workspace.inspector_visible_ && !workspace.model_visible_,
          "phone restores the chosen inspector after leaving a wide workspace");
    size(1366, 768);
    check(!workspace.model_visible_ && workspace.inspector_visible_,
          "wide workspace restores its own pane choices");
    click(workspace.model_action_);
    workspace.narrow_pane_.reset();
  }

  void verify_scale_layouts() {
    size(390, 844);
    if (!workspace.model_visible_)
      click(named_child(workspace.toolbar_, "Model & Views"));
    check(workspace.page_count_ > 1, "scale fixtures have multiple pages");
    activate(workspace.next_page_);
    check(workspace.page_index_ == 1, "page forward at the phone size");
    size(768, 1024);
    check(workspace.page_index_ == 1, "retain the model page at tablet size");
    activate(workspace.previous_page_);
    check(workspace.page_index_ == 0, "page backward at the tablet size");
    size(1050, 768);
    check(workspace.panes_split_, "enable dividers at the wide breakpoint");
    size(1366, 768);
    plainroot_ui_split_pane_set_ratio_v1(workspace.navigator_split_, 0);
    layout();
    const auto nav = visual_bounds(workspace.navigator_);
    const auto next = visual_bounds(workspace.next_page_);
    check(nav.width >= 244 && next.x >= nav.x &&
              next.x + next.width <= nav.x + nav.width + 0.01,
          "page controls fit the narrowest wide navigator");
    activate(workspace.next_page_);
    check(workspace.page_index_ == 1, "page forward after shrinking navigator");
    activate(workspace.view_filter_);
    check(workspace.page_index_ == 0 && workspace.page_count_ > 1,
          "scoping a large tree starts its own paged results at the first page");
    activate(workspace.next_page_);
    check(workspace.page_index_ == 1,
          "both scale fixtures retain paging in the active view filter");
  }

  void verify_appearance() {
    auto &canvas = workspace.canvas_;
    const auto &document = workspace.document_;
    const auto baseline = encode(document.model());
    const auto original_revision = document.revision();
    using Color = std::array<float, 4>;
    const auto luminance = [](const Color &color) {
      const auto linear = [](double component) {
        return component <= 0.04045
                   ? component / 12.92
                   : std::pow((component + 0.055) / 1.055, 2.4);
      };
      return 0.2126 * linear(color[0]) + 0.7152 * linear(color[1]) +
             0.0722 * linear(color[2]);
    };
    const auto ratio = [&](const Color &a, const Color &b) {
      return (std::max(luminance(a), luminance(b)) + 0.05) /
             (std::min(luminance(a), luminance(b)) + 0.05);
    };
    size(1366, 768);
    const auto original_height =
        canvas.scene_.nodes.front().labels.front().box.height;
    for (const auto preset : {PLAINROOT_UI_THEME_LIGHT, PLAINROOT_UI_THEME_DARK,
                              PLAINROOT_UI_THEME_HIGH_CONTRAST}) {
      plainroot_ui_theme_v5 theme{};
      theme.struct_size = sizeof(theme);
      check(plainroot_ui_theme_default_v5(preset, &theme) ==
                PLAINROOT_UI_RESULT_OK,
            "load a Toolkit preset");
      auto &metrics = theme.base.base.base.base;
      metrics.font_size = 24;
      const auto color = [&](std::uint32_t role) {
        Color color{};
        check(plainroot_ui_theme_color_v5(&theme, role, color.data()) ==
                  PLAINROOT_UI_RESULT_OK,
              "resolve a semantic theme role");
        return color;
      };
      check(plainroot_ui_context_set_theme_v5(ui, &theme) ==
                PLAINROOT_UI_RESULT_OK,
            "apply enlarged text and semantic colors");
      workspace.select(5, false);
      size(390, 844);
      size(768, 1024);
      size(1366, 768);
      check(canvas.scene_.nodes.front().labels.front().box.height >
                original_height * 1.4,
            "rebuild diagram label geometry when the UI font grows");
      tab_to(canvas.widget());
      const std::unique_ptr<plainroot_render_command_list_v2,
                            decltype(&plainroot_render_command_list_v2_destroy)>
          commands(plainroot_render_command_list_v2_create(),
                   plainroot_render_command_list_v2_destroy);
      check(commands && canvas.draw(commands.get(), metrics.focus_width),
            "draw the themed canvas and its keyboard focus");
      Color relationship{}, caption{}, focus{};
      const auto count = plainroot_render_command_list_v2_count(commands.get());
      for (std::size_t i = 0; i < count; ++i) {
        plainroot_render_command_v2 command{};
        command.struct_size = sizeof(command);
        check(plainroot_render_command_list_v2_get(commands.get(), i, &command),
              "inspect painted diagram commands");
        if (command.base.type == PLAINROOT_RENDER_COMMAND_POLYLINE)
          std::copy_n(command.base.spectrum + 2, 4, relationship.begin());
        if (command.base.type == PLAINROOT_RENDER_COMMAND_TEXT_LAYOUT)
          std::copy_n(command.base.color, 4, caption.begin());
        if (i == count - 1 &&
            command.base.type == PLAINROOT_RENDER_COMMAND_RECTANGLE)
          std::copy_n(command.base.color, 4, focus.begin());
      }
      const auto surface = color(PLAINROOT_UI_COLOR_SURFACE_V3);
      const auto boundary = color(PLAINROOT_UI_COLOR_SURFACE_CONTAINER_LOW_V3);
      const auto label = color(PLAINROOT_UI_COLOR_SURFACE_CONTAINER_HIGH_V3);
      const auto selected_ratio =
          std::min(ratio(relationship, surface), ratio(relationship, boundary));
      const auto focus_ratio = ratio(focus, surface);
      const auto label_ratio = ratio(caption, label);
      check(relationship[3] > 0 && selected_ratio >= 3,
            "selected connectors meet 3:1 on both diagram surfaces");
      check(focus[3] > 0 && focus_ratio >= 3,
            "canvas keyboard focus meets 3:1 on the diagram surface");
      check(caption[3] > 0 && label_ratio >= 4.5,
            "selected connector captions meet 4.5:1 on their label surface");
      std::cout << "appearance " << preset << " connector=" << selected_ratio
                << " focus=" << focus_ratio << " caption=" << label_ratio
                << '\n';
    }
    plainroot_ui_theme_v5 normal{};
    normal.struct_size = sizeof(normal);
    check(plainroot_ui_theme_default_v5(PLAINROOT_UI_THEME_LIGHT, &normal) ==
                  PLAINROOT_UI_RESULT_OK &&
              plainroot_ui_context_set_theme_v5(ui, &normal) ==
                  PLAINROOT_UI_RESULT_OK,
          "restore default layout appearance");
    workspace.fit();
    layout();
    check(document.revision() == original_revision &&
              encode(document.model()) == baseline,
          "appearance changes leave model bytes and revision unchanged");
  }

  void verify_authoring_warnings() {
    const auto &doc = workspace.document_;
    const auto baseline = encode(doc.model());
    check(workspace.warnings_.empty(), "the complete fixture has no warnings");
    auto application = doc.model().elements.at(3);
    auto storage = doc.model().elements.at(4);
    auto relationship = doc.model().relationships.at(7);
    application.description.clear();
    storage.technology.clear();
    relationship.technology.clear();
    const std::array<Command, 3> changes{
        PutElement{3, application}, PutElement{4, storage},
        PutRelationship{7, relationship}};
    check(workspace.apply(changes) && workspace.warnings_.size() == 3,
          "optional fields produce one warning each");
    const auto incomplete = encode(doc.model());
    const auto revision = doc.revision();
    size(390, 844);
    check(!workspace.apply(MovePlacement{8, 1, {2 * maximum_coordinate, 0}}),
          "an invalid edit is still blocked when authoring warnings exist");
    activate(workspace.problems_);
    const auto *warnings = find_role(workspace.form_->root,
                                     PLAINROOT_UI_WIDGET_BUTTON,
                                     "Authoring warnings");
    activate(warnings);
    const auto *list = workspace.form_->controls.at(0);
    const auto *first = named_child(list, "Add a description · Notes application #3");
    check(first && focused(first) && workspace.form_->choice(0) == 1 &&
              encode(doc.model()) == incomplete && doc.revision() == revision,
          "the phone warning list focuses its first named item without editing");
    activate(workspace.form_->confirmation);
    check(workspace.selected_ == 3 && focused(workspace.form_->controls.at(1)),
          "the warning focuses the exact Description field");
    enter(workspace.form_->controls[1], "Shows and edits notes");
    activate(workspace.form_->confirmation);
    check(workspace.warnings_.size() == 2, "saving the description clears its warning");

    size(768, 1024);
    click(workspace.problems_);
    list = workspace.form_->controls.at(0);
    click(named_child(list, "Specify technology · Reads and saves notes #7"));
    click(workspace.form_->confirmation);
    check(workspace.selected_ == 7 && focused(workspace.form_->controls.at(1)),
          "clicking an inter-container warning focuses relationship Technology");
    enter(workspace.form_->controls[1], "SQL");
    click(workspace.form_->confirmation);
    check(workspace.warnings_ ==
              std::vector{AuthoringWarning{4, AuthoringField::technology}},
          "the relationship correction leaves the storage warning reachable");

    size(1366, 768);
    click(workspace.problems_);
    click(workspace.form_->confirmation);
    check(workspace.selected_ == 4 && focused(workspace.form_->controls.at(2)),
          "the container warning targets its Technology control");
    enter(workspace.form_->controls[2], "SQLite");
    click(workspace.form_->confirmation);
    check(workspace.warnings_.empty() && encode(doc.model()) == baseline,
          "completing the fields restores the canonical document and clears warnings");

    std::vector<Command> more;
    for (Id i = 0; i < 25; ++i)
      more.emplace_back(PutElement{doc.next_id() + i,
                                   {ElementKind::person, 0, "Reader", {}, {}}});
    check(workspace.apply(more), "create a model with several warning pages");
    const auto paged = encode(doc.model());
    size(390, 844);
    activate(workspace.problems_);
    const auto action = [&](std::string_view label) {
      return find_role(workspace.form_->root, PLAINROOT_UI_WIDGET_BUTTON, label);
    };
    layout();
    key(PLAINROOT_UI_KEY_END);
    const auto *scroll =
        find_role(workspace.form_->root, PLAINROOT_UI_WIDGET_SCROLL_AREA);
    float x{}, y{};
    check(workspace.form_->choice(0) == 12 &&
              plainroot_ui_scroll_area_get_offset_v1(scroll, &x, &y) ==
                  PLAINROOT_UI_RESULT_OK &&
              y > 0,
          "keyboard selection scrolls its warning into view");
    activate(action("Next"));
    check(workspace.form_->choices.at(0).size() == 12 &&
              workspace.form_->choice(0) == 13 && action("Previous"),
          "the middle page has both navigation directions");
    click(action("Next"));
    check(workspace.form_->choices.at(0).size() == 1 && !action("Next"),
          "the last warning remains reachable through paging");
    click(action("Previous"));
    check(workspace.form_->choice(0) == 13 && encode(doc.model()) == paged,
          "page navigation leaves the model unchanged");
    key(PLAINROOT_UI_KEY_ESCAPE);
    activate(workspace.undo_);
    check(workspace.warnings_.empty() && encode(doc.model()) == baseline,
          "undo updates warnings to match the restored document");
  }

  void verify_view_labels() {
    const auto &doc = workspace.document_;
    const auto baseline = encode(doc.model());
    const auto text = [](const plainroot_ui_widget *widget) {
      const auto info = semantics(widget);
      return std::string_view(info.name_utf8, info.name_length);
    };
    const auto visible = [](const plainroot_ui_widget *widget) {
      std::uint8_t flag{};
      check(plainroot_ui_widget_get_visible_v1(widget, &flag) ==
                PLAINROOT_UI_RESULT_OK,
            "read legend visibility");
      return flag != 0;
    };
    const auto &nodes = workspace.node_legend_;
    workspace.set_view(8);
    check(text(workspace.view_scope_) == "System context view · Notes service" &&
              visible(nodes[0]) && visible(nodes[1]) && !visible(nodes[2]) &&
              !visible(workspace.boundary_legend_) &&
              visible(workspace.relationship_legend_),
          "context scope and legend identify the visible symbols");
    workspace.set_view(9);
    check(text(workspace.view_scope_) == "Container view · Notes service" &&
              visible(nodes[0]) && !visible(nodes[1]) && visible(nodes[2]) &&
              visible(workspace.boundary_legend_) &&
              visible(workspace.relationship_legend_),
          "a container view distinguishes a system boundary from a system node");

    auto changed = doc.model().views.at(9);
    changed.title = "Storage path";
    const auto external = doc.next_id();
    const std::array<Command, 3> add_external{
        PutElement{external,
                   {ElementKind::system, 0, "Identity service",
                    "Authenticates Reader", {}}},
        PutView{9, std::move(changed)}, PlaceElement{9, external, {600, 70}}};
    check(workspace.apply(add_external), "place an external system in the container view");
    check(text(workspace.title_) == "Storage path" &&
              text(workspace.view_scope_) == "Container view · Notes service" &&
              visible(nodes[1]),
          "the scope survives a custom title and the legend adds the external system");
    const auto check_legend_bounds = [&](int width, int height) {
      size(width, height);
      if (workspace.compact_ && workspace.model_visible_)
        click(workspace.model_action_);
      if (workspace.compact_ && workspace.inspector_visible_)
        click(workspace.inspector_action_);
      layout();
      for (const auto *entry : {nodes[0], nodes[1], nodes[2],
                                workspace.boundary_legend_,
                                workspace.relationship_legend_}) {
        const auto bounds = visual_bounds(entry);
        check(bounds.x >= 0 && bounds.x + bounds.width <= width &&
                  bounds.y + bounds.height <= height,
              "all five legend entries fit at each reference size");
      }
    };
    check_legend_bounds(390, 844);
    check_legend_bounds(768, 1024);
    check_legend_bounds(1366, 768);
    plainroot_ui_theme_v5 theme{};
    theme.struct_size = sizeof(theme);
    check(plainroot_ui_theme_default_v5(PLAINROOT_UI_THEME_LIGHT, &theme) ==
              PLAINROOT_UI_RESULT_OK,
          "load default theme for the legend measurements");
    auto enlarged = theme;
    enlarged.base.base.base.base.font_size = 24;
    check(plainroot_ui_context_set_theme_v5(ui, &enlarged) ==
              PLAINROOT_UI_RESULT_OK,
          "apply enlarged text to the legend");
    check_legend_bounds(390, 844);
    check(plainroot_ui_context_set_theme_v5(ui, &theme) == PLAINROOT_UI_RESULT_OK,
          "restore the default text size");

    const std::array<Command, 3> remove_items{RemovePlacement{9, 1},
                                              RemovePlacement{9, 3},
                                              RemovePlacement{9, 4}};
    check(workspace.apply(remove_items) && visible(nodes[1]) &&
              !visible(nodes[0]) && !visible(nodes[2]) &&
              !visible(workspace.boundary_legend_) &&
              !visible(workspace.relationship_legend_),
          "removing placements drops unused node, boundary, and arrow entries");
    check(workspace.apply(RemovePlacement{9, external}) &&
              !visible(workspace.legend_) && visible(workspace.view_scope_),
          "an empty active diagram still has a scope but no legend");
    for (int i = 0; i < 3; ++i)
      activate(workspace.undo_);
    check(encode(doc.model()) == baseline && visible(workspace.legend_) &&
              visible(workspace.boundary_legend_),
          "undo restores both the view and its legend");
    workspace.set_view(8);
  }

  void verify_document_bar() {
    const auto name_of = [](const plainroot_ui_widget *widget) {
      const auto info = semantics(widget);
      return std::string_view(info.name_utf8, info.name_length);
    };
    const auto name = [&] { return name_of(workspace.document_name_); };
    const auto state = [&] { return name_of(workspace.document_state_); };
    check(name() == "Notes example" && state() == "Unsaved",
          "the bundled example has a visible identity before its first save");
    check(workspace.apply(RenameElement{1, "First saved edit"}) &&
              state() == "Unsaved changes",
          "a manual edit marks the document in the header");
    workspace.status("Proposal received");
    check(state() == "Unsaved changes",
          "transient feedback leaves the document state visible");
    activate(workspace.undo_);
    check(state() == "Unsaved", "undo reaches the clean example baseline");
    activate(workspace.redo_);
    check(state() == "Unsaved changes", "redo restores the dirty state");

    char temporary[] = "/tmp/plainroot-modeler-document-bar.XXXXXX";
    const auto *directory = mkdtemp(temporary);
    check(directory != nullptr, "create a private directory for the save test");
    const std::string filename =
        "Notes אב عربي and a long filename for the document bar.model.json";
    const auto path = std::filesystem::path(directory) / filename;
    workspace.choose_path(true);
    enter(workspace.form_->controls[0], path.string());
    click(workspace.form_->confirmation);
    check(!workspace.form_ && name() == filename && state() == "Saved",
          "save as displays the new file's full name in the semantic tree");
    for (const auto &[width, height] : {std::pair{390, 844}, {768, 1024},
                                       {1366, 768}}) {
      size(width, height);
      const auto title = visual_bounds(workspace.document_name_);
      const auto save = visual_bounds(workspace.save_action_);
      check(name_of(workspace.save_action_) == "Save" && save.x >= 0 &&
                save.x + save.width <= width &&
                (title.x + title.width <= save.x ||
                 save.x + save.width <= title.x),
            "long filenames and Save fit the header at each reference size");
    }

    check(workspace.apply(RenameElement{1, "Direct save edit"}) &&
              state() == "Unsaved changes",
          "the saved document shows a new edit");
    check(!workspace.save((path / "missing").string(), false) &&
              name() == filename && state() == "Unsaved changes",
          "a failed save preserves the document identity and dirty state");
    click(workspace.save_action_);
    const auto reopened = read_model(path.string());
    check(reopened && reopened->elements.at(1).name == "Direct save edit" &&
              name() == filename && state() == "Saved",
          "direct Save writes edited bytes and clears the dirty state");

    auto external = *reopened;
    external.elements.at(2).name = "External change";
    check(write_model(path.string(), external, true).has_value() &&
              workspace.apply(RenameElement{1, "Local draft"}),
          "make independent edits on disk and in the workspace");
    click(workspace.save_action_);
    check(read_model(path.string()) == external && state() == "Unsaved changes" &&
              workspace.document_.model().elements.at(1).name == "Local draft" &&
              name_of(workspace.status_) == "The file changed on disk. Your edits are still open.",
          "Save preserves an external change and keeps the local draft open");
    const auto copy = path.parent_path() / "draft.model.json";
    workspace.choose_path(true);
    enter(workspace.form_->controls[0], copy.string());
    click(workspace.form_->confirmation);
    check(!workspace.form_ && read_model(copy.string()) == workspace.document_.model() &&
              read_model(path.string()) == external && state() == "Saved",
          "Save as can write the draft to a separate file after a conflict");

    activate(workspace.file_action_);
    key(PLAINROOT_UI_KEY_HOME);
    key(PLAINROOT_UI_KEY_ENTER);
    check(name() == "Untitled model" && state() == "Unsaved",
          "New in the header's File menu resets the name and file state");
    check(workspace.load(path.string()) && name() == filename &&
              state() == "Saved",
          "reopen restores the persisted document identity");
    const auto raw_path = path.parent_path() / "Notes \xff.model.json";
    std::filesystem::rename(path, raw_path);
    check(workspace.load(raw_path.string()) && name() == "Notes �.model.json" &&
              workspace.path_ == raw_path.string(),
          "repair display text without changing an undecodable file path");
    std::filesystem::remove_all(directory);
  }

  void verify_flowchart() {
    size(390, 844);
    click(workspace.file_action_);
    click(named_child(workspace.file_menu_, _("New flowchart")));
    const auto &doc = workspace.document_;
    check(doc.model().profile == Profile::flowchart && workspace.view_ == 1,
          "File starts a native flowchart with a visible workspace");
    const auto add_node = [&](std::string_view action, std::string_view name, ElementKind kind) {
      add_from_pointer(action);
      check(workspace.form_ && workspace.form_->controls.size() == 2,
            "open the flowchart node form");
      enter(workspace.form_->controls[0], name);
      activate(workspace.form_->confirmation);
      const auto id = workspace.selected_;
      check(!workspace.form_ && doc.model().elements.at(id).kind == kind &&
                doc.model().views.at(1).placements.contains(id),
            "the authored node appears in the flowchart");
      return id;
    };
    add_node(_("Start"), "Start review", ElementKind::start);
    const auto decision = add_node(_("Decision"), "Ready?", ElementKind::decision);
    const auto process = add_node(_("Process step"), "Review", ElementKind::process);
    const auto end = add_node(_("End"), "Return", ElementKind::end);
    check(workspace.warnings_.size() == 1, "warn about the unfinished decision");
    activate(workspace.problems_);
    check(workspace.form_ != nullptr, "open the incomplete decision warning");
    activate(workspace.form_->confirmation);
    check(workspace.form_ && workspace.form_->choice(0) == decision,
          "the warning opens a transition from the decision");
    plainroot_ui_context_dismiss_modal_immediately_v1(ui);

    size(768, 1024);
    const auto connect = [&](Id destination, std::string_view label) {
      add_from_keyboard(4);
      check(workspace.form_ && workspace.form_->controls.size() == 3,
            "open the transition form with the keyboard");
      const auto choose = [&](std::size_t index, Id id) {
        auto *field = workspace.form_->controls[index];
        click(field);
        click(named_child(field, element_reference(id, doc.model().elements.at(id))));
      };
      choose(0, decision);
      choose(1, destination);
      enter(workspace.form_->controls[2], label);
      activate(workspace.form_->confirmation);
      check(!workspace.form_ && doc.model().relationships.at(workspace.selected_).label == label,
            "create a labeled transition from the decision");
    };
    connect(process, "Yes");
    connect(end, "No");
    check(workspace.warnings_.empty(), "two branches clear the decision warning");

    size(1366, 768);
    const auto &scene = workspace.canvas_.scene();
    check(scene.nodes.size() == 4 && scene.edges.size() == 2 && !scene.boundary,
          "flowchart lays out its nodes and edges without a C4 boundary");
    const auto diamond = std::ranges::find(scene.nodes, decision, &Node::id);
    const auto start = scene.edges.front().path.front();
    const auto center = diamond->box.center();
    const auto ratio = std::abs(start.x - center.x) / (diamond->box.width / 2) +
                       std::abs(start.y - center.y) / (diamond->box.height / 2);
    check(std::abs(ratio - 1) < 0.001, "the transition meets the diamond outline");

    char temporary[] = "/tmp/plainroot-flowchart-workspace.XXXXXX";
    const auto *directory = mkdtemp(temporary);
    check(directory != nullptr, "create a private directory for the flowchart");
    const auto path = std::filesystem::path(directory) / "authored-flowchart.model.json";
    const auto authored = doc.model();
    workspace.choose_path(true);
    enter(workspace.form_->controls[0], path.string());
    activate(workspace.form_->confirmation);
    check(!workspace.form_ && read_model(path.string()) == authored && workspace.load(path.string()) &&
              workspace.document_.model() == authored,
          "save and reopen the authored flowchart through the workspace");
    std::filesystem::remove_all(directory);

    click(workspace.file_action_);
    click(named_child(workspace.file_menu_, _("New model")));
    check(doc.model().profile == Profile::c4, "New model still opens the C4 editor");
  }

  void verify_outline() {
    size(1366, 768);
    const auto &document = workspace.document_;
    const auto revision = document.revision();
    const auto original = encode(document.model());
    activate(workspace.outline_entry_);
    layout();
    check(workspace.outline_visible_ && workspace.model_visible_ &&
          workspace.tree_nodes_.contains(1) && workspace.tree_nodes_.contains(2) &&
          workspace.tree_nodes_.contains(5) && !workspace.tree_nodes_.contains(3) &&
          !workspace.tree_nodes_.contains(9), "outline is scoped to the context view");
    const auto rows = workspace.tree_nodes_;
    workspace.zoom_in();
    check(workspace.tree_nodes_ == rows, "zoom does not affect semantic membership");
    workspace.set_view(9);
    layout();
    check(workspace.tree_nodes_.contains(3) && workspace.tree_nodes_.contains(7) &&
          !workspace.tree_nodes_.contains(2) && !workspace.tree_nodes_.contains(5),
          "switching views removes stale semantic items");
    workspace.close_outline();
    check(!workspace.outline_visible_ && workspace.tree_nodes_.contains(5),
          "closing the outline restores the document navigator");
    size(660, 840);
    workspace.set_panels(false, false);
    layout();
    activate(workspace.outline_entry_);
    layout();
    check(workspace.outline_visible_ && workspace.model_visible_,
          "compact view opens the outline");
    activate(workspace.outline_close_);
    layout();
    check(!workspace.model_visible_ && focused(workspace.outline_entry_),
          "closing the compact outline restores its entry focus");
    check(document.revision() == revision && encode(document.model()) == original,
          "semantic navigation preserves the model bytes and history");
    workspace.set_view(8);
    workspace.narrow_pane_.reset();
    workspace.wide_model_.reset();
    workspace.wide_inspector_.reset();
    size(1366, 768);
  }

  void verify_intended_values(const std::filesystem::path &fixture_directory) {
    size(1366, 768);
    auto &doc = workspace.document_;
    const auto choice = [&](std::size_t index, std::string_view label) {
      auto *control = workspace.form_->controls.at(index);
      click(control);
      const auto *option = named_child(control, label);
      check(option != nullptr, "intended choice is visible");
      click(option);
    };
    const auto original = encode(doc.model());
    const auto starting_revision = doc.revision();
    workspace.select(2, false); // The default Source differs from the intended Reader.
    workspace.add_relationship();
    choice(0, "Reader #1");
    choice(1, "Notes service #2");
    check(workspace.form_->choice(0) == 1 && workspace.form_->choice(1) == 2,
          "the committed C4 choices match the literal IDs");
    key(PLAINROOT_UI_KEY_ESCAPE);
    check(doc.revision() == starting_revision && encode(doc.model()) == original,
          "C4 Cancel leaves revision and document bytes intact");
    workspace.add_relationship();
    choice(0, "Reader #1");
    choice(1, "Notes service #2");
    enter(workspace.form_->controls[2], "A11Y HTTPS oracle");
    enter(workspace.form_->controls[3], "HTTPS");
    check(workspace.form_->choice(0) == 1 && workspace.form_->choice(1) == 2 &&
              workspace.form_->get(3) == "HTTPS", "C4 form before Create");
    activate(workspace.form_->confirmation);
    const auto &edge = doc.model().relationships.at(10);
    check(doc.revision() == starting_revision + 1 &&
              edge.source == 1 && edge.target == 2 && edge.technology == "HTTPS",
          "C4 Create produces one revision with the intended values");
    std::cout << "C4 revision " << starting_revision << " -> " << doc.revision() << '\n';

    const auto fixture = read_model((fixture_directory / "orders.erd.model.json").string());
    check(fixture && !doc.open(*fixture), "read the pristine Customer orders fixture");
    workspace.view_ = workspace.selected_ = 0;
    workspace.refresh(true);
    const auto erd_base = doc.revision();
    workspace.edit_member(1, std::nullopt, MemberKind::column);
    enter(workspace.form_->controls[0], "accessibility_id");
    enter(workspace.form_->controls[1], "INTEGER");
    choice(2, "Primary key");
    check(workspace.form_->choice(2) == 2, "committed ERD key choice before Apply");
    activate(workspace.form_->confirmation);
    const auto &member = doc.model().elements.at(1).members.back();
    check(doc.revision() == erd_base + 1 && member.name == "accessibility_id" &&
              member.type == "INTEGER" && member.kind == MemberKind::primary_key,
          "ERD Apply produces one revision with the intended primary key");
    key(PLAINROOT_UI_KEY_ESCAPE);
    workspace.edit_structural_relationship(3, RelationshipKind::link);
    choice(1, "0..1");
    choice(2, "1..*");
    check(workspace.form_->choice(1) == 2 && workspace.form_->choice(2) == 5,
          "committed ERD multiplicity choices before Apply");
    activate(workspace.form_->confirmation);
    const auto &places = doc.model().relationships.at(3);
    check(doc.revision() == erd_base + 2 &&
              places.source_multiplicity == Multiplicity::zero_or_one &&
              places.target_multiplicity == Multiplicity::one_or_many,
          "Places Apply produces one revision with both intended cardinalities");
    std::cout << "ERD revisions " << erd_base << " -> " << erd_base+1
              << " -> " << doc.revision() << '\n';
    click(workspace.undo_);
    check(doc.model().relationships.at(3).source_multiplicity == Multiplicity::one &&
              doc.model().relationships.at(3).target_multiplicity == Multiplicity::zero_or_many,
          "undo restores both prior cardinalities");
    click(workspace.redo_);
    check(doc.model().relationships.at(3).source_multiplicity == Multiplicity::zero_or_one &&
              doc.model().relationships.at(3).target_multiplicity == Multiplicity::one_or_many,
          "redo restores both intended cardinalities");
  }

  void verify_structure(Profile profile) {
    const bool erd = profile == Profile::erd;
    size(390, 844);
    click(workspace.file_action_);
    click(named_child(workspace.file_menu_, erd ? _("New ERD") : _("New UML class diagram")));
    const auto &document = workspace.document_;
    check(document.model().profile == profile && workspace.view_ == 1,
          "create a native diagram and its first view from File");
    const auto add_node = [&](std::string_view name) {
      add_from_pointer(erd ? _("Entity") : _("Class"));
      check(workspace.form_ && workspace.form_->controls.size() == 2,
            "open the element creation dialog");
      enter(workspace.form_->controls[0], name);
      activate(workspace.form_->confirmation);
      check(!workspace.form_ &&
                document.model().elements.at(workspace.selected_).name == name,
            "add the named element to the model");
      return workspace.selected_;
    };
    const auto parent = add_node(erd ? "Customer" : "Library");
    const auto child = add_node(erd ? "Order" : "Loan");
    const auto select_option = [&](std::size_t field, std::string_view name) {
      auto *control = workspace.form_->controls.at(field);
      click(control);
      click(named_child(control, name));
    };
    const auto show_members = [&](Id id) {
      focus_model_row(id);
      key(PLAINROOT_UI_KEY_ENTER);
      if (!workspace.inspector_visible_)
        activate(workspace.inspector_action_);
      activate(workspace.edit_);
      const auto *action = find_role(workspace.form_->root, PLAINROOT_UI_WIDGET_BUTTON,
                                     erd ? _("Edit columns") : _("Edit members"));
      activate(action);
      check(workspace.form_ && workspace.form_->controls.size() == 1,
            "open the keyboard-accessible member chooser from the inspector");
    };
    const auto choose_member = [&](std::string_view row) {
      if (!row.empty())
        click(named_child(workspace.form_->controls[0], row));
      activate(workspace.form_->confirmation);
    };
    const auto submit_member = [&](std::string_view name, std::string_view type) {
      enter(workspace.form_->controls[0], name);
      enter(workspace.form_->controls[1], type);
    };

    show_members(parent);
    choose_member("");
    submit_member(erd ? "id" : "name", erd ? "UUID" : "String");
    select_option(2, erd ? _("Primary key") : _("Private"));
    activate(workspace.form_->confirmation);
    check(document.model().elements.at(parent).members.size() == 1,
          "apply the first typed member");
    if (erd) {
      plainroot_ui_context_dismiss_modal_immediately_v1(ui);
      show_members(child);
      choose_member("");
      submit_member("customer_id", "UUID");
      select_option(2, _("Foreign key"));
      select_option(3, element_reference(parent, document.model().elements.at(parent)));
      enter(workspace.form_->controls[4], "missing");
      activate(workspace.form_->confirmation);
      check(workspace.form_ && workspace.issue_ &&
                workspace.issue_->problem == Problem::invalid_key_reference &&
                document.model().elements.at(child).members.empty(),
            "report the missing referenced key without saving the column");
      enter(workspace.form_->controls[4], "id");
      activate(workspace.form_->confirmation);
      check(document.model().elements.at(child).members.front().reference ==
                ColumnReference{parent, "id"},
            "apply a foreign-key reference to the primary key");
    } else {
      choose_member(_("Add operation"));
      submit_member("checkout", "Loan");
      select_option(2, _("Public"));
      enter(workspace.form_->controls[3], "item : UUID");
      activate(workspace.form_->confirmation);
      const auto &members = document.model().elements.at(parent).members;
      check(members.size() == 2 && member_signature(members.back()) ==
                "+ checkout(item : UUID) : Loan",
            "apply a visible operation and its signature");
    }
    plainroot_ui_context_dismiss_modal_immediately_v1(ui);

    size(768, 1024);
    add_from_keyboard(1);
    check(workspace.form_ && workspace.form_->controls.size() == (erd ? 5u : 6u),
          "open the relationship form from the keyboard");
    select_option(0, element_reference(parent, document.model().elements.at(parent)));
    select_option(1, element_reference(child, document.model().elements.at(child)));
    enter(workspace.form_->controls[2], "Owns");
    if (!erd) {
      select_option(3, "1");
      select_option(4, "0..*");
      select_option(5, _("Composition"));
    }
    activate(workspace.form_->confirmation);
    check(!workspace.form_ && document.model().relationships.size() == 1,
          "place the relationship between the two visible elements");
    const auto link = workspace.selected_;
    if (!erd) {
      add_from_keyboard(2);
      select_option(0, element_reference(child, document.model().elements.at(child)));
      select_option(1, element_reference(parent, document.model().elements.at(parent)));
      activate(workspace.form_->confirmation);
      check(!workspace.form_ && document.model().relationships.size() == 2,
            "create a generalization from subclass to superclass");
    }

    size(1366, 768);
    workspace.fit();
    layout();
    const auto &scene = workspace.canvas_.scene();
    const auto edge = std::ranges::find(scene.edges, link, &Edge::id);
    check(scene.nodes.size() == 2 && !scene.nodes.front().dividers.empty() &&
              edge != scene.edges.end() && !edge->arrowhead,
          "render compartments and notation-specific relationship geometry");
    if (erd)
      check(edge->cardinalities == std::array{Multiplicity::one, Multiplicity::zero_or_many},
            "pass both crow's-foot ends to the canvas");
    else
      check(edge->kind == RelationshipKind::composition && edge->end_labels.size() == 2 &&
                scene.nodes.front().dividers.size() == 2 &&
                scene.edges.back().kind == RelationshipKind::generalization,
            "render class compartments, multiplicities and both UML relationship kinds");
    for (const auto &[width, height] :
         {std::pair{390, 844}, std::pair{768, 1024}, std::pair{1366, 768}}) {
      size(width, height);
      if (workspace.model_visible_ && !workspace.wide_)
        activate(workspace.model_action_);
      if (workspace.inspector_visible_ && !workspace.wide_)
        activate(workspace.inspector_action_);
      workspace.fit();
      layout();
    }
    char temporary[] = "/tmp/plainroot-structure-workspace.XXXXXX";
    const auto *directory = mkdtemp(temporary);
    check(directory != nullptr, "create a private test directory");
    const auto path = std::filesystem::path(directory) / "authored.model.json";
    const auto authored = document.model();
    workspace.choose_path(true);
    enter(workspace.form_->controls[0], path.string());
    activate(workspace.form_->confirmation);
    check(!workspace.form_ && read_model(path.string()) == authored &&
              workspace.load(path.string()) && document.model() == authored,
          "save and reopen the authored native diagram from the workspace");
    std::filesystem::remove_all(directory);
  }

  void verify_process_or_requirements(Profile profile) {
    const bool bpmn = profile == Profile::bpmn;
    size(390, 844);
    click(workspace.file_action_);
    click(named_child(workspace.file_menu_, bpmn ? _("New BPMN process") : _("New SysML model")));
    const auto &document = workspace.document_;
    check(document.model().profile == profile && workspace.view_ == 1,
          "create the native document and its first view from File");
    const auto add_node = [&](ElementKind kind, std::string_view name) {
      add_from_pointer(kind_name(kind));
      check(workspace.form_ && workspace.form_->controls.size() == 2,
            "open the named element editor");
      enter(workspace.form_->controls[0], name);
      activate(workspace.form_->confirmation);
      const Id id = workspace.selected_;
      check(!workspace.form_ && document.model().elements.at(id).kind == kind &&
                document.model().views.at(1).placements.contains(id),
            "author and place the node");
      return id;
    };
    const auto reference = [&](Id id) {
      return element_reference(id, document.model().elements.at(id));
    };
    const auto choose = [&](std::size_t index, std::string_view name) {
      auto *control = workspace.form_->controls.at(index);
      click(control);
      const auto *option = named_child(control, name);
      if (!option)
        std::cerr << "missing dropdown option " << name << " for field " << index << '\n';
      check(option != nullptr, "find a valid endpoint or flow type");
      click(option);
    };
    const auto fix_warning = [&](Id item, AuthoringField field, std::string_view content) {
      check(workspace.warnings_ == std::vector<AuthoringWarning>{{item, field}},
            "show the exact authoring warning for the draft");
      activate(workspace.problems_);
      activate(workspace.form_->confirmation);
      const auto index = field == AuthoringField::requirement_text ? 1 : 0;
      check(workspace.form_ && focused(workspace.form_->controls[index]),
            "Problems opens the editor with focus on the missing field");
      enter(workspace.form_->controls[index], content);
      activate(workspace.form_->confirmation);
      check(!workspace.form_ && workspace.warnings_.empty(), "complete the draft field");
    };
    Id first{}, second{}, gateway{}, end{};
    if (bpmn) {
      first = add_node(ElementKind::start_event, "Request opened");
      second = add_node(ElementKind::task, "Check request");
      gateway = add_node(ElementKind::exclusive_gateway, "Complete?");
      end = add_node(ElementKind::end_event, "Accepted");
    } else {
      first = add_node(ElementKind::part, "Draft store");
      second = add_node(ElementKind::requirement, "REQ-01 Save offline");
      fix_warning(second, AuthoringField::requirement_text,
                  "The application shall save drafts without a network connection.");
    }

    size(768, 1024);
    const auto connect = [&](Id source, Id target, bool fallback = false) {
      add_from_keyboard(bpmn ? 4 : 2);
      check(workspace.form_ && workspace.form_->controls.size() == (bpmn ? 4u : 3u),
            "open the relationship editor from the keyboard");
      choose(0, reference(source));
      choose(1, reference(target));
      if (fallback)
        choose(3, _("Default sequence flow"));
      activate(workspace.form_->confirmation);
      const Id id = workspace.selected_;
      check(!workspace.form_ && document.model().views.at(1).routes.contains(id),
            "create and show the relationship");
      return id;
    };
    const auto link = connect(first, second);
    Id conditional{}, fallback{};
    if (bpmn) {
      connect(second, gateway);
      conditional = connect(gateway, end);
      fallback = connect(gateway, second, true);
      fix_warning(conditional, AuthoringField::gateway_condition, "All details supplied");
    }

    size(1366, 768);
    workspace.fit();
    layout();
    const auto &scene = workspace.canvas_.scene();
    if (bpmn) {
      const auto decision = std::ranges::find(scene.nodes, gateway, &Node::id);
      const auto branch = std::ranges::find(scene.edges, conditional, &Edge::id);
      const auto default_flow = std::ranges::find(scene.edges, fallback, &Edge::id);
      check(scene.nodes.size() == 4 && scene.edges.size() == 4 &&
                scene.nodes.front().box.width == scene.nodes.front().box.height &&
                decision->labels.front().box.y > decision->box.y + decision->box.height &&
                branch->arrowhead && branch->label.text == "All details supplied" &&
                default_flow->kind == RelationshipKind::default_sequence_flow,
            "render event circles, the gateway symbol, and both directed flows");
      check(scene.pick(workspace.canvas_.camera_, workspace.canvas_.camera_.project(
                           decision->labels.front().box.center())) == Hit{HitKind::node, gateway},
            "pick a gateway by its outside caption");
    } else {
      check(scene.nodes.size() == 2 && scene.edges.size() == 1 && scene.edges.front().id == link &&
                scene.nodes.front().labels.front().text == "«part»" &&
                scene.nodes.back().labels.front().text == "«requirement»" &&
                !scene.nodes.back().dividers.empty() &&
                scene.edges.front().label.text == "«satisfy»" && scene.edges.front().arrowhead,
            "render the SysML part and requirement compartments and directed Satisfy link");
    }
    for (const auto &[width, height] :
         {std::pair{390, 844}, std::pair{768, 1024}, std::pair{1366, 768}}) {
      size(width, height);
      if (workspace.model_visible_ && !workspace.wide_)
        activate(workspace.model_action_);
      if (workspace.inspector_visible_ && !workspace.wide_)
        activate(workspace.inspector_action_);
      workspace.fit();
      layout();
    }
    char temporary[] = "/tmp/plainroot-notation-workspace.XXXXXX";
    const auto *directory = mkdtemp(temporary);
    check(directory != nullptr, "create a private test directory");
    const auto path = std::filesystem::path(directory) / "authored.model.json";
    const auto authored = document.model();
    workspace.choose_path(true);
    enter(workspace.form_->controls[0], path.string());
    activate(workspace.form_->confirmation);
    check(!workspace.form_ && read_model(path.string()) == authored &&
              workspace.load(path.string()) && document.model() == authored,
          "save and reopen the authored native notation through the workspace");
    std::filesystem::remove_all(directory);
  }

  void verify() {
    size(1366, 768);
    const auto &doc = workspace.document_;
    check(doc.model().views.size() == 2, "fixture has two views");
    const auto original = *encode(doc.model());
    verify_appearance();
    verify_pane_sizes();
    verify_header();
    verify_view_navigation();
    verify_compact_delete();
    verify_delete_impact();
    verify_route_editing();
    verify_model_row_actions();
    verify_view_filter();
    verify_shared_edit_scope();
    select_reader();
    activate(workspace.edit_);
    check(workspace.form_ && focused(workspace.form_->controls.at(0)),
          "the properties form focuses its name field");
    key(PLAINROOT_UI_KEY_ESCAPE);
    check(!workspace.form_ && focused(workspace.edit_),
          "Escape restores focus to the properties invoker");
    activate(workspace.edit_);
    check(workspace.form_ && workspace.form_->controls.size() == 3,
          "properties form");
    auto *name = workspace.form_->controls[0];
    enter(name, "Study participant");
    size(390, 844);
    size(768, 1024);
    size(1366, 768);
    check(workspace.form_->get(0) == "Study participant",
          "editing across responsive size changes");
    check(focused(name), "field focus survives responsive size changes");
    activate(workspace.form_->confirmation);
    check(doc.model().elements.at(1).name == "Study participant",
          "keyboard edits shared name");
    check(doc.model().views.at(8).placements.at(1) == Point{52, 110} &&
              doc.model().views.at(9).placements.at(1) == Point{28, 160},
          "property edit preserves both placements");
    plainroot_ui_context_dismiss_modal_immediately_v1(ui);

    click(workspace.move_);
    check(workspace.form_ && workspace.form_->controls.size() == 2,
          "view-local position form");
    const auto other = doc.model().views.at(9).placements.at(1);
    enter(workspace.form_->controls[0], "170");
    enter(workspace.form_->controls[1], "180");
    click(workspace.form_->confirmation);
    check(doc.model().views.at(8).placements.at(1) == Point{170, 180} &&
              doc.model().views.at(9).placements.at(1) == other,
          "only one placement moved");
    plainroot_ui_context_dismiss_modal_immediately_v1(ui);

    click(workspace.remove_);
    check(!doc.model().views.at(8).placements.contains(1) &&
              doc.model().elements.contains(1),
          "remove hides without deleting");
    click(workspace.place_);
    check(doc.model().views.at(8).placements.contains(1),
          "show restores placement");
    click(workspace.reveal_);
    check(focused(workspace.canvas_.widget()),
          "clicking Reveal focuses the canvas");
    click(workspace.delete_);
    check(workspace.form_ && doc.model().elements.contains(1),
          "delete needs explicit confirmation");
    const auto impact = impact_text();
    check(impact.find("Relationships to delete (2)") !=
                  std::string_view::npos &&
              impact.find("Manages notes #5") != std::string_view::npos &&
              impact.find("Edits notes #6") != std::string_view::npos &&
              impact.find("Views to update (2)") != std::string_view::npos &&
              impact.find("Views to delete") == std::string_view::npos,
          "the shared reader confirmation lists both incident arrows and "
          "changed views");
    click(workspace.form_->confirmation);
    check(!doc.model().elements.contains(1), "delete affects model");
    check(navigator_focused(2),
          "click-confirmed deletion focuses the next sibling");
    plainroot_ui_context_dismiss_modal_immediately_v1(ui);
    for (int i = 0; i < 5; ++i)
      activate(workspace.undo_);
    check(encode(doc.model()) == original,
          "GUI undo restores canonical original");

    add_from_keyboard(0);
    check(workspace.form_ && workspace.form_->controls.size() == 2,
          "new person form");
    enter(workspace.form_->controls[0], "Test visitor");
    activate(workspace.form_->confirmation);
    const auto visitor = workspace.selected_;
    check(doc.model().elements.at(visitor).name == "Test visitor" &&
              doc.model().views.at(8).placements.contains(visitor),
          "new person appears in the active view");
    plainroot_ui_context_dismiss_modal_immediately_v1(ui);

    add_from_keyboard(3);
    check(workspace.form_ && workspace.form_->controls.size() == 4,
          "relationship form");
    auto *target = workspace.form_->controls[1];
    tab_to(target);
    key(PLAINROOT_UI_KEY_ENTER);
    key(PLAINROOT_UI_KEY_HOME);
    key(PLAINROOT_UI_KEY_ENTER);
    check(workspace.form_->choice(1) == 1, "choose a target with keyboard");
    enter(workspace.form_->controls[2], "Asks for access");
    activate(workspace.form_->confirmation);
    const auto connection = workspace.selected_;
    check(doc.model().relationships.at(connection).source == visitor &&
              doc.model().relationships.at(connection).target == 1 &&
              doc.model().views.at(8).routes.contains(connection),
          "new labeled directed relationship appears in the active view");
    plainroot_ui_context_dismiss_modal_immediately_v1(ui);
    activate(workspace.undo_);
    activate(workspace.undo_);
    check(encode(doc.model()) == original, "undo creation and connection");

    size(390, 844);
    add_from_pointer("Person");
    check(workspace.form_ && workspace.form_->controls.size() == 2,
          "open the new person form with a click in the compact layout");
    auto *visitor_name = workspace.form_->controls.front();
    click(visitor_name);
    enter(visitor_name, "Pointer visitor");
    click(workspace.form_->confirmation);
    const auto pointer_visitor = workspace.selected_;
    check(doc.model().elements.at(pointer_visitor).name == "Pointer visitor",
          "create a person without dragging");
    check(!workspace.form_, "creating a person dismisses the form");

    add_from_pointer("Relationship");
    check(workspace.form_ && workspace.form_->controls.size() == 4,
          "open the relationship form with a click in the compact layout");
    auto *pointer_target = workspace.form_->controls[1];
    click(pointer_target);
    click(named_child(pointer_target, "Reader #1"));
    check(workspace.form_->choice(1) == 1,
          "choose a relationship target without dragging");
    auto *pointer_label = workspace.form_->controls[2];
    click(pointer_label);
    enter(pointer_label, "Asks for access");
    click(workspace.form_->confirmation);
    const auto pointer_connection = workspace.selected_;
    check(doc.model().relationships.at(pointer_connection).source ==
                  pointer_visitor &&
              doc.model().relationships.at(pointer_connection).target == 1 &&
              doc.model().views.at(8).routes.contains(pointer_connection),
          "connect and label a relationship without dragging");
    click(workspace.undo_);
    click(workspace.undo_);
    check(encode(doc.model()) == original,
          "pointer undo restores the model after connecting");

    size(1366, 768);
    select_reader();
    click(workspace.edit_);
    check(workspace.form_ && workspace.form_->controls.size() == 3,
          "click opens shared properties");
    auto *click_name = workspace.form_->controls.front();
    click(click_name);
    enter(click_name, "Pointer reader");
    click(workspace.form_->confirmation);
    check(doc.model().elements.at(1).name == "Pointer reader",
          "rename the shared element using the properties buttons");
    click(workspace.undo_);

    select_reader();
    activate(workspace.remove_);
    check(!doc.model().views.at(8).placements.contains(1) &&
              doc.model().views.at(9).placements.contains(1),
          "keyboard removal affects one view");
    activate(workspace.place_);
    check(doc.model().views.at(8).placements.contains(1),
          "keyboard restores a placement");
    activate(workspace.reveal_);
    check(focused(workspace.canvas_.widget()),
          "keyboard Reveal focuses the canvas");
    activate(workspace.delete_);
    check(workspace.form_ && doc.model().elements.contains(1),
          "keyboard deletion opens a confirmation");
    activate(workspace.form_->confirmation);
    check(!doc.model().elements.contains(1),
          "keyboard confirms deletion from the shared model");
    check(navigator_focused(2),
          "keyboard-confirmed deletion focuses the next sibling");
    for (int i = 0; i < 3; ++i)
      activate(workspace.undo_);
    check(encode(doc.model()) == original,
          "keyboard undo restores the layout and model");

    enter(workspace.search_, "reaDER");
    check(workspace.tree_nodes_.contains(1) &&
              !workspace.tree_nodes_.contains(4),
          "Unicode folded search filters stable model rows");
    enter(workspace.search_, "");
    check(workspace.tree_nodes_.contains(1) &&
              workspace.tree_nodes_.contains(4),
          "clearing search restores the model rows and hierarchy");
    select_reader();
    click(workspace.move_click_);
    check(workspace.click_move_.has_value(), "click placement armed");
    click(workspace.canvas_.widget());
    check(!workspace.click_move_ &&
              doc.model().views.at(8).placements.at(1) != Point{52, 110} &&
              doc.model().views.at(9).placements.at(1) == Point{28, 160},
          "click-only movement edits one view");
    activate(workspace.undo_);
    tab_to(workspace.canvas_.widget());
    key(PLAINROOT_UI_KEY_RIGHT);
    check(doc.model().views.at(8).placements.at(1) == Point{60, 110},
          "canvas arrows nudge the selected placement");
    activate(workspace.undo_);
    check(encode(doc.model()) == original,
          "undo both pointer and keyboard movement");

    tab_to(workspace.file_action_);
    workspace.focus_next_region();
    check(focused(workspace.search_),
          "region navigation moves from the toolbar to the navigator");
    workspace.focus_previous_region();
    check(focused(workspace.file_action_),
          "reverse region navigation returns to the toolbar");
    click(workspace.move_);
    enter(workspace.form_->controls[0], "9999999");
    click(workspace.form_->confirmation);
    check(workspace.issue_ &&
              workspace.issue_->problem == Problem::invalid_position &&
              encode(doc.model()) == original,
          "form validation preserves the document");
    plainroot_ui_context_dismiss_modal_immediately_v1(ui);
    click(workspace.problems_);
    check(workspace.form_ && workspace.form_->confirmation,
          "problem offers reveal action");
    click(workspace.form_->confirmation);
    check(workspace.selected_ == 1 && workspace.view_ == 8,
          "problem reveals its item and view");

    McpSession session;
    const auto call = [&](std::string_view message) {
      return session.message(message, [&](std::string_view request) {
        return workspace.agent_tool(request);
      });
    };
    check(
        call(
            R"({"jsonrpc":"2.0","id":1,"method":"initialize","params":{"protocolVersion":"2025-11-25","capabilities":{},"clientInfo":{"name":"workspace-test","version":"1"}}})")
                .find("2025-11-25") != std::string::npos,
        "initialize MCP");
    check(call(R"({"jsonrpc":"2.0","method":"notifications/initialized"})")
              .empty(),
          "MCP notification has no reply");
    check(call(R"({"jsonrpc":"2.0","id":2,"method":"tools/list"})")
                  .find("modeler_propose") != std::string::npos,
          "MCP tools listed");
    const std::string proposal =
        R"({"jsonrpc":"2.0","id":3,"method":"tools/call","params":{"name":"modeler_propose","arguments":{"requestId":"workspace-ui-test","documentId":"notes-example","baseRevision":)" +
        std::to_string(doc.revision()) +
        R"(,"summary":"Rename Reader and move one placement","edits":[{"kind":"rename","elementId":1,"name":"Subscriber"},{"kind":"move","elementId":1,"viewId":8,"position":[100,120]}]}}})";
    check(call(proposal).find("pending") != std::string::npos &&
              encode(doc.model()) == original,
          "MCP reply queues proposal without editing");
    click(workspace.proposals_action_);
    check(workspace.form_ && workspace.form_->choice(0) == 1,
          "proposal chooser");
    click(workspace.form_->confirmation);
    check(workspace.form_ && workspace.form_->confirmation &&
              !workspace.form_->alternates.empty(),
          "proposal review offers explicit accept and reject");
    const auto proposal_revision = doc.revision();
    const auto original_center = workspace.canvas_.near_center();
    activate(find_role(workspace.form_->root, PLAINROOT_UI_WIDGET_BUTTON,
                       "Preview on canvas"));
    layout();
    check(!workspace.form_ && workspace.preview_proposal_ &&
              workspace.canvas_.move_preview_ &&
              workspace.canvas_.move_preview_->destination == Point{100, 120} &&
              focused(workspace.canvas_.widget()) &&
              doc.revision() == proposal_revision &&
              encode(doc.model()) == original,
          "the canvas preview is visible and makes no document change");
    activate(workspace.proposals_action_);
    layout();
    const auto restored_center = workspace.canvas_.near_center();
    check(workspace.form_ && workspace.form_->confirmation &&
              !workspace.preview_proposal_ &&
              std::hypot(original_center.x - restored_center.x,
                         original_center.y - restored_center.y) < 0.001,
          "return to the review and restore the original camera");
    click(workspace.form_->confirmation);
    check(doc.model().elements.at(1).name == "Subscriber" &&
              doc.model().views.at(8).placements.at(1) == Point{100, 120} &&
              doc.model().views.at(9).placements.at(1) == Point{28, 160},
          "approval applies both scopes");
    check(call(proposal).find("accepted") != std::string::npos,
          "accepted retry outcome");
    activate(workspace.undo_);
    check(encode(doc.model()) == original,
          "one GUI undo restores the accepted proposal");

    const auto multi = workspace.proposals_.submit(
        {"compare-placements",
         doc.model().document_id,
         doc.revision(),
         "Compare positions",
         {ProposedMove{8, 1, {170, 150}}, ProposedMove{9, 1, {1020, 750}}}});
    check(multi.proposal && multi.proposal->status == ProposalStatus::pending,
          "queue proposed positions in two views");
    size(390, 844);
    workspace.review_proposal("compare-placements");
    click(find_role(workspace.form_->root, PLAINROOT_UI_WIDGET_BUTTON,
                    "Preview on canvas"));
    check(workspace.form_ && workspace.form_->choices.at(0).size() == 2,
          "multiple moves offer a choice of affected placement");
    auto *moves = workspace.form_->controls[0];
    click(moves);
    click(named_child(moves, "Reader · Notes service containers"));
    click(workspace.form_->confirmation);
    layout();
    check(workspace.view_ == 9 && workspace.selected_ == 1 &&
              workspace.canvas_.move_preview_ &&
              workspace.canvas_.move_preview_->destination ==
                  Point{1020, 750} &&
              encode(doc.model()) == original,
          "preview selects the chosen view and preserves the model");
    key(PLAINROOT_UI_KEY_RIGHT);
    layout();
    const auto manual = encode(doc.model());
    check(
        !workspace.preview_proposal_ && !workspace.canvas_.move_preview_ &&
            doc.model().views.at(9).placements.at(1) == Point{36, 160},
        "a manual nudge clears the preview and changes only its own placement");
    click(workspace.proposals_action_);
    check(workspace.form_ != nullptr,
          "open the proposal chooser after the manual edit");
    click(workspace.form_->confirmation);
    check(workspace.form_ && !workspace.form_->confirmation &&
              !workspace.form_->body_action && encode(doc.model()) == manual,
          "a stale proposal offers no acceptance or preview action");
    check(find_role(workspace.form_->root, PLAINROOT_UI_WIDGET_BUTTON, "Close") != nullptr,
          "a read-only stale review labels its dismissal Close");
    const auto *stale =
        find_role(workspace.form_->root, PLAINROOT_UI_WIDGET_RICH_TEXT);
    check(stale != nullptr, "stale explanation has readable semantics");
    const auto stale_info = plainroot::modeler::semantics(stale);
    check(std::string_view(stale_info.name_utf8, stale_info.name_length)
                  .find("Current revision " + std::to_string(doc.revision())) !=
              std::string_view::npos,
          "the stale explanation shows the current revision for a new request");
    key(PLAINROOT_UI_KEY_ESCAPE);
    click(workspace.undo_);
    check(encode(doc.model()) == original,
          "undo the manual nudge independently of the stale proposal");
    workspace.set_view(8);
    size(1366, 768);

    plainroot_ui_accessibility_info_v1 semantics{};
    semantics.struct_size = sizeof(semantics);
    check(plainroot_ui_widget_accessibility_v1(workspace.tree_, &semantics) ==
                  PLAINROOT_UI_RESULT_OK &&
              semantics.role == PLAINROOT_UI_WIDGET_TREE &&
              std::string_view(semantics.name_utf8, semantics.name_length) ==
                  "Model & Views",
          "semantic navigator role and name");
    size(390, 844);
    std::uint8_t visible{};
    if (!workspace.model_visible_)
      click(workspace.model_action_);
    layout();
    check(plainroot_ui_widget_get_visible_v1(workspace.navigator_, &visible) ==
                  PLAINROOT_UI_RESULT_OK &&
              visible,
          "compact navigator reachable");
    verify_authoring_warnings();
    verify_view_labels();
    verify_document_bar();
  }
};
} // namespace plainroot::modeler

int main(int argc, char **argv) {
  using namespace plainroot::modeler;
  check(argc == 2 || argc == 3, "fixture path");
  const std::string_view mode = argc == 3 ? argv[2] : "";
  const bool flowchart = mode == "--flowchart";
  const bool structure = mode == "--erd" || mode == "--uml-class";
  const bool process_or_requirements = mode == "--bpmn" || mode == "--sysml";
  const auto *catalogs = flowchart || structure || process_or_requirements
                             ? std::getenv("PLAINROOT_I18N_LOCALE_DIR") : nullptr;
  if (catalogs) {
    const plainroot_i18n_options_v1 options{sizeof(options), nullptr, "en"};
    check(plainroot_i18n_initialize_v1(&options, nullptr, 0) == PLAINROOT_I18N_RESULT_OK &&
              plainroot_i18n_bind_domain_v1("plainroot-modeler", catalogs, nullptr, 0) ==
                  PLAINROOT_I18N_RESULT_OK,
          "initialize the installed Modeler catalog");
    const std::string_view language = plainroot_i18n_language_tag_v1();
    const auto *title = flowchart ? "New flowchart" : mode == "--erd" ? "New ERD"
        : mode == "--bpmn" ? "New BPMN process" : mode == "--sysml" ? "New SysML model"
        : "New UML class diagram";
    const std::string_view translated = plainroot_i18n_gettext_v1("plainroot-modeler", title);
    check(language == "en" || language.starts_with("en-") ||
              translated != title,
          "the selected catalog supplies the command for the profile");
  }
  const auto fixture = read_model(argv[1]);
  check(fixture.has_value(), "read fixture");
  for (const auto direction : {PLAINROOT_UI_TEXT_LTR, PLAINROOT_UI_TEXT_RTL}) {
    const bool rtl = direction == PLAINROOT_UI_TEXT_RTL;
    if (catalogs && rtl != (plainroot_i18n_get_layout_direction_v1() ==
                            PLAINROOT_I18N_LAYOUT_DIRECTION_RTL))
      continue;
    const char *language = catalogs ? plainroot_i18n_language_tag_v1() : rtl ? "ar" : "en";
    const plainroot_toolkit_font_resolver_options_v1 options{
        sizeof(options), nullptr, language, nullptr};
    const std::unique_ptr<plainroot_toolkit_font_set,
                          decltype(&plainroot_toolkit_font_set_destroy)>
        fonts(plainroot_toolkit_font_set_create_v1(&options),
              plainroot_toolkit_font_set_destroy);
    check(fonts != nullptr, "resolve fonts");
    plainroot_ui_context_options_v5 ui_options{};
    ui_options.struct_size = sizeof(ui_options);
    ui_options.base.struct_size = sizeof(ui_options.base);
    ui_options.base.base.struct_size = sizeof(ui_options.base.base);
    ui_options.base.base.base.struct_size = sizeof(ui_options.base.base.base);
    auto &base = ui_options.base.base.base.base;
    base.struct_size = sizeof(base);
    base.language = language;
    base.text_direction = direction;
    const std::unique_ptr<plainroot_ui_context,
                          decltype(&plainroot_ui_context_destroy)>
        ui(plainroot_toolkit_ui_context_create_with_fonts_v1(fonts.get(),
                                                             &ui_options),
           plainroot_ui_context_destroy);
    check(ui != nullptr, "construct UI context");
    Workspace workspace(ui.get(), fonts.get(), language, *fixture, {},
                        argc == 2);
    check(workspace.build(), "build workspace");
    WorkspaceTest probe{workspace, ui.get()};
    if (flowchart)
      probe.verify_flowchart();
    else if (structure)
      probe.verify_structure(mode == "--erd" ? Profile::erd : Profile::uml_class);
    else if (process_or_requirements)
      probe.verify_process_or_requirements(mode == "--bpmn" ? Profile::bpmn : Profile::sysml);
    else if (mode == "--intended-values")
      probe.verify_intended_values(std::filesystem::path(argv[1]).parent_path());
    else if (argc == 3)
      probe.verify_scale_layouts();
    else {
      probe.verify_outline();
      probe.verify();
    }
  }
}
