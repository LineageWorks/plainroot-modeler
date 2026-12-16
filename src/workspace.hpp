#pragma once

#include "canvas.hpp"
#include "proposals.hpp"

#include <plainroot/ui/tree.h>

#include <array>
#include <initializer_list>
#include <set>

namespace plainroot::modeler {

class Workspace {
public:
  Workspace(plainroot_ui_context *context,
            const plainroot_toolkit_font_set *fonts, const char *language,
            Model model, std::string path = {}, bool bundled_example = false,
            std::string saved_bytes = {});
  ~Workspace();
  bool build();
  std::string agent_tool(std::string_view message);
  void attach(plainroot_toolkit_window *window);
  void set_brand_image(plainroot_render_image_id image, uint32_t width,
                       uint32_t height);
  static int close_requested(void *data, plainroot_toolkit_window *window);

private:
  friend struct WorkspaceTest;
  friend struct PresentationProbe;
  using Action = void (Workspace::*)();
  struct ButtonBinding {
    Workspace *owner;
    Action action;
  };

  plainroot_ui_widget *box(std::uint32_t direction, float spacing,
                           float weight);
  plainroot_ui_widget *label(plainroot_ui_widget *parent, std::string_view text,
                             std::uint32_t typography, float weight = 0);
  plainroot_ui_widget *button(plainroot_ui_widget *parent, const char *text,
                              Action action, std::uint32_t icon = 0);
  struct Choice {
    Id id;
    std::string name;
  };
  struct FormField {
    const char *caption;
    std::string initial;
    std::uint32_t maximum;
    std::vector<Choice> choices{};
    Id chosen{};
    bool coordinate{};
    bool list{};
    bool initial_focus{};
  };
  struct Form;
  using FormSubmit = std::function<bool(Form &)>;
  struct AlternateAction {
    const char *label;
    FormSubmit action;
  };
  void form(const char *title, std::string_view explanation,
            const char *confirm, std::initializer_list<FormField> fields,
            FormSubmit submit,
            std::vector<AlternateAction> alternates = {},
            bool scroll_body = false,
            std::optional<AlternateAction> body_action = std::nullopt);
  plainroot_ui_widget *menu_item(plainroot_ui_widget *menu, const char *text,
                                 Action action);
  bool build_tools(plainroot_ui_widget *toolbar);
  void update_toolbar(bool compact);
  bool build_document_bar(plainroot_ui_widget *bar);
  void update_document_bar();
  bool build_inspector(plainroot_ui_widget *body);
  bool build_legend(plainroot_ui_widget *parent);
  void update_panels();
  void update_inspector();
  void refresh(bool refit = false);
  void status(const char *message);
  bool apply(std::span<const Command> commands);
  bool apply(const Command &command) { return apply(std::span(&command, 1)); }
  void redraw();
  void toggle_model();
  void show_outline();
  void close_outline();
  void toggle_inspector();
  void set_panels(bool model, bool inspector);
  plainroot_ui_widget *profile_add_menu() const;
  void show_add_menu();
  void show_more_menu();
  void show_file_menu();
  void new_model();
  void new_flowchart();
  void new_erd();
  void new_uml_class();
  void new_bpmn();
  void new_sysml();
  void new_document(Profile profile);
  void open_model();
  void save_model();
  void save_model_as();
  void choose_file(bool save);
  void choose_path(bool save);
  void confirm_discard(const char *title, std::function<void()> action);
  bool load(std::string path, const char **error = nullptr);
  bool save(std::string path, bool replace_existing);
  void install_shortcuts();
  void show_problem();
  void show_warnings(std::size_t page = 0);
  void show_proposals();
  void review_proposal(std::string_view id);
  void preview_moves(std::string_view id);
  void show_move_preview(std::string_view id, const MoveEffect &move);
  bool clear_move_preview();
  void add_person();
  void add_system();
  void add_container();
  void add_start();
  void add_process();
  void add_decision();
  void add_end();
  void add_entity();
  void add_class();
  void add_start_event();
  void add_task();
  void add_exclusive_gateway();
  void add_end_event();
  void add_part();
  void add_requirement();
  void add_element(ElementKind kind);
  void add_context_view();
  void add_container_view();
  void add_standalone_view();
  void add_view(ViewKind kind);
  void add_relationship();
  void add_association();
  void add_generalization();
  bool save_relationship(Form &input, std::optional<Id> id, Relationship relationship);
  void edit_process_relationship(std::optional<Id> id,
                                 std::optional<AuthoringField> focus = std::nullopt);
  void edit_structural_relationship(std::optional<Id> id, RelationshipKind kind);
  void show_members(Id id);
  void edit_member(Id id, std::optional<std::size_t> index, MemberKind kind);
  std::vector<Choice>
  element_choices(std::optional<ElementKind> kind = std::nullopt) const;
  void edit_selection();
  void edit_properties(std::optional<AuthoringField> focus);
  void rename_item(Id id);
  void edit_route();
  void edit_route_position(Id view, Id relationship, Id part);
  void move_selection();
  void move_by_click();
  bool commit_click_move(Point position);
  bool nudge_placement(Point delta);
  bool cancel_click_move();
  void focus_next_region();
  void focus_previous_region();
  void focus_region(bool backwards);
  static plainroot_ui_widget *focused_within(plainroot_ui_widget *widget);
  bool arrange_panes(bool split);
  void reset_panes();
  void reveal_selection();
  void find_selection_in_views();
  Point introduction_point() const;
  void place_selection();
  void remove_selection();
  void delete_selection();
  void focus_after_delete(Id id, std::optional<Id> element_parent);
  void undo();
  void redo();
  void fit();
  void zoom_in();
  void zoom_out();
  void set_view(Id id);
  void select(Id id, bool from_navigator);
  void sync_navigator(bool reset_tree = false);
  void previous_model_page();
  void next_model_page();
  void update_view_labels();
  void resize(std::uint32_t width);
  static void tree_event(void *data, plainroot_ui_widget *,
                         const plainroot_ui_tree_event_v1 *event);

