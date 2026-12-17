# A01 deterministic provenance oracle freeze

Owner authorization: development handoff at checkpoint
`c2166c5c4ae38bf9b14aaab2a706bb104c0ed008`, Goal 3, isolated deterministic
implementation and qualification only. No timed/native workload, physical
replay, compositor or VT operation is authorized here.

The oracle was frozen before changes to the Modeler probe, canvas, Toolkit,
observer, runner, or audit. It uses fixed run, action, refresh, target,
generation, worker-job, swapchain epoch, image, presentation-request, and
output-sequence IDs. Event order and explicit identity fields determine
attribution; timestamps are not consulted.

Baseline: Modeler `bf08c4dcfd8cd05255d82d69bed6705aecf980c3`, Toolkit
`ec0dcfa348477a56d9903c84df33d1afc51e7957`, Wayland
`214c9d507bddec466a35c546cfd12bc2fc11e01d`, Vulkan
`bbfed4c6145adab76f1086366b5732eb18b4136e`.

Oracle source SHA-256 before instrumentation:
`ff442af32e53cf41d8b5381a7dcf1fdd1303f6cdc5cfb376e5eb438bf20860a3`

Command:

```sh
python3 tests/a01-provenance-oracle.py --self-test
```

Result: `A01 fixed-ID provenance oracle: 12 vectors passed`.

The frozen vectors cover historical sample 12's two candidate presents,
frames 67/70's two changed refreshes, shared-state action IDs, no-op refresh,
superseded state, swapchain image reuse after epoch change, rejected enqueue,
discarded feedback, unrelated modal refresh, presentation clock drift,
duplicate action identity, and observation overflow. They assert explicit
action dispositions and reject incomplete or ambiguous identity chains.
