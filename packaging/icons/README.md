# Icons (placeholder)

These icons are a **placeholder** derived from `AIChat/src/main/resources/AI.png` (padded to a
square, scaled to 16..1024 px). Replace them with final artwork before a public release.

- `aichatqt_<size>.png`: 16, 32, 48, 64, 128, 256, 512, 1024
- `AIChatQt.icns`: macOS (built with `iconutil` from an iconset)
- `AIChatQt.ico`: Windows (16..256 px, built with ImageMagick)

Regenerate: scale the source with `magick src.png -background none -gravity center -resize NxN -extent NxN aichatqt_N.png`,
then `iconutil -c icns AIChatQt.iconset` and `magick aichatqt_{16,32,48,64,128,256}.png AIChatQt.ico`.
