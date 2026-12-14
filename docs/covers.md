# Game Collection covers

`bn` shows the cover of a game from `/opt0/covers/<partition>.tm2` (`/opt0` is `__linux.4`) instead of
decoding `res/jkt_001.png` from the game's partition. If the file is missing, unreadable or made for an older
partition of the same name, `bn` shows the PNG and, once it has decoded it, makes the file again.

The file, encoded by `src/image/tim2cover.c`, holds one 8-bit indexed picture of at most 256×256 (the jacket
fitted with its aspect ratio kept), a linear 256-color CLUT with alpha on the GS scale (`0x80` opaque), and
in bytes 8–15 the ctime of the partition as `hdd0:` lists it (the 8 bytes at offset 0x50 of its APA header).

Who writes the files:

- `bn` at the end of an install from a channel;
- `bn` while idle, for every game of the Game Collection that has no file.

Files are written under a temporary name and renamed. Removing a game removes its file.
