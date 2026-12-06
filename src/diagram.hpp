#pragma once

#include "model.hpp"

#include <array>
#include <functional>
#include <string_view>

namespace plainroot::modeler {

struct Rect {
  double x{};
  double y{};
  double width{};
  double height{};

  bool contains(Point point) const;
  Point center() const { return {x + width / 2, y + height / 2}; }
};

class Camera {
public:
  Point project(Point point) const;
  Point unproject(Point point) const;
  void fit(Rect region, Rect viewport);
  void pan(Point delta);
  void zoom_at(Point anchor, double factor);
  double scale() const { return scale_; }
  Point offset() const { return offset_; }

private:
  double scale_{1};
  Point offset_;
};

inline constexpr double minimum_label_zoom = 0.4;

enum class LabelRole { title, detail, relationship };

constexpr bool has_external_caption(ElementKind kind) {
  return is_bpmn_event(kind) || kind == ElementKind::exclusive_gateway;
}

struct Label {
  std::string text;
  LabelRole role;
  Rect box;
};

struct Node {
  Id id;
  ElementKind kind;
  Rect box;
  std::vector<Label> labels;
  std::vector<double> dividers{};
};

struct Edge {
  Id id;
  std::vector<Point> path;
  std::vector<Point> bends;
  Label label;
  Rect stroke_bounds;
  std::optional<std::array<Point, 3>> arrowhead;
  RelationshipKind kind{RelationshipKind::link};
  std::array<Multiplicity, 2> cardinalities{};
  std::vector<Label> end_labels{};
};

struct Boundary {
  Rect box;
  Label label;
};

enum class HitKind { node, edge, label, bend };

struct Hit {
  HitKind kind;
  Id id;
  std::size_t bend_index{};
  bool operator==(const Hit &) const = default;
};

struct Scene {
  std::vector<Node> nodes;
  std::vector<Edge> edges;
  std::optional<Boundary> boundary;
  Rect bounds;

  std::optional<Hit> pick(const Camera &camera, Point screen_position,
                          Id selected_edge = 0) const;
};

// The presentation layer measures the exact shaped label it will draw.
using MeasureLabel = std::function<Point(std::string_view, LabelRole)>;
using ElementKindLabel = std::function<std::string_view(ElementKind)>;

Scene make_scene(const Model &model, Id view, const MeasureLabel &measure,
                 const ElementKindLabel &kind_label);

} // namespace plainroot::modeler
