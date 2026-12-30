# Game Collection covers

`bn` shows the cover of a game from `/opt0/covers/<partition>.tm2` (`/opt0` is `__linux.4`) instead of
decoding `res/jkt_001.png` from the game's partition. If the file is missing, not laid out exactly as
`src/image/tim2cover.c` writes it, or made for an older partition of the same name, `bn` shows the PNG and
converts that game again, before the others, the next time it is idle.

The file holds one 8-bit indexed picture of at most 256×256 (the jacket fitted with its aspect ratio kept), a
linear 256-color CLUT with alpha on the GS scale (`0x80` opaque), and in bytes 8–15 the ctime of the partition
as `hdd0:` lists it (the 8 bytes at offset 0x50 of its APA header).

`bn` writes the files while idle, for every application of the disk that has none, under a temporary name
and then renamed. A key, a page load, an import, a download, a system update or the removal of a game stops
the conversion under way; it starts again later. Removing a game removes its file, and so does the import for
a game gone from the disk.

# Music Channel covers

The Music Channel shows the cover of an album from `/opt2/MusicCh/contents/<album>/cover.tm2`
(`/opt2` is `__linux.8`). The file is the same format used by the Game Collection.