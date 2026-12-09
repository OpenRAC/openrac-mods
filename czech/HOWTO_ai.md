# Instructions for an AI agent: translate Ratchet & Clank into another language

You are asked to make a translation mod like this Czech one, for language `<lang>` (a folder name
such as `polish`) with code `<code>` (such as `pl`). [HOWTO.md](HOWTO.md) is the full guide for
people; read it once. This page is the short, strict version for you. Follow it in order.

## Hard rules

1. **Never commit game text.** The English comes from the user's disc. It lives only in
   `rac1-pal.pot` and `rac1-work.po`, which stay outside the repository (put them in your scratch
   folder or the user's documents). `po/rac1.po` holds keys (`msgid "id:523E"`) and the
   translation, nothing else. `po.py check` fails when a `msgid` holds text. See
   [CONTENT.md](../CONTENT.md).
2. **Do not touch the disc keys.** `po/rac1-pal1.keys` and `po/rac1-ntsc.keys` map the other
   discs to PAL v2.00's keys. They are the same for every language: copy them unchanged.
3. **Keep every tag, in order** (README.md lists them): buttons `[CROSS]` `[SQUARE]` ..., colours
   `{08}` to `{0F}`, line breaks `{01}`, and any other `{XX}`. Never translate, drop or add one.
4. **Use only letters the mod can draw.** Anything else becomes `?` in the game. Section "Letters"
   below.
5. **Do not change the port** (OpenRAC). Everything here is in the mod's folder, plus two lines
   outside it (step 1).
6. **Ask the user** when you do not know: a term, the tone, a letter the font cannot make. Do not
   guess.

## 1. Copy the mod

```sh
cp -r czech <lang>
```

Then in `<lang>/`:

- `openrac-mod.json`: `id` and `name` for the language, its description, `version` 0.1.0.
- `CMakeLists.txt`, `src/`, `tests/`: rename every `czech` (targets, tests, namespace) to
  `<lang>`. Then `grep -rn czech <lang>` must find only credits you mean to keep.
- `listing.json`, `README.md`: rewrite for the language. Keep `aiAssisted: true`.
- `po/rac1.po`: keep the header with `Language: <code>`, keep the 36 `caption:` entries with
  `msgstr ""`, delete every `id:` and `line:` entry.

Outside the folder: add `add_subdirectory(<lang>)` to the top `CMakeLists.txt` and `"<lang>"` to
`TREES` in `tools/cpp_style.py`.

## 2. Get the texts

The user needs a PAL v2.00 disc image and an OpenRAC checkout. Ask for their paths.

```sh
python3 <lang>/tools/texts.py <ISO> --extractor <OpenRAC>/extractor -o <scratch>/rac1-pal.pot
python3 <lang>/tools/po.py work <scratch>/rac1-pal.pot -o <scratch>/rac1-work.po
```

`rac1-work.po` has about 2400 entries: every help message (`id:`) and every scene's subtitle
(`line:`), with the English in `msgid`.

## 3. Translate

1. **Glossary first.** Before any entry, list the names that repeat: weapons, gadgets, planets,
   characters, menu words. Decide each one's translation once and show the list to the user. Keep
   proper names the game's English uses unless the user says otherwise. Use it everywhere.
2. **Work in batches** of a few hundred entries, by key order. Fill `msgstr`; leave `msgid` alone.
   The work file does not say where a text is shown: guess from the English, and ask the user
   when a short text could be a label or a sentence.
3. **Length.** Menu labels, item names and button texts must stay about as long as the English:
   their boxes do not grow. Subtitles may be a little longer; help messages longer still.
4. **Tone.** Informal and funny, like the game. Subtitles are speech: short, natural sentences.
5. **Save and check after every batch:**

   ```sh
   python3 <lang>/tools/po.py save <scratch>/rac1-work.po
   python3 <lang>/tools/po.py check --pot <scratch>/rac1-pal.pot
   ```

   Fix every error. Read every warning (a line much longer than its English) and shorten it when
   it is a label.
6. **Captions.** Translate the 36 `caption:` entries straight in `<lang>/po/rac1.po`. Their
   English is a picture, so it is not in the work file; read `czech/po/rac1.po` to see what each
   one says. `caption:0` to `caption:12` (hex) are the flight captions ("Planet Novalis"), one
   line. `caption:100` to `caption:110` are the story's captions ("Approaching Planet
   Veldin..."); `\n` starts a second line, two lines at most.

## 4. Letters

The font has ASCII and: `Á À Â Ä á à â ä É È Ê Ë é è ê ë Í Ì Î Ï í ì î ï Ó Ò Ô Ö ó ò ô ö Ú Ù Û Ü
ú ù û ü Ñ ñ Ç ç ß ¡ ¿`. Bytes 0x80 to 0xA7 are drawn as a base letter plus an accent, so other
accented letters can borrow the byte of a letter the language never uses.

1. List every character in the translation:
   `grep -v '^#' <lang>/po/rac1.po | grep -o . | sort -u`.
2. Letters the font has: keep them in `k_kept` (`src/common/letters.cpp`); drop the unused ones to
   free their bytes.
3. New letters: add them to `k_letters` (`src/common/letters.h`) with a base letter, an accent
   (`Acute`, `Caron`, `Ring`, `Apostrophe`) and a free byte.
4. An accent that is not ready (ogonek, dot, breve, double acute, stroke, cedilla): stop and ask
   the user. It needs new painting in `paint_accents`, which is real work, not a table change.
5. Typographic quotes, dashes and spaces: map them to ASCII in `k_plain` (`src/common/text.cpp`).
6. Update `tests/letters_test.cpp` and `tests/text_test.cpp` for the new letters.

## 5. Build and test

```sh
cmake -S . -B build -G Ninja
cmake --build build --target <lang>
ctest --test-dir build -R <lang> --output-on-failure
python3 tools/cpp_style.py
```

All must pass. The build compiles `po/rac1.po` into the library; a bad entry fails it.

If you can run the game, look in it with its language set to English (README.md, "Playing"):
the pause menu, the Help menu, the intro's captions, the flight to Novalis and its subtitles. The
game's log must not have the mod's warning "characters the fonts have no glyph for, shown as
'?'". If you cannot run the game, say so; do not claim the mod works in the game.

## 6. Commit

- Commit only `<lang>/`, the top `CMakeLists.txt` and `tools/cpp_style.py`.
- Before you commit: `git diff --cached --stat` must not list any `.pot`, any work file, or any
  file from the disc.
- One language per mod. Credit the translators (and say an AI helped) in `README.md`.

## Report to the user

Say what is translated (counts from `po.py save`), what you could not do (letters, untested
screens), the glossary, and the entries you were unsure about, by key, so a native speaker can
check them first.
