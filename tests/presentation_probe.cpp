#include "model_file.hpp"
#include "workspace.hpp"
#include "window_options.hpp"

#include <plainroot/core/log.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <mutex>
#include <optional>
#include <string_view>
#include <thread>

namespace plainroot::modeler {
namespace {

using Clock = std::chrono::steady_clock;

double milliseconds(Clock::time_point start) {
  return std::chrono::duration<double, std::milli>(Clock::now() - start)
      .count();
}

std::uint64_t private_kib() {
  std::ifstream source("/proc/self/smaps_rollup");
  std::uint64_t total{};
  for (std::string line; std::getline(source, line);) {
    if (line.starts_with("Private_Clean:") ||
        line.starts_with("Private_Dirty:") ||
        line.starts_with("Private_Hugetlb:"))
      total += std::stoull(line.substr(line.find(':') + 1));
  }
  return total;
}

double quantile(std::vector<double> samples, double fraction) {
  std::ranges::sort(samples);
  if (samples.empty())
    return 0;
  return samples[static_cast<std::size_t>(
                     std::ceil(samples.size() * fraction)) -
                 1];
}

constexpr int warmup = 30;
constexpr int sample_count = 60;
constexpr std::uint64_t nanoseconds_per_second = 1'000'000'000;
constexpr unsigned phase_bins = 4;

std::uint64_t presented_at(
    const plainroot_toolkit_presentation_feedback_v1 &feedback) {
  const auto seconds =
      (static_cast<std::uint64_t>(feedback.seconds_high) << 32) |
      feedback.seconds_low;
  return seconds * nanoseconds_per_second + feedback.nanoseconds;
}

std::optional<std::uint64_t> presentation_clock(std::uint32_t id) {
  timespec timestamp{};
  if (clock_gettime(static_cast<clockid_t>(id), &timestamp) != 0)
    return std::nullopt;
  return static_cast<std::uint64_t>(timestamp.tv_sec) *
             nanoseconds_per_second +
         timestamp.tv_nsec;
}

// Keep the event loop available to dispatch Wayland events while waiting.
class PhasePacer {
public:
  PhasePacer(plainroot_toolkit_application *app,
             plainroot_toolkit_application_task_fn task, void *data)
      : worker_([this, app, task, data](std::stop_token stop) {
          std::unique_lock lock(mutex_);
          while (changed_.wait(lock, stop,
                               [this] { return deadline_.has_value(); })) {
            const auto deadline = *deadline_;
            changed_.wait_until(lock, stop, deadline, [] { return false; });
            if (stop.stop_requested())
              return;
            deadline_.reset();
            lock.unlock();
            if (plainroot_toolkit_application_post_v1(app, task, data, nullptr) !=
                PLAINROOT_TOOLKIT_RESULT_OK) {
              std::fputs("could not post a timed probe action\n", stderr);
              std::_Exit(1);
            }
            lock.lock();
          }
        }) {}

  void arm(Clock::time_point deadline) {
    std::lock_guard lock(mutex_);
    deadline_ = deadline;
    changed_.notify_one();
  }

private:
  std::mutex mutex_;
  std::condition_variable_any changed_;
  std::optional<Clock::time_point> deadline_;
  std::jthread worker_;
};

} // namespace

struct PresentationProbe {
  Workspace &workspace;
  Clock::time_point cold;
  bool dispatch_canvas_input{};
  std::uint64_t frame_watermark{};
  unsigned observed_actions{};
  unsigned observed_revision{};
  std::uint64_t observed_target{};
  std::uint64_t observed_generation{};
  std::uint64_t action_ns{};
  std::uint64_t redraw_return_ns{};
  unsigned index{};
  unsigned discarded{};
  unsigned ignored_feedback{};
  unsigned canvas_focus_requests{};
  std::vector<double> samples{};
  std::vector<double> pan{};
  std::vector<double> zoom{};
  bool complete{};
  bool failed{};
  std::optional<PhasePacer> pacer{};
  plainroot_toolkit_window *phase_window{};
  std::optional<plainroot_toolkit_presentation_feedback_v1> pending_action{};
  unsigned phase_bin{};
  std::uint64_t nominal_phase_ns{};
  std::int64_t actual_phase_ns{};
  static constexpr std::uint32_t reference_width = 1910;
  static constexpr std::uint32_t reference_height = 922;
  plainroot_toolkit_window_state_v1 reference_viewport{};

