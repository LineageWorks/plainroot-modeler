#include "workspace_form.hpp"

#include "mcp.hpp"
#include "strings.hpp"

#include <array>

namespace plainroot::modeler {
namespace {

const char *label_for(ProposalStatus status) {
  switch (status) {
  case ProposalStatus::pending:
    return _("Awaiting review");
  case ProposalStatus::accepted:
    return _("Accepted");
  case ProposalStatus::rejected:
    return _("Rejected");
  case ProposalStatus::stale:
    return _("Stale");
  case ProposalStatus::invalid:
    return _("Invalid");
  }
  return "";
}

std::string format_number(double value) {
  std::array<char, 100> text{};
  std::size_t size{};
  if (plainroot_i18n_format_number_for_tag_v1(
          nullptr, value, 1, 0, 6, 0, text.data(), text.size(), &size) ==
      PLAINROOT_I18N_RESULT_OK)
    return text.data();
  return std::to_string(value);
}

std::string format_point(Point value) {
  return "(" + format_number(value.x) + ", " + format_number(value.y) + ")";
}

std::string describe(const Proposal &proposal) {
  std::string report = label_for(proposal.status);
  if (proposal.status == ProposalStatus::stale) {
    report += "\n";
    report += _("The model changed. Ask the agent to submit a new proposal for "
                "the current revision.");
  }
  if (proposal.status == ProposalStatus::invalid) {
    report += "\n";
    report += _("The proposal contains an invalid edit and cannot be applied.");
  }
  if (!proposal.request.summary.empty()) {
    report += "\n\n";
    report += _("Agent summary");
    report += "\n" + proposal.request.summary;
  }
  for (const auto &change : proposal.effects) {
    report += "\n\n";
    if (const auto *rename = std::get_if<RenameEffect>(&change)) {
      report += _("Shared rename");
      report += " #" + std::to_string(rename->element) + "\n";
      report += rename->before + " → " + rename->after;
      for (const auto &view : rename->views)
        report += "\n• " + view;
    } else {
      const auto &move = std::get<MoveEffect>(change);
      report += _("Position in one view");
      report += "\n" + move.view_title + " #" + std::to_string(move.view);
      report += "\n" + move.element_name + " #" + std::to_string(move.element);
      report +=
          "\n" + format_point(move.before) + " → " + format_point(move.after);
    }
  }
  if (proposal.status == ProposalStatus::pending && proposal.effects.empty()) {
    report += "\n\n";
    report += _("The proposed values already match the current model.");
  }
  return report;
}

} // namespace

std::string Workspace::agent_tool(std::string_view message) {
  const auto previous_size = proposals_.recent().size();
  auto response = model_tool(message, document_, proposals_);
  if (proposals_.recent().size() > previous_size)
    status(_("Proposal received"));
  return response;
}

void Workspace::show_proposals() {
  const auto recent = proposals_.recent();
  if (recent.empty()) {
    form(_("Proposals"), _("There are no proposals in this session."), nullptr,
         {}, {});
    return;
  }
  std::vector<Choice> choices;
  std::vector<std::string> ids;
  for (const auto *item : recent) {
    ids.push_back(item->request.id);
    choices.push_back(
        {static_cast<Id>(ids.size()),
         std::string(label_for(item->status)) + " · " + item->request.id});
  }
  form(_("Proposals"), {}, _("Review"),
       {{_("Proposal"), "", 0, std::move(choices), 1}},
       [this, ids = std::move(ids)](Form &input) {
         const auto index = input.choice(0);
         if (!index)
           return input.fail(_("Choose a proposal to review."));
         input.after = [this, id = ids.at(index - 1)] { review_proposal(id); };
         return true;
       });
}

void Workspace::review_proposal(std::string_view id) {
  const auto *proposal = proposals_.find(id);
  if (!proposal)
    return;
  const auto preview = describe(*proposal);
  const auto handle = std::string(id);
  if (proposal->status != ProposalStatus::pending) {
    form(_("Review proposal"), preview, nullptr, {}, {}, std::nullopt, true);
    return;
  }
  form(
      _("Review proposal"), preview, _("Accept proposal"), {},
      [this, handle](Form &input) {
        const auto *decision = proposals_.decide(handle, true);
        if (!decision || decision->status != ProposalStatus::accepted)
          return input.fail(_("The proposal is stale or invalid."));
        refresh();
        status(_("Proposal accepted"));
        return true;
      },
      AlternateAction{
          _("Reject proposal"),
          [this, handle](Form &input) {
            const auto *decision = proposals_.decide(handle, false);
            if (!decision || decision->status != ProposalStatus::rejected)
              return input.fail(_("The proposal is stale or invalid."));
            status(_("Proposal rejected"));
            return true;
          }},
      true);
}

} // namespace plainroot::modeler
