#define _GNU_SOURCE
#include <plainroot/wayland/wayland.h>
#include <wayland-client.h>

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>

enum { warmup = 30, sample_count = 300, slot_count = 4 };

struct slot {
  struct wl_buffer *buffer;
  int busy;
};

static void fail(const char *message) {
  fprintf(stderr, "%s\n", message);
  exit(EXIT_FAILURE);
}

static uint64_t monotonic_ns(void) {
  struct timespec now;
  if (clock_gettime(CLOCK_MONOTONIC, &now) != 0) fail("monotonic clock unavailable");
  return (uint64_t)now.tv_sec * UINT64_C(1000000000) + (uint64_t)now.tv_nsec;
}

static uint64_t joined(uint32_t high, uint32_t low) {
  return ((uint64_t)high << 32) | low;
}

static void shm_added(void *data, struct wl_registry *registry, uint32_t name,
                      const char *interface, uint32_t version) {
  (void)version;
  struct wl_shm **shm = data;
  if (!*shm && strcmp(interface, wl_shm_interface.name) == 0)
    *shm = wl_registry_bind(registry, name, &wl_shm_interface, 1);
}

static void global_removed(void *data, struct wl_registry *registry,
                           uint32_t name) {
  (void)data;
  (void)registry;
  (void)name;
}

static void released(void *data, struct wl_buffer *buffer) {
  (void)buffer;
  ((struct slot *)data)->busy = 0;
}

static void make_buffers(struct wl_shm *shm, int width, int height,
                         struct slot slots[slot_count]) {
  if (width < 1 || height < 1 || width > 4096 || height > 4096)
    fail("surface size outside this control's range");
  const int frame_bytes = width * height * 4;
  const int pool_bytes = frame_bytes * slot_count;
  const int fd = memfd_create("plainroot-shm-control", MFD_CLOEXEC);
  if (fd < 0 || ftruncate(fd, pool_bytes) != 0) fail("cannot size the shared pool");
  uint32_t *pixels = mmap(NULL, (size_t)pool_bytes, PROT_READ | PROT_WRITE,
                          MAP_SHARED, fd, 0);
  if (pixels == MAP_FAILED) fail("cannot map the shared pool");
  struct wl_shm_pool *pool = wl_shm_create_pool(shm, fd, pool_bytes);
  close(fd);
  if (!pool) fail("cannot create the shared pool");

  static const struct wl_buffer_listener listener = {.release = released};
  for (int index = 0; index < slot_count; ++index) {
    uint32_t *buffer_pixels = pixels + (size_t)index * width * height;
    const uint32_t color = index % 2 == 0 ? UINT32_C(0xff33455f) : UINT32_C(0xff667995);
    for (int pixel = 0; pixel < width * height; ++pixel) buffer_pixels[pixel] = color;
    slots[index].buffer = wl_shm_pool_create_buffer(
        pool, index * frame_bytes, width, height, width * 4, WL_SHM_FORMAT_XRGB8888);
    if (!slots[index].buffer ||
        wl_buffer_add_listener(slots[index].buffer, &listener, &slots[index]) != 0)
      fail("cannot create a shared-memory buffer");
  }
  wl_shm_pool_destroy(pool);
  munmap(pixels, (size_t)pool_bytes);
}

