# ThemeHospi9

Native **PowerPC Mac OS 9** port of **Theme Hospital** built on **CorsixTH v0.40** + **Retro68**, with native QuickDraw `GWorld` rendering, Sound Manager PCM audio, and **libsmacker** (`.SM4`/`.SMK`) movie playback.

## Features
- **100% Native Mac OS 9 PPC:** 16-bit RGB555 `GWorld` + `CopyBits` software renderer (`Cmd+F` fullscreen, `Cmd+Q` quit, Option/Control+Click for right-click).
- **Native Movie Playback:** Built-in `libsmacker` decoder plays Theme Hospital's original `.SM4` Smacker movies (intro, win/lose cutscenes) with synchronized Sound Manager PCM audio — zero FFmpeg or QuickTime required.
- **Native Sound Manager SFX:** Interrupt-safe 4-buffer InterfaceLib Sound Manager mixer for `SOUND-0.DAT` PCM sound effects.
- **Big-Endian Safe:** Byte-swaps little-endian Theme Hospital `.TAB`/`.DAT`/`.ANI`/`.FRA`/`.ELE`/string/sound data for PowerPC.
- **Everything Vendored:** Includes CorsixTH v0.40, Lua 5.1.5, LPeg, and libsmacker in-repo; builds automatically via GitHub Actions (`Retro68` PPC + SEA installer).

## Folder Layout on Mac OS 9
```
ThemeHospi9/
  ThemeHospi9        (Mac OS 9 PPC application)
  CorsixTH/          (CorsixTH.lua, Lua/, Bitmap/, Levels/)
  HOSP/              (copy your original Theme Hospital game files here, incl. ANIMS/)
```

## Building (GitHub Actions)
Push to `main` or trigger the **CI** workflow manually. It builds:
- `ThemeHospi9-<ver>.sea.bin` — Self-Extracting Mac OS 9 Installer (MacBinary II)
- `ThemeHospi9-<ver>.hqx` — Self-Extracting Mac OS 9 Installer (BinHex 4.0)
- `ThemeHospi9-<ver>.app.bin` — Standalone Mac OS 9 PPC application binary
