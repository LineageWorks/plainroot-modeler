#pragma once

#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <variant>
#include <vector>

namespace plainroot::modeler {

using Id = std::uint32_t;
using Revision = std::uint64_t;

inline constexpr std::size_t maximum_document_bytes = 16 * 1024 * 1024;
inline constexpr std::size_t maximum_elements = 4096;
inline constexpr std::size_t maximum_relationships = 8192;
inline constexpr std::size_t maximum_views = 128;
inline constexpr std::size_t maximum_bends = 64;
inline constexpr double maximum_coordinate = 1'000'000.0;

enum class Profile { c4, flowchart };
enum class ElementKind { person, system, container, start, process, decision, end };
enum class ViewKind { context, container, flowchart };

constexpr bool is_flowchart_node(ElementKind kind) {
  return kind == ElementKind::start || kind == ElementKind::process ||
         kind == ElementKind::decision || kind == ElementKind::end;
}

const char *element_kind_key(ElementKind kind);
const char *view_kind_key(ViewKind kind);

struct Point {
  double x{};
  double y{};
  bool operator==(const Point &) const = default;
};

struct Element {
  ElementKind kind{};
  Id parent{};
  std::string name;
  std::string description;
  std::string technology;
  bool operator==(const Element &) const = default;
};

struct Relationship {
  Id source{};
  Id target{};
  std::string label;
  std::string technology;
  bool operator==(const Relationship &) const = default;
};

struct Route {
  std::vector<Point> bends;
  Point label_offset;
  bool operator==(const Route &) const = default;
};

// The first profile places an element at most once in a given view.
struct View {
  ViewKind kind{};
  Id system{};
  std::string title;
  std::map<Id, Point> placements;
  std::map<Id, Route> routes;
  bool operator==(const View &) const = default;
};

struct Model {
  std::string document_id;
  Id next_id{1};
  std::map<Id, Element> elements;
  std::map<Id, Relationship> relationships;
  std::map<Id, View> views;
  Profile profile{Profile::c4};
  bool operator==(const Model &) const = default;
};

enum class Problem {
  invalid_document,
  invalid_id,
  invalid_text,
  invalid_kind,
  invalid_parent,
  invalid_scope,
  invalid_position,
  missing_endpoint,
  invalid_transition,
  invalid_decision_branches,
  missing_item,
  size_limit,
  stale_revision,
  unsupported_version,
  invalid_json,
};

struct Issue {
  Problem problem;
  Id item{};
  Id view{};
  std::size_t line{};
  std::size_t column{};
  bool operator==(const Issue &) const = default;
};

enum class AuthoringField { description, technology, decision_branches };

struct AuthoringWarning {
  Id item;
  AuthoringField field;
  bool operator==(const AuthoringWarning &) const = default;
};

struct DeletionImpact {
  std::set<Id> elements;
  std::set<Id> relationships;
  std::set<Id> removed_views;
  std::set<Id> changed_views;
};

std::optional<Issue> validate(const Model &model);
std::vector<AuthoringWarning> completeness_warnings(const Model &model);
bool in_scope(const View &view, Id id, const Element &element);
bool references_shared_item(const View &view, Id id);
DeletionImpact deletion_impact(const Model &model, Id id);

struct PutElement {
  Id id;
  Element element;
};
struct RenameElement {
  Id id;
  std::string name;
};
struct DeleteElement {
  Id id;
};
struct PutRelationship {
  Id id;
  Relationship relationship;
};
struct DeleteRelationship {
  Id id;
};
struct PutView {
  Id id;
  View view;
};
struct DeleteView {
  Id id;
};
struct PlaceElement {
  Id view;
  Id element;
  Point position;
};
struct MovePlacement {
  Id view;
  Id element;
  Point position;
};
struct RemovePlacement {
  Id view;
  Id element;
};
struct ShowRelationship {
  Id view;
  Id relationship;
  Route route;
};
struct HideRelationship {
  Id view;
  Id relationship;
};

using Command =
    std::variant<PutElement, RenameElement, DeleteElement, PutRelationship,
                 DeleteRelationship, PutView, DeleteView, PlaceElement,
                 MovePlacement, RemovePlacement, ShowRelationship,
                 HideRelationship>;

// A history entry is an immutable snapshot. Views can retain a snapshot while
// a command validates its replacement. Navigation state belongs to the UI.
class Document {
public:
  explicit Document(std::string document_id);

  const Model &model() const { return *current_; }
  std::shared_ptr<const Model> snapshot() const { return current_; }
  Revision revision() const { return revision_; }
  Id next_id() const { return next_id_; }
  bool dirty() const;
  bool can_undo() const { return !undo_.empty(); }
  bool can_redo() const { return !redo_.empty(); }

  std::optional<Issue> apply(const Command &command);
  std::optional<Issue> apply(std::span<const Command> commands,
                             std::optional<Revision> base = std::nullopt);
  std::optional<Issue> open(Model model);
  void mark_saved() { saved_ = current_; }
  bool undo();
  bool redo();

private:
  using Snapshot = std::shared_ptr<const Model>;
  static void record(std::vector<Snapshot> &history, const Snapshot &snapshot);

  Snapshot current_;
  Snapshot saved_;
  std::vector<Snapshot> undo_;
  std::vector<Snapshot> redo_;
  Revision revision_{1};
  Id next_id_{1};
};

} // namespace plainroot::modeler
