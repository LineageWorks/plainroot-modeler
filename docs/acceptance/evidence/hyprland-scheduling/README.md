# Nested Hyprland scheduler comparison

The Dell Vostro 5590 ran the installed Hyprland 0.57.0 at
`ab6141897d57e609e24c571a762c30c963e0885a`. These diagnostics used an
isolated Wayland-backed Hyprland session with its own runtime and D-Bus.
Settings went through the private compositor's control socket. The medium
fixture, probe, and libraries came from the refreshed study build. Each
run completed 30 warm-up and 300 measured pan and zoom actions using the native
DMA-BUF presenter. The probe began at 1366×768 logical pixels and
the nested presentation feedback reported a refresh interval of zero.
[Build and probe](../refreshed-study-timing/) · [Run order and metrics](runs.csv) · [Per-action samples](samples.csv.gz)

## Variable frame scheduling

Two runs each enabled and disabled `debug:vfr` in enabled, disabled,
disabled, enabled order. The enabled runs measured 33.146 and 16.967 ms
p95. The disabled runs measured 33.235 and 33.387 ms. The installed
renderer can request another frame after output work with this option
disabled. This comparison gives no evidence that disabling it removes
the longer cadence.
[Installed renderer source](https://github.com/hyprwm/Hyprland/blob/ab6141897d57e609e24c571a762c30c963e0885a/src/render/Renderer.cpp#L2501)

## Alternate render scheduler

The alternate scheduler is controlled by `render:new_render_scheduling`.
The installed Hyprland source also requires explicit sync, an available
monitor, synchronous output commit, and no active direct scanout. It
checks the render fence and can prepare the next output frame early
when the previous render missed the scheduler's budget.
[Installed scheduler source](https://github.com/hyprwm/Hyprland/blob/ab6141897d57e609e24c571a762c30c963e0885a/src/output/MonitorFrameScheduler.cpp) · [Output commit source](https://github.com/hyprwm/Hyprland/blob/ab6141897d57e609e24c571a762c30c963e0885a/src/output/OutputCommitCoordinator.cpp)

The first trace attempt yielded no scheduler events after enabling logging
on demand. The second private instance enabled logging at startup and
reported 674 calls to the alternate scheduler's normal frame branch and 674 render fences
within budget, with no logged misses. It reported 1,135 synchronous
and zero asynchronous submissions across startup, both runs, and
teardown. The counts describe the compositor's output, which also
renders frames outside the probe's action measurements. The traced
p95 was 33.253 ms with the default scheduler and 32.323 ms with the
alternate scheduler.
[Trace counts](trace-counts.csv) · [Installed logging configuration](https://github.com/hyprwm/Hyprland/blob/ab6141897d57e609e24c571a762c30c963e0885a/src/debug/log/Logger.cpp)

Four untraced pairs alternated off/on and on/off, with variable frame
scheduling enabled throughout. At 1366×768 the alternate scheduler
measured 0.066–0.313 ms lower p95 in each pair. A second four-pair
series used a 1910×922 outer window. The probe still began at
1366×768, and the alternate scheduler measured 0.048–0.215 ms lower
p95 in each pair. Both schedulers produced runs near two display
intervals at p95. The physical Dell repeat remains the qualification
series. Diagnosing the eDP output's commit and flip path requires a
trace from the physical display session.
[Physical display results and independent buffer controls](../direct-refresh-cadence/)

To reproduce the comparison, use the Desktop debug-session launcher
with its `--laptop` or `--laptop-size 1910x922` profile. Inside the
private session, set `general:border_size=0`, keep `debug:vfr=true`,
and alternate `render:new_render_scheduling` with `hyprctl eval`.
Verify each setting with `hyprctl -j getoption` before launching a
fresh probe. The trace requires `HYPRLAND_TRACE=1` on the private
compositor and `debug:disable_logs=false` in that session's startup
configuration. The untraced series used the regular debug-session
configuration with tracing disabled.
