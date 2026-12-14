# Čeština (Czech translation)

Ratchet & Clank in Czech, for OpenRAC's native port (PAL v2.00, PAL v1.00 and NTSC-U discs):
every text the game shows, the menus, the HUD, the vendor, the help messages and the travel
scenes' subtitles, with the Czech letters drawn in the game's own font.

With the mod off, the game is the PlayStation 2 game. A text not translated yet shows as the
game's own.

## Playing

Install it from the launcher's **Mods** tab (**Add from a link**:
`https://github.com/OpenRAC/openrac-mods`), switch it on, and set the game's language to
**English** in its options. It needs OpenRAC with mod interface 1.43.

## How it works

- **The texts.** The translation is built into the mod's library from `po/rac1.po`. At load the
  mod hands it to OpenRAC (`text_table`), which shows a Czech text wherever the game shows the
  text it replaces: the game's messages by their id, and the subtitles by their line. Nothing
  Czech is in OpenRAC itself.
- **The letters.** The game's font has á é í ó ú but no č ď ě ň ř š ť ů ž ý. It draws its accented
  letters as a base letter with an accent glyph over it, so the mod gives the Czech letters the
  codes of the accented letters Czech does not use (à â ä è ...):

  | Letters | Drawn as |
  |---|---|
  | á é í ó ú, ö ü | the game's own |
  | ý | y with the game's acute |
  | č ě ň ř š ž, Č Ď Ě Ň Ř Š Ť Ž | the letter with a háček: the game's circumflex upside down |
  | ů Ů | u with a kroužek: a small ring drawn from the circumflex's own strokes |
  | ď ť | the letter with the font's apostrophe after it |

  The háček and the kroužek are painted from the font's own texels each time a level loads the
  fonts, so they keep the game's colours and shading. `src/common/letters.h` has the details.
- **Typography the font lacks** („ “ – … and the no-break space) is printed as plain ASCII.

The game's other languages lose the accented letters Czech took (à â è ...): play it in English.

## Translating

The repository never holds the game's text ([CONTENT.md](../CONTENT.md)): `po/rac1.po` keeps a
key and the Czech for each text. The English comes from your own disc:

1. **Get the game's texts.** `python3 czech/tools/texts.py <your PAL v2.00 ISO> --extractor
   <OpenRAC>/extractor -o rac1-pal.pot` reads every help message and every scene's subtitle from
   your own disc, with where each is as a comment. It needs an OpenRAC checkout for its disc
   reader. Keep this file to yourself.
2. **Or dump them while playing.** The mod's setting **Developer: write the game's texts** writes
   `rac1-<disc>.pot` to its data folder as you play, with what the game shows (the Czech is off
   while it is on).
3. **Make a file to translate.** `python3 czech/tools/po.py work rac1-pal.pot -o work.po` gives a
   PO file with the English and the Czech done so far. Translate it in
   [Poedit](https://poedit.net) or any PO editor. Mark a text you are unsure of as *fuzzy*
   (*Needs work*): it is kept but not shown in the game.
4. **Save it back.** `python3 czech/tools/po.py save work.po` writes the Czech into
   `po/rac1.po`, without the English.
5. **Check it.** `python3 czech/tools/po.py check --pot rac1-pal.pot` says how much is done, and
   finds a text whose tags differ from the English one's or that is much longer than it. Build the
   mod (the repository's README) and its tests also find a letter the font cannot draw.

**Tags.** The game's control bytes are tags in the texts: keep each one the English text has.

| Tag | Is |
|---|---|
| `[CROSS]` `[CIRCLE]` `[SQUARE]` `[TRIANGLE]` `[L1]` `[L2]` `[R1]` `[R2]` `[L3]` `[R3]` | a pad button's icon |
| `{08}` ... `{0F}` | a colour: `{08}` back to the text's own (blue `{09}`, green `{0A}`, purple `{0B}`, orange `{0C}` for names) |
| `{01}` and others | another control byte, as the game has it |

**Keys.** `id:523E` is a message id of the PAL v2.00 disc, `line:89ABCDEF` a subtitle by the
FNV-1a of its English text, `caption:1` the caption of the flight to level 1 ("Planeta Novalis":
a picture on the disc, which OpenRAC draws from the text in the game's font), `caption:100` to
`caption:110` the story's captions ("Přiblížení k planetě Veldin…", pictures too; a line break
starts a second line). One translation serves every disc.

## Other languages

The same code can put the game into any Latin-alphabet language: [HOWTO.md](HOWTO.md), and
[HOWTO_ai.md](HOWTO_ai.md) for an AI agent doing the work.

## Discs and games

| Game | Discs | |
|---|---|---|
| Ratchet & Clank | PAL v2.00, PAL v1.00, NTSC-U | one translation for all three |
| Ratchet & Clank | NTSC-J | not yet: its fonts are another kind |
| Going Commando | | planned: `src/rac2`, over the same `src/common` |

**Other discs' keys.** The translation is keyed by PAL v2.00. PAL v1.00 and NTSC number about 780
help messages differently and word a few subtitles differently: `po/rac1-pal1.keys` and
`po/rac1-ntsc.keys` give those discs' keys for PAL v2.00's (keys only), and the mod uses them on
those discs. They are made from the discs by `tools/keys.py`, again only when a disc's texts
change (never for a translation's change):

```sh
python3 czech/tools/keys.py PAL_V2.iso PAL_V1.iso --disc pal1 --extractor <OpenRAC>/extractor -o czech/po/rac1-pal1.keys
python3 czech/tools/keys.py PAL_V2.iso NTSC.iso --disc ntsc --extractor <OpenRAC>/extractor -o czech/po/rac1-ntsc.keys
```

A subtitle split into two lines on one disc and one line on the other (5 lines) has no match: it
stays English on PAL v1.00 and NTSC.
