/*
 * Provides a helper for constructing the artwork URL for a music album.
 * Validates the album folder path and, if valid, sets the output URL to the folder's "cover.tm2" image.
 */

music_cover_url(folder[], url[])
{
    new length = strlen(folder);

    if (length < 2 || length > 240 || (is_packed(folder) ? folder{0} : folder[0]) != '/')
    {
        return 0;
    }

    sprintf(url, "file:%s/cover.tm2", folder);

    new st_mode, file_size;

    if (fileLstat(url, st_mode, file_size) != 0)
    {
        url[0] = 0;
        return 0;
    }

    return 1;
}
