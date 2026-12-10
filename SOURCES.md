# Sources, credits, and asset notices

Devout's original code/configuration is MIT licensed. **The software license does not relicense third-party images, fonts, or libraries.** This file records the retained source information and edits without inventing creator credits or claims about how an original image was made.

## Above the Clouds

- Christ/statue input: [Pexels asset 16708975](https://www.pexels.com/photo/16708975/). Creator not independently confirmed.
- Left cloud input: [Sunset above the clouds, Pexels 15746467](https://www.pexels.com/photo/sunset-above-the-clouds-15746467/). Retained indexed metadata identifies **Diego Girón**.
- A disclosed photo-derived composite with directional relighting, smooth mist treatment, and a uniform gamma 0.90 brightness lift. These edits were made with image-processing code, not AI outpainting. The method of creating every original input was not independently established.
- Finished clean scene: `scenes/clouds.png`; corresponding ordinary background: `backgrounds/03-in-stillness.png`.

## Majesty in the Storm

- Source: [Dramatic silhouette of Christ the Redeemer, Pexels 37022047](https://www.pexels.com/photo/dramatic-silhouette-of-christ-the-redeemer-37022047/).
- Retained indexed metadata identifies **Jonathan Borba**.
- Proportional reduction and vertical crop, without synthetic cloud tiling. Quote composition translates the photo right at unchanged scale; image-only output keeps the clean scene unshifted.
- Finished clean scene: `scenes/redeemer.png`; ordinary background: `backgrounds/05-stillness-and-majesty.png`.

Pexels inputs remain subject to the [Pexels License](https://www.pexels.com/license/) and [Terms of Service](https://www.pexels.com/terms-of-service/), including their redistribution restrictions. General download/use permission is not an additional MIT grant for these images.

## Crown of Thorns

- Retained input: [Unsplash image CDN asset photo-1711739648826-5a2c393a6a2e](https://images.unsplash.com/photo-1711739648826-5a2c393a6a2e?auto=format&fit=max&q=95&w=5000).
- **Creator and exact source-page mapping are not confirmed.** Whether the original is camera photography, a render, or AI-assisted imagery is also unverified. No camera-photography or creator claim is made.
- Native crop, grain reduction, and rightward placement against a near-black background. No subject enlargement.
- General platform reference: [Unsplash License](https://unsplash.com/license). This reference is not independent verification of the particular asset's license or creator.
- Finished clean scene: `scenes/thorns.png`; ordinary background: `backgrounds/06-crown-of-thorns.png`.

Please [open an issue](https://github.com/Cause-of-a-Kind/omarchy-devout-theme/issues) with a source correction, missing credit, or asset concern. We will review corrections and removal requests; no creator/platform endorsement is implied.

## Fonts and software

- **Cinzel Decorative Regular:** bundled under SIL OFL 1.1, with the original [license](native/assets/fonts/OFL.txt) and [pinned provenance](native/assets/fonts/provenance.json). The native executable embeds this font.
- **Liberation Serif/Sans:** system dependency (`ttf-liberation`), not bundled.
- **Qt:** system dependency, retaining its upstream license; not relicensed by this project.
- **Original Devout software/configuration:** [MIT](LICENSE), Copyright 2026 Cause of a Kind.
- The cross/launcher SVG and palette are original project UI assets. The `icons.theme` file names a system icon theme rather than redistributing that icon set.

## Scripture and screenshots

`verses.json` contains the four bundled KJV presets with their recorded references. Custom words and edition labels are stored privately and are not shipped as verified translations. README screenshots use only bundled scenes, public preset text, and a generated empty user library; see [screenshot reproduction](docs/SCREENSHOTS.md).

No original download archives, rejected artwork, private quotations, local verification reports, credentials, or desktop configuration are published here.
