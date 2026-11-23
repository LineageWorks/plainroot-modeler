#include "diagram.hpp"
#include "model_file.hpp"

#include <cstdlib>
#include <filesystem>
#include <iostream>

#include <unistd.h>

using namespace plainroot::modeler;

void check(bool result, const char *message) {
  if (!result) {
    std::cerr << message << '\n';
    std::exit(1);
  }
}

int main(int argc, char **argv) {
  check(argc == 3, "two fixture paths");
  for (const auto &[path, count] :
       {std::pair{argv[1], 100}, std::pair{argv[2], 1000}}) {
    auto loaded = read_model(path);
    check(loaded.has_value(), "open scale fixture");
    const auto view_id = loaded->views.begin()->first;
    Document doc(loaded->document_id);
    check(!doc.open(std::move(*loaded)), "load model");
    const auto scene = make_scene(
        doc.model(), view_id,
        [](std::string_view text, LabelRole role) {
          return Point{std::min(200.0, text.size() * 7.0),
                       role == LabelRole::title ? 18.0 : 14.0};
        },
        [](ElementKind) { return "element"; });
    check(scene.nodes.size() == static_cast<std::size_t>(count) &&
              scene.edges.size() == static_cast<std::size_t>(3 * count / 2) &&
              scene.boundary,
          "expected scene counts and system boundary");
    Camera camera;
    camera.fit(scene.bounds, {0, 0, 1366, 768});
    for (const auto index : {0, count / 2, count - 1}) {
      const auto &node = scene.nodes[index];
      const auto local = Point{node.box.x + 6, node.box.y + 6};
      auto pick = scene.pick(camera, camera.project(local));
      check(pick && pick->id == node.id && pick->kind == HitKind::node,
            "pick node by stable ID");
    }
    const auto original = encode(doc.model());
    const auto item = scene.nodes.back().id;
    const auto current = doc.model().views.at(view_id).placements.at(item);
    const std::vector<Command> commands{
        RenameElement{item, "Scale fixture edited"},
        MovePlacement{view_id, item, {current.x + 16, current.y + 16}}};
    check(!doc.apply(commands), "apply edits at scale");
    char temporary[] = "/tmp/plainroot-modeler-scale.XXXXXX";
    const auto *directory = mkdtemp(temporary);
    check(directory != nullptr, "temporary directory");
    const auto target = std::filesystem::path(directory) / "reopen.model.json";
    check(write_model(target.string(), doc.model(), false).has_value(),
          "persist large edit");
    const auto reopened = read_model(target.string());
    check(reopened && *reopened == doc.model(),
          "preserve edits across native I/O");
    std::filesystem::remove_all(directory);
    check(doc.undo() && encode(doc.model()) == original, "exact undo at scale");
  }
}
