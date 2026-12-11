# Professor Cat — desktop Pomodoro cat

A watercolor tabby that lives on your desktop, keeps your Pomodoro timer and plays
music from YouTube while you work.

There are two versions:

| Program | Music |
|---|---|
| **Professor Cat (Life)** — `ProfessorCatLife.py` | Comes with a default YouTube playlist. |
| **Professor Cat Study** — `ProfessorCatStudy.py` | No built-in music. Right-click the cat → **Add your study playlist…** and paste any YouTube playlist or video link. It is remembered. |

Everything else is identical.

## Download

See **Releases** for ready-to-run builds:

- **Windows:** unzip `ProfessorCatLife-windows.zip` or `ProfessorCatStudy-windows.zip` and run the `.exe` inside
  (keep the `_internal` folder next to it).
- **macOS:** `ProfessorCat*-mac-apple-silicon.zip` (M1–M4) or `...-mac-intel.zip`. Unzip and open the app.
  The apps are not signed or notarized by Apple yet, so the first time macOS says it *"can't be opened
  because Apple cannot check it for malicious software"*. To allow it (once per app):
  1. Click **OK** on that message.
  2. Open **System Settings → Privacy & Security** and scroll down.
  3. Next to *"ProfessorCat… was blocked"*, click **Open Anyway** and confirm.

  Or, in Terminal: `xattr -dr com.apple.quarantine /path/to/ProfessorCatLife.app`
- **Linux (x86-64):** `ProfessorCatLife-linux-x86_64.AppImage` or `ProfessorCatStudy-linux-x86_64.AppImage`,
  single files that run without installing (Ubuntu 22.04, Debian 12, Fedora 36 or newer):
  `chmod +x ProfessorCat*-linux-x86_64.AppImage`, then run it. Add `--install` to put it in your app menu
  (`--uninstall` removes it). On Wayland desktops it runs through XWayland so the cat can stay on top and
  walk around. If it says FUSE is missing, install `libfuse2` (`libfuse2t64` on Ubuntu 24.04+, `fuse-libs` on Fedora).

## What the cat does

- Walks, turns, sits, grooms, naps and wanders over to look at your mouse pointer.
  All four legs are animated with a real walk/gallop gait (near legs in front, darker far legs
  behind) with planted paws.
- Pick it up and it dangles; drop or throw it and it falls and lands.
- **Double-click** the cat to start/pause the timer. **Right-click** for presets, modes and music.
- **Music controls** on the badge: previous · play/pause · next · mute · volume − / +, with the song title.
- Music pauses on breaks and resumes for work.
- **Rest reminder:** after 2 hours of accumulated work the cat asks for a rest and a cat bed appears.
  Drag the cat into the bed to start a 15-minute sleep. Ignore it and the reminder disappears after
  30 seconds (it asks again after 15 more minutes of work).

## Run from source

```bash
pip install pyside6
python ProfessorCatLife.py      # or: python ProfessorCatStudy.py
```

## Build

- **Windows:** `pip install pyinstaller` then `pyinstaller ProfessorCatLife.spec` / `pyinstaller ProfessorCatStudy.spec`
  → `dist/ProfessorCatLife/ProfessorCatLife.exe`, `dist/ProfessorCatStudy/ProfessorCatStudy.exe`
- **macOS (on a Mac):** `bash build_mac.sh` → `dist/ProfessorCatLife.app`, `dist/ProfessorCatStudy.app`
- **macOS without a Mac:** Actions tab → **Build macOS apps** → **Run workflow**, then download the zips.
- **Linux:** Actions tab → **Build Linux AppImage** → **Run workflow** (give a release tag to attach the AppImages to it).

`prepare_life_sprites.py` regenerates `cat_sprites_life/` from `cat_sprites_real/` and the Gemini sprite sheet.
