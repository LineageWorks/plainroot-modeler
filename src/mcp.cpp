#include "mcp.hpp"

#include <jansson.h>

#include <cstdio>
#include <cstdlib>
#include <limits>

namespace plainroot::modeler {
namespace {

using Json = std::unique_ptr<json_t, decltype(&json_decref)>;

Json json(json_t *value) { return Json(value, json_decref); }

Json parse(std::string_view bytes) {
  return json(bytes.size() <= maximum_mcp_message
                  ? json_loadb(bytes.data(), bytes.size(),
                               JSON_REJECT_DUPLICATES, nullptr)
                  : nullptr);
}

std::string dump(const json_t *value) {
  std::unique_ptr<char, decltype(&std::free)> bytes(
      value ? json_dumps(value, JSON_COMPACT | JSON_ENSURE_ASCII) : nullptr,
      std::free);
  return bytes ? std::string(bytes.get()) : std::string{};
}

std::string_view str(json_t *value) {
  return json_is_string(value) ? std::string_view(json_string_value(value),
                                                  json_string_length(value))
                               : std::string_view{};
}

std::string_view str(json_t *object, const char *key) {
  return str(json_object_get(object, key));
}

std::optional<Id> id(json_t *object, const char *key) {
  auto *value = json_object_get(object, key);
  const auto numeric = json_integer_value(value);
  if (!json_is_integer(value) || numeric <= 0 ||
      numeric > std::numeric_limits<Id>::max())
    return std::nullopt;
  return static_cast<Id>(numeric);
}

json_t *position(Point point) { return json_pack("[f,f]", point.x, point.y); }

std::string error(json_t *id, int code, const char *message) {
  return dump(json(json_pack("{s:s,s:O,s:{s:i,s:s}}", "jsonrpc", "2.0", "id",
                             id ? id : json_null(), "error", "code", code,
                             "message", message))
                  .get());
}

std::string reply(json_t *id, json_t *result) {
  return dump(json(json_pack("{s:s,s:O,s:o}", "jsonrpc", "2.0", "id", id,
                             "result", result))
                  .get());
}

json_t *tool_error(const char *reason) {
  return json_pack("{s:b,s:[{s:s,s:s}]}", "isError", 1, "content", "type",
                   "text", "text", reason);
}

std::string outcome(json_t *payload) {
  const auto owned = json(payload);
  const auto fallback = dump(owned.get());
  auto result = json(json_pack("{s:b,s:O,s:[{s:s,s:s}]}", "isError", 0,
                               "structuredContent", owned.get(), "content",
                               "type", "text", "text", fallback.c_str()));
  auto bytes = dump(result.get());
  if (bytes.empty() || bytes.size() > maximum_mcp_message - 128)
    return dump(
        json(tool_error("Response exceeds the limit. Request a smaller page."))
            .get());
  return bytes;
}

const char *status_name(ProposalStatus status) {
  switch (status) {
  case ProposalStatus::pending:
    return "pending";
  case ProposalStatus::accepted:
    return "accepted";
  case ProposalStatus::rejected:
    return "rejected";
  case ProposalStatus::stale:
    return "stale";
  case ProposalStatus::invalid:
    return "invalid";
  }
  return "invalid";
}

json_t *proposal_result(const Proposal &proposal, bool retry) {
  return json_pack(
      "{s:s,s:s,s:b,s:I,s:I}", "requestId", proposal.request.id.c_str(),
      "status", status_name(proposal.status), "retry", retry, "baseRevision",
      static_cast<json_int_t>(proposal.request.base_revision),
      "acceptedRevision", static_cast<json_int_t>(proposal.accepted_revision));
}

std::optional<ProposalRequest> proposal_request(json_t *args) {
  const auto request_id = str(args, "requestId");
  const auto document_id = str(args, "documentId");
  auto *base = json_object_get(args, "baseRevision");
  auto *edits = json_object_get(args, "edits");
  auto *summary = json_object_get(args, "summary");
  if (!json_is_object(args) || json_object_size(args) != 5 ||
      request_id.empty() || document_id.empty() || !json_is_integer(base) ||
      json_integer_value(base) <= 0 || !json_is_array(edits) ||
      !json_is_string(summary) || json_array_size(edits) > 32)
    return std::nullopt;
  ProposalRequest result{std::string(request_id),
                         std::string(document_id),
                         static_cast<Revision>(json_integer_value(base)),
                         std::string(str(summary)),
                         {}};
  for (std::size_t i = 0; i < json_array_size(edits); ++i) {
    auto *edit = json_array_get(edits, i);
    const auto kind = str(edit, "kind");
    const auto element = id(edit, "elementId");
    if (!element)
      return std::nullopt;
    if (kind == "rename" && json_object_size(edit) == 3 &&
        json_is_string(json_object_get(edit, "name"))) {
      result.edits.emplace_back(
          ProposedRename{*element, std::string(str(edit, "name"))});
    } else if (kind == "move" && json_object_size(edit) == 4) {
      const auto view = id(edit, "viewId");
      auto *point = json_object_get(edit, "position");
      auto *x = json_array_get(point, 0);
      auto *y = json_array_get(point, 1);
      if (!view || json_array_size(point) != 2 || !json_is_number(x) ||
          !json_is_number(y))
        return std::nullopt;
      result.edits.emplace_back(ProposedMove{
          *view, *element, {json_number_value(x), json_number_value(y)}});
    } else {
      return std::nullopt;
    }
  }
  return result;
}

std::string read_model_page(const Document &document, json_t *args) {
  const auto &model = document.model();
  const auto view_id = id(args, "viewId");
  const auto view = view_id ? model.views.find(*view_id) : model.views.end();
  auto *offset_arg = json_object_get(args, "offset");
  auto *limit_arg = json_object_get(args, "limit");
  const auto offset_value = json_integer_value(offset_arg);
  const auto limit_value = json_integer_value(limit_arg);
  const auto rejected = [](const char *message) {
    return dump(json(tool_error(message)).get());
  };
  const std::size_t permitted = (view_id.has_value() ? 1 : 0) +
                                (offset_arg ? 1 : 0) + (limit_arg ? 1 : 0);
  if ((json_object_get(args, "viewId") &&
       (!view_id || view == model.views.end())) ||
      json_object_size(args) != permitted ||
      (offset_arg &&
       (!json_is_integer(offset_arg) || offset_value < 0 ||
        offset_value > static_cast<json_int_t>(maximum_relationships))) ||
      (limit_arg &&
       (!json_is_integer(limit_arg) || limit_value < 1 || limit_value > 32)))
    return rejected("Invalid page or unknown view.");
  const auto offset = static_cast<std::size_t>(offset_value);
  const auto limit = limit_value ? static_cast<std::size_t>(limit_value) : 12;
  auto elements = json(json_array());
  auto relationships = json(json_array());
  auto views = json(json_array());
  const auto append_page = [offset, limit](const auto &collection, auto include,
                                           auto append) {
    std::size_t seen = 0;
    for (const auto &[id, entry] : collection) {
      if (include(id)) {
        if (seen >= offset && seen < offset + limit)
          append(id, entry);
        ++seen;
      }
    }
    return static_cast<json_int_t>(seen);
  };
  const auto num_elements = append_page(
      model.elements,
      [&](Id id) { return !view_id || view->second.placements.contains(id); },
      [&](Id id, const Element &value) {
        const auto locations =
            view_id ? json(position(view->second.placements.at(id)))
                    : json(json_incref(json_null()));
        auto entry = json(json_pack("{s:I,s:s,s:I,s:s,s:O}", "id",
                                        static_cast<json_int_t>(id), "kind",
                                        element_kind_key(value.kind), "parentId",
                                        static_cast<json_int_t>(value.parent),
                                        "name", value.name.c_str(), "position",
                                        locations.get()));
        if (has_members(model.profile))
          json_object_set_new(entry.get(), "memberCount",
                              json_integer(static_cast<json_int_t>(value.members.size())));
        json_array_append_new(elements.get(), entry.release());
      });
  const auto num_relationships = append_page(
      model.relationships,
      [&](Id id) { return !view_id || view->second.routes.contains(id); },
      [&](Id id, const Relationship &value) {
        auto entry = json(json_pack("{s:I,s:I,s:I,s:s}", "id", static_cast<json_int_t>(id),
                      "sourceId", static_cast<json_int_t>(value.source),
                      "targetId", static_cast<json_int_t>(value.target),
                      "label", value.label.c_str()));
        if (has_typed_relationships(model.profile))
          json_object_set_new(entry.get(), "kind",
                              json_string(relationship_kind_key(value.kind)));
        if (has_members(model.profile)) {
          json_object_set_new(entry.get(), "sourceMultiplicity",
                              json_string(multiplicity_key(value.source_multiplicity)));
          json_object_set_new(entry.get(), "targetMultiplicity",
                              json_string(multiplicity_key(value.target_multiplicity)));
        }
        json_array_append_new(relationships.get(), entry.release());
      });
  const auto num_views = append_page(
      model.views, [&](Id id) { return !view_id || id == *view_id; },
      [&](Id id, const View &value) {
        json_array_append_new(
            views.get(),
            json_pack("{s:I,s:s,s:I,s:s}", "id", static_cast<json_int_t>(id),
                      "kind",
                      view_kind_key(value.kind),
                      "systemId", static_cast<json_int_t>(value.system),
                      "title", value.title.c_str()));
      });
  auto result = json(json_pack(
      "{s:s,s:I,s:I,s:I,s:I,s:I,s:I,s:o,s:o,s:o}", "documentId",
      model.document_id.c_str(), "revision",
      static_cast<json_int_t>(document.revision()), "offset",
      static_cast<json_int_t>(offset), "limit", static_cast<json_int_t>(limit),
      "elementCount", num_elements, "relationshipCount", num_relationships,
      "viewCount", num_views, "elements", elements.release(), "relationships",
      relationships.release(), "views", views.release()));
  if (has_typed_relationships(model.profile))
    json_object_set_new(result.get(), "profile", json_string(profile_key(model.profile)));
  return outcome(result.release());
}

constexpr auto tools_json = R"({
  "tools": [
    {
      "name": "modeler_read",
      "description": "Read a page of the active model. Supply viewId for view-local positions. Offset and limit apply independently to each collection.",
      "annotations": {"readOnlyHint": true},
      "inputSchema": {
        "type": "object",
        "properties": {
          "viewId": {"type": "integer", "minimum": 1},
          "offset": {"type": "integer", "minimum": 0},
          "limit": {"type": "integer", "minimum": 1, "maximum": 32}
        },
        "additionalProperties": false
      }
    },
    {
      "name": "modeler_propose",
      "description": "Queue a shared rename and/or a view-local move for review in Modeler. The document changes only after approval in the window.",
      "inputSchema": {
        "type": "object",
        "properties": {
          "requestId": {"type": "string", "minLength": 1, "maxLength": 128},
          "documentId": {"type": "string", "minLength": 1, "maxLength": 128},
          "baseRevision": {"type": "integer", "minimum": 1},
          "summary": {"type": "string", "maxLength": 1024},
          "edits": {
            "type": "array", "minItems": 1, "maxItems": 32,
            "items": {"oneOf": [
              {
                "type": "object",
                "properties": {
                  "kind": {"const": "rename"},
                  "elementId": {"type": "integer", "minimum": 1},
                  "name": {"type": "string", "minLength": 1, "maxLength": 512}
                },
                "required": ["kind", "elementId", "name"],
                "additionalProperties": false
              },
              {
                "type": "object",
                "properties": {
                  "kind": {"const": "move"},
                  "elementId": {"type": "integer", "minimum": 1},
                  "viewId": {"type": "integer", "minimum": 1},
                  "position": {"type": "array", "minItems": 2, "maxItems": 2, "items": {"type": "number"}}
                },
                "required": ["kind", "elementId", "viewId", "position"],
                "additionalProperties": false
              }
            ]}
          }
        },
        "required": ["requestId", "documentId", "baseRevision", "summary", "edits"],
        "additionalProperties": false
      }
    },
    {
      "name": "modeler_proposal_status",
      "description": "Read the recorded outcome of a proposal in the current application session.",
      "annotations": {"readOnlyHint": true},
      "inputSchema": {
        "type": "object",
        "properties": {"requestId": {"type": "string"}},
        "required": ["requestId"],
        "additionalProperties": false
      }
    }
  ]
})";

} // namespace

