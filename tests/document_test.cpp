#include "model_file.hpp"

#include <array>
#include <cerrno>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <limits>
#include <stdexcept>
#include <system_error>

namespace {

using namespace plainroot::modeler;

class TemporaryDirectory {
public:
  TemporaryDirectory() {
    auto pattern =
        (std::filesystem::temp_directory_path() / "plainroot-modeler-XXXXXX")
            .string();
    if (const char *directory = mkdtemp(pattern.data()))
      path = directory;
    else
      throw std::system_error(errno, std::generic_category(), "mkdtemp");
  }
  ~TemporaryDirectory() {
    std::error_code error;
    std::filesystem::remove_all(path, error);
  }
  std::filesystem::path path;
};

void require(bool result, const char *message) {
  if (!result)
    throw std::runtime_error(message);
}

std::string contents(const std::filesystem::path &path) {
  std::ifstream input(path, std::ios::binary);
  require(input.good(), "open saved file for byte comparison");
  return {std::istreambuf_iterator<char>(input), {}};
}

void test_shared_identity_and_history(const Model &model) {
  Document document("temporary");
  require(!document.open(model), "open valid fixture");
  const auto baseline = encode(document.model());
  const auto previous = document.snapshot();
  const auto revision = document.revision();
  const std::array<Command, 2> edit{RenameElement{1, "Note author"},
                                    MovePlacement{9, 1, {47, -25}}};
  require(!document.apply(edit, revision),
          "apply rename and local move as one edit");
  require(document.model().elements.at(1).name == "Note author",
          "update the shared element");
  require(document.model().views.at(8) == model.views.at(8),
          "preserve the other view");
  require(document.model().views.at(9).placements.at(1) == Point{47, -25},
          "update only selected placement");
  require(*previous == model && document.dirty(),
          "retain the previous immutable snapshot");
  require(document.revision() == revision + 1, "advance revision once");

  const auto stale = document.apply(edit, revision);
  require(stale && stale->problem == Problem::stale_revision,
          "reject the stale base revision");
  const auto changed = encode(document.model());
  require(changed && decode(*changed) == document.model(),
          "reopen both renamed views");
  require(document.undo() && encode(document.model()) == baseline,
          "undo one batch exactly");
  require(!document.dirty(), "undo to the saved contents");
  require(document.redo() && encode(document.model()) == changed,
          "redo the exact batch");
  require(document.undo(), "restore the baseline again");

  require(!document.apply(RemovePlacement{9, 1}),
          "remove a placement without deleting the model element");
  require(document.model().elements.contains(1) &&
              document.model().views.at(8).placements.contains(1),
          "retain shared identity and the other placement");
  require(!document.model().views.at(9).routes.contains(6),
          "remove the hidden placement's route");
  require(document.undo() && encode(document.model()) == baseline,
          "restore the hidden placement and its route");

  const auto reader = deletion_impact(document.model(), 1);
  require(reader.elements == std::set<Id>{1} &&
              reader.relationships == std::set<Id>{5, 6} &&
              reader.removed_views.empty() &&
              reader.changed_views == std::set<Id>{8, 9},
          "describe the reader cascade before mutating");
  require(!document.apply(DeleteElement{1}), "delete the shared element");
  require(document.model().relationships.size() == 1 &&
              !document.model().views.at(8).placements.contains(1) &&
              !document.model().views.at(9).placements.contains(1),
          "remove incident relationships and both placements");
  require(document.undo() && encode(document.model()) == baseline,
          "restore removal and routes byte for byte");
  require(document.redo() && document.undo() &&
              encode(document.model()) == baseline,
          "repeat delete and restoration");

  const auto system = deletion_impact(document.model(), 2);
  require(system.elements == std::set<Id>{2, 3, 4} &&
              system.relationships == std::set<Id>{5, 6, 7} &&
              system.removed_views == std::set<Id>{8, 9} &&
              system.changed_views.empty(),
          "describe the system cascade with entire views removed");
  require(!document.apply(DeleteElement{2}), "delete a software system");
  require(document.model().elements.size() == 1 &&
              document.model().views.empty() &&
              document.model().relationships.empty(),
          "cascade through contained elements and scoped views");
  require(document.undo() && encode(document.model()) == baseline,
          "undo all effects of deleting the system");

  const auto link = deletion_impact(document.model(), 7);
  require(link.elements.empty() && link.relationships == std::set<Id>{7} &&
              link.removed_views.empty() &&
              link.changed_views == std::set<Id>{9},
          "describe the effect of deleting one relationship");
  require(!document.apply(DeleteRelationship{7}) &&
              document.model().views.at(8) == model.views.at(8) &&
              !document.model().views.at(9).routes.contains(7),
          "delete exactly the relationship and its displayed route");
  require(document.undo() && encode(document.model()) == baseline,
          "undo the relationship deletion byte for byte");
}

void test_invalid_mutations(const Model &model) {
  Document document("temporary");
  require(!document.open(model), "open fixture for validation");
  const auto revision = document.revision();
  const auto snapshot = document.snapshot();
  const std::array<Command, 2> invalid{RenameElement{1, "Temporary"},
                                       PlaceElement{8, 3, {10, 10}}};
  const auto issue = document.apply(invalid);
  require(issue && issue->problem == Problem::invalid_scope &&
              issue->view == 8 && issue->item == 3,
          "identify the container that cannot appear in a system context view");
  require(document.snapshot() == snapshot && document.revision() == revision &&
              !document.can_undo(),
          "discard the whole invalid batch");

  const auto invalid_move = document.apply(
      MovePlacement{9, 1, {std::numeric_limits<double>::infinity(), 0}});
  require(invalid_move && invalid_move->problem == Problem::invalid_position,
          "reject nonfinite geometry");
  const auto invalid_parent = document.apply(
      PutElement{3, {ElementKind::container, 3, "Loop", {}, {}}});
  require(invalid_parent && invalid_parent->problem == Problem::invalid_parent,
          "reject containment cycles");
  const auto invalid_relationship =
      document.apply(PutRelationship{10, {1, 999, "Broken link", {}}});
  require(invalid_relationship &&
              invalid_relationship->problem == Problem::missing_endpoint,
          "reject dangling endpoints");
  require(!document.apply(RenameElement{1, model.elements.at(1).name}) &&
              document.revision() == revision,
          "skip no-op edits");
}

void test_authoring_warnings(Model model) {
  require(completeness_warnings(model).empty(),
          "the complete Notes fixture has no authoring warnings");
  model.elements.at(2).description = " \t\n";
  model.elements.at(4).technology.clear();
  model.relationships.at(7).technology.clear();
  const std::vector expected{
      AuthoringWarning{2, AuthoringField::description},
      AuthoringWarning{4, AuthoringField::technology},
      AuthoringWarning{7, AuthoringField::technology}};
  require(!validate(model) && completeness_warnings(model) == expected,
          "blank optional fields produce warnings without rejecting the model");
  const auto json = encode(model);
  require(json.has_value(), "serialize an incomplete model");
  const auto reopened = decode(*json);
  require(reopened && completeness_warnings(*reopened) == expected,
          "native JSON round trip derives the same non-blocking warnings");
}

void test_migration_and_parsing() {
  constexpr auto legacy =
      R"({"schemaVersion":0,"documentId":"legacy","nextId":3,
      "elements":[{"id":1,"kind":"person","parent":0,"name":"Reader","description":""},
                  {"id":2,"kind":"system","parent":0,"name":"Notes","description":""}],
      "relationships":[],"views":[]})";
  auto migrated = decode(legacy);
  require(migrated && migrated->elements.at(2).technology.empty(),
          "migrate the prototype document");
  auto canonical = encode(*migrated);
  require(canonical &&
              canonical->find("\"schemaVersion\": 1") != std::string::npos &&
              decode(*canonical) == *migrated,
          "save the migration in the current schema");
  auto future = decode(R"({"schemaVersion":2})");
  require(!future && future.error().problem == Problem::unsupported_version,
          "reject future schema");
  auto malformed = decode("{\n \"schemaVersion\": }");
  require(!malformed && malformed.error().line == 2,
          "report malformed JSON location");
  auto duplicate = decode(R"({"schemaVersion":1,"schemaVersion":0})");
  require(!duplicate && duplicate.error().problem == Problem::invalid_json,
          "reject duplicate JSON keys");
  auto deep = decode(std::string(13, '[') + std::string(13, ']'));
  require(!deep && deep.error().problem == Problem::size_limit,
          "enforce bounded nesting");
}

