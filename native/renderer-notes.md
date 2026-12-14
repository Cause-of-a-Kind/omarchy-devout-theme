# Native wallpaper renderer

`Devout::QuoteRenderer` uses QImage, QPainter and Qt text layout. Include `renderer.pri` from qmake targets. Its composition methods do not save preferences, invoke processes, or modify source photographs.

## Fonts and image-only behavior

Call `QuoteRenderer::initializeFonts()` on the QGuiApplication thread before starting rendering workers. Cinzel Decorative is embedded through `renderer.qrc`; Liberation Serif/Sans are system dependencies. Missing required fonts produce explicit errors.

`layout()` rejects empty/malformed quotes and unknown profiles. `render()` treats an empty quote object as image-only and returns the decoded source pixels without a quote layer; the Store handles exact **raw-file-byte** image-only output. A nonempty quote requires nonblank text. Omitted reference/version are blank and omitted drop-cap is true. Explicit fields retain strict types.

Save-time validation against every declared scene profile belongs to Store. Errors do not echo the user's full quote/reference/footer.

## Approved geometry

At 3840×2160:

- Body/reference inset: 96px.
- Body size: 84px maximum, 42px minimum; Liberation Serif regular on gold and italic on monochrome.
- Cinzel Decorative initial: measured ink height spanning exactly two body rows; only those rows indent and the third returns to the full margin. Unsupported/numeric initials and dense text below 60px fall back to ordinary text.
- Gold/storm fade: 32%–71% of width; crown fade: 26%–49%.
- Storm quote mode shifts the original photo right by 28% at unchanged scale; image-only mode never shifts it.
- Branding/footer use shared-baseline tracked glyphs so mixed-case text and periods remain aligned.

The layout metadata includes font, body/reference bounds, rows, offsets, and measured drop-cap outlines. Explicit paragraph breaks and long grapheme-safe wrapping preserve entered text.

## Qualification

Follow [the native test guide](README.md#tests). The real-image matrix renders all three scenes with cap on/off and eight footer choices, validates bundled presets in each profile, protects the original right-side photo pixels, and rehashes source files.

The app was ported from a Python behavior reference, but that application is no longer shipped. Qt and Pillow do not rasterize identically: the approved Qt result preserves composition and geometry, not a claim of cross-engine pixel identity. Ordinary non-Latin glyph coverage depends on installed fallback fonts; tracked labels are not a promise of complete complex-script shaping.

## Monitor-aware canvases

QuoteRenderer accepts an optional physical-pixel target size. With a quote, it smooth-scales the clean photograph using KeepAspectRatioByExpanding and takes the centered target rectangle, then runs the existing shading, storm translation and measured typography on that framed photo. Equal source/target dimensions take the original pixel path. With no quote it returns the source unchanged. Store's `devout-qt-native-v2-monitor` key includes the effective quote width/height; no-quote keys omit them. GUI jobs snapshot the target alongside their generation, and Apply revalidates target ownership before/after backend execution. CLI defaults to source dimensions and supports `--target-size WIDTHxHEIGHT` without screen discovery.
