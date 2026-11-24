#include "diagram.hpp"
#include "model_file.hpp"

#include <array>
#include <cmath>
#include <iostream>
#include <stdexcept>

namespace {

using namespace plainroot::modeler;

void require(bool value, const char *message) {
  if (!value)
    throw std::runtime_error(message);
}

double difference(Point left, Point right) {
  return std::hypot(left.x - right.x, left.y - right.y);
}

Point measure(std::string_view text, LabelRole role) {
  return {static_cast<double>(text.size()) * (role == LabelRole::title ? 8 : 6),
          18};
}

std::string_view kind(ElementKind kind) {
  constexpr std::array labels{"Person", "System", "Container"};
  return labels.at(static_cast<std::size_t>(kind));
}

void test_camera() {
  const Rect viewport{23, 65, 520, 377};
  const Rect diagram{-14, -62, 790, 300};
  Camera camera;
  camera.fit(diagram, viewport);
  require(difference(camera.project(diagram.center()), viewport.center()) < 0.5,
          "center the diagram in the assigned viewport");
  const Point zoom_anchor{111, 173};
  const Point logical = camera.unproject(zoom_anchor);
  camera.zoom_at(zoom_anchor, 2.0);
  require(difference(camera.project(logical), zoom_anchor) < 0.5,
          "keep the zoom anchor steady");
  camera.pan({-247, 399});
  const Point test{-204, 402};
  require(difference(camera.unproject(camera.project(test)), test) < 0.5,
          "invert the same view transform used for drawing");
}

void test_scene(Model model) {
  const auto context = make_scene(model, 8, measure, kind);
  require(context.nodes.size() == 2 && context.edges.size() == 1 &&
              !context.boundary,
          "draw the C4 system context");
  const auto original = make_scene(model, 9, measure, kind);
  require(original.nodes.size() == 3 && original.edges.size() == 2 &&
              original.boundary.has_value(),
          "draw the contained applications and a system boundary");
  require(original.nodes[0].id == context.nodes[0].id &&
              original.nodes[0].box.center() != context.nodes[0].box.center(),
          "use independent positions for the same person");

  model.elements.at(1).name = "مستخدم עברית und English";
  model.elements.at(3).name = model.elements.at(4).name;
  model.relationships.emplace(
      10, Relationship{3, 1, "Returns the saved note", "IPC"});
  model.relationships.emplace(11, Relationship{1, 3, "Opens a note", {}});
  model.next_id = 12;
  model.views.at(9).routes.emplace(10, Route{{}, {0, 55}});
  model.views.at(9).routes.emplace(11, Route{{}, {0, -60}});
  require(!validate(model), "build the mixed-label and parallel-edge fixture");
  auto scene = make_scene(model, 9, measure, kind);
  require(scene.edges.size() == 4 &&
              scene.edges[0].path != scene.edges[2].path &&
              scene.edges[0].path != scene.edges[3].path,
          "distinguish explicit parallel and return routes");
  for (const auto &edge : scene.edges) {
    require(edge.arrowhead && (*edge.arrowhead)[1] == edge.path.back(),
            "prepare each arrowhead at its route target");
    const auto &head = *edge.arrowhead;
    const auto prior = edge.path[edge.path.size() - 2];
    const Point base{(head[0].x + head[2].x) / 2,
                     (head[0].y + head[2].y) / 2};
    const auto tip = head[1];
    require((tip.x - base.x) * (tip.x - prior.x) +
                    (tip.y - base.y) * (tip.y - prior.y) >
                0,
            "point the arrowhead along the last route segment");
    for (const auto point : edge.path)
      require(edge.stroke_bounds.contains(point),
              "classify the whole route in its conservative stroke bounds");
  }
  require(scene.nodes[1].labels.front().text ==
                  scene.nodes[2].labels.front().text &&
              scene.nodes[1].id != scene.nodes[2].id,
          "keep equal display names independently selectable");
  const auto &route = original.edges[1].path;
  const Point between{(route[0].x + route[1].x) / 2,
                      (route[0].y + route[1].y) / 2};
  auto overlapping = scene;
  auto &overlap = overlapping.edges[1];
  overlap.label.box.x = overlap.bends.front().x - overlap.label.box.width / 2;
  overlap.label.box.y = overlap.bends.front().y - overlap.label.box.height / 2;
  for (double zoom : {0.5, 1.0, 2.0}) {
    Camera camera;
    camera.zoom_at({}, zoom);
    camera.pan({70, -28});
    const auto screen = [&camera](Point point) {
      return camera.project(point);
    };
    require(scene.pick(camera, screen(scene.nodes.front().box.center())) ==
                Hit{HitKind::node, 1},
            "pick the person at each zoom level");
    require(scene.pick(camera, screen({-100, -100})) == std::nullopt,
            "leave empty space unselected");
    require(scene.pick(camera, screen(scene.edges[1].label.box.center())) ==
                Hit{HitKind::label, 7},
            "pick a relationship by its label");
    require(original.pick(camera, screen(between)) == Hit{HitKind::edge, 7},
            "pick the connector stroke at each tested zoom");
    require(overlapping.pick(camera, screen(overlap.bends.front())) ==
                Hit{HitKind::label, 7},
            "the overlapping label wins without active bend handles");
    require(overlapping.pick(camera, screen(overlap.bends.front()), 7) ==
                Hit{HitKind::bend, 7, 0},
            "the active bend handle wins over the overlapping label");
  }
}

void test_crowded_relationship(Model model) {
  const auto initial = make_scene(model, 8, measure, kind);
  const auto &clear = initial.edges.front();
  const auto offset = model.views.at(8).routes.at(5).label_offset;
  const Point preferred{
      (clear.path.front().x + clear.path.back().x) / 2 + offset.x,
      (clear.path.front().y + clear.path.back().y) / 2 + offset.y};
  require(difference(clear.label.box.center(), preferred) < 0.001,
          "keep the author's preferred offset when the label fits");

  model.elements.at(1).name = "Subscriber";
  model.views.at(8).placements.at(1) = {110, 120};
  const auto before = encode(model);
  const auto scene = make_scene(model, 8, measure, kind);
  const auto &edge = scene.edges.front();
  const auto label = edge.label.box;
  const Point cramped{(edge.path.front().x + edge.path.back().x) / 2 + offset.x,
                      (edge.path.front().y + edge.path.back().y) / 2 +
                          offset.y};
  require(difference(label.center(), cramped) > 4,
          "move a label that would cover an endpoint");
  for (const auto &node : scene.nodes)
    require(label.x + label.width + 4 <= node.box.x ||
                node.box.x + node.box.width + 4 <= label.x ||
                label.y + label.height + 4 <= node.box.y ||
                node.box.y + node.box.height + 4 <= label.y,
            "keep the painted label and its pick area clear of both cards");

  require(scene.pick(Camera{}, label.center()) == Hit{HitKind::label, 5},
          "pick the relationship at its adjusted label");
  for (const auto &node : scene.nodes)
    require(scene.pick(Camera{}, node.box.center()) ==
                Hit{HitKind::node, node.id},
            "keep each card independently selectable");
  require(encode(model) == before,
          "leave the saved placement and route intact");
}

} // namespace

int main(int argc, char **argv) {
  if (argc != 2)
    return 2;
  try {
    const auto model = read_model(argv[1]);
    require(model.has_value(), "read the C4 fixture");
    test_camera();
    test_scene(*model);
    test_crowded_relationship(*model);
    return 0;
  } catch (const std::exception &error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
