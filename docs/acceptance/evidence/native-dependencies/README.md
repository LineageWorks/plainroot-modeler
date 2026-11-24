# Native dependencies

The installed Modeler at `085c9a57f23b626bd97cc817eda6d509c8d9d851`
was checked with `ldd` and each resolved library's `DT_NEEDED` entries.
It used Toolkit `c66bfbbdcf8fb530b5c910b38140f00d6941c733` and Settings
Client `1bc855856d11172ca19f78ce3e57f9ed495ed294` from the local release
stage. The default distro HarfBuzz was 12.1.0.

| Library | GNOME library in its direct dependencies | Origin |
| --- | --- | --- |
| Toolkit | GLib, GIO, GObject | Main-context polling, file chooser, tray |
| Settings Client | GLib | Main-context source and utility functions |
| Distro HarfBuzz | GLib | Optional HarfBuzz integration enabled by the package |
| GIO | GLib, GObject, GModule | GIO runtime |

The staged executable resolved no GTK, GDK, ATK, AT-SPI client library,
or libadwaita. The independent provider test registered Modeler's tree
with a private sd-bus registry. The `plainroot-filechooser` repository
already provides a native backend for the freedesktop FileChooser portal.
Provider selection is controlled by the desktop session.
[Provider evidence](../platform-review/) · [Plainroot FileChooser](https://github.com/lineageworks/plainroot-filechooser)

## HarfBuzz build check

A separate prefix used the local `harfbuzz-13.1.0.tar.xz` archive with
SHA-256 `a9959a0db77554d266803e1e524249ed4504695fef63524aebca749ac6260a7f`.
The Meson release configuration used these options for a library-only
build with FreeType and built-in Unicode functions.

```sh
meson setup build harfbuzz-13.1.0 --prefix "$prefix" --libdir lib \
  --buildtype release --wrap-mode nodownload \
  -Dglib=disabled -Dgobject=disabled -Dintrospection=disabled \
  -Dcairo=disabled -Dchafa=disabled -Ddocs=disabled -Dutilities=disabled \
  -Dtests=disabled -Dsubset=disabled -Draster=disabled -Dvector=disabled \
  -Dfreetype=enabled -Dicu=disabled
meson compile -C build
meson install -C build
readelf -d "$prefix/lib/libharfbuzz.so.0"
```

The staged HarfBuzz declared only libm, FreeType, and libc as direct
runtime dependencies. `ldd` confirmed that Modeler resolved it from this
prefix. All seven Modeler tests passed with the staged shaping library.
The test used existing Modeler binaries and the compatible HarfBuzz
SONAME. Native package selection remains a build input.

## Native portal client review

Toolkit `c4f84a79d1708f203db4d3ad7a2348ff3044429d` on the local
`modeler-native-bus-review` branch restores the earlier sd-bus portal
transport. It retains the split between the public chooser and portal
files and uses the standard request path derived from the D-Bus unique
name. The public chooser ABI is unchanged.

All 17 tests in this Toolkit configuration passed, including private
D-Bus acceptance, dismissal, cancellation, teardown, and portal fd
wakeup of the production event dispatcher. All seven Modeler tests also
passed against the installed review Toolkit and staged HarfBuzz. The
review branch still resolves GLib for event integration and Settings
Client, and GIO for tray publication. The complete installed dependency
closure still includes GLib, GIO, GObject, and GModule.

## Native Settings Client review

Settings Client `54ffbed7bc743ee8cd613bd7d3c83c13ce8410ce` on the local
`modeler-native-settings-review` branch adds a borrowed poll descriptor
and monotonic deadline. It uses POSIX synchronization and ICU for the
existing Unicode validation. The library keeps the same SONAME and all
previous exported functions. The default GLib integration remains
available for existing consumers.

Meson release builds with `-Dglib_event_context=false` and `true` both
passed the private-bus test. The test wakes a native poll on a settings
change, checks that a different thread cannot dispatch it, and verifies
that the owning thread receives the exact notification once. The disabled
build declares libsystemd, ICU, and libc as direct runtime dependencies.
Its resolved library closure and `pkg-config` metadata omit GLib and GIO.

Toolkit `f266695397b3ce87198bbbf1203d4da0e29e5f9e` uses this descriptor
and deadline in its event dispatcher. It merges interest with any
descriptor already supplied by the compatibility context. The private
integration test verifies that an active-theme notification wakes the
production Toolkit poll and reaches its subscriber with the GLib option
disabled in Settings Client. Toolkit passed 17 tests and Modeler passed
seven with the installed combined review libraries. The combined launch
still resolves GLib, GIO, GObject, and GModule through Toolkit. The
review changes are held on local branches.

## Standalone native release build

Toolkit `9bf4d73dcd8173df7e2b9d4d45e145a1bd4a4ddf` moved portal session-bus
descriptors and deadlines into the native Wayland poll. Toolkit
`e9920e7565e2e23ae08b18fad6bfe4863a320dea`
adds `-Dtray=false` to omit the optional GIO tray integration. The default
tray build remains available and both builds export the same 100 Toolkit
function symbols. On the native build, creating a tray item returns
`PLAINROOT_TOOLKIT_RESULT_BACKEND_ERROR`.

The native prefix used Toolkit `e9920e7` with `-Dtray=false`, Settings Client
`54ffbed` with `-Dglib_event_context=false`, and the staged HarfBuzz 13.1.0
build above. Local Desktop review `f1618aa787e3f38526db934f036800e10e4a6308`
pins Toolkit and Settings Client at those commits. The remaining libraries
came from the same [platform review inputs](../platform-review/source-revisions.txt).
A fresh local Git clone at Modeler `aa541815d2f41938be279ee95da41d2726742f95`
configured, built, tested, and installed using that prefix through Meson
and `pkg-config`.

| Check | Native result |
| --- | --- |
| Toolkit without tray | 16 of 16 tests passed, including native portal cancellation, URI conversion, and settings poll wakeup |
| Default Toolkit with tray | 17 of 17 tests passed, including tray publication |
| Fresh installed Modeler | 7 of 7 tests passed, including scale layout, persistence, and English and Arabic workspace coverage |
| Installed `DT_NEEDED` closure and live process mappings | GTK, GDK, libadwaita, GLib, GIO, GObject, GModule, ATK, and the AT-SPI client library were absent |

On the nested 1366×768 Wayland output, the private session bus offered
only the bus daemon for activation. A Plainroot sd-bus test peer provided
the AT-SPI registry directly. Activating Save opened the native path form,
which saved the bundled model with both C4 views to a mixed-script file
name. Ctrl+O reopened a second model and exposed its changed person name.
In that same session, Python MCP SDK 1.25.0 submitted the shared rename
and single-view move. The installed app's proposal review applied them
and one GUI Undo restored the SDK's exact baseline in both views. The
process mapping audit ran after these operations.

A diagnostic run found that opening Modeler's **File** menu exposed
none of its items in the bulk cache. The open workflow for this build used
Ctrl+O. A subsequent native review repaired the menu and verified it through
AT-SPI. [File menu follow-up](../native-file-menu.md)

## Refreshed study package

The installed Modeler executable from `b5af354` in the Desktop `6a4cad0`
study package resolved all 35 shared libraries under the staged launcher's
library path. Its closure contained no GTK, GDK, libadwaita, GLib, GIO,
GObject, GModule, ATK, or AT-SPI client library. Toolkit, Settings Client,
and HarfBuzz all resolved inside the package. The native AT-SPI provider
was exercised independently through D-Bus in the same package.
[Loader closure and hashes](study-loader-closure.txt) · [Reviewed package and speech verification](../proposal-heading-speech.md)

## Physical presentation on the native build

The standard probe ran five new processes per fixture, each with 30
warm-up and 300 measured pan and zoom actions. It used the unprofiled Intel
Vulkan driver on the Dell Vostro 5590's eDP-1 output at 1920×1080, 59.977 Hz,
1× scale, and VRR off. The Modeler window measured 1910×922. The medium
fixture has 100 placements and 150 edges, and the large fixture has
1,000 placements and 1,500 edges.

| Placements | Trial | Cold open (ms) | Warm private memory (KiB) | Warm p50 (ms) | Warm p95 (ms) |
| --- | ---: | ---: | ---: | ---: | ---: |
| 100 | 1 | 148.604 | 100,024 | 33.212 | 33.540 |
| 100 | 2 | 158.753 | 99,988 | 32.176 | 33.425 |
| 100 | 3 | 164.651 | 100,116 | 32.007 | 33.395 |
| 100 | 4 | 166.251 | 99,788 | 33.223 | 33.508 |
| 100 | 5 | 170.256 | 105,364 | 33.134 | 33.610 |
| 1,000 | 1 | 264.600 | 129,948 | 50.008 | 50.297 |
| 1,000 | 2 | 256.449 | 130,364 | 49.989 | 50.298 |
| 1,000 | 3 | 255.887 | 130,424 | 50.017 | 50.278 |
| 1,000 | 4 | 254.652 | 131,228 | 50.024 | 50.317 |
| 1,000 | 5 | 258.183 | 129,960 | 49.958 | 50.286 |

One medium trial replaced a discarded presentation. All five medium runs
exceeded 33.3 ms p95. The large fixture remains a characterization fixture.
