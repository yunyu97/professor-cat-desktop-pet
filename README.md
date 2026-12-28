# Professor Cat — desktop Pomodoro cat

A watercolor tabby that lives on your desktop, keeps your Pomodoro timer and plays music from
YouTube, Bilibili and other websites while you work. Written in C, about 1 MB.

There are two versions:

| Program | Music |
|---|---|
| **Professor Cat** (`ProfessorCatLife`) | Comes with a default YouTube playlist. |
| **Professor Cat Study** (`ProfessorCatStudy`) | No built-in music: right-click the cat and add your own link. |

Everything else is identical.

## Download

From **[Releases](../../releases/latest)**:

- **Windows 10 / 11:** run `ProfessorCatLife-windows-setup.exe` or `ProfessorCatStudy-windows-setup.exe`. It needs no
  administrator rights. Uninstall it from **Settings → Apps** like any other program. A newer installer removes the older
  version first, shows you that it does, and keeps your music and settings. Windows may warn about an *unknown publisher*
  because the installer isn't signed: **More info → Run anyway**. There is also a `.zip` that runs without installing.
- **macOS 11 or newer:** `ProfessorCat*-mac-apple-silicon.zip` or `...-mac-intel.zip` (the same app, for both kinds of Mac).
  Unzip and open it. It isn't notarized by Apple, so the first time macOS says it *can't be opened*:
  click **OK**, open **System Settings → Privacy & Security**, scroll down and click **Open Anyway**.
- **Linux (x86-64):** `ProfessorCat*-linux-x86_64.AppImage` (Ubuntu 22.04, Debian 12, Fedora 36 or newer).
  `chmod +x` it and run it; `--install` adds it to your app menu and `--uninstall` removes it.
  Music uses your system's WebKitGTK (`libwebkit2gtk-4.1-0`, on Fedora `webkit2gtk4.1`).
  If it says FUSE is missing, install `libfuse2` (`libfuse2t64` on Ubuntu 24.04+, `fuse-libs` on Fedora).

## Music from any website

Right-click the cat → **Music** → paste a link. Links copied from a phone app's *Share* button work too.

| Site | Checked on Windows |
|---|---|
| YouTube videos and playlists, Bilibili, NetEase Cloud Music, SoundCloud, Dailymotion, links to audio files | play, pause and volume |
| Other sites | The page opens in the player window and the cat controls whatever video or sound it finds. Not every site has been tried. |

Choose **Show player** to see the page, sign in or pick something else. Sites that need an account or a
subscription still do, and what plays is up to each site. The music pauses on breaks and resumes for work.

The cat uses the web engine your system already has (Edge WebView2, WebKit), so it doesn't bring a browser of its own.

## What the cat does

- Walks, turns, sits, grooms, naps and wanders over to look at your mouse pointer, with a real walk and gallop.
- Pick it up and it dangles; drop or throw it and it falls and lands.
- **Double-click** the cat to start or pause the timer. **Right-click** for presets, modes and music.
- **Music controls** on the badge: previous · play/pause · next · mute · volume − / +, with the song title.
- **Rest reminder:** after 2 hours of work the cat asks for a rest and a cat bed appears. Drag the cat into
  the bed for a 15-minute sleep. Ignored, the reminder disappears after 30 seconds and returns 15 minutes of work later.

## Build

`python build.py` compiles both editions into `dist/`.

- **Windows:** `pip install ziglang==0.17.1` provides the compiler; [Inno Setup](https://jrsoftware.org/isinfo.php) makes the
  installer from `packaging/windows/installer.iss`.
- **macOS:** Xcode command-line tools, then `bash packaging/mac/bundle.sh`.
- **Linux:** `gcc`, `libgtk-3-dev`, `libfontconfig1-dev`.

GitHub Actions builds and tests all of it, including installing, upgrading and uninstalling; a tag such as `v2.0.0` publishes a release.

`src/cat.c` is the cat and `src/petkit/` the part shared with [Study Bunny](https://github.com/yunyu97/study-bunny):
windows, drawing and the music player. `--shots DIR` draws every pose to PNG files and `--test-link URL` tries a music link, muted.
`prepare_life_sprites.py` regenerates `cat_sprites_life/`. The older Python version is in the history, up to commit `9279e14`.

Uses [plutovg](https://github.com/sammycage/plutovg) (MIT) and the Microsoft WebView2 SDK; licenses are in `third_party/`.
