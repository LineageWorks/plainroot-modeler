#pragma once

#include "model.hpp"

#include <string_view>

namespace plainroot::modeler {

struct ProposedRename {
  Id element;
  std::string name;
  bool operator==(const ProposedRename &) const = default;
};

struct ProposedMove {
  Id view;
  Id element;
  Point position;
  bool operator==(const ProposedMove &) const = default;
};

using ProposedEdit = std::variant<ProposedRename, ProposedMove>;

struct ProposalRequest {
  std::string id;
  std::string document_id;
  Revision base_revision{};
  std::string summary;
  std::vector<ProposedEdit> edits;
  bool operator==(const ProposalRequest &) const = default;
};

enum class ProposalStatus { pending, accepted, rejected, stale, invalid };

struct RenameEffect {
  Id element;
  std::string before;
  std::string after;
  std::vector<std::string> views;
};

struct MoveEffect {
  Id view;
  std::string view_title;
  Id element;
  std::string element_name;
  Point before;
  Point after;
};

using ProposalEffect = std::variant<RenameEffect, MoveEffect>;

struct Proposal {
  ProposalRequest request;
  ProposalStatus status{ProposalStatus::pending};
  std::optional<Issue> issue;
  Revision accepted_revision{};
  std::vector<ProposalEffect> effects;
};

enum class Delivery {
  recorded,
  retry,
  request_id_conflict,
  invalid_request,
  full
};

struct ProposalDelivery {
  Delivery delivery;
  const Proposal *proposal{};
};

class Proposals {
public:
  explicit Proposals(Document &document) : document_(document) {}

  ProposalDelivery submit(ProposalRequest request);
  const Proposal *find(std::string_view id);
  std::vector<const Proposal *> recent();
  const Proposal *decide(std::string_view id, bool accept);

private:
  void mark_stale(Proposal &entry);
  Document &document_;
  std::map<std::string, Proposal, std::less<>> entries_;
  std::vector<std::string> order_;
};

} // namespace plainroot::modeler
