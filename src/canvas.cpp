#include "canvas.hpp"

#include "strings.hpp"

#include <plainroot/render/canvas.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <numeric>
#include <ranges>
#include <unistd.h>

namespace plainroot::modeler {
namespace {
struct TimedTrace {
  int descriptor{-1};
  const char *run{""};
  unsigned count{};
};

TimedTrace &timed_trace() {
  static TimedTrace trace = [] {
    const char *fd = std::getenv("PLAINROOT_A01_TRACE_FD");
    const char *run = std::getenv("PLAINROOT_A01_RUN_ID");
    if (!fd || !run || !*run || std::string_view(run).size() > 64)
      return TimedTrace{};
    for (const char ch : std::string_view(run)) {
      if (!((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
            (ch >= '0' && ch <= '9') || ch == '-' || ch == '_' || ch == '.'))
        return TimedTrace{};
    }
    char *end = nullptr;
    const long descriptor = std::strtol(fd, &end, 10);
    if (end == fd || *end || descriptor < 3 || descriptor > 1024)
      return TimedTrace{};
    return TimedTrace{static_cast<int>(descriptor), run};
  }();
  return trace;
}
} // namespace

bool a01_timed_enabled() noexcept { return timed_trace().descriptor >= 0; }

void a01_timed_record(const char *kind, const char *fields, ...) noexcept {
  auto &trace = timed_trace();
  if (trace.descriptor < 0 || trace.count > 8192) return;
  if (++trace.count > 8192) {
    constexpr char overflow[] = "{\"kind\":\"overflow\"}\n";
    (void)::write(trace.descriptor, overflow, sizeof(overflow) - 1);
    return;
  }
  std::array<char, 512> line{};
  const int prefix = std::snprintf(line.data(), line.size(), "{\"run\":\"%s\",\"kind\":\"%s\",",
                                   trace.run, kind);
  if (prefix <= 0 || static_cast<std::size_t>(prefix) >= line.size() - 2) return;
  const auto available = line.size() - prefix - 2;
  va_list args;
  va_start(args, fields);
  const int size = std::vsnprintf(line.data() + prefix, available, fields, args);
  va_end(args);
  if (size < 0 || static_cast<std::size_t>(size) >= available) return;
  line[prefix + size] = '}';
  line[prefix + size + 1] = '\n';
  (void)::write(trace.descriptor, line.data(), prefix + size + 2);
}

namespace {

namespace rendering = plainroot::render;

#ifdef MODELER_UI_LAYOUT_REUSE
constexpr auto camera_input_handled = PLAINROOT_UI_EVENT_HANDLED_REPAINT;
#else
constexpr auto camera_input_handled = PLAINROOT_UI_EVENT_HANDLED;
#endif

rendering::Color color(plainroot_ui_context *context, std::uint32_t role) {
  float values[4]{};
  plainroot_ui_context_theme_color_v3(context, role, values);
  return {values[0], values[1], values[2], values[3]};
}

double luminance(rendering::Color color) {
  const auto linear = [](double channel) {
    return channel <= 0.04045 ? channel / 12.92
                              : std::pow((channel + 0.055) / 1.055, 2.4);
  };
  return 0.2126 * linear(color.red) + 0.7152 * linear(color.green) +
         0.0722 * linear(color.blue);
}

bool has_contrast(rendering::Color ink, rendering::Color background,
                  double target) {
  const auto ink_light = luminance(ink);
  const auto background_light = luminance(background);
  return (std::max(ink_light, background_light) + 0.05) /
             (std::min(ink_light, background_light) + 0.05) >=
         target;
}

bool intersects(Rect a, Rect b) {
  return a.x <= b.x + b.width && b.x <= a.x + a.width &&
         a.y <= b.y + b.height && b.y <= a.y + a.height;
}

rendering::Rect render_rect(Rect rect) {
  return {rect.x, rect.y, rect.width, rect.height};
}

rendering::Point render_point(Point point) { return {point.x, point.y}; }

void card(rendering::Canvas2D &canvas, Rect rect, rendering::Color background,
          rendering::Color border, float width, float radius = 0) {
  canvas.fill_rect(render_rect(rect), border, radius);
  if (rect.width > width * 2 && rect.height > width * 2)
    canvas.fill_rect({rect.x + width, rect.y + width, rect.width - width * 2,
                      rect.height - width * 2},
                     background, std::max(0.0f, radius - width));
}

void stroke_segment(rendering::Canvas2D &canvas, rendering::Point from,
                    rendering::Point to, rendering::Color tint, float width) {
  rendering::Path segment;
  segment.move_to(from).line_to(to);
  canvas.stroke_path(segment, tint, width);
}

void draw_connection(rendering::Canvas2D &canvas, const Camera &camera,
                     const Edge &edge, rendering::Color tint,
                     rendering::Color background, float width) {
  if (edge.path.size() < 2)
    return;
  const auto vertex = [&](Point point) {
    const auto p = camera.project(point);
    return rendering::PolylinePoint{
        p.x, p.y, {tint.red, tint.green, tint.blue, tint.alpha}};
  };
  std::array<rendering::PolylinePoint, 5> automatic_route;
  if (edge.bends.empty() && edge.path.size() <= automatic_route.size()) {
    // The renderer batches connected straight segments as triangle strips.
    // Keep its general stroke path for explicitly routed bends and caps.
    const auto end =
        std::ranges::transform(edge.path, automatic_route.begin(), vertex).out;
    canvas.stroke_polyline({automatic_route.begin(), end}, width);
  } else {
    rendering::Path path;
    path.move_to(render_point(camera.project(edge.path.front())));
    for (const auto point : std::span(edge.path).subspan(1))
      path.line_to(render_point(camera.project(point)));
    canvas.stroke_path(path, tint, width);
  }

  if (edge.arrowhead) {
    if (edge.kind == RelationshipKind::sequence_flow ||
        edge.kind == RelationshipKind::default_sequence_flow) {
      const auto &head = *edge.arrowhead;
      rendering::Path marker;
      marker.move_to(render_point(camera.project(head[0])))
          .line_to(render_point(camera.project(head[1])))
          .line_to(render_point(camera.project(head[2]))).close();
      canvas.fill_path(marker, tint);
    } else {
      std::array<rendering::PolylinePoint, 3> head;
      std::ranges::transform(*edge.arrowhead, head.begin(), vertex);
      canvas.stroke_polyline(head, width);
    }
  }

  const auto decorate = [&](bool source, Multiplicity cardinality) {
    const bool triangle = !source && edge.kind == RelationshipKind::generalization;
    const bool diamond = source && (edge.kind == RelationshipKind::aggregation ||
                                    edge.kind == RelationshipKind::composition);
    const bool default_flow = source && edge.kind == RelationshipKind::default_sequence_flow;
    if (!triangle && !diamond && !default_flow && cardinality == Multiplicity::unspecified)
      return;
    const auto point_at = [&](std::size_t index) {
      return camera.project(edge.path[source ? index : edge.path.size() - index - 1]);
    };
    const auto tip = point_at(0);
    std::size_t index = 1;
    auto inner = point_at(index);
    while (inner == tip && ++index < edge.path.size())
      inner = point_at(index);
    const double length = std::hypot(inner.x - tip.x, inner.y - tip.y);
    if (length < 0.01)
      return;
    const double x = (inner.x - tip.x) / length;
    const double y = (inner.y - tip.y) / length;
    const double clearance = edge.path.size() == 2 && cardinality != Multiplicity::unspecified
                                 ? 50 : 27;
    const auto unit = std::min(std::clamp(camera.scale(), 0.45, 1.5), length / clearance);
    const auto point = [&](double along, double across) {
      return render_point({tip.x + unit * (x * along - y * across),
                           tip.y + unit * (y * along + x * across)});
    };
    const auto line = [&](rendering::Point a, rendering::Point b) {
      stroke_segment(canvas, a, b, tint, width);
    };
    if (default_flow) {
      line(point(7, -6), point(13, 6));
      return;
    }
    if (triangle || diamond) {
      rendering::Path marker;
      marker.move_to(point(0, 0)).line_to(point(diamond ? 10 : 16, 6));
      if (diamond)
        marker.line_to(point(20, 0));
      marker.line_to(point(diamond ? 10 : 16, -6)).close();
      canvas.fill_path(marker, edge.kind == RelationshipKind::composition ? tint : background);
      canvas.stroke_path(marker, tint, width);
      return;
    }
    if (cardinality == Multiplicity::zero_or_many ||
        cardinality == Multiplicity::one_or_many) {
      line(point(12, 0), point(2, 6));
      line(point(12, 0), point(2, -6));
    } else {
      line(point(6, 6), point(6, -6));
    }
    if (cardinality == Multiplicity::zero_or_one ||
        cardinality == Multiplicity::zero_or_many) {
      const auto center = point(20, 0);
      const auto radius = 4 * unit;
      canvas.fill_ellipse({center.x - radius - width / 2, center.y - radius - width / 2,
                           radius * 2 + width, radius * 2 + width}, tint);
      canvas.fill_ellipse({center.x - radius, center.y - radius, radius * 2, radius * 2},
                          background);
    } else {
      line(point(20, 6), point(20, -6));
    }
  };
  decorate(true, edge.cardinalities[0]);
  decorate(false, edge.cardinalities[1]);
}

bool visible_edge(const Edge &edge, Rect visible) {
  if (!intersects(edge.stroke_bounds, visible))
    return false;
  for (std::size_t i = 1; i < edge.path.size(); ++i) {
    const auto a = edge.path[i - 1];
    const auto b = edge.path[i];
    if (intersects({std::min(a.x, b.x) - 10, std::min(a.y, b.y) - 10,
                    std::abs(a.x - b.x) + 20, std::abs(a.y - b.y) + 20},
                   visible))
      return true;
  }
  return false;
}

} // namespace

struct DiagramCanvas::Text {
  std::unique_ptr<plainroot_render_text_paragraph_layout,
                  decltype(&plainroot_render_text_paragraph_layout_destroy)>
      layout{nullptr, plainroot_render_text_paragraph_layout_destroy};
  plainroot_render_text_paragraph_metrics_v1 metrics{sizeof(metrics), 0, 0, 0,
                                                     0};
  double inline_origin{};
  std::vector<plainroot_render_text_paragraph_fragment_v1> fragments;
  bool used{};
};

DiagramCanvas::DiagramCanvas(plainroot_ui_context *context,
                             const plainroot_toolkit_font_set *fonts,
                             const char *language)
    : context_(context), language_(language ? language : "en") {
  std::vector<plainroot_render_text_font_source_v1> sources;
  for (std::size_t index = 0;
       index < plainroot_toolkit_font_set_face_count(fonts); ++index) {
    plainroot_toolkit_font_face_info_v1 face{};
    face.struct_size = sizeof(face);
    if (plainroot_toolkit_font_set_face_v1(fonts, index, &face))
      sources.push_back({sizeof(plainroot_render_text_font_source_v1),
                         face.font_data, face.font_data_size, face.face_index,
                         nullptr, 0});
  }
  const plainroot_render_text_context_options_v3 text_options{
      sizeof(text_options), sources.data(), sources.size()};
  fonts_ = plainroot_render_text_context_create_v3(&text_options);
  if (!fonts_)
    return;
  widget_ =
      plainroot_ui_box_create_v1(context, PLAINROOT_UI_AXIS_VERTICAL, 0, 1);
  if (widget_) {
    const auto *name = _("Diagram canvas");
    plainroot_ui_widget_set_accessible_name_v1(widget_, name, length(name));
    plainroot_ui_widget_set_render_callback_v1(widget_, render, this);
    plainroot_ui_widget_set_input_callbacks_v1(widget_, input, nullptr, scroll,
                                               this);
  }
}

DiagramCanvas::~DiagramCanvas() {
  text_.clear();
  if (fonts_)
    plainroot_render_text_context_destroy(fonts_);
}

DiagramCanvas::Text &DiagramCanvas::shaped(std::string_view text,
                                           LabelRole role) {
  if (const auto cached = text_.find(TextKeyView{text, role});
      cached != text_.end()) {
    cached->second->used = true;
    return *cached->second;
  }

  auto layout = std::make_unique<Text>();
  const plainroot_render_text_run_v1 run{sizeof(run), text.data(),
                                         length(text)};
  plainroot_render_text_paragraph_options_v1 options{};
  options.struct_size = sizeof(options);
  options.max_width = role == LabelRole::relationship ? 156.0f : 210.0f;
  options.font_size =
      (role == LabelRole::title ? 16.0f : 12.0f) * text_scale_;
  options.line_spacing = 1;
  const auto direction =
      plainroot_i18n_get_layout_direction_for_tag_v1(language_.c_str());
  options.direction = direction == PLAINROOT_I18N_LAYOUT_DIRECTION_RTL
                          ? PLAINROOT_RENDER_TEXT_RTL
                          : PLAINROOT_RENDER_TEXT_LTR;
  options.language = language_.c_str();
  layout->layout.reset(plainroot_render_text_paragraph_layout_create_v1(
      fonts_, &options, &run, 1));
  if (layout->layout && plainroot_render_text_paragraph_layout_metrics_v1(
                            layout->layout.get(), &layout->metrics)) {
    double left = std::numeric_limits<double>::infinity();
    double right = -std::numeric_limits<double>::infinity();
    for (std::size_t i = 0; i < layout->metrics.fragment_count; ++i) {
      plainroot_render_text_paragraph_fragment_v1 fragment{};
      fragment.struct_size = sizeof(fragment);
      plainroot_render_text_metrics_v1 bounds{};
      bounds.struct_size = sizeof(bounds);
      if (plainroot_render_text_paragraph_layout_fragment_v1(
              layout->layout.get(), i, &fragment) &&
          plainroot_render_text_layout_metrics_v1(fragment.layout, &bounds)) {
        left = std::min(left, static_cast<double>(fragment.x));
        right = std::max(right,
                         static_cast<double>(fragment.x) + bounds.advance_x);
        layout->fragments.push_back(fragment);
      }
    }
    if (!layout->fragments.empty()) {
      // RTL lines can start near the far edge of the wrapping width.
      // Normalize the visual run coordinates to the measured label box.
      layout->inline_origin = left;
      layout->metrics.width = static_cast<float>(right - left);
    }
  }
  layout->used = true;
  const auto found =
      text_.emplace(TextKey{std::string(text), role}, std::move(layout)).first;
  return *found->second;
}

void DiagramCanvas::show(std::shared_ptr<const Model> model, Id view,
                         bool refit) {
  std::erase_if(view_cameras_, [&](const auto &entry) {
    return !model->views.contains(entry.first);
  });
  if (view != view_) {
    if (!fit_pending_ && model->views.contains(view_))
      view_cameras_.insert_or_assign(
          view_, ViewportCamera{camera_, viewport_.center()});
    view_ = view;
    reveal_pending_ = 0;
    const auto previous = view_cameras_.find(view);
    if (previous == view_cameras_.end()) {
      refit = true;
    } else {
      camera_ = previous->second.camera;
      const auto center = viewport_.center();
      const auto origin = previous->second.center;
      camera_.pan({center.x - origin.x, center.y - origin.y});
      fit_pending_ = false;
    }
  }
  model_ = std::move(model);
  rebuild_scene();
  if (refit)
    fit();
}

void DiagramCanvas::rebuild_scene() {
  for (auto &[key, layout] : text_)
    layout->used = false;
  scene_ = make_scene(
      *model_, view_,
      [this](std::string_view text, LabelRole role) {
        const auto &shape = shaped(text, role);
        return Point{shape.metrics.width, shape.metrics.height};
      },
      kind_name);
  std::erase_if(text_, [](const auto &item) { return !item.second->used; });
}

std::uint32_t DiagramCanvas::node_fill_role(ElementKind kind) {
  switch (kind) {
  case ElementKind::person:
  case ElementKind::start:
  case ElementKind::end:
  case ElementKind::start_event:
  case ElementKind::end_event:
    return PLAINROOT_UI_COLOR_SECONDARY_CONTAINER_V3;
  case ElementKind::system:
  case ElementKind::decision:
  case ElementKind::exclusive_gateway:
  case ElementKind::requirement:
    return PLAINROOT_UI_COLOR_TERTIARY_CONTAINER_V3;
  case ElementKind::container:
  case ElementKind::process:
  case ElementKind::entity:
  case ElementKind::uml_class:
  case ElementKind::task:
  case ElementKind::part:
    return PLAINROOT_UI_COLOR_PRIMARY_CONTAINER_V3;
  }
  return PLAINROOT_UI_COLOR_SURFACE_V3;
}

void DiagramCanvas::reset_cameras() {
  view_cameras_.clear();
  view_ = 0;
  fit();
}

void DiagramCanvas::fit() {
  fit_pending_ = true;
  reveal_pending_ = 0;
}

void DiagramCanvas::zoom(double factor) {
  camera_.zoom_at(viewport_.center(), factor);
}

void DiagramCanvas::preview_move(Id id, Point destination) {
  move_preview_ = MovePreview{id, destination, std::nullopt};
}

void DiagramCanvas::clear_move_preview() {
  if (move_preview_ && move_preview_->original_camera) {
    const auto &original = *move_preview_->original_camera;
    camera_ = original.camera;
    const auto center = viewport_.center();
    camera_.pan({center.x - original.center.x, center.y - original.center.y});
  }
  move_preview_.reset();
}

std::optional<Point> DiagramCanvas::bend_insertion_point(Id id) const {
  const auto edge = std::ranges::find(scene_.edges, id, &Edge::id);
  if (edge == scene_.edges.end())
    return std::nullopt;
  const auto &path = edge->path;
  const auto previous = path[path.size() - 2];
  const auto last = path.back();
  // Preserve the lane when a parallel connector gets its first manual bend.
  const auto point = edge->bends.empty() && path.size() == 3
                         ? previous
                         : Point{std::midpoint(previous.x, last.x),
                                 std::midpoint(previous.y, last.y)};
  const auto round_coordinate = [](double value) {
    return std::round(
               std::clamp(value, -maximum_coordinate, maximum_coordinate) *
               100) /
           100;
  };
  return Point{round_coordinate(point.x), round_coordinate(point.y)};
}

void DiagramCanvas::reveal(Id id) {
  if (fit_pending_) {
    reveal_pending_ = id;
    return;
  }
  for (const auto &node : scene_.nodes) {
    if (node.id == id) {
      const auto origin = camera_.project(node.box.center());
      const auto center = viewport_.center();
      camera_.pan({center.x - origin.x, center.y - origin.y});
      return;
    }
  }
  for (const auto &edge : scene_.edges) {
    if (edge.id == id) {
      const auto origin = camera_.project(edge.label.box.center());
      const auto center = viewport_.center();
      camera_.pan({center.x - origin.x, center.y - origin.y});
      return;
    }
  }
}

int DiagramCanvas::render(void *data, const plainroot_ui_rect_v1 *bounds,
                          const plainroot_ui_theme_v1 *theme,
                          plainroot_render_command_list_v2 *commands) {
  auto &self = *static_cast<DiagramCanvas *>(data);
  try {
    const float scale = theme->font_size / 16.0f;
    if (scale != self.text_scale_ && self.model_) {
      self.text_scale_ = scale;
      self.text_.clear();
      self.rebuild_scene();
    }
    if (self.viewport_.width != bounds->width ||
        self.viewport_.height != bounds->height) {
      const auto previous = self.viewport_.center();
      self.viewport_.width = bounds->width;
      self.viewport_.height = bounds->height;
      const auto current = self.viewport_.center();
      self.camera_.pan({current.x - previous.x, current.y - previous.y});
    }
    const auto previous = self.viewport_.center();
    self.viewport_.x = bounds->x;
    self.viewport_.y = bounds->y;
    const auto current = self.viewport_.center();
    self.camera_.pan({current.x - previous.x, current.y - previous.y});
    const bool refit = self.fit_pending_;
    if (refit) {
      self.camera_.fit(self.scene_.bounds, self.viewport_);
      self.fit_pending_ = false;
    }
    if (self.move_preview_ && (!self.move_preview_->original_camera || refit)) {
      auto &preview = *self.move_preview_;
      const auto node =
          std::ranges::find(self.scene_.nodes, preview.element, &Node::id);
      if (node != self.scene_.nodes.end()) {
        if (!preview.original_camera)
          preview.original_camera =
              ViewportCamera{self.camera_, self.viewport_.center()};
        const auto x = std::min(node->box.x, preview.destination.x);
        const auto y = std::min(node->box.y, preview.destination.y);
        self.camera_.fit(
            {x, y,
             std::max(node->box.x, preview.destination.x) - x + node->box.width,
             std::max(node->box.y, preview.destination.y) - y +
                 node->box.height},
            self.viewport_);
        const Rect destination{preview.destination.x, preview.destination.y,
                               node->box.width, node->box.height};
        if (!self.viewport_.contains(
                self.camera_.project(destination.center())))
          self.camera_.fit(destination, self.viewport_);
      }
    }
    if (self.reveal_pending_) {
      const auto id = self.reveal_pending_;
      self.reveal_pending_ = 0;
      self.reveal(id);
    }
    if (a01_timed_enabled()) {
      const auto center = self.near_center();
      a01_timed_record("canvas_state",
          "\"state_revision\":%llu,\"center_x\":%.17g,\"center_y\":%.17g,\"scale\":%.17g",
          static_cast<unsigned long long>(self.a01_render_state_revision_),
          center.x, center.y, self.camera_.scale());
    }
    return self.draw(commands, theme->focus_width);
  } catch (...) {
    return 0;
  }
}

int DiagramCanvas::draw(plainroot_render_command_list_v2 *commands,
                        float focus_width) {
  const auto surface = color(context_, PLAINROOT_UI_COLOR_SURFACE_V3);
  const auto border = color(context_, PLAINROOT_UI_COLOR_OUTLINE_V3);
  const auto foreground = color(context_, PLAINROOT_UI_COLOR_ON_SURFACE_V3);
  const auto primary = color(context_, PLAINROOT_UI_COLOR_PRIMARY_V3);
  const auto boundary_fill = color(context_, boundary_fill_role);
  const auto label_fill =
      color(context_, PLAINROOT_UI_COLOR_SURFACE_CONTAINER_HIGH_V3);
  const bool accent_stroke = has_contrast(primary, surface, 3) &&
                             has_contrast(primary, boundary_fill, 3);
  const auto selected_stroke = accent_stroke ? primary : foreground;
  const auto selected_caption =
      has_contrast(primary, label_fill, 4.5) ? primary : foreground;
  struct CardColors {
    rendering::Color fill;
    rendering::Color ink;
    rendering::Color selection;
  };
  const auto card_colors = [&](std::uint32_t fill, std::uint32_t ink) {
    const auto background = color(context_, fill);
    const bool use_accent =
        accent_stroke && has_contrast(primary, background, 3);
    return CardColors{background, color(context_, ink),
                      use_accent ? primary : border};
  };
  const auto person = card_colors(node_fill_role(ElementKind::person),
                                  PLAINROOT_UI_COLOR_ON_SECONDARY_CONTAINER_V3);
  const auto system = card_colors(node_fill_role(ElementKind::system),
                                  PLAINROOT_UI_COLOR_ON_TERTIARY_CONTAINER_V3);
  const auto container =
      card_colors(node_fill_role(ElementKind::container),
                  PLAINROOT_UI_COLOR_ON_PRIMARY_CONTAINER_V3);
  rendering::Canvas2D canvas(commands, render_rect(viewport_));
  canvas.fill_rect(render_rect(viewport_), surface);
  const auto top_left = camera_.unproject({viewport_.x, viewport_.y});
  const double zoom = camera_.scale();
  const bool show_labels = zoom >= minimum_label_zoom;
  const Rect visible{top_left.x, top_left.y, viewport_.width / zoom,
                     viewport_.height / zoom};
  // Project path coordinates explicitly so the base bounds and the path
  // payload stay in the same space even at unit zoom.
  const auto project_rect = [&](Rect rect) {
    const auto start = camera_.project({rect.x, rect.y});
    return Rect{start.x, start.y, rect.width * zoom, rect.height * zoom};
  };
  const auto label = [&](const Label &label, rendering::Color tint) {
    if (!show_labels || !intersects(label.box, visible))
      return;
    const auto &shape = shaped(label.text, label.role);
    const auto offset = camera_.offset();
    const auto transform = canvas.push_transform(
        {static_cast<float>(zoom), 0, 0, static_cast<float>(zoom),
         static_cast<float>(offset.x), static_cast<float>(offset.y)});
    for (const auto &fragment : shape.fragments)
      canvas.draw_text_layout(fragment.layout,
                              {label.box.x + fragment.x - shape.inline_origin,
                               label.box.y + fragment.baseline},
                              tint);
  };
  if (scene_.boundary && intersects(scene_.boundary->box, visible)) {
    const auto &boundary = *scene_.boundary;
    card(canvas, project_rect(boundary.box), boundary_fill, border, 1);
    label(boundary.label, foreground);
  }
  const auto draw_edge = [&](const Edge &edge) {
    if (visible_edge(edge, visible))
      draw_connection(canvas, camera_, edge,
                      edge.id == selection_ ? selected_stroke : foreground,
                      surface, edge.id == selection_ ? 2.8f : 1.6f);
  };
  for (const auto &edge : scene_.edges)
    draw_edge(edge);
  for (const auto &node : scene_.nodes) {
    const bool external_caption = has_external_caption(node.kind);
    if (!intersects(node.box, visible)) {
      if (external_caption)
        label(node.labels.front(), foreground);
      continue;
    }
    const auto fill = node_fill_role(node.kind);
    const auto &colors = fill == PLAINROOT_UI_COLOR_SECONDARY_CONTAINER_V3 ? person
                       : fill == PLAINROOT_UI_COLOR_TERTIARY_CONTAINER_V3 ? system
                                                                         : container;
    const auto outline = node.id == selection_ ? colors.selection : border;
    float weight = node.id == selection_ ? 3.0F : 1.0F;
    const auto box = project_rect(node.box);
    if (node.kind == ElementKind::decision || node.kind == ElementKind::exclusive_gateway) {
      const auto center = box.center();
      rendering::Path diamond;
      diamond.move_to({center.x, box.y})
          .line_to({box.x + box.width, center.y})
          .line_to({center.x, box.y + box.height})
          .line_to({box.x, center.y})
          .close();
      canvas.fill_path(diamond, colors.fill);
      canvas.stroke_path(diamond, outline, weight);
      if (node.kind == ElementKind::exclusive_gateway) {
        const auto mark = box.width / 7;
        const auto ink_width = static_cast<float>(std::clamp(2 * zoom, 1.0, 5.0));
        stroke_segment(canvas, {center.x - mark, center.y - mark},
                       {center.x + mark, center.y + mark}, colors.ink, ink_width);
        stroke_segment(canvas, {center.x - mark, center.y + mark},
                       {center.x + mark, center.y - mark}, colors.ink, ink_width);
      }
    } else if (node.kind == ElementKind::start || node.kind == ElementKind::end ||
               is_bpmn_event(node.kind)) {
      if (node.kind == ElementKind::end_event)
        weight += static_cast<float>(std::max(1.0, 2 * zoom));
      canvas.fill_ellipse(render_rect(box), outline);
      const Rect interior{box.x + weight, box.y + weight,
                          box.width - 2 * weight, box.height - 2 * weight};
      if (interior.width > 0 && interior.height > 0)
        canvas.fill_ellipse(render_rect(interior), colors.fill);
    } else {
      const auto radius = node.kind == ElementKind::task ? static_cast<float>(8 * zoom) : 0;
      card(canvas, box, colors.fill, outline, weight, radius);
    }
    for (const auto y : node.dividers) {
      const auto projected = camera_.project({node.box.x, y});
      canvas.fill_rect({box.x, projected.y, box.width, 1}, outline);
    }
    for (const auto &text : node.labels)
      label(text, external_caption ? foreground : colors.ink);
  }
  for (const auto &edge : scene_.edges) {
    const auto draw_label = [&](const Label &caption) {
      const auto box = caption.box;
      if (!show_labels || caption.text.empty() || !intersects(box, visible))
        return;
      canvas.fill_rect(
          render_rect(project_rect(
              {box.x - 4, box.y - 2, box.width + 8, box.height + 4})),
          label_fill, static_cast<float>(2 * zoom));
      label(caption, edge.id == selection_ ? selected_caption : foreground);
    };
    draw_label(edge.label);
    for (const auto &end : edge.end_labels)
      draw_label(end);
    if (edge.id == selection_) {
      const double radius = 4.0 / zoom;
      for (const auto bend : edge.bends)
        if (visible.contains(bend))
          canvas.fill_ellipse(
              render_rect(project_rect(
                  {bend.x - radius, bend.y - radius, radius * 2, radius * 2})),
              selected_stroke);
    }
  }
  if (move_preview_) {
    const auto node =
        std::ranges::find(scene_.nodes, move_preview_->element, &Node::id);
    if (node != scene_.nodes.end()) {
      const auto box = project_rect({move_preview_->destination.x,
                                     move_preview_->destination.y,
                                     node->box.width, node->box.height});
      constexpr double dash = 9;
      constexpr double width = 2;
      const auto outline = [&](Rect line, bool horizontal) {
        const double start = horizontal ? line.x : line.y;
        const double extent = horizontal ? line.width : line.height;
        for (double offset = 0; offset < extent; offset += 2 * dash) {
          const double span = std::min(dash, extent - offset);
          if (horizontal) {
            line.x = start + offset;
            line.width = span;
          } else {
            line.y = start + offset;
            line.height = span;
          }
          canvas.fill_rect(render_rect(line), selected_stroke);
        }
      };
      outline({box.x, box.y, box.width, width}, true);
      outline({box.x, box.y + box.height, box.width, width}, true);
      outline({box.x, box.y, width, box.height}, false);
      outline({box.x + box.width, box.y, width, box.height}, false);
    }
  }
  plainroot_ui_accessibility_info_v1 info{};
  info.struct_size = sizeof(info);
  if (plainroot_ui_widget_accessibility_v1(widget_, &info) ==
          PLAINROOT_UI_RESULT_OK &&
      (info.state & PLAINROOT_UI_WIDGET_STATE_FOCUSED)) {
    const auto [x, y, width, height] = viewport_;
    const auto stroke =
        std::min({static_cast<double>(std::max(2.0f, focus_width)), width / 2,
                  height / 2});
    for (const Rect edge :
         {Rect{x, y, width, stroke},
          Rect{x, y + height - stroke, width, stroke},
          Rect{x, y + stroke, stroke, height - 2 * stroke},
          Rect{x + width - stroke, y + stroke, stroke, height - 2 * stroke}})
      canvas.fill_rect(render_rect(edge), selected_stroke);
  }
  return canvas.error() == rendering::CanvasError::none;
}

plainroot_ui_result_v1 DiagramCanvas::input(void *data, plainroot_ui_widget *,
                                            const plainroot_ui_event_v1 *event,
                                            uint8_t *handled) {
  auto &self = *static_cast<DiagramCanvas *>(data);
  const bool pointer_event = event->type == PLAINROOT_UI_EVENT_POINTER_DOWN ||
                             event->type == PLAINROOT_UI_EVENT_POINTER_UP ||
                             event->type == PLAINROOT_UI_EVENT_POINTER_MOVE;
  if (pointer_event && self.pointer_blocked && self.pointer_blocked()) {
    self.press_.reset();
    return PLAINROOT_UI_RESULT_OK;
  }
  const Point position{event->x, event->y};
  if (event->type == PLAINROOT_UI_EVENT_POINTER_DOWN) {
    self.press_ = position;
  } else if (event->type == PLAINROOT_UI_EVENT_POINTER_UP && self.press_) {
    const auto start = *self.press_;
    self.press_.reset();
    if (std::hypot(start.x - position.x, start.y - position.y) <= 5 &&
        self.viewport_.contains(position)) {
      if ((!self.on_place ||
           !self.on_place(self.camera_.unproject(position))) &&
          self.on_select) {
        const auto hit =
            self.scene_.pick(self.camera_, position, self.selection_);
        self.on_select(hit ? hit->id : 0);
      }
      *handled = PLAINROOT_UI_EVENT_HANDLED;
    }
  } else if (event->type == PLAINROOT_UI_EVENT_FOCUS_LOST) {
    self.press_.reset();
  } else if (event->type == PLAINROOT_UI_EVENT_KEY_DOWN) {
    if (event->key == PLAINROOT_UI_KEY_ESCAPE && self.on_cancel &&
        self.on_cancel()) {
      *handled = PLAINROOT_UI_EVENT_HANDLED;
      return PLAINROOT_UI_RESULT_OK;
    }
    Point delta;
    switch (event->key) {
    case PLAINROOT_UI_KEY_UP:
      delta.y = 48;
      break;
    case PLAINROOT_UI_KEY_DOWN:
      delta.y = -48;
      break;
    case PLAINROOT_UI_KEY_LEFT:
      delta.x = 48;
      break;
    case PLAINROOT_UI_KEY_RIGHT:
      delta.x = -48;
      break;
    default:
      return PLAINROOT_UI_RESULT_OK;
    }
    if (self.on_nudge && self.on_nudge({-delta.x / 6, -delta.y / 6})) {
      *handled = PLAINROOT_UI_EVENT_HANDLED;
    } else {
      self.pan(delta);
      *handled = camera_input_handled;
    }
  }
  return PLAINROOT_UI_RESULT_OK;
}

plainroot_ui_result_v1 DiagramCanvas::scroll(void *data, plainroot_ui_widget *,
                                             float x, float y,
                                             uint8_t *handled) {
  auto &self = *static_cast<DiagramCanvas *>(data);
  self.pan({-x, -y});
  *handled = camera_input_handled;
  return PLAINROOT_UI_RESULT_OK;
}

} // namespace plainroot::modeler
