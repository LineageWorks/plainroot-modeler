#include "model_file.hpp"
#include "proposals.hpp"

#include <cstdlib>
#include <iostream>

using namespace plainroot::modeler;

void check(bool result, const char *message) {
  if (!result) {
    std::cerr << message << '\n';
    std::exit(1);
  }
}

int main(int argc, char **argv) {
  check(argc == 2, "reference fixture path");
  auto input = read_model(argv[1]);
  check(input.has_value(), "read reference fixture");
  Document document(input->document_id);
  check(!document.open(*input), "open reference fixture");
  Proposals proposals(document);
  const auto before = encode(document.model());
  const auto unchanged = [&] {
    check(encode(document.model()) == before,
          "proposal preserves canonical document bytes");
    check(!document.can_undo() && !document.can_redo() && !document.dirty(),
          "proposal preserves clean history");
  };
  const auto request = [&](std::string id) {
    return ProposalRequest{
        std::move(id),
        document.model().document_id,
        document.revision(),
        "Rename the reader and move its context placement",
        {ProposedRename{1, "Subscriber"}, ProposedMove{8, 1, {96, 124}}}};
  };
  auto reject = request("reject");
  const auto pending = proposals.submit(reject);
  check(pending.delivery == Delivery::recorded &&
            pending.proposal->effects.size() == 2,
        "reviewable effects");
  const auto &rename = std::get<RenameEffect>(pending.proposal->effects[0]);
  const auto &move = std::get<MoveEffect>(pending.proposal->effects[1]);
  check(rename.before == "Reader" && rename.after == "Subscriber" &&
            rename.views.size() == 2,
        "shared rename preview");
  check(move.view == 8 && move.before == Point{52, 110} &&
            move.after == Point{96, 124},
        "view-local position preview");
  unchanged();
  check(proposals.decide(reject.id, false)->status == ProposalStatus::rejected,
        "reject");
  check(proposals.submit(reject).delivery == Delivery::retry &&
            proposals.submit(reject).proposal->status ==
                ProposalStatus::rejected,
        "retry outcome");
  std::get<ProposedRename>(reject.edits[0]).name = "Changed retry";
  check(proposals.submit(reject).delivery == Delivery::request_id_conflict,
        "reject reused id");
  unchanged();

  auto system_rename = request("system-rename");
  system_rename.edits = {ProposedRename{2, "Shared notes"}};
  const auto system = proposals.submit(system_rename);
  check(system.proposal && system.proposal->effects.size() == 1 &&
            std::get<RenameEffect>(system.proposal->effects.front()).views ==
                std::vector<std::string>{"Notes service system context",
                                         "Notes service containers"},
        "a system rename names both the placement and boundary views");
  unchanged();

  auto invalid = request("invalid");
  std::get<ProposedMove>(invalid.edits[1]).element = 1234;
  const auto bad = proposals.submit(invalid);
  check(bad.proposal->status == ProposalStatus::invalid &&
            bad.proposal->effects.empty() && bad.proposal->issue.has_value(),
        "reject invalid mixed batch at preview");
  check(proposals.decide(invalid.id, true)->status == ProposalStatus::invalid,
        "no accept invalid");
  unchanged();

  auto missing = request("missing");
  missing.edits = {ProposedRename{1234, "Missing"}};
  check(proposals.submit(missing).proposal->issue->problem ==
            Problem::missing_item,
        "missing element");
  auto wrong_doc = request("wrong-doc");
  wrong_doc.document_id = "other-document";
  check(proposals.submit(wrong_doc).proposal->status == ProposalStatus::stale,
        "wrong document");
  unchanged();

  auto stale = request("stale");
  check(proposals.submit(stale).proposal->status == ProposalStatus::pending,
        "store pending");
  check(!document.apply(RenameElement{1, "Manual edit"}),
        "manual revision change");
  const auto edited = encode(document.model());
  const auto revision = document.revision();
  check(proposals.decide(stale.id, true)->status == ProposalStatus::stale &&
            proposals.submit(stale).proposal->status == ProposalStatus::stale,
        "recheck stale revision");
  check(encode(document.model()) == edited && document.revision() == revision &&
            document.can_undo() && !document.can_redo(),
        "stale does not alter current edits or history");
  check(document.undo() && encode(document.model()) == before,
        "reset from manual edit");

  auto accept = request("accept");
  check(proposals.submit(accept).proposal->status == ProposalStatus::pending,
        "fresh request pending");
  check(proposals.decide(accept.id, true)->status == ProposalStatus::accepted &&
            document.model().elements.at(1).name == "Subscriber" &&
            document.model().views.at(8).placements.at(1) == Point{96, 124} &&
            document.model().views.at(9).placements.at(1) == Point{28, 160},
        "apply both scopes");
  const auto accepted_revision = document.revision();
  check(proposals.submit(accept).proposal->accepted_revision ==
                accepted_revision &&
            proposals.decide(accept.id, true)->accepted_revision ==
                accepted_revision &&
            document.revision() == accepted_revision,
        "accept replay is idempotent");
  check(document.undo() && encode(document.model()) == before &&
            !document.can_undo(),
        "one undo restores the whole accepted batch exactly");
}