void test_atomic_save(const Model &model) {
  TemporaryDirectory temporary;
  const auto path = temporary.path / "notes.model.json";
  Document document("temporary");
  require(!document.open(model), "open fixture for save");
  require(write_model(path.string(), model, false) == SaveOutcome::durable,
          "atomically create the document");
  const auto original = contents(path);
  for (int index = 0; index < 10; ++index) {
    require(write_model(path.string(), document.model(), true) ==
                SaveOutcome::durable,
            "save a no-op snapshot");
    require(contents(path) == original, "save identical canonical UTF-8 bytes");
  }
  require(!document.apply(RenameElement{1, "Editor"}), "edit the saved file");
  auto collision = write_model(path.string(), document.model(), false);
  require(!collision && contents(path) == original && document.dirty(),
          "keep original bytes on a create collision");
  auto missing_directory = write_model(
      (temporary.path / "missing" / "file").string(), document.model(), true);
  require(!missing_directory && document.dirty(),
          "preserve dirty state on a write failure");
  require(write_model(path.string(), document.model(), true) ==
              SaveOutcome::durable,
          "atomically replace the document");
  document.mark_saved();
  auto result = read_model(path.string());
  require(result && *result == document.model() && !document.dirty(),
          "reopen the edited document");
}

void test_flowchart(const Model &model) {
  require(model.profile == Profile::flowchart && model.views.at(10).kind == ViewKind::flowchart,
          "open a native flowchart profile");
  require(completeness_warnings(model).empty(), "the two labeled branches complete the decision");
  const auto bytes = encode(model);
  require(bytes && decode(*bytes) == model, "preserve flowchart nodes, routes and labels");
  Model incompatible = model;
  incompatible.profile = Profile::c4;
  require(validate(incompatible).value().problem == Problem::invalid_kind,
          "reject flowchart nodes under the C4 profile");

  Document document("flowchart-test");
  document.open(model);
  const auto reject = [&](Relationship transition, Problem problem) {
    const auto issue = document.apply(PutRelationship{document.next_id(), std::move(transition)});
    require(issue && issue->problem == problem && document.model() == model,
            "a rejected transition preserves the document");
  };
  reject({2, 99, "Missing", {}}, Problem::missing_endpoint);
  reject({4, 3, "From end", {}}, Problem::invalid_transition);
  reject({3, 1, "Into start", {}}, Problem::invalid_transition);
  reject({2, 5, "Third", {}}, Problem::invalid_decision_branches);
  for (const auto label : {"", "  Yes  "}) {
    const auto issue = document.apply(PutRelationship{8, {2, 4, label, {}}});
    require(issue && issue->problem == Problem::invalid_decision_branches && document.model() == model,
            "reject a blank branch label or a duplicate after trimming");
  }
  require(!document.apply(DeleteRelationship{8}) &&
              completeness_warnings(document.model()) ==
                  std::vector<AuthoringWarning>{{2, AuthoringField::decision_branches}},
          "an unfinished decision remains editable and reports a warning");
  require(document.undo() && document.model() == model, "undo restores the decision and its route");
  TemporaryDirectory directory;
  const auto path = directory.path / "decision.model.json";
  require(write_model(path.string(), document.model(), false).has_value() &&
              read_model(path.string()) == model,
          "save and reopen the native flowchart from disk");
}

