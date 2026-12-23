# Music Collection covers

Place a square PNG named `cover.png` beside the tracks in an existing Music
Collection album directory. Use the directory recorded in the album URL.
A 256 Ã— 256 image is the tested size. Keep the filename lowercase.

The Collection, player and track Information page read the same file. The
scripts do not edit the database or extract embedded artwork. The stock icon
is the fallback for missing or undecodable files. The 256-character URL buffer
allows up to 240 characters in the absolute directory path.

## Checking the UI

Build and install the updated scripts together as described in [scripts](scripts.md).
Use a test collection and leave the original audio and metadata in place.

- Browse an empty Collection, then one, two, three and more than seven albums.
  At each end, check both directions, the counter and the selected title.
  A single album should stay selected. Longer lists should wrap in one step.
- Try a valid cover, no cover and an invalid PNG on adjacent albums.
  Check that a previous cover never replaces a missing one.
- Open a track with long credits. Check normal-width text, the ellipsis and
  the timer clearance during play and stop. Open Options and return.
- Open track Information. Check the thumbnail and confirm the text fields
  are still editable where supported.
- Check Favorites, audio CDs and portable devices separately. They should
  retain their stock icons and navigation.