  plainroot_ui_context *context_;
  plainroot_toolkit_window *window_{};
  DiagramCanvas canvas_;
  Document document_{"model"};
  Proposals proposals_{document_};
  Id view_{};
  Id selected_{};
  bool compact_{};
  bool inspector_visible_{true};
  bool wide_{true};
  bool model_visible_{true};
  enum class Pane { diagram, model, inspector };
  std::optional<Pane> narrow_pane_;
  std::optional<bool> wide_model_;
  std::optional<bool> wide_inspector_;
  bool panes_split_{};
  static constexpr float inspector_minimum = 252;
  plainroot_ui_widget *body_{};
  plainroot_ui_widget *navigator_split_{};
  plainroot_ui_widget *inspector_split_{};
  plainroot_ui_widget *reset_panes_action_{};
  plainroot_ui_widget *navigator_{};
  plainroot_ui_widget *header_{};
  plainroot_toolkit_app_bar *app_bar_{};
  struct BrandImage {
    plainroot_render_image_id id{};
    uint32_t width{}, height{};
  } brand_image_;
  plainroot_ui_widget *toolbar_{};
  plainroot_ui_widget *model_action_{};
  plainroot_ui_widget *inspector_action_{};
  plainroot_ui_widget *more_action_{};
  plainroot_ui_widget *more_menu_{};
  plainroot_ui_widget *view_item_{};
  plainroot_ui_widget *undo_item_{};
  plainroot_ui_widget *redo_item_{};
  plainroot_ui_widget *file_action_{};
  plainroot_ui_widget *save_action_{};
  plainroot_ui_widget *document_name_{};
  plainroot_ui_widget *document_state_{};
  plainroot_ui_widget *surface_{};
  plainroot_ui_widget *inspector_{};
  plainroot_ui_widget *kind_{};
  plainroot_ui_widget *endpoints_{};
  plainroot_ui_widget *view_state_{};
  plainroot_ui_widget *edit_{};
  plainroot_ui_widget *place_{};
  plainroot_ui_widget *move_{};
  plainroot_ui_widget *move_click_{};
  plainroot_ui_widget *route_{};
  plainroot_ui_widget *remove_{};
  plainroot_ui_widget *reveal_{};
  plainroot_ui_widget *find_in_views_{};
  plainroot_ui_widget *delete_{};
  plainroot_ui_widget *undo_{};
  plainroot_ui_widget *redo_{};
  plainroot_ui_widget *add_menu_{};
  plainroot_ui_widget *flowchart_add_menu_{};
  plainroot_ui_widget *erd_add_menu_{};
  plainroot_ui_widget *uml_add_menu_{};
  plainroot_ui_widget *bpmn_add_menu_{};
  plainroot_ui_widget *sysml_add_menu_{};
  plainroot_ui_widget *file_menu_{};
  std::string path_;
  std::string saved_bytes_;
  bool bundled_example_{};
  bool displayed_dirty_{};
  bool allow_close_{};
  std::optional<bool> choosing_file_;
  plainroot_ui_widget *status_{};
  plainroot_ui_widget *problems_{};
  plainroot_ui_widget *proposals_action_{};
  std::optional<Issue> issue_;
  std::vector<AuthoringWarning> warnings_;
  std::shared_ptr<Form> form_;
  plainroot_ui_widget *tree_{};
  plainroot_ui_widget *outline_entry_{};
  plainroot_ui_widget *outline_close_{};
  bool outline_visible_{};
  Id outline_view_{};
  Revision outline_revision_{};
  std::string outline_document_;
  plainroot_ui_widget *search_{};
  plainroot_ui_widget *view_filter_{};
  plainroot_ui_widget *navigation_empty_{};
  bool in_this_view_{};
  plainroot_ui_widget *pages_{};
  plainroot_ui_widget *previous_page_{};
  plainroot_ui_widget *page_label_{};
  plainroot_ui_widget *next_page_{};
  std::size_t page_index_{};
  std::size_t page_count_{};
  plainroot_ui_widget *legend_{};
  std::array<plainroot_ui_widget *, 3> node_legend_{};
  plainroot_ui_widget *boundary_legend_{};
  plainroot_ui_widget *relationship_legend_{};
  std::optional<std::pair<Id, Id>> click_move_;
  plainroot_ui_widget *title_{};
  plainroot_ui_widget *view_scope_{};
  plainroot_ui_widget *preview_banner_{};
  std::optional<std::string> preview_proposal_;
  plainroot_ui_widget *selection_{};
  std::set<std::uint64_t> tree_nodes_;
  std::set<std::uint64_t> collapsed_nodes_;
  std::map<std::uint64_t, std::uint64_t> tree_parents_;
  std::vector<std::unique_ptr<ButtonBinding>> buttons_;
};

} // namespace plainroot::modeler
