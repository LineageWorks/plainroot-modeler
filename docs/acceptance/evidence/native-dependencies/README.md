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
