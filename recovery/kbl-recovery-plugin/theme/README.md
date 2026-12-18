# Dark-gray TWRP theme

TWRP's default theme is defined by XML under `gui/theme/<resolution>/`. The device
(`a52sxq`, 1080x2400) uses `portrait_hdpi`. This patch only changes the palette
variables in `gui/theme/portrait_hdpi/ui.xml` and `splash.xml`; layout and images
are untouched.

| Variable | Stock | KBL dark gray |
|---|---|---|
| `background_color` | `#1A1A1A` / `#222222` | `#1E1E1E` |
| `header_color` | `#555555` | `#2A2A2A` |
| `accent_color` | `#0090CA` | `#8A8A8A` |
| `accent_color_semitransparent` | `#0090CA30` | `#8A8A8A30` |
| `highlight_color` | `#1A1A1A80` | `#3A3A3A80` |
| `fileselector_highlight_color` | `#555555` | `#2A2A2A` |
| `fileselector_linecolor` | `#555555` | `#2A2A2A` |
| `caps_highlight_color` | `#22222280` | `#2A2A2A80` |
| `text_color` / `text_button_color` | `#EEEEEE` | `#D6D6D6` |
| `text_fail_color` | `#FF0101` | `#CF6679` |
| `text_success_color` | `#76FF03` | `#8FBF7F` |

## Apply

Against a TWRP `android_bootable_recovery` checkout (branch `android-12.1`):

```bash
recovery/kbl-recovery-plugin/theme/apply-theme.sh /path/to/android_bootable_recovery
```

Then build recovery as usual; the theme ends up in the recovery ramdisk under
`twres/`.

## Notes

- Icon and header PNGs are not recolored. They are gray/blue-ish neutral; if they
  clash, replace them in `gui/theme/portrait_hdpi/images/`.
- If the device uses a different resolution bucket, apply the same mapping to
  that `ui.xml`/`splash.xml`.
- The KBL UEFI menu (green theme, Limine-based) and the TWRP theme (dark gray) are
  separate UIs and intentionally use different palettes.
