# Fonts

| File | What | License |
|---|---|---|
| NotoSans-Regular.ttf, NotoSans-SemiBold.ttf | text, a subset of Noto Sans: Latin, Latin Extended-A, punctuation | SIL OFL 1.1 (see LICENSE-NotoSans.txt) |
| fa-solid-subset.ttf | icons, a subset of Font Awesome Free 6.7.2 Solid | SIL OFL 1.1 (see LICENSE-FontAwesome.txt) |

All fonts are embedded into the client at build time (cmake/EmbedFile.cmake).

The icon font only keeps the icons the client uses. It was made with fontTools:

```bash
python3 -m fontTools.subset fa-solid-900.ttf --no-hinting --layout-features='' \
  --output-file=fa-solid-subset.ttf \
  --unicodes="U+f130,U+f131,U+f025,U+f013,U+f3dd,U+f028,U+f023,U+f012,U+f2f5,U+f1d8,U+f05a,U+f080,U+f007,U+f0c0,U+f186,U+f185,U+f00d,U+f233,U+f0d7,U+f090,U+f292,U+f111,U+f1eb,U+f086,U+f1e6,U+f1de"
```

To add an icon: look up its code on fontawesome.com, add it to the list above,
run the command again and add a constant in client/icons.h.
