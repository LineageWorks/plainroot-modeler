#include "workspace_form.hpp"

#include "model_file.hpp"
#include "strings.hpp"

#include <unicode/unistr.h>

#include <algorithm>
#include <array>
#include <filesystem>
#include <random>

namespace plainroot::modeler {
namespace {

std::string new_document_id() {
  constexpr std::string_view digits = "0123456789abcdef";
  std::random_device source;
  std::uniform_int_distribution<unsigned> digit(0, 15);
  std::string id(32, '0');
  for (auto &character : id)
    character = digits[digit(source)];
  return id;
}

} // namespace

bool Workspace::build_document_bar(plainroot_ui_widget *bar) {
  file_action_ = button(bar, _("File"), &Workspace::show_file_menu);
  save_action_ = button(bar, _("Save"), &Workspace::save_model);
  if (!file_action_ || !save_action_)
    return false;
  plainroot_ui_button_set_style_v1(save_action_,
                                  PLAINROOT_UI_BUTTON_STYLE_FILLED_TONAL);
  file_menu_ = plainroot_ui_menu_create_v1(context_, file_action_, 0);
  return file_menu_ &&
         menu_item(file_menu_, _("New model"), &Workspace::new_model) &&
         menu_item(file_menu_, _("New flowchart"), &Workspace::new_flowchart) &&
         menu_item(file_menu_, _("New ERD"), &Workspace::new_erd) &&
         menu_item(file_menu_, _("New UML class diagram"), &Workspace::new_uml_class) &&
         menu_item(file_menu_, _("New BPMN process"), &Workspace::new_bpmn) &&
         menu_item(file_menu_, _("New SysML model"), &Workspace::new_sysml) &&
         menu_item(file_menu_, _("Open model"), &Workspace::open_model) &&
         menu_item(file_menu_, _("Save"), &Workspace::save_model) &&
         menu_item(file_menu_, _("Save as"), &Workspace::save_model_as);
}

void Workspace::update_document_bar() {
  std::string name;
  if (path_.empty()) {
    name = bundled_example_ ? _("Notes example") : _("Untitled model");
  } else {
    auto filename = std::filesystem::path(path_).filename().native();
    std::ranges::replace_if(filename,
                            [](unsigned char c) { return c < 32 || c == 127; },
                            ' ');
    icu::UnicodeString::fromUTF8(filename).toUTF8String(name);
  }
  const bool dirty = document_.dirty();
  const char *state = dirty           ? _("Unsaved changes")
                      : path_.empty() ? _("Unsaved")
                                      : _("Saved");
  plainroot_toolkit_app_bar_set_title_v1(app_bar_, name.data(), length(name));
  plainroot_toolkit_app_bar_set_subtitle_v1(app_bar_, state, length(state));
  if (dirty && !displayed_dirty_)
    plainroot_ui_context_announce_accessibility_v1(
        context_, document_state_, state, length(state),
        PLAINROOT_UI_ACCESSIBILITY_ANNOUNCEMENT_POLITE);
  displayed_dirty_ = dirty;
}

void Workspace::show_file_menu() {
  plainroot_ui_menu_set_open_v1(file_menu_, 1);
  redraw();
}

void Workspace::confirm_discard(const char *title,
                                std::function<void()> action) {
  if (!document_.dirty()) {
    action();
    return;
  }
  form(title,
       _("This model has unsaved changes. Save them first or discard them to "
         "continue."),
       _("Discard changes"), {}, [action = std::move(action)](Form &input) {
         input.after = action;
         return true;
       });
}

int Workspace::close_requested(void *data, plainroot_toolkit_window *) {
  auto &self = *static_cast<Workspace *>(data);
  if (self.allow_close_ || !self.document_.dirty())
    return 1;
  self.confirm_discard(_("Close model"), [&self] {
    self.allow_close_ = true;
    plainroot_toolkit_window_request_close(self.window_);
  });
  return 0;
}

void Workspace::new_model() { new_document(Profile::c4); }

void Workspace::new_flowchart() { new_document(Profile::flowchart); }
void Workspace::new_erd() { new_document(Profile::erd); }
void Workspace::new_uml_class() { new_document(Profile::uml_class); }
void Workspace::new_bpmn() { new_document(Profile::bpmn); }
void Workspace::new_sysml() { new_document(Profile::sysml); }

void Workspace::new_document(Profile profile) {
  const char *action{};
  const char *title{};
  const char *instruction{};
  switch (profile) {
  case Profile::c4:
    action = _("New model");
    instruction = _("Add a software system, then create a context or container view.");
    break;
  case Profile::flowchart:
    action = _("New flowchart");
    title = _("Flowchart");
    instruction = _("Add a start, process step, decision, or end.");
    break;
  case Profile::erd:
    action = _("New ERD");
    title = _("Entity relationship diagram");
    instruction = _("Add an entity, then use Edit properties to add columns.");
    break;
  case Profile::uml_class:
    action = _("New UML class diagram");
    title = _("UML class diagram");
    instruction = _("Add a class, then use Edit properties to add members.");
    break;
  case Profile::bpmn:
    action = _("New BPMN process");
    title = _("BPMN process");
    instruction = _("Add events and tasks, then connect them with sequence flows.");
    break;
  case Profile::sysml:
    action = _("New SysML model");
    title = _("SysML requirements");
    instruction = _("Add parts and requirements, then connect a part with Satisfy.");
    break;
  }
  confirm_discard(action, [this, profile, title, instruction] {
    Model model;
    model.document_id = new_document_id();
    model.profile = profile;
    if (const auto kind = standalone_view_kind(profile)) {
      model.views.emplace(1, View{*kind, 0, title, {}, {}});
      model.next_id = 2;
    }
    document_.open(std::move(model));
    canvas_.reset_cameras();
    path_.clear();
    saved_bytes_.clear();
    bundled_example_ = false;
    view_ = selected_ = 0;
    page_index_ = 0;
    collapsed_nodes_.clear();
    issue_.reset();
    status(instruction);
    refresh(true);
  });
}

void Workspace::open_model() {
  if (!choosing_file_)
    confirm_discard(_("Open model"), [this] { choose_file(false); });
}

void Workspace::save_model() {
  if (path_.empty())
    save_model_as();
  else
    save(path_, true);
}

void Workspace::save_model_as() {
  if (!choosing_file_)
    choose_file(true);
}

void Workspace::choose_file(bool saving) {
  if (!window_)
    return;
  plainroot_toolkit_file_chooser_options_v1 options{};
  options.struct_size = sizeof(options);
  options.mode = saving ? PLAINROOT_TOOLKIT_FILE_CHOOSER_SAVE_FILE
                        : PLAINROOT_TOOLKIT_FILE_CHOOSER_OPEN_FILES;
  options.title_utf8 = saving ? _("Save model as") : _("Open model");
  options.title_length = length(options.title_utf8);
  options.accept_label_utf8 = saving ? _("Save") : _("Open");
  options.accept_label_length = length(options.accept_label_utf8);
  options.suggested_name_utf8 = saving ? "model.model.json" : nullptr;
  options.suggested_name_length =
      saving ? length(options.suggested_name_utf8) : 0;
  const auto completion =
      [](void *data, plainroot_toolkit_window *,
         plainroot_toolkit_file_chooser_result_v1 result,
         const plainroot_toolkit_file_selection_v1 *selections, uint32_t count,
         const char *) {
        auto &self = *static_cast<Workspace *>(data);
        const bool saving = self.choosing_file_.value_or(false);
        self.choosing_file_.reset();
        if (result == PLAINROOT_TOOLKIT_FILE_CHOOSER_ACCEPTED && count == 1 &&
            selections[0].local_path_bytes) {
          std::string path(selections[0].local_path_bytes,
                           selections[0].local_path_length);
          if (saving)
            self.save(std::move(path), true);
          else
            self.load(std::move(path));
        } else if (result != PLAINROOT_TOOLKIT_FILE_CHOOSER_CANCELLED) {
          self.choose_path(saving);
        }
      };
  choosing_file_ = saving;
  if (plainroot_toolkit_window_show_file_chooser_v1(
          window_, &options, completion, this) != PLAINROOT_TOOLKIT_RESULT_OK) {
    choosing_file_.reset();
    choose_path(saving);
  }
}

void Workspace::choose_path(bool saving) {
  form(saving ? _("Save to a new file") : _("Open model"),
       _("Enter a local file path."), saving ? _("Save") : _("Open"),
       {{_("File path"), "", 4096}}, [this, saving](Form &input) {
         auto path = input.get(0);
         if (path.empty())
           return input.fail(_("Enter a local file path."));
         if (saving)
           return save(std::move(path), false) ||
                  input.fail(_("Could not create the file. You can choose a different path."));
         const char *message = _("Could not open the model document.");
         return load(std::move(path), &message) || input.fail(message);
       });
}

bool Workspace::load(std::string path, const char **error) {
  std::string saved_bytes;
  auto model = read_model(path, &saved_bytes);
  if (!model) {
    const char *message = _("Could not open the model document.");
    if (const auto &issue = model.error().issue) {
      if (issue->problem == Problem::unsupported_version)
        message = _("This model uses a newer document format.");
      else if (issue->problem == Problem::invalid_kind)
        message = _("This model contains a construct that Modeler does not support.");
    }
    if (error)
      *error = message;
    else
      status(message);
    return false;
  }
  if (document_.open(std::move(*model)))
    return false;
  canvas_.reset_cameras();
  path_ = std::move(path);
  saved_bytes_ = std::move(saved_bytes);
  bundled_example_ = false;
  view_ = selected_ = 0;
  page_index_ = 0;
  collapsed_nodes_.clear();
  issue_.reset();
  status(_("Model opened"));
  refresh(true);
  return true;
}

bool Workspace::save(std::string path, bool replace_existing) {
  std::error_code error;
  const bool current =
      replace_existing && !path_.empty() &&
      (path == path_ || std::filesystem::equivalent(path, path_, error));
  const auto expected = current ? std::optional<std::string_view>(saved_bytes_)
                                : std::nullopt;
  const auto result = write_model(path, document_.model(), replace_existing,
                                  expected, &saved_bytes_);
  if (!result) {
    status(result.error().result == PLAINROOT_CORE_FS_BUSY
               ? _("The file changed on disk. Your edits are still open.")
               : _("Could not save the model."));
    return false;
  }
  path_ = std::move(path);
  bundled_example_ = false;
  document_.mark_saved();
  update_document_bar();
  status(*result == SaveOutcome::durable
             ? _("Model saved")
             : _("Model saved. Disk durability could not be confirmed."));
  return true;
}

void Workspace::install_shortcuts() {
  struct Binding {
    const char *id;
    const char *chord;
    Action action;
  };
  static constexpr Binding bindings[]{
      {"new", "Ctrl+N", &Workspace::new_model},
      {"open", "Ctrl+O", &Workspace::open_model},
      {"save", "Ctrl+S", &Workspace::save_model},
      {"save-as", "Ctrl+Shift+S", &Workspace::save_model_as},
      {"undo", "Ctrl+Z", &Workspace::undo},
      {"redo", "Ctrl+Shift+Z", &Workspace::redo},
      {"navigator", "Ctrl+1", &Workspace::toggle_model},
      {"inspector", "Ctrl+2", &Workspace::toggle_inspector},
      {"fit", "Ctrl+0", &Workspace::fit},
      {"next-region", "F6", &Workspace::focus_next_region},
      {"previous-region", "Shift+F6", &Workspace::focus_previous_region},
  };
  std::vector<plainroot_toolkit_shortcut_v1> shortcuts;
  for (const auto &binding : bindings) {
    plainroot_toolkit_shortcut_v1 shortcut{};
    shortcut.struct_size = sizeof(shortcut);
    shortcut.action_id = binding.id;
    if (plainroot_toolkit_shortcut_parse_v1(binding.chord, &shortcut.key,
                                            &shortcut.modifiers) !=
        PLAINROOT_TOOLKIT_RESULT_OK)
      continue;
    shortcut.callback = [](void *data, plainroot_toolkit_application *,
                           plainroot_toolkit_window *, const char *id) {
      auto &self = *static_cast<Workspace *>(data);
      if (self.form_ || self.choosing_file_)
        return;
      for (const auto &candidate : bindings) {
        if (std::string_view(id) == candidate.id) {
          (self.*candidate.action)();
          break;
        }
      }
    };
    shortcut.user_data = this;
    shortcuts.push_back(shortcut);
  }
  plainroot_toolkit_window_set_shortcuts_v1(window_, shortcuts.data(),
                                            shortcuts.size());
}

} // namespace plainroot::modeler