void test_structure(const Model &model, Profile profile) {
  require(model.profile == profile &&
              model.views.begin()->second.kind == standalone_view_kind(profile),
          "open the native notation profile");
  const auto bytes = encode(model);
  require(bytes && decode(*bytes) == model, "round-trip members, ends and routes");
  auto unknown = *bytes;
  const auto field = unknown.find("\"profile\": \"");
  require(field != std::string::npos, "write the profile discriminator");
  const auto value = field + std::string_view("\"profile\": \"").size();
  unknown.replace(value, unknown.find('"', value) - value, "unsupported-notation");
  const auto rejected = decode(unknown);
  require(!rejected && rejected.error().problem == Problem::unsupported_version,
          "reject an unknown document profile");
  Document document("structural-test");
  require(!document.open(model), "initialize a native notation document");
  const auto reject = [&](const Command &command, Problem problem) {
    const auto issue = document.apply(command);
    require(issue && issue->problem == problem && document.model() == model,
            "an invalid edit preserves the full prior document");
  };
  auto duplicate = model.elements.at(1);
  duplicate.members.push_back(duplicate.members.front());
  reject(PutElement{1, duplicate}, Problem::duplicate_member);
  auto other_kind = model.elements.at(1);
  other_kind.kind = ElementKind::process;
  reject(PutElement{1, other_kind}, Problem::invalid_kind);

  if (profile == Profile::erd) {
    const auto &foreign = model.elements.at(2).members.back();
    require(foreign.reference == ColumnReference{1, "id"},
            "persist the referenced entity and primary-key column");
    auto order = model.elements.at(2);
    order.members.back().reference->column = "email";
    reject(PutElement{2, order}, Problem::invalid_key_reference);
    order.members.back().reference->entity = 99;
    reject(PutElement{2, order}, Problem::invalid_key_reference);
    reject(DeleteElement{1}, Problem::invalid_key_reference);
    auto link = model.relationships.at(3);
    link.target_multiplicity = Multiplicity::unspecified;
    reject(PutRelationship{3, link}, Problem::invalid_multiplicity);
  } else {
    const auto &operation = model.elements.at(1).members.back();
    require(operation.parameters == "id : UUID" && operation.visibility == Visibility::public_,
            "persist the operation signature and visibility");
    auto association = model.relationships.at(4);
    association.source = 99;
    reject(PutRelationship{4, association}, Problem::missing_endpoint);
    association.source = 1;
    association.target_multiplicity = static_cast<Multiplicity>(99);
    reject(PutRelationship{4, association}, Problem::invalid_multiplicity);
    auto generalization = model.relationships.at(5);
    generalization.source = 2;
    generalization.target = 3;
    reject(PutRelationship{document.next_id(), generalization}, Problem::invalid_generalization);
    generalization.source_multiplicity = Multiplicity::one;
    reject(PutRelationship{5, generalization}, Problem::invalid_multiplicity);
  }
  require(!document.apply(RenameElement{1, "Edited"}) && document.undo() &&
              encode(document.model()) == bytes && document.redo() &&
              document.model().elements.at(1).name == "Edited",
          "undo and redo a persistent profile edit");
  TemporaryDirectory directory;
  const auto path = directory.path / "structure.model.json";
  require(write_model(path.string(), document.model(), false).has_value() &&
              read_model(path.string()) == document.model(),
          "save and reopen the edited native diagram from disk");
}