std::string model_tool(std::string_view input, const Document &document,
                       Proposals &proposals) {
  const auto request = parse(input);
  auto *args = json_object_get(request.get(), "arguments");
  const auto name = str(request.get(), "name");
  const auto rejected = [](const char *message) {
    return dump(json(tool_error(message)).get());
  };
  if (!json_is_object(request.get()) || (args && !json_is_object(args)))
    return rejected("Invalid tool arguments.");
  if (name == "modeler_read")
    return read_model_page(document, args);
  if (name == "modeler_proposal_status") {
    const auto *proposal = proposals.find(str(args, "requestId"));
    return proposal ? outcome(proposal_result(*proposal, false))
                    : rejected("Unknown request ID.");
  }
  if (name == "modeler_propose") {
    auto proposal = proposal_request(args);
    if (!proposal)
      return rejected("Invalid proposal arguments.");
    const auto result = proposals.submit(std::move(*proposal));
    if (result.delivery == Delivery::request_id_conflict)
      return rejected("Request ID was already used with different content.");
    if (result.delivery == Delivery::full)
      return rejected("The session proposal limit has been reached.");
    if (!result.proposal)
      return rejected("Invalid proposal.");
    return outcome(
        proposal_result(*result.proposal, result.delivery == Delivery::retry));
  }
  return rejected("Unknown Modeler tool.");
}

