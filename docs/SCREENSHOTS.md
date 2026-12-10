# Public screenshots

These images use only the three artwork files in `scenes/`, the bundled John 8:12 KJV preset in `verses.json`, and the default **TO GOD BE THE GLORY** footer. They contain no personal quotes, private library entries, desktop captures, or user paths.

## Images and provenance

| File in `docs/screenshots/` | Dimensions | Content |
| --- | --- | --- |
| `companion.png` | 1280 × 1080 | Actual production Qt Quick companion, captured offscreen with `QQuickWindow::grabWindow()` after its native preview finishes. |
| `theme-overview.png` | 1440 × 1296 | Editorial contact sheet: three clean image-only scenes above one larger native Clouds/John 8:12 composition. The outer headings, margins and labels are composed for documentation, not presented as application UI. |
| `clouds-quote.png` | 1440 × 810 | Above the Clouds, gold native quote treatment. |
| `redeemer-quote.png` | 1440 × 810 | Majesty in the Storm, native monochrome quote treatment. |
| `thorns-quote.png` | 1440 × 810 | Crown of Thorns, native monochrome quote treatment. |

The companion image is **not** a mockup, HTML reconstruction, or screenshot of a different editor. The helper embeds the unchanged production `native/Main.qml` and uses the real `Controller`, `Store`, `PreviewProvider`, and `QuoteRenderer`. No QML controls or text are patched for capture. The taller window keeps quote, reference/version, footer and Apply controls visible together; normal shorter windows use the application's existing editor scrolling. Small lettering inside the preview is naturally reduced from the full-resolution wallpaper; the separate artwork images show the composition more clearly.

All styled images are rendered at 3840 × 2160 by the native renderer before downscaling. The contact sheet's clean scenes are image-only native render results, checked for pixel equality with their original inputs. No source artwork is regenerated or overwritten. Artwork ownership/attribution and redistribution permissions remain separate from this screenshot provenance; consult the repository's asset notices.

## Reproduce

Build dependencies are those of the native companion, plus Qt Test for the event-loop wait helper. The ornamental fonts are registered through the renderer's embedded Qt resources; Liberation Serif/Sans must be installed as documented for the application. There is no Python, Pillow, Tk, browser, or fallback UI path.

Run from the checkout root. `TMPDIR` must already identify a writable private scratch directory, not the live application's state directory:

```sh
source_root="$(pwd -P)"
build_root="${TMPDIR:?}/devout-public-screenshots-build"
mkdir -p "$build_root"
cd "$build_root"
qmake6 "$source_root/native/tools/screenshots.pro"
make -j3
QT_FATAL_WARNINGS=1 ./devout-screenshots \
  "$source_root" "$source_root/docs/screenshots"
```

The two arguments are explicit theme and output directories. Do not point the theme argument at private/custom manifests. The helper requires the public three-scene/four-preset manifest shape and selects `clouds` / `John 8:12` without consulting a default user-state path.

Before constructing `QGuiApplication`, the helper creates an owner-only temporary root below `TMPDIR`, redirects HOME and XDG config/data/cache/runtime locations there, removes DISPLAY/Wayland display addresses, and forces `QT_QPA_PLATFORM=offscreen`, `QT_QUICK_BACKEND=software`, `QML_DISABLE_DISK_CACHE=1` and scale factor 1. It creates only this controlled state fixture:

```json
{"custom":[],"selection":{"scene":"clouds","quote":"John 8:12"},"footer":"TO GOD BE THE GLORY"}
```

Capture waits for `busy == false`, a valid applicable preview, and the selected public scene/quote. It compares the provider's 3840 × 2160 pixels to an independent native draft render, then lets QML paint before grabbing the window. There is no pending-preview placeholder in the saved capture. Failure to settle, missing controls, clipped required controls, an empty grab or a PNG decode failure exits nonzero rather than generating substitute UI.

The helper never calls Save, Save footer, Apply, integration installation, or desktop commands. Its Controller backend executable and background target are deliberately nonexistent paths inside its owned temporary root, not the production Omarchy executable or desktop link. It verifies the fixture remains byte-identical and that no state lock/generated directory appeared. Temporary fixture/home files are removed on exit. Only the documented PNGs and manifest are written to the requested output directory. No real desktop window is mapped or captured.

## Verification and repeatability

`capture-manifest.json` records the Qt version, dimensions, byte counts and SHA-256 of all **five PNGs**, plus the three original artwork SHA-256 values. Each saved PNG is decoded through `QImageReader`; its decoded dimensions must match. All three source artwork hashes are checked before and after capture.

The checked-in images were generated with Qt 6.12.0. Two consecutive complete captures with Qt warnings fatal returned success and identical SHA-256 values for all five PNGs. Rasterization may change with Qt, font or platform versions; reproducibility across different rendering stacks is not claimed.

Visual review checked the actual companion capture for the selected Clouds scene, John 8:12/KJV text, default footer, reachable actions, and a completed preview without errors. The overview was checked for all three scene labels, intact scenery, readable quotation and clean margins. The individual monochrome images were also inspected for quote/initial geometry and attribution/footer clearance. This verifies documentation rendering only; it does not claim any live wallpaper application or desktop integration activation.
