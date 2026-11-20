# Reference run of the original

How to run the original MM6 from a player's disc copy without its installer. The reference run is used to compare the engine with the original (golden values in M7, behaviour checks). Everything here happens outside the repository; nothing from it is committed.

## 1. Extract the data from the disc images

The CD version consists of two discs:

| Disc | Image format | Contents |
| --- | --- | --- |
| CD1 | raw MODE1/2352 (`.bin/.cue`) | InstallShield 5 installer: `_setup\data1.cab` holds the game |
| CD2 | raw 2448-byte sectors with subchannel (`.mdf/.mds`) | data track with `ANIMS\Anims2.vid`, then 15 CD-audio tracks (2–16), the background music |

Steps:

1. Convert each raw image to a 2048-byte ISO by taking the user data of every Mode 1 sector (bytes 16–2063 of each sector); stop at the first sector without a sync pattern (the end of the data track).
2. Unpack `_setup\data1.cab` from the CD1 ISO with [unshield](https://github.com/twogood/unshield) (MIT). It holds 13 files in four groups: `Minimum` (`mm6.exe`, `MSS32.DLL`, `SMACKW32.DLL`, `GAMEUP.EXE`, `README.TXT`, `Sounds\Audio.snd`, `Anims\Anims1.vid`, `data\BITMAPS.LOD`, `games.lod`, `icons.lod`), `Anims` (`Anims\Anims2.vid`), `SpritesHI` (`data\SPRITES.LOD`), `SpritesLO` (`data\spriteLO.lod`). The other cabinets (`_sys1.cab`, `_user1.cab`) hold only installer files.
3. Lay the files out as an installed game: `mm6.exe` and the DLLs at the top, `data\`, `Sounds\`, `Anims\` with both videos.
4. Optionally extract the CD-audio tracks of CD2 to WAV (track table from the `.mds`, 2352 audio bytes of each 2448-byte sector).

`GAMEUP.EXE` is the 3DO online updater (its servers no longer exist); `LAUNCHER.EXE` on CD1 only starts `mm6.exe` or the installer.

## 2. GrayFace MM6 Patch

The unpatched `mm6.exe` 1.0 fails on Windows 11 with `DDraw->SetDisplayMode() failed`. The [GrayFace MM6 Patch](https://grayface.github.io/mm/) fixes this and includes the official patches 1.1 and 1.2.

- Version used: 2.5.7, English build, from the author's GitHub release (`MM6.Patch.v2.5.7.exe`, SHA-256 `29825cf57c2519b341291b2bbd633bc42306ee43f3bca516d25fb6d652879109`). It is an Inno Setup installer; run it on a copy of the game directory.
- The patch has no uninstaller. Keep an untouched copy of the extracted game.

What the patch changes (measured by comparing the directory before and after installation):

| Kind | Files |
| --- | --- |
| Replaced executables | `mm6.exe` 1.0 → 1.2 (the official version), newer `MSS32.DLL`, `SMACKW32.DLL` |
| Added code | `mm6patch.dll` (fixes applied in memory), `mp3dec.asi` |
| Added configuration | `mm6.ini`, `mm6lang.ini` (created on first run) |
| Added data | `data\00 patch.games.lod` — 26 maps (14 `.blv`, 2 `.dlv`, 10 `.odm`); `data\00 patch.icons.lod` — 36 `.evt` scripts, 7 tables (`items.txt`, `npcnames.txt`, `npctext.txt`, `quests.txt`, `skilldes.txt`, `proftext.txt`, `global.txt`) and `dobjlist.bin`; `data\00 patch.sprites.lod` — 59 skeleton frames; `data\00 patch.bitmaps.lod` — palette `pal298`; `data\00 add.icons.lod` — 6 new icons; mouse cursor bitmaps |

The stock LOD archives stay byte-identical: the added archives are loaded after them, and an entry with the same name replaces the stock one. Most gameplay fixes of the patch can be switched off in `mm6.ini`; see its ReadMe.

## 3. Running on Windows 11

- With the patch the game starts without a CD (`NoCD=1`, requires both videos in `Anims\`).
- Music without the CD: copy the extracted tracks to `Music\2.wav` … `Music\16.wav` (or `.mp3`) and add `PlayMP3=1` to the `[Settings]` section of `mm6.ini`; music volume then follows the in-game sound volume.
- `BorderlessFullscreen=1` (default) runs the game at the desktop resolution; `F4` switches between windowed and full-screen mode.
- If the game shows only a taskbar icon and no window, its saved window position is off-screen. The original stores settings in the registry (virtualised for non-admin users to `HKCU\Software\Classes\VirtualStore\MACHINE\SOFTWARE\WOW6432Node\New World Computing\Might and Magic® VI\1.0`); `window X` and `window Y` of `4294935296` (−32000, the position of a minimised window) must be set to on-screen values such as 100.

## Data baseline

The extracted disc data is version 1.0. The official patches changed text tables; with the GrayFace patch those changes and the patch's own fixes come together in `00 patch.icons.lod`. Which data the engine treats as the reference is an open question (`open-questions.md`).