int main(void) {
  setvbuf(stdout, NULL, _IOLBF, 0);
  const uint64_t cold_start = monotonic_ns();
  char error[256] = {0};
  plainroot_wayland_display *display = NULL;
  const plainroot_wayland_display_options_v1 display_options = {
      .struct_size = sizeof(display_options),
  };
  if (!plainroot_wayland_display_create(&display_options, &display, error, sizeof(error)))
    fail(error);
  struct wl_display *native_display = plainroot_wayland_display_native_handle(display);
  struct wl_registry *registry = wl_display_get_registry(native_display);
  struct wl_shm *shm = NULL;
  static const struct wl_registry_listener registry_listener = {
      .global = shm_added, .global_remove = global_removed,
  };
  if (!registry || wl_registry_add_listener(registry, &registry_listener, &shm) != 0 ||
      wl_display_roundtrip(native_display) < 0 || !shm)
    fail("wl_shm unavailable");

  const plainroot_wayland_window_options_v1 window_options = {
      .struct_size = sizeof(window_options),
      .title = "Plainroot Shared-Memory Presentation Control",
      .app_id = "org.plainroot.modeler.acceptance",
      .initial_width = 1910,
      .initial_height = 922,
      .maximum_width = 1910,
      .maximum_height = 922,
  };
  plainroot_wayland_window *window = NULL;
  if (!plainroot_wayland_window_create(display, &window_options, &window, error, sizeof(error)))
    fail(error);
  struct wl_surface *surface = plainroot_wayland_window_native_surface(window);
  struct slot slots[slot_count] = {0};
  int width = 0, height = 0;
  unsigned presents = 0, discarded = 0;
  uint64_t pending = 0, action_ns = 0, previous_output = 0;
  int pending_feedback = 0;
  while (presents <= warmup + sample_count) {
    if (width && !pending_feedback) {
      for (unsigned index = presents % 2; index < slot_count; index += 2) {
        if (slots[index].busy) continue;
        if (!action_ns) action_ns = monotonic_ns();
        if (!plainroot_wayland_window_request_presentation_feedback_v1(window, &pending))
          fail("presentation feedback unavailable");
        slots[index].busy = 1;
        wl_surface_attach(surface, slots[index].buffer, 0, 0);
        wl_surface_damage(surface, 0, 0, width, height);
        wl_surface_commit(surface);
        if (!plainroot_wayland_window_mark_frame_committed_v1(window, pending))
          fail("could not record the committed buffer");
        pending_feedback = 1;
        break;
      }
    }

    if (!plainroot_wayland_display_dispatch(display, 2500, error, sizeof(error)))
      fail(error);
    plainroot_wayland_event_v1 event = {.struct_size = sizeof(event)};
    while (plainroot_wayland_display_next_event(display, &event)) {
      if (event.type == PLAINROOT_WAYLAND_EVENT_WINDOW_CLOSE_REQUESTED)
        fail("the compositor closed the control");
      if (event.type != PLAINROOT_WAYLAND_EVENT_WINDOW_CONFIGURED || width)
        continue;
      width = event.width;
      height = event.height;
      make_buffers(shm, width, height, slots);
    }
    plainroot_wayland_presentation_feedback_v1 feedback = {.struct_size = sizeof(feedback)};
    while (plainroot_wayland_display_next_presentation_feedback_v1(display, &feedback)) {
      if (!pending_feedback || feedback.frame_sequence != pending)
        fail("feedback did not match its buffer");
      pending_feedback = 0;
      if (feedback.outcome == PLAINROOT_WAYLAND_PRESENTATION_DISCARDED) {
        ++discarded;
        continue;
      }
      if (feedback.outcome != PLAINROOT_WAYLAND_PRESENTATION_PRESENTED ||
          feedback.clock_id != CLOCK_MONOTONIC)
        fail("unsupported presentation clock");
      const uint64_t presented_ns = joined(feedback.seconds_high, feedback.seconds_low) *
                                    UINT64_C(1000000000) + feedback.nanoseconds;
      const uint64_t output = joined(feedback.sequence_high, feedback.sequence_low);
      if (presented_ns < action_ns || (previous_output && output <= previous_output))
        fail("presentation values did not advance");
      if (!presents) {
        printf("cold_ms=%.3f width=%d height=%d refresh_ns=%u\n",
               (presented_ns - cold_start) / 1e6, width, height, feedback.refresh_nanoseconds);
        puts("sample,action_ns,presented_ns,action_to_present_ms,output_intervals");
      } else if (presents > warmup) {
        printf("%u,%" PRIu64 ",%" PRIu64 ",%.3f,%" PRIu64 "\n",
               presents - warmup - 1, action_ns, presented_ns, (presented_ns - action_ns) / 1e6,
               output - previous_output);
      }
      previous_output = output;
      action_ns = 0;
      ++presents;
    }
  }
  printf("warm_count=%u discarded=%u\n", presents - warmup - 1, discarded);
  for (int index = 0; index < slot_count; ++index) wl_buffer_destroy(slots[index].buffer);
  plainroot_wayland_window_destroy(window);
  wl_shm_destroy(shm);
  wl_registry_destroy(registry);
  plainroot_wayland_display_destroy(display);
  return 0;
}
