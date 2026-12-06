#include "diagram.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <iterator>
#include <limits>
#include <utility>

namespace plainroot::modeler {
namespace {

constexpr double minimum_zoom = 0.025;
constexpr double maximum_zoom = 4;
constexpr double node_padding = 12;
constexpr double boundary_padding = 22;
constexpr double label_padding = 4;
constexpr double connection_tolerance = 6;

Point operator+(Point a, Point b) { return {a.x + b.x, a.y + b.y}; }
Point operator-(Point a, Point b) { return {a.x - b.x, a.y - b.y}; }
Point operator*(Point point, double factor) {
  return {point.x * factor, point.y * factor};
}

double distance(Point a, Point b) { return std::hypot(a.x - b.x, a.y - b.y); }
bool finite(Point point) {
  return std::isfinite(point.x) && std::isfinite(point.y);
}

Rect unite(Rect a, Rect b) {
  if (a.width <= 0 && a.height <= 0)
    return b;
  const double x = std::min(a.x, b.x);
  const double y = std::min(a.y, b.y);
  return {x, y, std::max(a.x + a.width, b.x + b.width) - x,
          std::max(a.y + a.height, b.y + b.height) - y};
}

Rect pad(Rect box, double padding) {
  return {box.x - padding, box.y - padding, box.width + 2 * padding,
          box.height + 2 * padding};
}

bool overlaps(Rect a, Rect b) {
  return a.x < b.x + b.width && b.x < a.x + a.width && a.y < b.y + b.height &&
         b.y < a.y + a.height;
}

Rect clear_endpoints(Rect preferred, Rect source, Rect target) {
  constexpr double clearance = label_padding + 4;
  source = pad(source, clearance);
  target = pad(target, clearance);
  const auto is_clear = [&](Rect box) {
    return !overlaps(box, source) && !overlaps(box, target);
  };
  if (is_clear(preferred))
    return preferred;

  Rect best = preferred;
  double closest = std::numeric_limits<double>::infinity();
  for (const Rect endpoint : {source, target}) {
    const std::array<Point, 4> origins{{
        {preferred.x, endpoint.y - preferred.height},
        {preferred.x, endpoint.y + endpoint.height},
        {endpoint.x - preferred.width, preferred.y},
        {endpoint.x + endpoint.width, preferred.y},
    }};
    for (const auto origin : origins) {
      const Rect candidate{origin.x, origin.y, preferred.width,
                           preferred.height};
      const double displacement = distance(origin, {preferred.x, preferred.y});
      if (displacement < closest && is_clear(candidate)) {
        best = candidate;
        closest = displacement;
      }
    }
  }
  return best;
}

double segment_distance(Point point, Point a, Point b) {
  const auto delta = b - a;
  const auto length_squared = delta.x * delta.x + delta.y * delta.y;
  if (length_squared == 0)
    return distance(point, a);
  const auto offset = point - a;
  const auto t = std::clamp(
      (offset.x * delta.x + offset.y * delta.y) / length_squared, 0.0, 1.0);
  return distance(point, a + delta * t);
}

std::optional<std::array<Point, 3>> arrowhead(const std::vector<Point> &path) {
  if (path.size() < 2)
    return std::nullopt;
  const auto tip = path.back();
  for (std::size_t i = path.size() - 1; i > 0; --i) {
    const auto delta = tip - path[i - 1];
    const double size = std::hypot(delta.x, delta.y);
    if (size < 0.01)
      continue;
    const Point unit{delta.x / size, delta.y / size};
    const auto base = tip - unit * std::min(11.0, size);
    const auto wing = Point{-unit.y, unit.x} * 4.5;
    return std::array{base + wing, tip, base - wing};
  }
  return std::nullopt;
}

double outline_ratio(Rect box, Point point, ElementKind kind) {
  const auto delta = point - box.center();
  const double x = std::abs(delta.x) / (box.width / 2);
  const double y = std::abs(delta.y) / (box.height / 2);
  if (kind == ElementKind::decision || kind == ElementKind::exclusive_gateway)
    return x + y;
  if (kind == ElementKind::start || kind == ElementKind::end || is_bpmn_event(kind))
    return std::hypot(x, y);
  return std::max(x, y);
}

Point anchor(Rect box, Point toward, ElementKind kind) {
  const auto center = box.center();
  const auto delta = toward - center;
  const auto proportion = outline_ratio(box, toward, kind);
  if (proportion == 0)
    return {box.x + box.width, center.y};
  return center + delta * (1 / proportion);
}

Point midpoint(const std::vector<Point> &path) {
  double length = 0;
  for (std::size_t index = 1; index < path.size(); ++index)
    length += distance(path[index - 1], path[index]);
  double remaining = length / 2;
  for (std::size_t index = 1; index < path.size(); ++index) {
    const auto segment = distance(path[index - 1], path[index]);
    if (segment > 0 && remaining <= segment)
      return path[index - 1] +
             (path[index] - path[index - 1]) * (remaining / segment);
    remaining -= segment;
  }
  return path.back();
}

Label place_label(std::string text, LabelRole role, Point position,
                  const MeasureLabel &measure) {
  const Point size = measure(text, role);
  return {
      std::move(text),
      role,
      {position.x, position.y, std::max(1.0, size.x), std::max(1.0, size.y)}};
}

Node make_node(Id id, const Element &element, Point position,
               const MeasureLabel &measure,
               const ElementKindLabel &kind_label) {
  Node node{id, element.kind, {position.x, position.y, 160, 0}, {}};
  if (has_external_caption(element.kind)) {
    const double size = is_bpmn_event(element.kind) ? 48 : 60;
    node.box.width = node.box.height = size;
    auto caption = place_label(element.name, LabelRole::detail,
                               {position.x, position.y + size + 6}, measure);
    caption.box.x += (size - caption.box.width) / 2;
    node.labels.push_back(std::move(caption));
    return node;
  }
  double next_y = position.y + node_padding;
  const auto add = [&](std::string text, LabelRole role) {
    if (text.empty())
      return;
    auto label = place_label(std::move(text), role,
                             {position.x + node_padding, next_y}, measure);
    next_y += label.box.height + 3;
    node.box.width =
        std::max(node.box.width, label.box.width + 2 * node_padding);
    node.labels.push_back(std::move(label));
  };
  const bool sysml = element.kind == ElementKind::part || element.kind == ElementKind::requirement;
  if (sysml)
    add(element.kind == ElementKind::part ? "«part»" : "«requirement»", LabelRole::detail);
  add(element.name, LabelRole::title);
  const bool structural = element.kind == ElementKind::entity ||
                          element.kind == ElementKind::uml_class;
  if (structural) {
    const auto compartment = [&](bool operations) {
      const auto belongs = [operations](const Member &member) {
        return (member.kind == MemberKind::operation) == operations;
      };
      if (!std::ranges::any_of(element.members, belongs))
        return;
      node.dividers.push_back(next_y + 3);
      next_y += 9;
      for (const auto &member : element.members)
        if (belongs(member))
          add(member_signature(member), LabelRole::detail);
    };
    compartment(false);
    compartment(true);
  } else if (sysml) {
    if (!element.description.empty()) {
      node.dividers.push_back(next_y + 3);
      next_y += 9;
      add(element.description, LabelRole::detail);
    }
  } else if (element.kind != ElementKind::task) {
    add(std::string(kind_label(element.kind)), LabelRole::detail);
    add(element.technology, LabelRole::detail);
    add(element.description, LabelRole::detail);
  }
  node.box.height = next_y + node_padding - position.y - 3;
  if (element.kind == ElementKind::start || element.kind == ElementKind::process ||
      element.kind == ElementKind::decision || element.kind == ElementKind::end) {
    const bool diamond = element.kind == ElementKind::decision;
    const bool terminal = element.kind == ElementKind::start || element.kind == ElementKind::end;
    const double extra_width = diamond ? node.box.width * 0.8 : terminal ? 32 : 0;
    const double extra_height = diamond ? node.box.height * 0.8 : terminal ? 16 : 0;
    node.box.width += extra_width;
    node.box.height += extra_height;
    for (auto &label : node.labels) {
      label.box.x = node.box.x + (node.box.width - label.box.width) / 2;
      label.box.y += extra_height / 2;
    }
  }
  if ((structural || element.kind == ElementKind::task) && !node.labels.empty())
    node.labels.front().box.x = node.box.x +
        (node.box.width - node.labels.front().box.width) / 2;
  if (sysml)
    for (auto &heading : std::span(node.labels).first(std::min(node.labels.size(), std::size_t{2})))
      heading.box.x = node.box.x + (node.box.width - heading.box.width) / 2;
  return node;
}

using Endpoints = std::pair<Id, Id>;

Endpoints endpoints(const Relationship &relationship) {
  return std::minmax(relationship.source, relationship.target);
}

std::vector<Point> make_path(const Relationship &relationship,
                             const Route &route,
                             const std::map<Id, Rect> &boxes, double lane,
                             ElementKind source_kind, ElementKind target_kind) {
  const auto &source = boxes.at(relationship.source);
  const auto &target = boxes.at(relationship.target);
  auto bends = route.bends;
  if (bends.empty() && source.center() == target.center()) {
    const auto padding = 24 + std::abs(lane);
    bends = {{source.x + source.width + padding, source.center().y},
             {source.x + source.width + padding, source.y - padding},
             {source.center().x, source.y - padding}};
  } else if (bends.empty() && lane != 0) {
    const auto pair = endpoints(relationship);
    const auto from = boxes.at(pair.first).center();
    const auto to = boxes.at(pair.second).center();
    const auto delta = to - from;
    const auto length = distance(from, to);
    bends.push_back((from + to) * 0.5 +
                    Point{-delta.y, delta.x} * (lane / length));
  }

  std::vector<Point> path;
  path.reserve(bends.size() + 2);
  path.push_back(
      anchor(source, bends.empty() ? target.center() : bends.front(), source_kind));
  path.insert(path.end(), bends.begin(), bends.end());
  path.push_back(
      anchor(target, bends.empty() ? source.center() : bends.back(), target_kind));
  return path;
}

} // namespace

bool Rect::contains(Point point) const {
  return point.x >= x && point.y >= y && point.x <= x + width &&
         point.y <= y + height;
}

Point Camera::project(Point point) const { return point * scale_ + offset_; }
Point Camera::unproject(Point point) const {
  return (point - offset_) * (1 / scale_);
}

void Camera::fit(Rect region, Rect viewport) {
  if (region.width <= 0 || region.height <= 0 || viewport.width <= 0 ||
      viewport.height <= 0)
    return;
  const double available_width = std::max(1.0, viewport.width - 36);
  const double available_height = std::max(1.0, viewport.height - 36);
  scale_ = std::clamp(std::min(available_width / region.width,
                               available_height / region.height),
                      minimum_zoom, 1.0);
  offset_ = viewport.center() - region.center() * scale_;
}

void Camera::pan(Point delta) {
  const auto moved = offset_ + delta;
  if (finite(moved))
    offset_ = moved;
}

void Camera::zoom_at(Point anchor, double factor) {
  if (!finite(anchor) || !std::isfinite(factor) || factor <= 0)
    return;
  const auto point = unproject(anchor);
  scale_ = std::clamp(scale_ * factor, minimum_zoom, maximum_zoom);
  offset_ = anchor - point * scale_;
}

Scene make_scene(const Model &model, Id id, const MeasureLabel &measure,
                 const ElementKindLabel &kind_label) {
  Scene scene;
  const auto selected_view = model.views.find(id);
  if (selected_view == model.views.end())
    return scene;
  const auto &view = selected_view->second;
  std::map<Id, Rect> boxes;
  Rect contained;
  for (const auto &[element_id, position] : view.placements) {
    const auto &element = model.elements.at(element_id);
    auto node = make_node(element_id, element, position, measure, kind_label);
    boxes.emplace(element_id, node.box);
    if (element.kind == ElementKind::container && element.parent == view.system)
      contained = unite(contained, node.box);
    scene.bounds = unite(scene.bounds, node.box);
    if (has_external_caption(element.kind))
      scene.bounds = unite(scene.bounds, node.labels.front().box);
    scene.nodes.push_back(std::move(node));
  }
  if (contained.width > 0) {
    auto label =
        place_label(model.elements.at(view.system).name, LabelRole::title,
                    {contained.x, contained.y}, measure);
    Rect boundary = pad(contained, boundary_padding);
    boundary.y -= label.box.height;
    boundary.height += label.box.height;
    boundary.width =
        std::max(boundary.width, label.box.width + 2 * boundary_padding);
    label.box.y = boundary.y + label_padding;
    scene.bounds = unite(scene.bounds, boundary);
    scene.boundary = Boundary{boundary, std::move(label)};
  }

  std::map<Endpoints, std::size_t> counts;
  std::map<Endpoints, std::size_t> visited;
  for (const auto &[relationship_id, route] : view.routes) {
    if (route.bends.empty())
      ++counts[endpoints(model.relationships.at(relationship_id))];
  }
  for (const auto &[relationship_id, route] : view.routes) {
    const auto &relationship = model.relationships.at(relationship_id);
    double lane = 0;
    if (route.bends.empty()) {
      const auto pair = endpoints(relationship);
      lane = (static_cast<double>(visited[pair]++) -
              static_cast<double>(counts[pair] - 1) / 2) *
             24;
    }
    auto path = make_path(relationship, route, boxes, lane,
                          model.elements.at(relationship.source).kind,
                          model.elements.at(relationship.target).kind);
    auto caption = relationship.label;
    if (!relationship.technology.empty())
      caption += " · " + relationship.technology;
    if (relationship.kind == RelationshipKind::satisfy)
      caption = caption.empty() ? "«satisfy»" : "«satisfy»\n" + caption;
    auto label = place_label(std::move(caption), LabelRole::relationship,
                             midpoint(path) + route.label_offset, measure);
    label.box.x -= label.box.width / 2;
    label.box.y -= label.box.height / 2;
    label.box = clear_endpoints(label.box, boxes.at(relationship.source),
                                boxes.at(relationship.target));
    Rect stroke_bounds;
    for (Point point : path) {
      scene.bounds = unite(scene.bounds, {point.x - 1, point.y - 1, 2, 2});
      stroke_bounds = unite(stroke_bounds, {point.x - 10, point.y - 10, 20, 20});
    }
    if (!label.text.empty())
      scene.bounds = unite(scene.bounds, pad(label.box, label_padding));
    Edge edge{relationship_id, std::move(path), route.bends, std::move(label),
              stroke_bounds, {}, relationship.kind};
    if (!has_members(model.profile)) {
      edge.arrowhead = arrowhead(edge.path);
    } else if (model.profile == Profile::erd) {
      edge.cardinalities = {relationship.source_multiplicity,
                            relationship.target_multiplicity};
    } else {
      const auto add_end_label = [&](Multiplicity value, Point tip, Point inward) {
        if (value == Multiplicity::unspecified)
          return;
        const auto size = distance(tip, inward);
        if (size < 0.01)
          return;
        const auto unit = (inward - tip) * (1 / size);
        Point across{-unit.y, unit.x};
        if (across.y > 0 || (across.y == 0 && across.x < 0))
          across = across * -1;
        auto end_label = place_label(multiplicity_key(value), LabelRole::relationship,
                                     {}, measure);
        const auto label_center = tip + unit * std::min(27.0, size / 3) +
            across * (std::abs(across.x) * end_label.box.width / 2 +
                      std::abs(across.y) * end_label.box.height / 2 + 8);
        end_label.box.x = label_center.x;
        end_label.box.y = label_center.y;
        end_label.box.x -= end_label.box.width / 2;
        end_label.box.y -= end_label.box.height / 2;
        end_label.box = clear_endpoints(end_label.box, boxes.at(relationship.source),
                                       boxes.at(relationship.target));
        scene.bounds = unite(scene.bounds, pad(end_label.box, label_padding));
        edge.end_labels.push_back(std::move(end_label));
      };
      add_end_label(relationship.source_multiplicity, edge.path.front(), edge.path[1]);
      add_end_label(relationship.target_multiplicity, edge.path.back(),
                    edge.path[edge.path.size() - 2]);
    }
    scene.edges.push_back(std::move(edge));
  }
  return scene;
}

std::optional<Hit> Scene::pick(const Camera &camera, Point screen_position,
                               Id selected_edge) const {
  const auto point = camera.unproject(screen_position);
  const auto tolerance = connection_tolerance / camera.scale();
  for (const auto &edge : edges) {
    if (edge.id != selected_edge)
      continue;
    for (std::size_t index = edge.bends.size(); index > 0; --index) {
      if (distance(edge.bends[index - 1], point) <= tolerance)
        return Hit{HitKind::bend, edge.id, index - 1};
    }
  }
  if (camera.scale() >= minimum_label_zoom) {
    for (auto edge = edges.rbegin(); edge != edges.rend(); ++edge) {
      if (!edge->label.text.empty() && pad(edge->label.box, label_padding).contains(point))
        return Hit{HitKind::label, edge->id};
      if (std::ranges::any_of(edge->end_labels, [&](const Label &label) {
            return pad(label.box, label_padding).contains(point);
          }))
        return Hit{HitKind::edge, edge->id};
    }
  }
  for (auto node = nodes.rbegin(); node != nodes.rend(); ++node) {
    if (outline_ratio(node->box, point, node->kind) <= 1)
      return Hit{HitKind::node, node->id};
    if (camera.scale() >= minimum_label_zoom && has_external_caption(node->kind) &&
        node->labels.front().box.contains(point))
      return Hit{HitKind::node, node->id};
  }
  for (auto edge = edges.rbegin(); edge != edges.rend(); ++edge) {
    for (std::size_t index = 1; index < edge->path.size(); ++index) {
      if (segment_distance(point, edge->path[index - 1], edge->path[index]) <=
          tolerance)
        return Hit{HitKind::edge, edge->id};
    }
  }
  return std::nullopt;
}

} // namespace plainroot::modeler
