# Prepared canvas geometry

The release comparison uses Modeler `185dcbfe260f92280d3e30400a55e68717eb760c`
and `085c9a57f23b626bd97cc817eda6d509c8d9d851` with the same installed
[platform review libraries](../platform-review/source-revisions.txt).
The updated build passed all seven Modeler Meson tests, including route
directions and picking on both scale fixtures, and installed successfully.

## CPU emission diagnostic

A headless workspace at 1366×768 alternated ±18-pixel pan and 1.12× zoom
steps. It timed `plainroot_ui_context_emit_v1` after clearing the command
list, with 100 warm-up and 500 measured emissions per process. Each fixture
used five fresh processes per build with alternating build order. Both
builds emitted identical command counts at these camera positions. The
table reports the median of per-process values in milliseconds.

| Placements | Layout language | Before p50 | Prepared p50 | Before p95 | Prepared p95 |
| --- | --- | ---: | ---: | ---: | ---: |
| 100 | English | 0.139 | 0.132 | 0.164 | 0.176 |
| 100 | Arabic | 0.133 | 0.137 | 0.180 | 0.173 |
| 1,000 | English | 1.364 | 1.307 | 1.857 | 1.784 |
| 1,000 | Arabic | 1.358 | 1.335 | 1.815 | 1.813 |

## Physical presentation

The unprofiled medium sweep used the standard presentation probe with
30 warm-up and 300 measured actions per process. It ran on the same
59.977 Hz eDP-1 monitor at 1920×1080 and 1× scale, with VRR off. The
window was 1910×922. One trial replaced one discarded presentation.

| Trial | Cold open (ms) | Warm private memory (KiB) | Warm p50 (ms) | Warm p95 (ms) |
| --- | ---: | ---: | ---: | ---: |
| 1 | 148.328 | 104,320 | 33.145 | 33.627 |
| 2 | 154.259 | 104,568 | 33.160 | 33.641 |
| 3 | 151.708 | 104,284 | 33.109 | 33.442 |
| 4 | 149.787 | 103,312 | 33.378 | 33.680 |
| 5 | 156.598 | 104,608 | 33.366 | 33.659 |

All five p95 values exceeded 33.3 ms. Two additional profiled trials
with canvas input on the 1,000-placement fixture completed at 50.314 and
66.600 ms p95. The two equivalent baseline trials measured 50.336 and
66.830 ms p95. The 1,000-placement fixture remains a characterization
fixture.
