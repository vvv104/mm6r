# ADR-0020: Simplified Chinese text

Game strings and save fields retain their original bytes. A local build's
`--chinese` takes priority. Otherwise mm6r checks MM6.exe for FNT resources
121, 120 and 124 with enough bytes for 87 rows of 94 GB2312 glyphs each.
The Simplified Chinese executable marks its resources as English (1033).
If the fonts are missing or incomplete, mm6r compares the byte length and
CRC-32 of GLOBAL.TXT entries 1, 3 and 5 with known GBK signatures. Any one
match suffices. Chinese uses GBK and `lang/zh-CN.json`. The default is
English with Windows-1252.

The Chinese edition's class.txt and NPCPROF.TXT keep English names; its names
are GLOBAL.TXT's, where the exe takes them in either edition: the classes'
from the text `classNamesText` on, the professions' by the exe's table
`professionTexts` (`rules/mm6.json`, mechanics facts, numbers only).

JSON translations remain UTF-8 on disk and are converted to GBK when loaded.
Windows uses code page 936. Other platforms use iconv for GBK conversion.
The original ASCII glyphs stay in use. By default the Chinese glyphs come
from the player's MM6.exe. Its FNT resources 121, 120 and 124 hold 16, 24
and 30 pixel bitmaps in GB2312 order. A missing larger glyph uses the body
font. If the bitmap resources are unavailable, Windows selects a
Chinese TrueType font. Startup fails if neither source is usable.
ChineseFont can force original bitmaps or a Windows family; it is written
to mm6.ini only when set to something other than auto, so an English copy's
file never names it.
A typed name takes each UTF-8 character as the game's code page writes it
(Windows-1252 or GBK), leaving out one it has not.
The settings window's labels that the original's pictures do not hold, drawn
in English in the original's gold capitals (cut from its pictures), are drawn
in a Chinese edition in the font's characters painted with the gold of those
capitals. The gradient comes from the original pictures (`ui::measureGold`,
`ui::paintGold`). Gold labels and light ordinary Chinese text (as the Latin glyphs, whose
shadow is drawn in; dark text on parchment has none, `Canvas::shadowsChinese`)
share a black shadow offset down and right by a tenth of the character height, rounded to whole
pixels with a minimum of one. The labels use extra spacing and keep the font's
original stroke weight. A local build's
`--chinese` shows them over any data.
No system font or original game asset is redistributed.
Text measurement, wrapping and editing must respect double-byte boundaries.
English-specific spell text corrections must not alter GBK bytes.

This is a compatibility step, not a migration of game data or saves to Unicode.
Traditional Chinese and other encodings require separate support.
