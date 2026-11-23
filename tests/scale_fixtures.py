#!/usr/bin/env python3
"""Generate the deterministic 100/150 and 1,000/1,500 acceptance fixtures."""

import argparse
import json
from pathlib import Path


def fixture(count):
    elements = [
        dict(id=1, kind="system", parent=0, name="Notes service", description="", technology="")
    ]
    placements = []
    for index in range(count):
        identifier = index + 2
        contained = index >= count // 10
        description = "Synchronizes personal notes for multilingual readers مُستخدِم עברית Deutsch" if index % 9 == 0 else ""
        elements.append(dict(id=identifier, kind="container" if contained else "person",
                             parent=1 if contained else 0, name=f"Architecture element {identifier}",
                             description=description, technology="SQLite" if contained else ""))
        column, row = index % 10, index // 10
        placements.append(dict(element=identifier, position=[column * 310, row * 168]))

    relationships = []
    routes = []
    for index in range(3 * count // 2):
        identifier = count + 2 + index
        source = index % count
        # Rows mix ordinary, parallel and return edges in reproducible groups.
        target = (source + (1 if source % 10 != 9 else -1)) % count
        if source % 5 == 4:
            target = source - 1
        label = "Replicates note state and metadata to the next service" if index % 37 == 0 else f"Reads notes {index + 1}"
        relationships.append(dict(id=identifier, source=2 + source, target=2 + target,
                                  label=label, technology=""))
        routes.append(dict(relationship=identifier, bends=[], labelOffset=[0, 18]))

    view = count + 2 + len(relationships)
    return dict(schemaVersion=1, profileVersion=1, documentId=f"modeler-scale-{count}",
                nextId=view + 1, elements=elements, relationships=relationships,
                views=[dict(id=view, kind="container", system=1, title=f"Notes service · {count}",
                            placements=placements, routes=routes)])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path)
    directory = parser.parse_args().directory
    directory.mkdir(parents=True, exist_ok=True)
    for count in (100, 1000):
        (directory / f"scale-{count}.model.json").write_text(
            json.dumps(fixture(count), ensure_ascii=False, indent=2) + "\n", encoding="utf-8"
        )


if __name__ == "__main__":
    main()
