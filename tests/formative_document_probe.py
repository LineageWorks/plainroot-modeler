#!/usr/bin/env python3
"""Check saved Notes-model checkpoints from the formative study."""

import argparse
from copy import deepcopy
import json
from pathlib import Path


FIXTURE = Path(__file__).resolve().parents[1] / "fixtures" / "notes.model.json"
READER = 1
NOTES_APPLICATION = 3
CONTEXT = 8
CONTAINER = 9


def item(items, key, value):
    matches = [entry for entry in items if entry[key] == value]
    if len(matches) != 1:
        raise ValueError(f"expected exactly one {key} {value}")
    return matches[0]


def view(document, view_id):
    return item(document["views"], "id", view_id)


def add_connection(expected, actual):
    existing = {entry["id"] for entry in expected["relationships"]}
    added = [entry for entry in actual["relationships"] if entry["id"] not in existing]
    if len(added) != 1:
        raise ValueError("expected one added relationship")
    relation = added[0]
    if (relation["source"], relation["target"]) != (READER, NOTES_APPLICATION):
        raise ValueError("expected a directed Reader to Notes application relationship")
    if not relation["label"].strip():
        raise ValueError("the added relationship needs a label")
    relationship_id = relation["id"]
    if not expected["nextId"] <= relationship_id < actual["nextId"]:
        raise ValueError("the added relationship needs a new stable ID")
    route = item(view(actual, CONTAINER)["routes"], "relationship", relationship_id)
    expected["relationships"].append(relation)
    view(expected, CONTAINER)["routes"].append(route)
    expected["nextId"] = actual["nextId"]


def rename_and_move(expected, actual):
    item(expected["elements"], "id", READER)["name"] = "Subscriber"
    placement = item(view(expected, CONTEXT)["placements"], "element", READER)
    position = item(view(actual, CONTEXT)["placements"], "element", READER)["position"]
    if placement["position"] == position:
        raise ValueError("the Reader's context placement did not move")
    placement["position"] = position


def incident_relationships(document):
    return {entry["id"] for entry in document["relationships"]
            if READER in (entry["source"], entry["target"])}


def remove_placement(diagram, incident):
    diagram["placements"] = [entry for entry in diagram["placements"]
                             if entry["element"] != READER]
    diagram["routes"] = [route for route in diagram["routes"]
                         if route["relationship"] not in incident]


def check(checkpoint, start, actual):
    expected = deepcopy(start)
    if checkpoint == "connect":
        add_connection(expected, actual)
    elif checkpoint == "rename-move":
        rename_and_move(expected, actual)
    elif checkpoint in ("remove-context", "remove-container"):
        view_id = CONTEXT if checkpoint == "remove-context" else CONTAINER
        remove_placement(view(expected, view_id), incident_relationships(start))
    elif checkpoint == "delete":
        incident = incident_relationships(start)
        expected["elements"] = [entry for entry in expected["elements"]
                                if entry["id"] != READER]
        expected["relationships"] = [entry for entry in expected["relationships"]
                                     if entry["id"] not in incident]
        for diagram in expected["views"]:
            remove_placement(diagram, incident)
    differences = [key for key in sorted(expected.keys() | actual.keys())
                   if key not in expected or key not in actual or expected[key] != actual[key]]
    if differences:
        raise ValueError(f"unexpected document sections: {', '.join(differences)}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("checkpoint", choices=(
        "connect", "rename-move", "remove-context", "remove-container", "delete", "restored"
    ))
    parser.add_argument("saved_model", type=Path)
    args = parser.parse_args()
    try:
        start = json.loads(FIXTURE.read_text(encoding="utf-8"))
        actual = json.loads(args.saved_model.read_text(encoding="utf-8"))
        check(args.checkpoint, start, actual)
    except (OSError, ValueError, KeyError, TypeError, AttributeError) as error:
        parser.exit(1, f"{args.checkpoint}: {error}\n")
    print(f"{args.checkpoint}: saved Notes model matches the expected checkpoint")


if __name__ == "__main__":
    main()
