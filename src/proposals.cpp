#include "proposals.hpp"

#include <algorithm>
#include <cmath>

namespace plainroot::modeler {
namespace {

constexpr std::size_t maximum_proposals = 128;
constexpr std::size_t maximum_proposed_edits = 32;

bool valid_request(const ProposalRequest &request) {
  if (request.id.empty() || request.id.size() > 128 ||
      request.document_id.empty() || request.document_id.size() > 128 ||
      request.base_revision == 0 || request.summary.size() > 1024 ||
      request.edits.empty() || request.edits.size() > maximum_proposed_edits)
    return false;
  return std::ranges::all_of(request.edits, [](const ProposedEdit &edit) {
    if (const auto *rename = std::get_if<ProposedRename>(&edit))
      return rename->name.size() <= 512;
    const auto &move = std::get<ProposedMove>(edit);
    return std::isfinite(move.position.x) && std::isfinite(move.position.y);
  });
}

std::vector<Command> commands(const ProposalRequest &request) {
  std::vector<Command> result;
  for (const auto &edit : request.edits) {
    if (const auto *rename = std::get_if<ProposedRename>(&edit))
      result.emplace_back(RenameElement{rename->element, rename->name});
    else {
      const auto &move = std::get<ProposedMove>(edit);
      result.emplace_back(
          MovePlacement{move.view, move.element, move.position});
    }
  }
  return result;
}

std::vector<ProposalEffect> preview(const ProposalRequest &request,
                                    const Model &before, const Model &after) {
  std::vector<ProposalEffect> result;
  for (const auto &edit : request.edits) {
    if (const auto *rename = std::get_if<ProposedRename>(&edit)) {
      const auto &old_name = before.elements.at(rename->element).name;
      const auto &name = after.elements.at(rename->element).name;
      if (old_name == name ||
          std::ranges::any_of(result, [&](const auto &effect) {
            const auto *previous = std::get_if<RenameEffect>(&effect);
            return previous && previous->element == rename->element;
          }))
        continue;
      RenameEffect effect{rename->element, old_name, name, {}};
      for (const auto &[id, view] : before.views)
        if (view.placements.contains(rename->element) ||
            (view.kind == ViewKind::container &&
             view.system == rename->element))
          effect.views.push_back(view.title);
      result.emplace_back(std::move(effect));
    } else {
      const auto &move = std::get<ProposedMove>(edit);
      const auto &view = before.views.at(move.view);
      const auto old_point = view.placements.at(move.element);
      const auto point = after.views.at(move.view).placements.at(move.element);
      if (old_point == point ||
          std::ranges::any_of(result, [&](const auto &effect) {
            const auto *previous = std::get_if<MoveEffect>(&effect);
            return previous && previous->element == move.element &&
                   previous->view == move.view;
          }))
        continue;
      result.emplace_back(MoveEffect{move.view, view.title, move.element,
                                     before.elements.at(move.element).name,
                                     old_point, point});
    }
  }
  return result;
}

} // namespace

ProposalDelivery Proposals::submit(ProposalRequest request) {
  if (!valid_request(request))
    return {Delivery::invalid_request};
  if (auto entry = entries_.find(request.id); entry != entries_.end()) {
    if (entry->second.request != request)
      return {Delivery::request_id_conflict};
    mark_stale(entry->second);
    return {Delivery::retry, &entry->second};
  }
  if (entries_.size() >= maximum_proposals)
    return {Delivery::full};

  const std::string id = request.id;
  Proposal entry;
  entry.request = std::move(request);
  mark_stale(entry);
  if (entry.status == ProposalStatus::pending) {
    auto candidate = document_;
    entry.issue =
        candidate.apply(commands(entry.request), entry.request.base_revision);
    if (entry.issue)
      entry.status = ProposalStatus::invalid;
    else
      entry.effects =
          preview(entry.request, document_.model(), candidate.model());
  }
  auto [record, inserted] = entries_.emplace(id, std::move(entry));
  try {
    order_.push_back(id);
  } catch (...) {
    entries_.erase(record);
    throw;
  }
  return {Delivery::recorded, &record->second};
}

void Proposals::mark_stale(Proposal &entry) {
  if (entry.status == ProposalStatus::pending &&
      (entry.request.document_id != document_.model().document_id ||
       entry.request.base_revision != document_.revision())) {
    entry.status = ProposalStatus::stale;
    entry.issue = Issue{Problem::stale_revision};
  }
}

const Proposal *Proposals::find(std::string_view id) {
  const auto found = entries_.find(id);
  if (found == entries_.end())
    return nullptr;
  mark_stale(found->second);
  return &found->second;
}

std::vector<const Proposal *> Proposals::recent() {
  std::vector<const Proposal *> result;
  for (auto item = order_.rbegin(); item != order_.rend(); ++item)
    result.push_back(find(*item));
  return result;
}

const Proposal *Proposals::decide(std::string_view id, bool accept) {
  const auto found = entries_.find(id);
  if (found == entries_.end())
    return nullptr;
  auto &entry = found->second;
  mark_stale(entry);
  if (entry.status != ProposalStatus::pending)
    return &entry;
  if (!accept) {
    entry.status = ProposalStatus::rejected;
  } else {
    entry.issue =
        document_.apply(commands(entry.request), entry.request.base_revision);
    if (entry.issue) {
      entry.status = entry.issue->problem == Problem::stale_revision
                         ? ProposalStatus::stale
                         : ProposalStatus::invalid;
    } else {
      entry.status = ProposalStatus::accepted;
      entry.accepted_revision = document_.revision();
    }
  }
  return &entry;
}

} // namespace plainroot::modeler
