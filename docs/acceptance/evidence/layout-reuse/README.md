# Layout reuse experiment

The medium comparison used the Dell Vostro 5590 with an Intel Core
i7-10510U and Intel UHD CML GT2. Hyprland 0.57.0 at `ab6141897`
reported eDP-1 at 59.977 Hz, 1920×1080, 1× scale, with VRR off. The
Modeler probe configured a 1910×922 window and capped content width at
1366 logical pixels. The probe used the Intel Vulkan ICD, default FIFO,
and the English Noto Sans font setup.

| Input | Revision |
| --- | --- |
| Modeler app | `d4c4cd6c5b17a856814d80858bf0924487838c98` |
| Presentation probe | `dd44cac85aa197c011186e9f41c7a43d1ccea989` |
| Desktop dependency pins | `8280cefb5fc5e3b7a8754609eb8cb0f2e9690809` |
| UI | `704ab1e3bd909a1e4e463570d5ec80494ea7f58e` |
| Toolkit | `11728f2e758301002cf26d9b7dab2b05655fb5ef` |
| Gfx Vulkan | `94b8172051fb4be0e06575c8983d196c2f9cc0dc` |
| Medium fixture SHA-256 | `1aab76f34972a12f7ef399e02fda3d3508d19b5930b639dea789d1eb3cfe4b03` |

Only the loaded UI shared library differed between variants.
[Loader checksums](linked-ui.txt) · [Monitor](monitor.json) · [Run order](runs.txt) · [Timings](summary.csv) · [Profile phase medians](phase-summary.csv)

## Repeat the comparison

Build Modeler and the staged desktop dependencies from the pinned sources.
Use the modeler release build directory as `MODELER_BUILD`, the dependency
install prefix as `STAGED_PREFIX`, and the directory containing this report
as `EVIDENCE`. Apply the experiment in a copy of the pinned UI source.

```sh
export PKG_CONFIG_PATH="$STAGED_PREFIX/lib/pkgconfig"
export LD_LIBRARY_PATH="$STAGED_PREFIX/lib"
patch -d "$UI_COPY" -p1 < "$EVIDENCE/ui-layout-reuse.diff"
meson setup "$UI_COPY/build" "$UI_COPY" --buildtype=release
meson compile -C "$UI_COPY/build"
export PLAINROOT_GFX_VULKAN_SHADER_DIR="$STAGED_PREFIX/share/plainroot-gfx-vulkan/shaders"
export VK_DRIVER_FILES=/usr/share/vulkan/icd.d/intel_icd.x86_64.json
probe="$MODELER_BUILD/modeler-presentation-probe"
fixture="$MODELER_BUILD/scale-100.model.json"
timeout 75 "$probe" "$fixture" > control.csv
LD_LIBRARY_PATH="$UI_COPY/build:$LD_LIBRARY_PATH" \
  timeout 75 "$probe" "$fixture" > candidate.csv
```

Start a new process for each run, follow the recorded interleave order,
and enable `PLAINROOT_PROFILE_RENDER=1` and
`PLAINROOT_PROFILE_RENDER_STAGES=1` only for the two profile runs. Capture
the profile on stderr and use `tests/presentation_phases.py` from Modeler
to join each profile to its samples.

Compile the small deferred-input check with UI's normal test font data
available. Exit 0 means the second button moved after explicit layout.
Exit 1 means it stayed in its original position and exit 2 means setup
failed.

```sh
c++ -std=c++20 -I"$UI_COPY/tests" $(pkg-config --cflags plainroot-ui) \
  "$EVIDENCE/deferred-layout.cpp" $(pkg-config --libs plainroot-ui) \
  -Wl,-rpath-link,"$STAGED_PREFIX/lib" -o deferred-layout
./deferred-layout
LD_LIBRARY_PATH="$UI_COPY/build:$LD_LIBRARY_PATH" ./deferred-layout
```

[Deferred-input results](deferred-layout.txt) · [UI tests](ui-tests.txt) · [Modeler tests](modeler-tests.txt)

## Guarded cache and canvas input

The follow-up uses the same staged dependencies and output. Modeler
uses the probe source committed with this report and the common medium
fixture. The first UI variant is the staged control. The second applies
`guarded-reuse.diff` after `ui-layout-reuse.diff` in the UI copy and
rebuilds. Run both variants with
`PLAINROOT_PROFILE_RENDER=1 PLAINROOT_PROFILE_RENDER_STAGES=1` and append
`--canvas-input` after the fixture argument. The two 300-sample profiles
each include 75 keyboard pans, 75 wheel pans, and 150 direct zooms.

[Action breakdown](input-action-summary.csv) · [Guard patch](guarded-reuse.diff) · [Deferred-keyboard check](deferred-layout-guarded.txt) · [Guarded UI tests](guarded-ui-tests.txt) · [Modeler release tests](input-modeler-tests.txt)
