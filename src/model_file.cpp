#include "model_file.hpp"

#include <plainroot/core/filesystem.hpp>
#include <plainroot/core/filesystem_atomic_writer.hpp>

#include <jansson.h>

#include <cstdlib>
#include <fcntl.h>
#include <filesystem>
#include <limits>
#include <memory>
#include <new>
#include <sys/file.h>
#include <unistd.h>
#include <utility>

namespace plainroot::modeler {
namespace {

constexpr json_int_t schema_version = 1;
constexpr json_int_t profile_version = 1;
constexpr std::size_t maximum_nesting = 12;

struct JsonDeleter {
  void operator()(json_t *value) const { json_decref(value); }
};
using Json = std::unique_ptr<json_t, JsonDeleter>;

struct DirectoryLock {
  int descriptor = -1;
  ~DirectoryLock() {
    if (descriptor >= 0)
      close(descriptor);
  }

  bool acquire(std::string_view path) {
    const auto parent = std::filesystem::path(path).parent_path();
    descriptor = open(parent.empty() ? "." : parent.c_str(),
                      O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    return descriptor >= 0 && flock(descriptor, LOCK_EX | LOCK_NB) == 0;
  }
};

void field(json_t *object, const char *name, Json value) {
  if (!value || json_object_set(object, name, value.get()) != 0)
    throw std::bad_alloc();
}

void append(json_t *array, Json value) {
  if (!value || json_array_append(array, value.get()) != 0)
    throw std::bad_alloc();
}

Json point_json(Point point) {
  return Json(json_pack("[f,f]", point.x == 0 ? 0.0 : point.x,
                        point.y == 0 ? 0.0 : point.y));
}

Json view_json(Id id, const View &view) {
  Json result(json_pack(
      "{s:I,s:s,s:I,s:s}", "id", json_int_t(id), "kind",
      view_kind_key(view.kind), "system",
      json_int_t(view.system), "title", view.title.c_str()));
  Json placements(json_array());
  for (const auto &[element, position] : view.placements) {
    Json entry(json_pack("{s:I}", "element", json_int_t(element)));
    field(entry.get(), "position", point_json(position));
    append(placements.get(), std::move(entry));
  }
  field(result.get(), "placements", std::move(placements));

  Json routes(json_array());
  for (const auto &[relationship, route] : view.routes) {
    Json entry(json_pack("{s:I}", "relationship", json_int_t(relationship)));
    Json bends(json_array());
    for (Point bend : route.bends)
      append(bends.get(), point_json(bend));
    field(entry.get(), "bends", std::move(bends));
    field(entry.get(), "labelOffset", point_json(route.label_offset));
    append(routes.get(), std::move(entry));
  }
  field(result.get(), "routes", std::move(routes));
  return result;
}

const json_t *member(const json_t *object, const char *key) {
  return json_object_get(object, key);
}

std::optional<Id> id_field(const json_t *object, const char *key,
                           bool allow_zero = false) {
  const auto *value = member(object, key);
  if (!json_is_integer(value))
    return std::nullopt;
  const auto integer = json_integer_value(value);
  if (integer < (allow_zero ? 0 : 1) ||
      integer > std::numeric_limits<Id>::max())
    return std::nullopt;
  return static_cast<Id>(integer);
}

std::optional<std::string> text_field(const json_t *object, const char *key,
                                      bool optional = false) {
  const auto *value = member(object, key);
  if (value == nullptr && optional)
    return std::string{};
  if (!json_is_string(value))
    return std::nullopt;
  return std::string(json_string_value(value), json_string_length(value));
}

std::optional<Point> read_point(const json_t *array) {
  if (!json_is_array(array) || json_array_size(array) != 2)
    return std::nullopt;
  const auto *x = json_array_get(array, 0);
  const auto *y = json_array_get(array, 1);
  if (!json_is_number(x) || !json_is_number(y))
    return std::nullopt;
  return Point{json_number_value(x), json_number_value(y)};
}

std::optional<ElementKind> read_element_kind(const std::string &name) {
  for (const auto kind : {ElementKind::person, ElementKind::system,
                          ElementKind::container, ElementKind::start,
                          ElementKind::process, ElementKind::decision,
                          ElementKind::end})
    if (name == element_kind_key(kind))
      return kind;
  return std::nullopt;
}

std::optional<Issue> read_element(Model &model, const json_t *value,
                                  bool legacy) {
  const auto id = id_field(value, "id");
  const auto kind_text = text_field(value, "kind");
  const auto kind = kind_text ? read_element_kind(*kind_text) : std::nullopt;
  const auto parent = id_field(value, "parent", true);
  auto name = text_field(value, "name");
  auto description = text_field(value, "description");
  auto technology = text_field(value, "technology", legacy);
  if (!id || !kind || !parent || !name || !description || !technology ||
      json_object_size(value) != (legacy ? 5u : 6u))
    return Issue{Problem::invalid_json, id.value_or(0)};
  Element element{*kind, *parent, std::move(*name), std::move(*description),
                  std::move(*technology)};
  if (!model.elements.emplace(*id, std::move(element)).second)
    return Issue{Problem::invalid_id, *id};
  return std::nullopt;
}

std::optional<Issue> read_relationship(Model &model, const json_t *value,
                                       bool legacy) {
  const auto id = id_field(value, "id");
  const auto source = id_field(value, "source");
  const auto target = id_field(value, "target");
  auto label = text_field(value, "label");
  auto technology = text_field(value, "technology", legacy);
  if (!id || !source || !target || !label || !technology ||
      json_object_size(value) != (legacy ? 4u : 5u))
    return Issue{Problem::invalid_json, id.value_or(0)};
  Relationship relationship{*source, *target, std::move(*label),
                            std::move(*technology)};
  if (!model.relationships.emplace(*id, std::move(relationship)).second)
    return Issue{Problem::invalid_id, *id};
  return std::nullopt;
}

std::optional<Issue> read_placements(View &view, Id view_id,
                                     const json_t *values) {
  if (!json_is_array(values))
    return Issue{Problem::invalid_json, 0, view_id};
  if (json_array_size(values) > maximum_elements)
    return Issue{Problem::size_limit, 0, view_id};
  size_t index;
  json_t *value;
  json_array_foreach(values, index, value) {
    const auto id = id_field(value, "element");
    const auto point = read_point(member(value, "position"));
    if (!id || !point || json_object_size(value) != 2)
      return Issue{Problem::invalid_json, id.value_or(0), view_id};
    if (!view.placements.emplace(*id, *point).second)
      return Issue{Problem::invalid_id, *id, view_id};
  }
  return std::nullopt;
}

std::optional<Issue> read_routes(View &view, Id view_id, const json_t *values) {
  if (!json_is_array(values))
    return Issue{Problem::invalid_json, 0, view_id};
  if (json_array_size(values) > maximum_relationships)
    return Issue{Problem::size_limit, 0, view_id};
  size_t index;
  json_t *value;
  json_array_foreach(values, index, value) {
    const auto id = id_field(value, "relationship");
    const auto offset = read_point(member(value, "labelOffset"));
    const auto *bends = member(value, "bends");
    if (!id || !offset || !json_is_array(bends) || json_object_size(value) != 3)
      return Issue{Problem::invalid_json, id.value_or(0), view_id};
    if (json_array_size(bends) > maximum_bends)
      return Issue{Problem::size_limit, *id, view_id};
    Route route{{}, *offset};
    size_t bend_index;
    json_t *bend;
    json_array_foreach(bends, bend_index, bend) {
      auto point = read_point(bend);
      if (!point)
        return Issue{Problem::invalid_json, *id, view_id};
      route.bends.push_back(*point);
    }
    if (!view.routes.emplace(*id, std::move(route)).second)
      return Issue{Problem::invalid_id, *id, view_id};
  }
  return std::nullopt;
}

std::optional<Issue> read_view(Model &model, const json_t *value, bool) {
  const auto id = id_field(value, "id");
  const auto kind = text_field(value, "kind");
  const auto system = id_field(value, "system", model.profile == Profile::flowchart);
  auto title = text_field(value, "title");
  if (!id || !kind || !system || !title || json_object_size(value) != 6)
    return Issue{Problem::invalid_json, 0, id.value_or(0)};
  std::optional<ViewKind> parsed;
  for (const auto candidate : {ViewKind::context, ViewKind::container, ViewKind::flowchart})
    if (*kind == view_kind_key(candidate))
      parsed = candidate;
  if (!parsed)
    return Issue{Problem::invalid_json, 0, *id};
  View view{*parsed, *system, std::move(*title), {}, {}};
  if (auto issue = read_placements(view, *id, member(value, "placements")))
    return issue;
  if (auto issue = read_routes(view, *id, member(value, "routes")))
    return issue;
  if (!model.views.emplace(*id, std::move(view)).second)
    return Issue{Problem::invalid_id, 0, *id};
  return std::nullopt;
}

using RecordReader = std::optional<Issue> (*)(Model &, const json_t *, bool);

std::optional<Issue> read_array(Model &model, const json_t *values,
                                std::size_t limit, RecordReader read,
                                bool legacy) {
  if (!json_is_array(values))
    return Issue{Problem::invalid_json};
  if (json_array_size(values) > limit)
    return Issue{Problem::size_limit};
  size_t index;
  json_t *value;
  json_array_foreach(values, index, value) {
    if (auto issue = read(model, value, legacy))
      return issue;
  }
  return std::nullopt;
}

bool nesting_exceeds_limit(std::string_view bytes) {
  std::size_t depth = 0;
  bool string = false;
  bool escaped = false;
  for (char byte : bytes) {
    if (escaped) {
      escaped = false;
    } else if (string && byte == '\\') {
      escaped = true;
    } else if (byte == '"') {
      string = !string;
    } else if (!string) {
      if ((byte == '[' || byte == '{') && ++depth > maximum_nesting)
        return true;
      if ((byte == ']' || byte == '}') && depth > 0)
        --depth;
    }
  }
  return false;
}

} // namespace

std::expected<std::string, Issue> encode(const Model &model) {
  if (auto issue = validate(model))
    return std::unexpected(*issue);
  try {
    Json root(json_pack("{s:I,s:I,s:s,s:I}", "schemaVersion", schema_version,
                        "profileVersion", profile_version, "documentId",
                        model.document_id.c_str(), "nextId",
                        json_int_t(model.next_id)));
    if (model.profile == Profile::flowchart)
      field(root.get(), "profile", Json(json_string("flowchart")));
    Json elements(json_array());
    for (const auto &[id, element] : model.elements) {
      append(elements.get(),
             Json(json_pack("{s:I,s:s,s:I,s:s,s:s,s:s}", "id", json_int_t(id),
                            "kind", element_kind_key(element.kind), "parent",
                            json_int_t(element.parent), "name",
                            element.name.c_str(), "description",
                            element.description.c_str(), "technology",
                            element.technology.c_str())));
    }
    field(root.get(), "elements", std::move(elements));
    Json relationships(json_array());
    for (const auto &[id, relationship] : model.relationships) {
      append(relationships.get(),
             Json(json_pack("{s:I,s:I,s:I,s:s,s:s}", "id", json_int_t(id),
                            "source", json_int_t(relationship.source), "target",
                            json_int_t(relationship.target), "label",
                            relationship.label.c_str(), "technology",
                            relationship.technology.c_str())));
    }
    field(root.get(), "relationships", std::move(relationships));
    Json views(json_array());
    for (const auto &[id, view] : model.views)
      append(views.get(), view_json(id, view));
    field(root.get(), "views", std::move(views));

    std::unique_ptr<char, decltype(&std::free)> dumped(
        json_dumps(root.get(), JSON_INDENT(2) | JSON_SORT_KEYS), std::free);
    if (!dumped)
      return std::unexpected(Issue{Problem::invalid_document});
    std::string bytes(dumped.get());
    bytes += '\n';
    if (bytes.size() > maximum_document_bytes)
      return std::unexpected(Issue{Problem::size_limit});
    return bytes;
  } catch (const std::bad_alloc &) {
    return std::unexpected(Issue{Problem::size_limit});
  }
}

std::expected<Model, Issue> decode(std::string_view bytes) {
  if (bytes.empty())
    return std::unexpected(Issue{Problem::invalid_json});
  if (bytes.size() > maximum_document_bytes || nesting_exceeds_limit(bytes))
    return std::unexpected(Issue{Problem::size_limit});
  json_error_t error{};
  Json root(
      json_loadb(bytes.data(), bytes.size(), JSON_REJECT_DUPLICATES, &error));
  if (!root)
    return std::unexpected(
        Issue{Problem::invalid_json, 0, 0,
              error.line > 0 ? static_cast<std::size_t>(error.line) : 0,
              error.column > 0 ? static_cast<std::size_t>(error.column) : 0});
  const auto schema = id_field(root.get(), "schemaVersion", true);
  if (!schema)
    return std::unexpected(Issue{Problem::invalid_json});
  const bool legacy = *schema == 0;
  if (!legacy && (*schema != schema_version ||
                  id_field(root.get(), "profileVersion") != profile_version))
    return std::unexpected(Issue{Problem::unsupported_version});

  auto document_id = text_field(root.get(), "documentId");
  const auto next_id = id_field(root.get(), "nextId");
  const bool explicit_profile = member(root.get(), "profile") != nullptr;
  if (explicit_profile && (legacy || text_field(root.get(), "profile") != "flowchart"))
    return std::unexpected(Issue{Problem::unsupported_version});
  if (!document_id || !next_id ||
      json_object_size(root.get()) != (legacy ? 6u : 7u + explicit_profile))
    return std::unexpected(Issue{Problem::invalid_json});
  Model model{std::move(*document_id), *next_id, {}, {}, {}};
  if (explicit_profile)
    model.profile = Profile::flowchart;
  if (auto issue = read_array(model, member(root.get(), "elements"),
                              maximum_elements, read_element, legacy))
    return std::unexpected(*issue);
  if (auto issue = read_array(model, member(root.get(), "relationships"),
                              maximum_relationships, read_relationship, legacy))
    return std::unexpected(*issue);
  if (auto issue = read_array(model, member(root.get(), "views"), maximum_views,
                              read_view, legacy))
    return std::unexpected(*issue);
  if (auto issue = validate(model))
    return std::unexpected(*issue);
  return model;
}

std::expected<Model, FileError> read_model(std::string_view path,
                                          std::string *file_bytes) {
  core::filesystem::Buffer buffer;
  const auto result =
      core::filesystem::read_utf8(path, buffer, {maximum_document_bytes});
  if (result != PLAINROOT_CORE_FS_OK)
    return std::unexpected(FileError{result, std::nullopt});
  auto model = decode(buffer.text());
  if (!model)
    return std::unexpected(FileError{PLAINROOT_CORE_FS_OK, model.error()});
  if (file_bytes)
    file_bytes->assign(buffer.text());
  return std::move(*model);
}

std::expected<SaveOutcome, FileError>
write_model(std::string_view path, const Model &model, bool replace_existing,
            std::optional<std::string_view> expected_bytes,
            std::string *saved_bytes) {
  auto bytes = encode(model);
  if (!bytes)
    return std::unexpected(FileError{PLAINROOT_CORE_FS_OK, bytes.error()});
  std::uint32_t flags = PLAINROOT_CORE_FS_WRITE_DURABLE;
  flags |= replace_existing ? PLAINROOT_CORE_FS_WRITE_PRESERVE_PERMISSIONS
                            : PLAINROOT_CORE_FS_WRITE_NO_REPLACE;
  core::filesystem::AtomicWriter writer;
  if (const auto result = writer.open(path, {flags});
      result != PLAINROOT_CORE_FS_OK)
    return std::unexpected(FileError{result, std::nullopt});
  if (const auto result = writer.write(*bytes); result != PLAINROOT_CORE_FS_OK)
    return std::unexpected(FileError{result, std::nullopt});

  // Serialize Modeler replacements and compare the original bytes just before
  // committing. Other programs can still replace the path between this check
  // and the rename because they do not share this lock.
  DirectoryLock lock;
  if (replace_existing && !lock.acquire(path))
    return std::unexpected(FileError{PLAINROOT_CORE_FS_IO_ERROR, std::nullopt});
  if (expected_bytes) {
    core::filesystem::Metadata metadata;
    const auto observed = core::filesystem::stat(path, metadata);
    if (observed == PLAINROOT_CORE_FS_NOT_FOUND ||
        (observed == PLAINROOT_CORE_FS_OK &&
         metadata.kind != PLAINROOT_CORE_FS_ENTRY_REGULAR_FILE))
      return std::unexpected(FileError{PLAINROOT_CORE_FS_BUSY, std::nullopt});
    if (observed != PLAINROOT_CORE_FS_OK)
      return std::unexpected(FileError{observed, std::nullopt});
    core::filesystem::Buffer current;
    const auto result = core::filesystem::read_bytes(
        path, current, {maximum_document_bytes});
    if (result == PLAINROOT_CORE_FS_NOT_FOUND ||
        result == PLAINROOT_CORE_FS_TOO_LARGE ||
        (result == PLAINROOT_CORE_FS_OK && current.text() != *expected_bytes))
      return std::unexpected(FileError{PLAINROOT_CORE_FS_BUSY, std::nullopt});
    if (result != PLAINROOT_CORE_FS_OK)
      return std::unexpected(FileError{result, std::nullopt});
  }
  const auto result = writer.commit();
  if (result != PLAINROOT_CORE_FS_OK &&
      result != PLAINROOT_CORE_FS_COMMITTED_NOT_DURABLE)
    return std::unexpected(FileError{result, std::nullopt});
  if (saved_bytes)
    *saved_bytes = std::move(*bytes);
  return result == PLAINROOT_CORE_FS_OK ? SaveOutcome::durable
                                      : SaveOutcome::durability_unconfirmed;
}

} // namespace plainroot::modeler