std::string McpSession::message(std::string_view input,
                                const ToolEndpoint &endpoint) {
  const auto request = parse(input);
  if (!request)
    return error(nullptr, -32700, "Parse error");
  auto *id = json_object_get(request.get(), "id");
  const auto method = str(request.get(), "method");
  if (!json_is_object(request.get()) ||
      str(request.get(), "jsonrpc") != "2.0" || method.empty() ||
      (id && !json_is_string(id) && !json_is_integer(id)))
    return error(nullptr, -32600, "Invalid request");
  if (!id) {
    if (method == "notifications/initialized" && state_ == State::initializing)
      state_ = State::ready;
    return {};
  }
  if (method == "ping")
    return reply(id, json_object());
  auto *params = json_object_get(request.get(), "params");
  if (method == "initialize" && state_ == State::new_session) {
    const auto version = str(params, "protocolVersion");
    if (version.empty() ||
        !json_is_object(json_object_get(params, "capabilities")) ||
        !json_is_object(json_object_get(params, "clientInfo")))
      return error(id, -32602, "Invalid initialization parameters");
    state_ = State::initializing;
    const bool previous = version == "2025-06-18" || version == "2025-03-26";
    return reply(id, json_pack("{s:s,s:{s:{}},s:{s:s,s:s}}", "protocolVersion",
                               previous ? version.data() : "2025-11-25",
                               "capabilities", "tools", "serverInfo", "name",
                               "plainroot-modeler", "version", "0.1.0"));
  }
  if (state_ != State::ready)
    return error(id, -32002, "Server is not initialized");
  if (method == "tools/list")
    return reply(id, parse(tools_json).release());
  if (method == "tools/call") {
    const auto tool = str(params, "name");
    if (tool != "modeler_read" && tool != "modeler_propose" &&
        tool != "modeler_proposal_status")
      return error(id, -32602, "Unknown tool");
    const auto response = parse(endpoint(dump(params)));
    return reply(
        id, response
                ? json_incref(response.get())
                : tool_error("Could not reach the active Modeler session."));
  }
  return error(id, -32601, "Method not found");
}

} // namespace plainroot::modeler
