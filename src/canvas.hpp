#pragma once

#include "diagram.hpp"

#include <plainroot/toolkit/toolkit.h>

#include <cstdint>
#include <functional>

namespace plainroot::modeler {

struct PresentationProbe;
// Private observation channel used only by the timed fixture.
bool a01_timed_enabled() noexcept;
void a01_timed_record(const char *kind, const char *fields, ...) noexcept;

class DiagramCanvas {
public:
  DiagramCanvas(plainroot_ui_context *context,
                const plainroot_toolkit_font_set *fonts, const char *language);
  ~DiagramCanvas();
  DiagramCanvas(const DiagramCanvas &) = delete;
  DiagramCanvas &operator=(const DiagramCanvas &) = delete;

  plainroot_ui_widget *widget() const { return widget_; }
  const Scene &scene() const { return scene_; }
  static std::uint32_t node_fill_role(ElementKind kind);
  static constexpr auto boundary_fill_role =
      PLAINROOT_UI_COLOR_SURFACE_CONTAINER_LOW_V3;
  void show(std::shared_ptr<const Model> model, Id view, bool refit);
  void reset_cameras();
  void select(Id id) { selection_ = id; }
  void fit();
  void zoom(double factor);
  void pan(Point logical_delta) { camera_.pan(logical_delta); }
  Point near_center() const { return camera_.unproject(viewport_.center()); }
  std::optional<Point> bend_insertion_point(Id id) const;
  void preview_move(Id id, Point destination);
  void clear_move_preview();
  void reveal(Id id);
  std::function<bool()> pointer_blocked;
  std::function<void(Id)> on_select;
  std::function<bool(Point)> on_place;
  std::function<bool(Point)> on_nudge;
  std::function<bool()> on_cancel;

private:
  friend struct PresentationProbe;
  friend struct WorkspaceTest;
  struct Text;
  struct ViewportCamera {
    Camera camera;
    Point center;
  };
  struct MovePreview {
    Id element;
    Point destination;
    std::optional<ViewportCamera> original_camera;
  };
  using TextKey = std::pair<std::string, LabelRole>;
  using TextKeyView = std::pair<std::string_view, LabelRole>;
  struct TextOrder {
    using is_transparent = void;
    bool operator()(TextKeyView left, TextKeyView right) const {
      return left < right;
    }
  };
  Text &shaped(std::string_view text, LabelRole role);
  static int render(void *data, const plainroot_ui_rect_v1 *bounds,
                    const plainroot_ui_theme_v1 *,
                    plainroot_render_command_list_v2 *commands);
  static plainroot_ui_result_v1 input(void *data, plainroot_ui_widget *,
                                      const plainroot_ui_event_v1 *event,
                                      uint8_t *handled);
  static plainroot_ui_result_v1 scroll(void *data, plainroot_ui_widget *,
                                       float x, float y, uint8_t *handled);
  void rebuild_scene();
  int draw(plainroot_render_command_list_v2 *commands, float focus_width);

  plainroot_ui_context *context_;
  plainroot_ui_widget *widget_{};
  plainroot_render_text_context *fonts_{};
  std::string language_;
  std::shared_ptr<const Model> model_;
  float text_scale_{1};
  std::map<TextKey, std::unique_ptr<Text>, TextOrder> text_;
  Scene scene_;
  Camera camera_;
  Rect viewport_;
  std::map<Id, ViewportCamera> view_cameras_;
  std::optional<MovePreview> move_preview_;
  Id view_{};
  bool fit_pending_{true};
  Id reveal_pending_{};
  Id selection_{};
  std::optional<Point> press_;
  std::uint64_t a01_render_state_revision_{};
};

} // namespace plainroot::modeler