void test_process_or_requirements(const Model &model, Profile profile) {
  require(model.profile == profile &&
              model.views.begin()->second.kind == standalone_view_kind(profile),
          "open the native notation and view");
  require(completeness_warnings(model).empty(), "the bundled example is complete");
  const auto bytes = encode(model);
  require(bytes && decode(*bytes) == model, "round-trip typed relationships and routes");
  Document document("notation-test");
  require(!document.open(model), "open a fresh document from the fixture");
  const auto reject = [&](Relationship link, Problem problem) {
    const auto before = document.snapshot();
    const auto issue = document.apply(PutRelationship{document.next_id(), std::move(link)});
    require(issue && issue->problem == problem && document.snapshot() == before,
            "reject the invalid link without committing a revision");
  };
  if (profile == Profile::bpmn) {
    const auto sequence = RelationshipKind::sequence_flow;
    const auto fallback = RelationshipKind::default_sequence_flow;
    reject({2, 1, "", {}, sequence}, Problem::invalid_sequence_flow);
    reject({5, 2, "", {}, sequence}, Problem::invalid_sequence_flow);
    reject({3, 4, "", {}, fallback}, Problem::invalid_default_flow);
    reject({2, 4, "", {}, fallback}, Problem::invalid_default_flow);
    reject({3, 6, "  All details supplied  ", {}, sequence},
           Problem::duplicate_gateway_condition);
    const auto branch_id = document.next_id();
    require(!document.apply(PutRelationship{branch_id, {3, 6, "", {}, sequence}}),
            "allow a third gateway branch and preserve the incomplete draft");
    require(completeness_warnings(document.model()) ==
                std::vector<AuthoringWarning>{{branch_id, AuthoringField::gateway_condition}},
            "report the unlabeled conditional branch and accept the blank default");
    auto unknown = *bytes;
    const auto identifier = unknown.find("\"sequence-flow\"");
    require(identifier != std::string::npos, "serialize the sequence-flow kind");
    unknown.replace(identifier, std::string_view("\"sequence-flow\"").size(),
                    "\"message-flow\"");
    const auto unsupported = decode(unknown);
    require(!unsupported && unsupported.error().problem == Problem::invalid_kind &&
                unsupported.error().item == 7,
            "reject an unsupported native BPMN relationship kind");
  } else {
    const auto satisfy = RelationshipKind::satisfy;
    reject({2, 1, "", {}, satisfy}, Problem::invalid_satisfaction);
    reject({1, 1, "", {}, satisfy}, Problem::invalid_satisfaction);
    reject({1, 2, "", {}, satisfy}, Problem::invalid_satisfaction);
    reject({1, 999, "", {}, satisfy}, Problem::missing_endpoint);
    auto requirement = model.elements.at(2);
    requirement.description.clear();
    require(!document.apply(PutElement{2, requirement}) &&
                completeness_warnings(document.model()) ==
                    std::vector<AuthoringWarning>{{2, AuthoringField::requirement_text}},
            "keep an incomplete requirement and identify its missing text");
  }
  require(document.undo() && document.model() == model && document.redo() && document.dirty(),
          "undo and redo an incomplete notation draft");
  TemporaryDirectory directory;
  const auto path = directory.path / "draft.model.json";
  require(write_model(path.string(), document.model(), false).has_value() &&
              read_model(path.string()) == document.model(),
          "save and reopen the native draft through disk");
}

} // namespace

int main(int argc, char **argv) {
  if (argc != 2 && argc != 3)
    return 2;
  try {
    const auto model = read_model(argv[1]);
    require(model.has_value(), "read the model fixture");
    if (argc == 3 && std::string_view(argv[2]) == "--flowchart") {
      test_flowchart(*model);
      return 0;
    }
    if (argc == 3) {
      const std::string_view profile = argv[2];
      if (profile == "--bpmn" || profile == "--sysml") {
        test_process_or_requirements(*model, profile == "--bpmn" ? Profile::bpmn : Profile::sysml);
        return 0;
      }
      require(profile == "--erd" || profile == "--uml-class", "known test profile");
      test_structure(*model, profile == "--erd" ? Profile::erd : Profile::uml_class);
      return 0;
    }
    test_shared_identity_and_history(*model);
    test_invalid_mutations(*model);
    test_authoring_warnings(*model);
    test_migration_and_parsing();
    test_atomic_save(*model);
    return 0;
  } catch (const std::exception &error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
