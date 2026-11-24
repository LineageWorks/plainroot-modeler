# Input timing across the refresh cycle

Modeler `fcfc61e` built against the installed libraries from Desktop
`6d5db2b`, Toolkit `0cd97cc`, and UI `7026f1f`. All seven Modeler tests
passed. The reference Dell Vostro 5590 used Intel UHD CML GT2 with Mesa
26.0.4 and its 1920×1080, 59.977 Hz eDP-1 panel at 1× scale with VRR off.
[Native build inputs](../native-file-menu.md) · [Monitor](monitor.json)

Every run used the 100-node, 150-edge fixture and measured 300 action
presentations after 30 warm-up actions. The standard probe dispatches
the next action during presentation feedback. The `--phase-sweep`
diagnostic pairs a pan and zoom at each of eight offsets from the prior
presentation. With `--canvas-input`, the pan alternates between the
canvas keyboard and scroll handlers. Each bin includes both pan inputs
and zoom. The probe records the actual dispatch offset from Wayland's
reported presentation timestamp.

| Unprofiled run | Runs | Action-to-present p95 (ms) |
| --- | ---: | ---: |
| Standard FIFO, direct camera | 1 | 33.683 |
| Standard FIFO, canvas input | 2 | 33.473–33.504 |
| Phase sweep, FIFO | 2 | 37.288–37.371 |
| Phase sweep, Mesa mailbox | 2 | 37.178–37.285 |

The standard controls exceeded the 33.3 ms target. The phase sweep is a
timing diagnostic with a different dispatch schedule. The medium
physical gate remains open. [Per-run results](runs.csv) · [Raw samples](samples/)

## Effect of dispatch timing

Across the 600 unprofiled samples per mode, FIFO displayed all sampled
changes at least two refreshes after the preceding presentation. Mesa
mailbox displayed 107 after one refresh, including 55 of the 80 in the
first bin. The last two bins had actual offsets of 12.6–15.2 ms. They
accounted for 58 of FIFO's 78 third-refresh presentations and 56 of
mailbox's 69. That was 38% and 37% of the samples in those bins,
respectively. The unprofiled interval counts use the elapsed time
between the preceding and resulting presentation divided by the nominal
refresh period. [Results by phase](phase-bins.csv)

The two profiled runs match all 600 sampled actions to queued frames and
presentation feedback. The 598 adjacent output-sequence gaps agree with
the elapsed-time interval counts. The two- and three-refresh cases had
similar queue and command-recording times. The larger timing difference
was between the end of the Vulkan present call and the reported
presentation. That interval includes driver handoff, compositor scheduling,
and scanout.

| Profiled mode and refresh gap | Adjacent samples | Median action to queue (ms) | Median command recording (ms) | Median after present call (ms) |
| --- | ---: | ---: | ---: | ---: |
| FIFO, two refreshes | 274 | 0.538 | 0.598 | 24.647 |
| FIFO, three refreshes | 25 | 0.544 | 0.605 | 33.775 |
| Mesa mailbox, one refresh | 91 | 0.696 | 0.842 | 11.249 |
| Mesa mailbox, two refreshes | 181 | 0.784 | 0.929 | 20.770 |
| Mesa mailbox, three refreshes | 27 | 0.785 | 0.930 | 33.330 |

Separate runs with Wayland protocol logging verified the driver override.
Both traces attached 333 buffers. The FIFO trace included 332 FIFO
barriers, 661 waits, and 329 commit timestamps. The mailbox trace emitted
zero of those requests. The driver processes the override after the
renderer selects its requested FIFO mode.
[FIFO protocol trace](samples/fifo-phase-wire.log.gz) · [Mailbox protocol trace](samples/mailbox-phase-wire.log.gz)

## Reproduce

From the Modeler checkout, run the release-build `modeler-presentation-probe`
with `scale-100.model.json --canvas-input` on a fixed-refresh output.
Append `--phase-sweep` for the eight offsets. Set
`MESA_VK_WSI_PRESENT_MODE=mailbox` for the driver override. Save stdout to
CSV. For a profiled run, set `PLAINROOT_PROFILE_RENDER=1` and
`PLAINROOT_PROFILE_RENDER_STAGES=1` and save stderr to a separate file.

```sh
evidence=docs/acceptance/evidence/input-phase/samples
python3 tests/presentation_phases.py "$evidence/fifo-phase-trace.csv" "$evidence/fifo-phase-trace.log.gz"
python3 tests/presentation_phases.py "$evidence/mailbox-phase-trace.csv" "$evidence/mailbox-phase-trace.log.gz"
```

The SHA-256 of the probe was
`fb7656a5a42fbb98364e173bf9549c1ba5d327f561bc8a9cf6fb3e420835d2ad`.
The fixture hash was
`1aab76f34972a12f7ef399e02fda3d3508d19b5930b639dea789d1eb3cfe4b03`.
