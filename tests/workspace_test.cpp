#include "mcp.hpp"
#include "model_file.hpp"
#include "workspace_form.hpp"

#include <array>
#include <cstdlib>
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

void focus(plainroot_ui_widget *widget) {
  check(plainroot_ui_widget_accessibility_perform_action_v1(
            widget, PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS) ==
            PLAINROOT_UI_RESULT_OK,
        "focus widget");
}

} // namespace

struct WorkspaceTest {
  Workspace &workspace;
  plainroot_ui_context *ui;
  plainroot_ui_rect_v1 bounds{sizeof(bounds), 0, 0, 1366, 768};

  void layout() {
    check(plainroot_ui_context_layout_v1(ui, &bounds) == PLAINROOT_UI_RESULT_OK,
          "layout workspace");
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

  void click(plainroot_ui_widget *widget) {
    layout();
    plainroot_ui_rect_v1 item{};
    item.struct_size = sizeof(item);
    check(plainroot_ui_widget_visual_bounds_v1(widget, &item) ==
                  PLAINROOT_UI_RESULT_OK &&
              item.width > 0 && item.height > 0,
          "pointer target has bounds");
    const auto x = item.x + item.width / 2;
    const auto y = item.y + item.height / 2;
    event(ui, PLAINROOT_UI_EVENT_POINTER_DOWN, 0, x, y);
    event(ui, PLAINROOT_UI_EVENT_POINTER_UP, 0, x, y);
  }

  void key(std::uint32_t id) {
    event(ui, PLAINROOT_UI_EVENT_KEY_DOWN, id);
    event(ui, PLAINROOT_UI_EVENT_KEY_UP, id);
  }

  void activate(plainroot_ui_widget *widget) {
    layout();
    focus(widget);
    key(PLAINROOT_UI_KEY_ENTER);
  }

  void enter(plainroot_ui_widget *widget, std::string_view value) {
    focus(widget);
    key(PLAINROOT_UI_KEY_SELECT_ALL);
    if (value.empty()) {
      key(PLAINROOT_UI_KEY_BACKSPACE);
      return;
    }
    check(plainroot_ui_context_insert_text_v1(ui, value.data(), value.size()) ==
              PLAINROOT_UI_RESULT_OK,
          "enter text in focused field");
  }

  void verify() {
    size(1366, 768);
    const auto &doc = workspace.document_;
    check(doc.model().views.size() == 2, "fixture has two views");
    const auto original = *encode(doc.model());
    check(plainroot_ui_tree_focus_node_v1(workspace.tree_, 1) ==
              PLAINROOT_UI_RESULT_OK,
          "focus Reader row");
    key(PLAINROOT_UI_KEY_ENTER);
    check(workspace.selected_ == 1, "keyboard selected Reader from model tree");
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
    click(workspace.delete_);
    check(workspace.form_ && doc.model().elements.contains(1),
          "delete needs explicit confirmation");
    click(workspace.form_->confirmation);
    check(!doc.model().elements.contains(1), "delete affects model");
    plainroot_ui_context_dismiss_modal_immediately_v1(ui);
    for (int i = 0; i < 5; ++i)
      activate(workspace.undo_);
    check(encode(doc.model()) == original,
          "GUI undo restores canonical original");

    workspace.add_person();
    check(workspace.form_ && workspace.form_->controls.size() == 2,
          "new person form");
    enter(workspace.form_->controls[0], "Test visitor");
    activate(workspace.form_->confirmation);
    const auto visitor = workspace.selected_;
    check(doc.model().elements.at(visitor).name == "Test visitor" &&
              doc.model().views.at(8).placements.contains(visitor),
          "new person appears in the active view");
    plainroot_ui_context_dismiss_modal_immediately_v1(ui);

    workspace.add_relationship();
    check(workspace.form_ && workspace.form_->controls.size() == 4,
          "relationship form");
    auto *target = workspace.form_->controls[1];
    focus(target);
    key(PLAINROOT_UI_KEY_ENTER);
    key(PLAINROOT_UI_KEY_HOME);
    key(PLAINROOT_UI_KEY_ENTER);
    check(workspace.form_->choice(1) == 1, "choose a target with keyboard");
    enter(workspace.form_->controls[2], "Asks for access");
    click(workspace.form_->confirmation);
    const auto connection = workspace.selected_;
    check(doc.model().relationships.at(connection).source == visitor &&
              doc.model().relationships.at(connection).target == 1 &&
              doc.model().views.at(8).routes.contains(connection),
          "new labeled directed relationship appears in the active view");
    plainroot_ui_context_dismiss_modal_immediately_v1(ui);
    activate(workspace.undo_);
    activate(workspace.undo_);
    check(encode(doc.model()) == original, "undo creation and connection");

    enter(workspace.search_, "reaDER");
    check(workspace.tree_nodes_.contains(1) &&
              !workspace.tree_nodes_.contains(4),
          "Unicode folded search filters stable model rows");
    enter(workspace.search_, "");
    check(workspace.tree_nodes_.contains(1) &&
              workspace.tree_nodes_.contains(4),
          "clearing search restores the model rows and hierarchy");
    plainroot_ui_tree_focus_node_v1(workspace.tree_, 1);
    key(PLAINROOT_UI_KEY_ENTER);
    click(workspace.move_click_);
    check(workspace.click_move_.has_value(), "click placement armed");
    click(workspace.canvas_.widget());
    check(!workspace.click_move_ &&
              doc.model().views.at(8).placements.at(1) != Point{52, 110} &&
              doc.model().views.at(9).placements.at(1) == Point{28, 160},
          "click-only movement edits one view");
    activate(workspace.undo_);
    focus(workspace.canvas_.widget());
    key(PLAINROOT_UI_KEY_RIGHT);
    check(doc.model().views.at(8).placements.at(1) == Point{60, 110},
          "canvas arrows nudge the selected placement");
    activate(workspace.undo_);
    check(encode(doc.model()) == original,
          "undo both pointer and keyboard movement");

    workspace.focus_next_region();
    plainroot_ui_accessibility_info_v1 focused{};
    focused.struct_size = sizeof(focused);
    plainroot_ui_widget_accessibility_v1(workspace.file_action_, &focused);
    check((focused.state & PLAINROOT_UI_WIDGET_STATE_FOCUSED) == 0,
          "region navigation leaves the toolbar after an undo action");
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
              workspace.form_->alternate,
          "proposal review offers explicit accept and reject");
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
    check(plainroot_ui_widget_get_visible_v1(workspace.navigator_, &visible) ==
                  PLAINROOT_UI_RESULT_OK &&
              !visible,
          "canvas visible on compact start");
    workspace.toggle_model();
    layout();
    check(plainroot_ui_widget_get_visible_v1(workspace.navigator_, &visible) ==
                  PLAINROOT_UI_RESULT_OK &&
              visible,
          "compact navigator reachable");
  }
};
} // namespace plainroot::modeler

int main(int argc, char **argv) {
  using namespace plainroot::modeler;
  check(argc == 2 || argc == 3, "fixture path");
  const auto fixture = read_model(argv[1]);
  check(fixture.has_value(), "read fixture");
  for (const auto direction : {PLAINROOT_UI_TEXT_LTR, PLAINROOT_UI_TEXT_RTL}) {
    const char *language = direction == PLAINROOT_UI_TEXT_LTR ? "en" : "ar";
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
    Workspace workspace(ui.get(), fonts.get(), language, *fixture);
    check(workspace.build(), "build workspace");
    WorkspaceTest probe{workspace, ui.get()};
    if (argc == 3)
      probe.size(1366, 768);
    else
      probe.verify();
  }
}