  bool verify_viewport(plainroot_toolkit_window *window) {
    plainroot_toolkit_window_state_v1 state{};
    state.struct_size = sizeof(state);
    if (plainroot_toolkit_window_get_state(window, &state) !=
            PLAINROOT_TOOLKIT_RESULT_OK ||
        !(state.flags & PLAINROOT_TOOLKIT_WINDOW_CONFIGURED) ||
        state.width != reference_width || state.height != reference_height ||
        state.scale != 1.0F || !state.generation ||
        (reference_viewport.generation &&
         state.generation != reference_viewport.generation)) {
      std::fprintf(stderr,
                   "reference viewport failed at action %u: %ux%u scale %.2f "
                   "generation %lu (expected %lu)\n",
                   index, state.width, state.height, state.scale,
                   state.generation, reference_viewport.generation);
      failed = true;
      plainroot_toolkit_window_request_close(window);
      return false;
    }
    if (!reference_viewport.generation) {
      reference_viewport = state;
      std::printf("reference_viewport=%u,%u,%lu,%g warmup=%d\n",
                  state.width, state.height, state.generation, state.scale,
                  warmup);
    }
    return true;
  }

  bool focus_canvas() {
    auto *widget = workspace.canvas_.widget();
    plainroot_ui_accessibility_info_v1 info{};
    info.struct_size = sizeof(info);
    if (plainroot_ui_widget_accessibility_v1(widget, &info) !=
        PLAINROOT_UI_RESULT_OK)
      return false;
    if (info.state & PLAINROOT_UI_WIDGET_STATE_FOCUSED)
      return true;
    if (plainroot_ui_widget_accessibility_perform_action_v1(
            widget, PLAINROOT_UI_ACCESSIBILITY_ACTION_FOCUS) !=
        PLAINROOT_UI_RESULT_OK)
      return false;
    ++canvas_focus_requests;
    return true;
  }

  bool pan_with_input() {
    auto &canvas = workspace.canvas_;
    auto *context = workspace.context_;
    const auto before = canvas.near_center();
    if (index % 4 == 0) {
      plainroot_ui_event_v1 key{};
      key.struct_size = sizeof(key);
      key.type = PLAINROOT_UI_EVENT_KEY_DOWN;
      key.key = PLAINROOT_UI_KEY_LEFT;
      std::uint8_t handled{};
      if (plainroot_ui_context_handle_event_v2(context, &key, &handled) !=
              PLAINROOT_UI_RESULT_OK ||
          handled == PLAINROOT_UI_EVENT_UNHANDLED)
        return false;
    } else {
      plainroot_ui_rect_v1 bounds{};
      bounds.struct_size = sizeof(bounds);
      if (plainroot_ui_widget_visual_bounds_v1(canvas.widget(), &bounds) !=
              PLAINROOT_UI_RESULT_OK ||
          plainroot_ui_context_handle_scroll_v1(
              context, bounds.x + bounds.width / 2,
              bounds.y + bounds.height / 2, 48, 0) != PLAINROOT_UI_RESULT_OK)
        return false;
    }
    const auto after = canvas.near_center();
    return before.x != after.x;
  }

