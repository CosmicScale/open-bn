/* The Music database stores an absolute album directory. Both DCDE receivers
 * accept 256 characters including the terminator, "file:" and "/cover.png". */
const MUSIC_COVER_SIZE = 224;

music_cover_url(folder[], url[])
{
    new length = strlen(folder);
    if (length < 2 || length > 240 || (is_packed(folder) ? folder{0} : folder[0]) != '/')
    {
        return 0;
    }
    sprintf(url, "file:%s/cover.png", folder);
    return 1;
}
