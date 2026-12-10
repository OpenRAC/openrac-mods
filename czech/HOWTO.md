# How to translate Ratchet & Clank into another language

This mod puts the game into Czech. It is also a template: the same code can put the game into any
language that uses the Latin alphabet. This page says how. [README.md](README.md) says how the
Czech mod works and how translators use it. An AI agent doing this work reads
[HOWTO_ai.md](HOWTO_ai.md) too.

## What you need

- OpenRAC with mod interface 1.43 or later (the `text_table` call).
- A Ratchet & Clank disc of your own: PAL v2.00, PAL v1.00 or NTSC (US). The Japanese disc has
  other fonts and does not work yet.
- Python 3, CMake and a C++20 compiler, as for every mod in this repository.

## 1. Copy the mod

1. Copy `czech/` to a folder named after your language, for example `polish/`.
2. In `openrac-mod.json`, change `id`, `name` and the description. Start `version` at 0.1.0.
3. In `CMakeLists.txt`, rename the target and its tests (`czech` → `polish`).
4. Add the folder to the top `CMakeLists.txt` (`add_subdirectory`) and to `TREES` in
   `tools/cpp_style.py`.
5. Rename the namespace `czech` in `src/` and `tests/`, and write your own `listing.json` and
   `README.md`.
6. Empty `po/rac1.po`: keep its header and set `Language:` to your language's code. Keep the 36
   `caption:` entries with an empty `msgstr` (section 3 says why); delete every `id:` and `line:`
   entry.

## 2. Get the game's texts

1. Read them from your PAL v2.00 disc: `python3 <lang>/tools/texts.py <ISO> --extractor
   <OpenRAC>/extractor -o rac1-pal.pot`. You get every help message and every scene's subtitle.
2. Make a file to translate: `python3 <lang>/tools/po.py work rac1-pal.pot -o rac1-work.po`.
3. The other discs' keys (`po/rac1-pal1.keys`, `po/rac1-ntsc.keys`) are the same for every
   language: copy them.

This file holds the game's English, so it stays on your machine. Never commit it.

## 3. Translate

Open `rac1-work.po` in Poedit or any PO editor. Then:

- **Tags:** keep every one, in order: `[CROSS]`, `[SQUARE]` and the other buttons, `{0C}…{08}`
  (a highlighted name) and `{01}` (a line break).
- **Glossary:** make one before you start, so the same thing gets the same name everywhere.
- **Labels:** keep menu labels about as short as the English. The boxes do not grow: Czech
  "Záznam nápovědy" (Help Log) did not fit, "Záznamy" does.
- **Save:** `python3 <lang>/tools/po.py save rac1-work.po` writes only the keys and your text to
  `po/rac1.po`. That file is the one you commit.
- **Check:** `python3 <lang>/tools/po.py check --pot rac1-pal.pot` finds missing tags and lines
  much longer than the English.

**Captions.** Some titles on screen are pictures on the disc, not text, so `texts.py` cannot read
them and they are not in `rac1-work.po`. OpenRAC draws your text in their place, in the game's
font, and shrinks it when it is too wide. Translate them in `po/rac1.po` itself (they hold no game
text, so this is allowed); the Czech mod's `po/rac1.po` shows what each one says:

- `caption:0` to `caption:12` (hex): the caption of the flight to each level, "Planet Novalis".
  One line.
- `caption:100` to `caption:110` (hex): the story's captions, "Approaching Planet Veldin...",
  "(11:47 local time)" and the others. `\n` starts a second line; at most two.

## 4. Your language's letters

The game's fonts have only ASCII and these accented letters, at bytes 0x80 to 0xAF:

```
Á À Â Ä á à â ä   É È Ê Ë é è ê ë   Í Ì Î Ï í ì î ï
Ó Ò Ô Ö ó ò ô ö   Ú Ù Û Ü ú ù û ü   Ñ ñ Ç ç ß ¡ ¿
```

The game draws each byte from 0x80 to 0xA7 as two glyphs: a base letter (glyph `c`), and an accent
over it (glyph `c + 0x40`). So a letter the fonts do not have can borrow the byte of a letter your
language never uses: the mod points the base at the letter you want and the accent at the accent
you want. Nothing new is drawn; the fonts' own texels are moved about, so the game's colours and
look stay the same.

How to add letters:

1. **Letters the font already has:** in `k_kept` (`src/common/letters.cpp`). Drop the ones your
   language does not use; their bytes are then free to borrow.
2. **New letters:** in `k_letters` (`src/common/letters.h`): the letter, its base letter, its
   accent and the byte it borrows. These accents are ready:
   - `Acute`: the font's own (ý, ś, ź, ć, ń, ĺ, ŕ).
   - `Caron`: the háček, the font's circumflex turned upside down (č š ž ř ě ň).
   - `Ring`: the kroužek, made from the circumflex (ů, å).
   - `Apostrophe`: the font's apostrophe after the letter (ď ť ľ).
3. **Other accents:** a new kind is painted in `paint_accents` (`src/common/letters.cpp`), into the
   cell of an accent your language does not use. The Czech mod paints the háček into the grave's
   cell and the kroužek into the circumflex's. Examples of new kinds: the ogonek (ą ę), the dot
   (ż), the breve (ă ğ), the double acute (ő ű) and the stroke (ł đ). A stroke or cedilla goes
   through or under the letter, so it needs a new cell, not just an accent over it.
4. **Quotes, dashes and spaces:** the font has none of your language's typographic ones. Map them
   to ASCII in `k_plain` (`src/common/text.cpp`).
5. **Test:** set up `tests/letters_test.cpp` and `tests/text_test.cpp` for your letters. `to_game`
   turns any character it cannot draw into `?` and the mod lists them in the log, so read the log
   after your first run.

If your language needs more new letters than there are free bytes, ask in the OpenRAC Discord
before you start.

## 5. Build and look

1. Build: `cmake --build build --target <lang>`. The build turns `po/rac1.po` into C++
   (`po.py build`), so the texts are inside the library.
2. Install the package and play with the game set to English.
3. Look at your letters in the pause menu (Start) and in the help popups. The pause menu's six
   labels are a good place to test new letters: put test words on them and look.
4. Start a new game: the intro shows the story's captions, and the flight to Novalis its caption
   and the first subtitles (turn subtitles on in the options).
5. Run the tests: `ctest --test-dir build -R <lang>`.

## Rules

- **No game text in the repository:** `po/rac1.po` has only keys and your translation
  ([CONTENT.md](../CONTENT.md)).
- **One language a mod:** players turn on one translation; two together fight over the same
  texts. The first mod to set a text wins.
- **Credit translators:** put them in your README.