  void measure(plainroot_toolkit_window *window,
               const plainroot_toolkit_presentation_feedback_v1 &feedback) {
    if (complete || failed)
      return;
    if (reference_viewport.generation && !verify_viewport(window))
      return;
    const bool dropped = feedback.outcome == PLAINROOT_TOOLKIT_PRESENTATION_DISCARDED;
    if (dropped)
      ++discarded;
    if (pending_action ||
        (frame_watermark && feedback.frame_sequence <= frame_watermark)) {
      ++ignored_feedback;
      return;
    }
    if (dropped) {
      if (frame_watermark) {
        if (a01_timed_enabled())
          a01_timed_record("timed_retry",
              "\"target\":%llu,\"generation\":%llu,\"presentation_sequence\":%llu,"
              "\"action\":%u,\"state_revision\":%u",
              static_cast<unsigned long long>(observed_target),
              static_cast<unsigned long long>(observed_generation),
              static_cast<unsigned long long>(feedback.frame_sequence),
              observed_actions, observed_revision);
        // Re-submit the same viewport state. Keep the original action
        // timestamp so a dropped frame is reflected in user-visible latency.
        frame_watermark = feedback.frame_sequence;
        if (plainroot_toolkit_window_request_redraw(window) !=
            PLAINROOT_TOOLKIT_RESULT_OK) {
          failed = true;
          plainroot_toolkit_window_request_close(window);
        }
      }
      return;
    }
    if (!frame_watermark) {
      if (dispatch_canvas_input && !focus_canvas()) {
        std::fprintf(stderr, "could not focus the canvas for input dispatch\n");
        failed = true;
        plainroot_toolkit_window_request_close(window);
        return;
      }
      const auto cold_ms = milliseconds(cold);
      plainroot_toolkit_window_state_v1 state{};
      state.struct_size = sizeof(state);
      plainroot_toolkit_window_get_state(window, &state);
      std::printf("cold_ms=%.3f private_kib=%lu width=%u height=%u scale=%.2f "
                  "refresh_ns=%u\n",
                  cold_ms, private_kib(), state.width, state.height,
                  state.scale, feedback.refresh_nanoseconds);
      std::fputs("sample,action,frame,action_to_present_ms,action_ns,frame_watermark,redraw_return_ns,present_ns,clock_id",
                 stdout);
      if (pacer)
        std::fputs(",phase_bin,nominal_phase_ns,actual_phase_ns", stdout);
      std::fputs(",viewport_width,viewport_height,viewport_generation,viewport_scale", stdout);
      std::putchar('\n');
    } else {
      const auto presented_ns = presented_at(feedback);
      if (presented_ns < action_ns) {
        failed = true;
        plainroot_toolkit_window_request_close(window);
        return;
      }
      if (a01_timed_enabled())
        a01_timed_record("timed_scored_frame",
            "\"target\":%llu,\"generation\":%llu,\"action\":%u,\"frame_sequence\":%llu",
            static_cast<unsigned long long>(observed_target),
            static_cast<unsigned long long>(observed_generation), observed_actions,
            static_cast<unsigned long long>(feedback.frame_sequence));
      const double latency = (presented_ns - action_ns) / 1e6;
      if (index >= warmup) {
        const bool is_pan = index % 2 == 0;
        const char *action = "zoom";
        if (is_pan) {
          action = "pan";
          if (dispatch_canvas_input)
            action = index % 4 == 0 ? "pan-key" : "pan-scroll";
        }
        std::printf("%u,%s,%lu,%.6f,%lu,%lu,%lu,%lu,%u", index - warmup, action,
                    feedback.frame_sequence, latency, action_ns, frame_watermark,
                    redraw_return_ns, presented_ns, feedback.clock_id);
        if (pacer)
          std::printf(",%u,%lu,%ld", phase_bin, nominal_phase_ns,
                      actual_phase_ns);
        std::printf(",%u,%u,%lu,%g", reference_viewport.width,
                    reference_viewport.height, reference_viewport.generation,
                    reference_viewport.scale);
        std::putchar('\n');
        samples.push_back(latency);
        (is_pan ? pan : zoom).push_back(latency);
      }
      ++index;
    }
    if (index >= warmup + sample_count) {
      unsigned direct_presenter = 0;
#ifdef MODELER_TOOLKIT_DIRECT_PRESENTATION
      plainroot_toolkit_window_state_v1 state{};
      state.struct_size = sizeof(state);
      if (plainroot_toolkit_window_get_state(window, &state) ==
          PLAINROOT_TOOLKIT_RESULT_OK)
        direct_presenter = (state.flags & PLAINROOT_TOOLKIT_WINDOW_DIRECT_PRESENTATION_ACTIVE) != 0;
#endif
      std::printf(
          "warm_count=%zu discarded=%u ignored_feedback=%u private_kib=%lu "
          "p50=%.3f p95=%.3f "
          "pan_p50=%.3f pan_p95=%.3f zoom_p50=%.3f zoom_p95=%.3f "
          "canvas_focus_requests=%u direct_presenter=%u\n",
          samples.size(), discarded, ignored_feedback, private_kib(),
          quantile(samples, 0.5), quantile(samples, 0.95), quantile(pan, 0.5),
          quantile(pan, 0.95), quantile(zoom, 0.5), quantile(zoom, 0.95),
          canvas_focus_requests, direct_presenter);
      complete = true;
      plainroot_toolkit_window_request_close(window);
      return;
    }
    if (pacer)
      schedule_action(window, feedback);
    else
      run_action(window, feedback);
  }

