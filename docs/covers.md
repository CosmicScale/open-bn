# The cover archive

The Game Collection shows the cover of each game from a TIM2 file in `/opt0/covers/` instead of decoding
`res/jkt_001.png` in the game's partition. A TIM2 is uploaded to the GS as it is: no PNG decoding, no
lookup in the image cache and no mount of the game's partition while the album scrolls.

## Where

`/opt0/covers/<partition>.tm2`, where `<partition>` is the name of the game's partition on `hdd0:`, the
part of its resource path `pfs:/<partition>/res` (for example `PP.SLES-51496.01.BREATH_OF_FIRE.tm2`).
`/opt0` is the ext2 partition `__linux.4`.

When a page asks for `pfs:/<partition>/res/jkt_001.png`, `imgDecStart` loads this file instead. If the file
is missing, empty, truncated or has a header `bn` cannot read, `imgDecStart` decodes
`res/jkt_001.png` as it did before the archive existed; if that fails too, the page shows its default icon.

Subfolders of `/opt0/covers/` are reserved for other sizes of the same covers.

## Format

A TIM2 file with one picture, all fields little-endian:

| offset | size | field | value |
|---|---:|---|---|
| 0 | 4 | magic | `TIM2` |
| 4 | 1 | format version | 4 |
| 5 | 1 | format id | 0 (16-byte file header) |
| 6 | 2 | pictures | 1 |
| 8 | 8 | reserved | 0 |
| 16 | 4 | total size | 48 + image size + CLUT size |
| 20 | 4 | CLUT size | 1024 |
| 24 | 4 | image size | width × height |
| 28 | 2 | header size | 48 |
| 30 | 2 | CLUT colors | 256 |
| 32 | 1 | picture format | 0 |
| 33 | 1 | mipmap levels | 1 |
| 34 | 1 | CLUT type | `0x83`: 32-bit colors in linear order |
| 35 | 1 | image type | 5: 8-bit indexed |
| 36 | 2 | width | at most 256 |
| 38 | 2 | height | at most 256 |
| 40 | 24 | GS registers | 0 |
| 64 | width × height | pixels | one byte per pixel, rows top to bottom |
| 64 + image size | 1024 | CLUT | 256 colors of 4 bytes: R, G, B, A |

The CLUT is stored in linear order (index 0 to 255); `bn` puts it in the order the GS reads (CSM1) when it
uploads it. Alpha uses the GS scale: `0x80` is opaque, `0` transparent.

The picture is the jacket fitted in 256×256 with its aspect ratio kept: the pages take the aspect ratio of the
cover from the width and height of the file.

## Who writes the files

- The installer of the Definitive Patch, for every game partition, each time it installs or updates the
  system.
- `bn`, at the end of an install of its own (a download from a channel, `TRYInstManager::StartInstall`): it
  copies `res/jkt_001.png` next to the archive, decodes it, reduces it to 256 colors and writes the file.
  Without a jacket, or when it cannot be converted, it removes the file of an earlier install.

A file is written under a temporary name and then renamed, so a reader never sees half of it. A game without a
file, for example one that installs itself to the hard disk from its own disc, shows its `jkt_001.png`.

Removing a game from `bn` (`bnUninstallApplication`, `bnDeleteApplication`) removes its file too.
