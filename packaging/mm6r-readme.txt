mm6r - a remake of a 1998 role-playing game with new graphics
==========================================================

mm6r is a new engine that plays the original game's own story, maps, quests
and texts, read from your copy of the game, with new graphics. It holds
nothing of the original: you need the game itself (the folder with MM6.exe,
from a disc or a digital store).

This is a beta. Things will be missing or wrong; please tell us what you see.


Installing
----------

1. Unpack this archive into the game's folder, the one with MM6.exe:
   mm6r.exe goes beside MM6.exe and the folder mm6r beside it too.
2. Start mm6r.exe. Windows may say it protected your PC: the program is
   not signed yet. Click "More info", then "Run anyway"; it asks once.

Nothing of the original is changed or removed. MM6.exe still runs as before.


What mm6r shares with the original
----------------------------------

- Saves: the folder Saves of the game. Saves made by mm6r load in MM6.exe
  and the other way round, in the same list. Back up your saves before you
  play the beta.
- Settings: mm6.ini in the game's folder. mm6r adds its own section [mm6r]
  to it, with a comment under each setting: the window and every key. Edit
  it with Notepad while the game is closed. MM6.exe does not read that
  section and mm6r does not change the others.
- Music: put tracks 2 to 16 in the game's Music folder (GrayFace patch)
  or Sounds folder (GOG copy). Use .mp3, .wav, .flac or .ogg (Vorbis).
  Both 2.ogg and 02.ogg work. mm6r does not play CDs. Without the files,
  the game has sound effects but no music. MusicVolume in [mm6r] sets
  the music volume. Start mm6r from a command prompt to see where it
  found the music ("music:") or whether it found none ("no music:").

What mm6r writes of its own goes into the folder mm6r: the images it makes
once on the first start (this takes a moment) and the notes below.


Keys
----

As in mm6.ini, [mm6r]. Some that are new:

  F5 / F9   quick save / quick load
  F6        notes where the party is into mm6r\mm6r-spot.txt
  F11       full screen and back
  F12       the frame rate in the corner, on and off
  Esc       the menu; closes windows


Reporting a bug
---------------

Say what you did and what you saw, and if you can:
- press F6 where it happens and send the last line of mm6r\mm6r-spot.txt;
- send a save (from Saves) made just before it;
- a screenshot.


Removing
--------

Delete mm6r.exe, the folder mm6r, the four files .dll that came with this
archive (msvcp140.dll, msvcp140_2.dll, vcruntime140.dll, vcruntime140_1.dll)
and the section [mm6r] of mm6.ini.