  void schedule_action(
      plainroot_toolkit_window *window,
      const plainroot_toolkit_presentation_feedback_v1 &feedback) {
    const auto now = presentation_clock(feedback.clock_id);
    if (!now || !feedback.refresh_nanoseconds) {
      std::fputs("phase sweep needs a presentation clock and refresh interval\n",
                 stderr);
      failed = true;
      plainroot_toolkit_window_request_close(window);
      return;
    }
    // Each measured phase holds 15 alternating pan and zoom actions.
    phase_bin = index < warmup ? 0 : (index - warmup) / 15;
    nominal_phase_ns = static_cast<std::uint64_t>(feedback.refresh_nanoseconds) *
                       phase_bin / phase_bins;
    const auto target = presented_at(feedback) + nominal_phase_ns;
    const auto delay = target > *now ? target - *now : 0;
    phase_window = window;
    pending_action = feedback;
    pacer->arm(Clock::now() + std::chrono::nanoseconds(delay));
  }

  static void dispatch_phase_action(void *data) {
    auto &probe = *static_cast<PresentationProbe *>(data);
    const auto feedback = *probe.pending_action;
    probe.pending_action.reset();
    probe.run_action(probe.phase_window, feedback);
  }

  void run_action(plainroot_toolkit_window *window,
                  const plainroot_toolkit_presentation_feedback_v1 &feedback) {
    if (index >= warmup && !verify_viewport(window))
      return;
    // This probe dispatches synthetic input into its own UI context. Prepare
    // the keyboard target before timing because the compositor can clear it.
    if (dispatch_canvas_input && index % 4 == 0 && !focus_canvas()) {
      std::fprintf(stderr, "could not focus the canvas for a keyboard pan\n");
      failed = true;
      plainroot_toolkit_window_request_close(window);
      return;
    }

    const auto timestamp = presentation_clock(feedback.clock_id);
    if (!timestamp) {
      failed = true;
      plainroot_toolkit_window_request_close(window);
      return;
    }
    // Feedback can arrive for a frame already in flight before this action.
    // Include undelivered requests in the watermark.
    frame_watermark = std::max(
        feedback.frame_sequence,
        plainroot_toolkit_window_last_frame_sequence_v1(window));
    action_ns = *timestamp;
    if (pacer)
      actual_phase_ns = static_cast<std::int64_t>(action_ns) -
                        static_cast<std::int64_t>(presented_at(feedback));
    const bool observation = a01_timed_enabled();
    const auto view_before = observation ? workspace.canvas_.near_center() : Point{};
    const double scale_before = observation ? workspace.canvas_.camera_.scale() : 0;
    if (index % 2 == 0 && dispatch_canvas_input) {
      if (!pan_with_input()) {
        std::fprintf(stderr, "canvas input did not pan the view\n");
        failed = true;
        plainroot_toolkit_window_request_close(window);
        return;
      }
    } else if (index % 2 == 0) {
      workspace.canvas_.pan({index % 4 == 0 ? 18.0 : -18.0, 0});
    } else {
      workspace.canvas_.zoom(index % 4 == 1 ? 1.12 : 1.0 / 1.12);
    }
    if (observation) {
      auto &canvas = workspace.canvas_;
      const auto view_after = canvas.near_center();
      const auto scale_after = canvas.camera_.scale();
      const bool changed = view_before.x != view_after.x || view_before.y != view_after.y ||
                           scale_before != scale_after;
      if (changed) ++observed_revision;
      canvas.a01_render_state_revision_ = observed_revision;
      plainroot_toolkit_window_state_v1 snapshot{};
      snapshot.struct_size = sizeof(snapshot);
      if (plainroot_toolkit_window_get_state(window, &snapshot) == PLAINROOT_TOOLKIT_RESULT_OK) {
        observed_target = snapshot.window_id;
        observed_generation = snapshot.generation;
        const auto target = static_cast<unsigned long long>(observed_target);
        const auto generation = static_cast<unsigned long long>(observed_generation);
        a01_timed_record("geometry",
            "\"target\":%llu,\"generation\":%llu,\"width\":%u,\"height\":%u,\"scale\":%.17g",
            target, generation, snapshot.width, snapshot.height, static_cast<double>(snapshot.scale));
        const char *route = index % 2 ? "zoom" :
            (dispatch_canvas_input && index % 4 == 0 ? "pan-key" : "pan-scroll");
        a01_timed_record("timed_action",
            "\"target\":%llu,\"generation\":%llu,\"action\":%u,\"state_revision\":%u,"
            "\"visual_change\":%s,\"route\":\"%s\",\"center_x\":%.17g,\"center_y\":%.17g,\"scale\":%.17g",
            target, generation, ++observed_actions, observed_revision, changed ? "true" : "false",
            route, view_after.x, view_after.y, scale_after);
      }
    }
    const auto redraw = plainroot_toolkit_window_request_redraw(window);
    const auto returned = presentation_clock(feedback.clock_id);
    if (redraw != PLAINROOT_TOOLKIT_RESULT_OK || !returned) {
      failed = true;
      plainroot_toolkit_window_request_close(window);
      return;
    }
    redraw_return_ns = *returned;
  }
};

} // namespace plainroot::modeler

int main(int argc, char **argv) {
  using namespace plainroot::modeler;
  const auto started = Clock::now();
  a01_timed_record("timed_start", "\"warmups\":%d,\"measured\":%d,\"phases\":%u",
                   warmup, sample_count, phase_bins);
  std::setvbuf(stdout, nullptr, _IOFBF, 32768);
  bool dispatch_canvas_input = false;
  bool phase_sweep = false;
  bool fifo = false;
  bool valid_arguments = argc >= 2;
  for (int i = 2; i < argc; ++i) {
    const std::string_view argument(argv[i]);
    if (argument == "--canvas-input" && !dispatch_canvas_input)
      dispatch_canvas_input = true;
    else if (argument == "--phase-sweep" && !phase_sweep)
      phase_sweep = true;
    else if (argument == "--fifo" && !fifo)
      fifo = true;
    else
      valid_arguments = false;
  }
  if (!valid_arguments) {
    std::fprintf(stderr, "usage: %s FIXTURE [--canvas-input] [--phase-sweep] [--fifo]\n",
                 argv[0]);
    return 2;
  }
  std::string log_error;
  if (plainroot::core::logging::configure(
          {"modeler-presentation-probe", PLAINROOT_LOG_LEVEL_INFO},
          &log_error) != PLAINROOT_LOG_RESULT_OK) {
    std::fprintf(stderr, "%s\n", log_error.c_str());
    return 1;
  }
  struct Logging {
    ~Logging() { plainroot::core::logging::shutdown(); }
  } logging;
  const auto model = read_model(argv[1]);
  if (!model) {
    std::fprintf(stderr, "could not load fixture %s\n", argv[1]);
    return 1;
  }
  const plainroot_toolkit_font_resolver_options_v1 fonts_options{
      sizeof(fonts_options), nullptr, "en", nullptr};
  const std::unique_ptr<plainroot_toolkit_font_set,
                        decltype(&plainroot_toolkit_font_set_destroy)>
      fonts(plainroot_toolkit_font_set_create_v1(&fonts_options),
            plainroot_toolkit_font_set_destroy);
  plainroot_ui_context_options_v5 ui{};
  ui.struct_size = sizeof(ui);
  ui.base.struct_size = sizeof(ui.base);
  ui.base.base.struct_size = sizeof(ui.base.base);
  ui.base.base.base.struct_size = sizeof(ui.base.base.base);
  ui.base.base.base.base.struct_size = sizeof(ui.base.base.base.base);
  ui.base.base.base.base.language = "en";
  ui.base.base.base.base.text_direction = PLAINROOT_UI_TEXT_LTR;
  const std::unique_ptr<plainroot_ui_context,
                        decltype(&plainroot_ui_context_destroy)>
      context(
          plainroot_toolkit_ui_context_create_with_fonts_v1(fonts.get(), &ui),
          plainroot_ui_context_destroy);
  if (!context) {
    std::fprintf(stderr, "could not create UI context\n");
    return 1;
  }
  Workspace workspace(context.get(), fonts.get(), "en", *model);
  if (!workspace.build()) {
    std::fprintf(stderr, "could not construct workspace\n");
    return 1;
  }

  std::array<char, 512> error{};
  plainroot_toolkit_application_options_v1 options{};
  options.struct_size = sizeof(options);
  options.flags = PLAINROOT_TOOLKIT_APPLICATION_MANUAL_THEME;
  const std::unique_ptr<plainroot_toolkit_application,
                        decltype(&plainroot_toolkit_application_destroy)>
      app(plainroot_toolkit_application_create_v1(&options, error.data(),
                                                  error.size()),
          plainroot_toolkit_application_destroy);
  if (!app) {
    std::fprintf(stderr, "%s\n", error.data());
    return 1;
  }

  plainroot_toolkit_window_options_v1 window_options{};
  window_options.struct_size = sizeof(window_options);
  window_options.title = "Modeler Presentation Probe";
  window_options.app_id = "org.plainroot.modeler.acceptance";
  window_options.initial_width = PresentationProbe::reference_width;
  window_options.initial_height = PresentationProbe::reference_height;
  window_options.maximum_width = PresentationProbe::reference_width;
  window_options.maximum_height = PresentationProbe::reference_height;
  window_options.content_max_width = PresentationProbe::reference_width;
  window_options.ui_context = context.get();
  plainroot_toolkit_window *window{};
  if (create_modeler_window(
          app.get(), window_options, nullptr, nullptr, &window, error.data(),
          error.size(), !fifo) != PLAINROOT_TOOLKIT_RESULT_OK) {
    std::fprintf(stderr, "%s\n", error.data());
    return 1;
  }
  workspace.attach(window);
  PresentationProbe probe{workspace, started, dispatch_canvas_input};
  if (phase_sweep)
    probe.pacer.emplace(app.get(), PresentationProbe::dispatch_phase_action,
                        &probe);
  plainroot_toolkit_window_set_presentation_callback_v1(
      window,
      [](void *data, plainroot_toolkit_window *window,
         const plainroot_toolkit_presentation_feedback_v1 *feedback) {
        static_cast<PresentationProbe *>(data)->measure(window, *feedback);
      },
      &probe);
  const auto result = plainroot_toolkit_application_run_v1(
      app.get(), error.data(), error.size());
  probe.pacer.reset();
  plainroot_toolkit_window_destroy(window);
  if (result != PLAINROOT_TOOLKIT_RESULT_OK)
    std::fprintf(stderr, "%s\n", error.data());
  a01_timed_record("timed_end", "\"complete\":%s,\"actions\":%u",
                   result == PLAINROOT_TOOLKIT_RESULT_OK && probe.complete ? "true" : "false",
                   probe.observed_actions);
  return result == PLAINROOT_TOOLKIT_RESULT_OK && probe.complete ? 0 : 1;
}
