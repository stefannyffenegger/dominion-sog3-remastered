/* dominion-setup: installs Dominion: Storm Over Gift 3 with our program, from the player's
 * own discs or disc images (docs/INSTALL.md). The game's data can't be shipped: it comes from
 * the discs. No Wine, no other tools: the discs' files (ISO 9660 images, or the discs
 * themselves) and the InstallShield cabinet are read here, and the music is ripped from the
 * physical discs (images usually lack their audio tracks).
 *
 * What it does:
 *   1. finds disc 1 and disc 2 (a drive holding them, or asks: an image file or a folder);
 *   2. unpacks the game from disc 1's cabinet into the game folder, and the videos from both
 *      discs; the original engine and game logic stay as data (Rtlib32_orig.dll, ISO_orig.dll);
 *   3. writes the game's Dominion.ini (its own defaults, the folders set) into the settings
 *      folder the program presents as the Windows folder, unless there is one;
 *   4. copies our program from the folder next to dominion-setup (program/) in;
 *   5. rips the music from the discs if there is a drive and the player wants it, or opens the
 *      folder it goes into, for music ripped before;
 *   6. adds shortcuts, as the player chooses: the Start menu or application menu, the desktop
 *      (with the original's icon).
 * An installed game (the folder noted in game-folder.txt, or the default) can instead be
 * updated: our program replaced, no discs, and the settings our program reads that differ
 * from the defaults listed, to keep or reset.
 *
 * Folders: Linux ~/.local/share/dominion-sog3/{game,windows}; Windows
 * %LOCALAPPDATA%\dominion-sog3\{game,windows}.
 * usage: dominion-setup [--disc1 PATH] [--disc2 PATH] [--dest DIR] [--no-music] [--yes]
 *        dominion-setup --music   (the music only, for an installed game) */
#include "cab.h"
#include "cdaudio.h"
#include "disc.h"
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <string.h>
#ifndef _WIN32
#include <sys/stat.h>
#endif

#define TITLE "Dominion: Storm Over Gift 3 setup"

static int g_yes; /* no questions (--yes): the defaults */
static char g_root[1024], g_game[1024], g_windows[1024];

/* ---- talking to the player ---- */

static void say(const char *fmt, ...)
{
    char line[2048];
    va_list ap;
    va_start(ap, fmt);
    SDL_vsnprintf(line, sizeof line, fmt, ap);
    va_end(ap);
    SDL_Log("%s", line);
}

/* a message with buttons (the first is the default); the index of the one pressed, -1 closed */
static int ask(SDL_MessageBoxFlags kind, const char *text, int n, const char *const *buttons)
{
    say("%s", text);
    if (g_yes)
        return 0;
    SDL_MessageBoxButtonData b[4];
    for (int i = 0; i < n && i < 4; i++)
        b[i] = (SDL_MessageBoxButtonData){i == 0 ? SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT
                                                 : (i == n - 1 ? SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT : 0),
                                          i, buttons[i]};
    SDL_MessageBoxData box = {kind | SDL_MESSAGEBOX_BUTTONS_LEFT_TO_RIGHT, NULL, TITLE, text, n, b, NULL};
    int pressed = -1;
    if (!SDL_ShowMessageBox(&box, &pressed))
        return -1;
    return pressed;
}

static void tell(SDL_MessageBoxFlags kind, const char *text)
{
    static const char *const ok[] = {"OK"};
    ask(kind, text, 1, ok);
}

/* SDL's file and folder dialogs answer through a callback: wait for it */
typedef struct {
    int done;
    char path[1024];
} Choice;

static void SDLCALL chosen(void *ctx, const char *const *list, int filter)
{
    (void)filter;
    Choice *c = ctx;
    if (list && list[0])
        SDL_strlcpy(c->path, list[0], sizeof c->path);
    c->done = 1;
}

static int choose(int folder, const char *start, char *out, size_t n)
{
    static const SDL_DialogFileFilter images[] = {{"Disc images", "iso"}, {"All files", "*"}};
    Choice c = {0, ""};
    if (folder)
        SDL_ShowOpenFolderDialog(chosen, &c, NULL, start, false);
    else
        SDL_ShowOpenFileDialog(chosen, &c, NULL, images, 2, start, false);
    while (!c.done) {
        SDL_Event e;
        SDL_WaitEventTimeout(&e, 50);
    }
    if (!c.path[0])
        return 0;
    SDL_strlcpy(out, c.path, n);
    return 1;
}

/* ---- the discs ---- */

/* disc 1 has the cabinet; disc 2 the Mercenaries' videos (and its label) */
static int is_disc(Disc *d, int number)
{
    if (number == 1)
        return disc_has(d, "SETUP/DATA1.CAB");
    return !disc_has(d, "SETUP/DATA1.CAB") && (disc_has(d, "CINE/M_END.SMK") || !SDL_strcasecmp(disc_label(d), "DOMINION2"));
}

/* a drive holding the disc, mounted: its folder */
static Disc *find_in_drives(int number)
{
    char names[8][64], label[64], want[16];
    SDL_snprintf(want, sizeof want, "DOMINION%d", number);
    int n = cd_drives(names, 8);
    for (int i = 0; i < n; i++) {
        Drive *drive = cd_open(names[i]);
        int ok = drive && cd_label(drive, label, sizeof label) && !SDL_strcasecmp(label, want);
        cd_close(drive);
        if (!ok)
            continue;
#ifdef _WIN32
        char root[8];
        SDL_snprintf(root, sizeof root, "%c:\\", names[i][0]);
        Disc *d = disc_open(root);
#else
        char mount[512];
        const char *user = SDL_getenv("USER");
        SDL_snprintf(mount, sizeof mount, "/run/media/%s/%s", user ? user : "", want);
        Disc *d = disc_open(mount);
        if (!d) {
            SDL_snprintf(mount, sizeof mount, "/media/%s/%s", user ? user : "", want);
            d = disc_open(mount);
        }
#endif
        if (d && is_disc(d, number))
            return d;
        disc_close(d);
    }
    return NULL;
}

static Disc *get_disc(int number, const char *given)
{
    char text[512], path[1024];
    if (given) {
        Disc *d = disc_open(given);
        if (d && is_disc(d, number))
            return d;
        disc_close(d);
        SDL_snprintf(text, sizeof text, "%s is not Dominion's disc %d.", given, number);
        tell(SDL_MESSAGEBOX_ERROR, text);
        return NULL;
    }
    Disc *d = find_in_drives(number);
    if (d) {
        say("disc %d: in the drive", number);
        return d;
    }
    for (;;) {
        static const char *const buttons[] = {"Image file...", "Disc or folder...", "Cancel"};
        SDL_snprintf(text, sizeof text,
                     "Where is Dominion's disc %d?\n\nChoose its image file (.iso), or the disc itself (its drive or "
                     "folder), or a copy of it.",
                     number);
        int b = g_yes ? 2 : ask(SDL_MESSAGEBOX_INFORMATION, text, 3, buttons);
        if (b < 0 || b == 2 || !choose(b == 1, NULL, path, sizeof path))
            return NULL;
        d = disc_open(path);
        if (d && is_disc(d, number))
            return d;
        disc_close(d);
        SDL_snprintf(text, sizeof text, "That is not Dominion's disc %d.", number);
        tell(SDL_MESSAGEBOX_WARNING, text);
    }
}

/* ---- installing ---- */

#ifdef _WIN32
#define SEP "\\"
#else
#define SEP "/"
#endif

static int join(char *out, size_t n, const char *a, const char *b)
{
    size_t la = strlen(a);
    return SDL_snprintf(out, n, "%s%s%s", a, !*b || (la && (a[la - 1] == '/' || a[la - 1] == '\\')) ? "" : SEP, b) < (int)n;
}

/* what the cabinet has that is not the game: the dead Mplayer.com lobby client */
static int skip_file(const char *path)
{
    static const char *const dirs[] = {"System/", "Programs/", "Art/", "Commands/", "Sounds/"};
    for (unsigned i = 0; i < sizeof dirs / sizeof *dirs; i++)
        if (!SDL_strncasecmp(path, dirs[i], strlen(dirs[i])))
            return 1;
    /* and the 1998 C runtime: nothing of ours uses it, and on Windows an old msvcrt.dll in
     * the game folder could stand in the way of the system's */
    return !SDL_strcasecmp(path, "mpdomin.mpi") || !SDL_strcasecmp(path, "msvcrt.dll");
}

typedef struct {
    Disc *disc;
    const char *dir;
    int copied, failed;
} CopyCtx;

static void copy_video(void *ctx, const char *name)
{
    CopyCtx *c = ctx;
    char src[512], dst[1536], cine[1200];
    SDL_snprintf(src, sizeof src, "CINE/%s", name);
    join(cine, sizeof cine, g_game, "CINE");
    join(dst, sizeof dst, cine, name);
    SDL_PathInfo info;
    if (SDL_GetPathInfo(dst, &info)) /* (disc 2 has some of disc 1's too) */
        return;
    say("  %s", name);
    if (disc_copy(c->disc, src, dst))
        c->copied++;
    else
        c->failed++;
}

/* the game's own defaults for Dominion.ini (in its game logic), with the folders set as an
 * installed game has them */
static int write_settings(void)
{
    char ini[1200], src[1200];
    join(ini, sizeof ini, g_windows, "Dominion.ini");
    SDL_PathInfo info;
    if (SDL_GetPathInfo(ini, &info)) {
        say("keeping %s", ini);
        return 1;
    }
    join(src, sizeof src, g_game, "ISO_orig.dll");
    size_t size = 0;
    char *d = SDL_LoadFile(src, &size);
    if (!d)
        return 0;
    const char *start = NULL;
    for (size_t i = 0; i + 10 < size && !start; i++)
        if (!memcmp(d + i, "[Dominion]", 10))
            start = d + i;
    if (!start) {
        SDL_free(d);
        return 0;
    }
    size_t len = strnlen(start, (size_t)(d + size - start));
    char *out = SDL_malloc(len * 2 + 64);
    size_t at = 0;
    for (const char *line = start; line < start + len;) {
        const char *end = line;
        while (end < start + len && *end != '\r' && *end != '\n')
            end++;
        size_t n = (size_t)(end - line);
        if (!SDL_strncasecmp(line, "VideoMode=", 10)) /* (the interface's largest art: at the
                                                        * screen's size, the largest that fits) */
            at += (size_t)SDL_snprintf(out + at, 64, "VideoMode=1280");
        else if (!SDL_strncasecmp(line, "CineDir=", 8))
            at += (size_t)SDL_snprintf(out + at, 64, "CineDir=.\\\\CINE\\\\");
        else if (!SDL_strncasecmp(line, "MapsDir=", 8))
            at += (size_t)SDL_snprintf(out + at, 64, "MapsDir=.\\\\");
        else {
            memcpy(out + at, line, n);
            at += n;
        }
        out[at++] = '\r', out[at++] = '\n';
        while (end < start + len && (*end == '\r' || *end == '\n'))
            end += *end == '\r' && end[1] == '\n' ? 2 : 1;
        line = end;
    }
    int ok = SDL_SaveFile(ini, out, at);
    SDL_free(out);
    SDL_free(d);
    say("wrote %s", ini);
    return ok;
}

/* our program: everything in program/ next to dominion-setup */
static int copy_program(void)
{
    char dir[1024];
    const char *base = SDL_GetBasePath();
    join(dir, sizeof dir, base ? base : ".", "program");
    int count = 0, ok = 1;
    char **names = SDL_GlobDirectory(dir, "*", 0, &count);
    if (!names || !count) {
        SDL_free(names);
        say("no program/ folder next to dominion-setup");
        return 0;
    }
    for (int i = 0; i < count; i++) {
        char src[1600], dst[1600];
        join(src, sizeof src, dir, names[i]);
        join(dst, sizeof dst, g_game, names[i]);
        ok = SDL_CopyFile(src, dst) && ok;
#ifndef _WIN32
        if (!SDL_strcmp(names[i], "dominion"))
            ok = chmod(dst, 0755) == 0 && ok;
#endif
        say("  %s", names[i]);
    }
    SDL_free(names);
    return ok;
}

/* ---- an update: an installed game gets the new program only ---- */

/* where the game was installed (a folder chosen may not be the default): a note in the
 * settings root, written by each install */
static void game_folder_path(char *out, size_t n)
{
    join(out, n, g_root, "game-folder.txt");
}

static void remember_game_folder(void)
{
    char note[1200];
    game_folder_path(note, sizeof note);
    SDL_SaveFile(note, g_game, strlen(g_game));
}

/* a game folder with the discs' data and our program in it */
static int is_installed(const char *dir)
{
    static const char *const need[] = {"ISO_orig.dll", "Rtlib32_orig.dll",
#ifdef _WIN32
                                       "dominion.exe"};
#else
                                       "dominion"};
#endif
    for (unsigned i = 0; i < sizeof need / sizeof *need; i++) {
        char path[1600];
        SDL_PathInfo info;
        join(path, sizeof path, dir, need[i]);
        if (!SDL_GetPathInfo(path, &info))
            return 0;
    }
    return 1;
}

/* the installed game's folder into g_game: the one noted, else the default */
static int find_installed(void)
{
    char note[1200];
    game_folder_path(note, sizeof note);
    size_t size = 0;
    char *noted = SDL_LoadFile(note, &size);
    if (noted && size && size < sizeof g_game && is_installed(noted)) {
        SDL_strlcpy(g_game, noted, sizeof g_game);
        SDL_free(noted);
        return 1;
    }
    SDL_free(noted);
    return is_installed(g_game);
}

/* our settings ([Remastered] in Dominion.ini) and their defaults, as the program has them */
static const char *const remastered_defaults[][2] = {
    {"Fullscreen", "1"}, {"WindowScale", "2"}, {"Scale", "fit"}, {"Resolution", "screen"}, {"Zoom", "auto"},
    {"MouseButtons", "classic"},
};

/* the settings the player has set apart from the defaults: listed, and reset if they want
 * (a new version may handle them better; the program adds the missing ones itself) */
static void review_settings(void)
{
    char ini[1200];
    join(ini, sizeof ini, g_windows, "Dominion.ini");
    size_t size = 0;
    char *d = SDL_LoadFile(ini, &size);
    if (!d)
        return;
    char list[1024] = "";
    int changed[sizeof remastered_defaults / sizeof *remastered_defaults] = {0}, any = 0, in_ours = 0;
    for (size_t at = 0; at < size;) {
        size_t end = at;
        while (end < size && d[end] != '\r' && d[end] != '\n')
            end++;
        const char *line = d + at;
        size_t n = end - at;
        if (n && line[0] == '[')
            in_ours = n >= 12 && !SDL_strncasecmp(line, "[Remastered]", 12);
        else if (in_ours)
            for (unsigned k = 0; k < sizeof remastered_defaults / sizeof *remastered_defaults; k++) {
                size_t kl = strlen(remastered_defaults[k][0]);
                const char *def = remastered_defaults[k][1];
                if (n > kl && line[kl] == '=' && !SDL_strncasecmp(line, remastered_defaults[k][0], kl) &&
                    (n - kl - 1 != strlen(def) || SDL_strncasecmp(line + kl + 1, def, n - kl - 1))) {
                    char item[160];
                    SDL_snprintf(item, sizeof item, "  %.*s   (default: %s)\n", (int)(n < 100 ? n : 100), line, def);
                    SDL_strlcat(list, item, sizeof list);
                    changed[k] = 1, any = 1;
                }
            }
        while (end < size && (d[end] == '\r' || d[end] == '\n'))
            end++;
        at = end;
    }
    if (!any) {
        SDL_free(d);
        return;
    }
    char text[1600];
    SDL_snprintf(text, sizeof text,
                 "These settings in Dominion.ini are not the defaults:\n\n%s\n"
                 "Keep them, or set them back to the defaults?",
                 list);
    static const char *const keep[] = {"Keep mine", "Use the defaults"};
    if (ask(SDL_MESSAGEBOX_INFORMATION, text, 2, keep) != 1) {
        SDL_free(d);
        return;
    }
    /* the same file with those lines' values replaced */
    char *out = SDL_malloc(size + 256);
    size_t o = 0;
    in_ours = 0;
    for (size_t at = 0; at < size;) {
        size_t end = at;
        while (end < size && d[end] != '\r' && d[end] != '\n')
            end++;
        const char *line = d + at;
        size_t n = end - at;
        int done = 0;
        if (n && line[0] == '[')
            in_ours = n >= 12 && !SDL_strncasecmp(line, "[Remastered]", 12);
        else if (in_ours)
            for (unsigned k = 0; k < sizeof remastered_defaults / sizeof *remastered_defaults && !done; k++) {
                size_t kl = strlen(remastered_defaults[k][0]);
                if (changed[k] && n > kl && line[kl] == '=' && !SDL_strncasecmp(line, remastered_defaults[k][0], kl)) {
                    o += (size_t)SDL_snprintf(out + o, 64, "%s=%s", remastered_defaults[k][0], remastered_defaults[k][1]);
                    done = 1;
                }
            }
        if (!done) {
            memcpy(out + o, line, n);
            o += n;
        }
        size_t eol = end;
        while (eol < size && (d[eol] == '\r' || d[eol] == '\n'))
            eol++;
        memcpy(out + o, d + end, eol - end);
        o += eol - end;
        at = eol;
    }
    if (SDL_SaveFile(ini, out, o))
        say("reset the settings in %s", ini);
    else
        tell(SDL_MESSAGEBOX_ERROR, "Dominion.ini could not be written.");
    SDL_free(out);
    SDL_free(d);
}

static int update(void)
{
    say("updating our program in %s", g_game);
    if (!copy_program()) {
        tell(SDL_MESSAGEBOX_ERROR, "The program could not be copied (dominion-setup needs its program/ folder next to it, "
                                   "and the game must not be running).");
        return 0;
    }
    remember_game_folder();
    review_settings();
    return 1;
}

static int install(Disc *d1, Disc *d2)
{
    char path[1200];
    SDL_CreateDirectory(g_game);
    SDL_CreateDirectory(g_windows);
    say("unpacking the game from disc 1");
    size_t size = 0;
    void *cab = disc_read(d1, "SETUP/DATA1.CAB", &size);
    int files = 0;
    if (!cab || !cab_extract(cab, size, g_game, skip_file, &files)) {
        SDL_free(cab);
        tell(SDL_MESSAGEBOX_ERROR, "Disc 1's game files could not be unpacked (is the disc or image damaged?).");
        return 0;
    }
    SDL_free(cab);
    say("  %d files", files);

    say("the videos");
    join(path, sizeof path, g_game, "CINE");
    SDL_CreateDirectory(path);
    CopyCtx c1 = {d1, "CINE", 0, 0}, c2 = {d2, "CINE", 0, 0};
    disc_list(d1, "CINE", "*.SMK", copy_video, &c1);
    disc_list(d2, "CINE", "*.SMK", copy_video, &c2);
    if (c1.failed || c2.failed) {
        tell(SDL_MESSAGEBOX_ERROR, "Some videos could not be copied (is a disc or image damaged?).");
        return 0;
    }
    join(path, sizeof path, g_game, "Manual.pdf");
    disc_copy(d1, "Manual.pdf", path);

    /* the original engine and game logic: data for our program */
    static const char *const keep[][2] = {{"Rtlib32.dll", "Rtlib32_orig.dll"}, {"ISO.R32", "ISO_orig.dll"}};
    for (int i = 0; i < 2; i++) {
        char src[1200], dst[1200];
        join(src, sizeof src, g_game, keep[i][0]);
        join(dst, sizeof dst, g_game, keep[i][1]);
        if (!SDL_CopyFile(src, dst)) {
            tell(SDL_MESSAGEBOX_ERROR, "The game's files from disc 1 are incomplete.");
            return 0;
        }
    }
    if (!write_settings()) {
        tell(SDL_MESSAGEBOX_ERROR, "The game's settings (Dominion.ini) could not be written.");
        return 0;
    }
    say("our program");
    if (!copy_program()) {
        tell(SDL_MESSAGEBOX_ERROR, "The program could not be copied (dominion-setup needs its program/ folder next to it).");
        return 0;
    }
    remember_game_folder();
    return 1;
}

/* ---- the music ---- */

static void rip_progress(void *ctx, int pct)
{
    if (pct % 10 == 0)
        say("    track %d: %d%%", *(int *)ctx, pct);
}

/* rips the disc in a drive if it is one of the game's; 1 done, 0 not a game disc, -1 failed */
static int rip_disc(const char *drive_name, int *done)
{
    Drive *d = cd_open(drive_name);
    char label[64];
    if (!d || !cd_label(d, label, sizeof label) || SDL_strncasecmp(label, "DOMINION", 8) || (label[8] != '1' && label[8] != '2') ||
        done[label[8] - '1']) {
        cd_close(d);
        return 0;
    }
    char music[1200], dir[1300];
    join(music, sizeof music, g_game, "music");
    SDL_CreateDirectory(music);
    join(dir, sizeof dir, music, label[8] == '1' ? "DOMINION1" : "DOMINION2");
    SDL_CreateDirectory(dir);
    CdTrack t[100];
    int n = cd_tracks(d, t, 100), ok = 1;
    say("ripping the music of %s", label);
    for (int i = 0; i < n && ok; i++) {
        if (!t[i].audio)
            continue;
        char name[32], path[1400];
        SDL_snprintf(name, sizeof name, "track%02d.cdda.wav", t[i].number);
        join(path, sizeof path, dir, name);
        ok = cd_rip(d, &t[i], path, rip_progress, &t[i].number);
    }
    cd_close(d);
    if (ok)
        done[label[8] - '1'] = 1;
    return ok ? 1 : -1;
}

/* the music folders, with a note on what goes in them, opened in the file manager: for music
 * ripped before (or with another program) */
static void open_music_folder(void)
{
    static const char note[] =
        "Dominion's music: the CD audio tracks of the two game discs, as WAV files\r\n"
        "(44.1 kHz, 16-bit stereo, as ripped from the discs).\r\n\r\n"
        "Disc 1's tracks go into DOMINION1, disc 2's into DOMINION2, named after their\r\n"
        "track numbers: track02.wav, track03.wav ... (track01 is the data track; names\r\n"
        "like track02.cdda.wav, as cd-paranoia writes them, work as well).\r\n\r\n"
        "The game finds them the next time it starts.\r\n";
    char dir[1200], sub[1300];
    join(dir, sizeof dir, g_game, "music");
    SDL_CreateDirectory(dir);
    join(sub, sizeof sub, dir, "DOMINION1");
    SDL_CreateDirectory(sub);
    join(sub, sizeof sub, dir, "DOMINION2");
    SDL_CreateDirectory(sub);
    join(sub, sizeof sub, dir, "README.txt");
    SDL_SaveFile(sub, note, sizeof note - 1);
    say("the music folder: %s", dir);
    if (g_yes)
        return;
    char url[1400];
#ifdef _WIN32
    SDL_snprintf(url, sizeof url, "file:///%s", dir);
#else
    SDL_snprintf(url, sizeof url, "file://%s", dir);
#endif
    for (char *c = url; *c; c++)
        if (*c == '\\')
            *c = '/';
    if (!SDL_OpenURL(url)) {
        char text[1500];
        SDL_snprintf(text, sizeof text, "Put the music files into:\n%s\n\n(see README.txt there)", dir);
        tell(SDL_MESSAGEBOX_INFORMATION, text);
    }
}

static void music(void)
{
    char drives[8][64];
    int n = cd_drives(drives, 8), done[2] = {0, 0};
    static const char *const with_drive[] = {"Rip from the discs", "I have the files...", "Not now"};
    static const char *const no_drive[] = {"I have the files...", "Not now"};
    const char *text = n ? "The game's music is on the discs as CD audio, which disc images usually don't have.\n\n"
                           "Rip it from the discs now (both discs, a few minutes each)? Or, if you ripped it "
                           "before, open the folder it goes into."
                         : "The game's music is on the discs as CD audio, which disc images usually don't have, "
                           "and there is no CD drive to rip it from.\n\nIf you ripped it before, open the folder it "
                           "goes into? (dominion-setup --music does this later too.)";
    int b = ask(SDL_MESSAGEBOX_INFORMATION, text, n ? 3 : 2, n ? with_drive : no_drive);
    if (g_yes) /* (no questions: no ripping either) */
        return;
    if (b < 0 || b == (n ? 2 : 1))
        return;
    if (b == (n ? 1 : 0)) {
        open_music_folder();
        return;
    }
    while (!done[0] || !done[1]) {
        for (int i = 0; i < n; i++)
            if (rip_disc(drives[i], done) < 0)
                tell(SDL_MESSAGEBOX_WARNING, "Reading the disc failed. Clean it and try again.");
        if (done[0] && done[1])
            break;
        char put[256];
        static const char *const next[] = {"OK, it's in", "Skip"};
        SDL_snprintf(put, sizeof put, "Put disc %d into the drive.", done[0] ? 2 : 1);
        if (ask(SDL_MESSAGEBOX_INFORMATION, put, 2, next) != 0)
            break;
        SDL_Delay(3000); /* (the drive takes a moment to read a new disc) */
    }
}

/* ---- the desktop entry (Linux) ---- */

#ifndef _WIN32
/* a resource of a PE file (the first language): its data, or NULL */
static const uint8_t *pe_resource(const uint8_t *pe, size_t size, uint32_t type, uint32_t id, uint32_t *len)
{
#define U32(o) ((uint32_t)pe[o] | (uint32_t)pe[(o) + 1] << 8 | (uint32_t)pe[(o) + 2] << 16 | (uint32_t)pe[(o) + 3] << 24)
#define U16(o) ((uint32_t)pe[o] | (uint32_t)pe[(o) + 1] << 8)
    if (size < 0x40)
        return NULL;
    uint32_t nt = U32(0x3c);
    if (nt + 0xf8 > size)
        return NULL;
    uint32_t nsec = U16(nt + 6), opt = U16(nt + 20), rsrc_rva = U32(nt + 24 + 112);
    uint32_t sec = nt + 24 + opt, raw = 0, va = 0;
    for (uint32_t i = 0; i < nsec; i++, sec += 40)
        if (sec + 40 <= size && rsrc_rva >= U32(sec + 12) && rsrc_rva < U32(sec + 12) + U32(sec + 16))
            va = U32(sec + 12), raw = U32(sec + 20);
    if (!raw)
        return NULL;
    uint32_t root = raw + (rsrc_rva - va), dir = root;
    uint32_t want[3] = {type, id, 0xffffffffu};
    for (int level = 0; level < 3; level++) {
        if (dir + 16 > size)
            return NULL;
        uint32_t n = U16(dir + 12) + U16(dir + 14), next = 0;
        for (uint32_t i = 0; i < n; i++) {
            uint32_t e = dir + 16 + i * 8;
            if (e + 8 > size)
                return NULL;
            if (want[level] == 0xffffffffu || (!(U32(e) & 0x80000000u) && U32(e) == want[level])) {
                next = U32(e + 4);
                break;
            }
        }
        if (!next)
            return NULL;
        if (level < 2) {
            if (!(next & 0x80000000u))
                return NULL;
            dir = root + (next & 0x7fffffffu);
        } else {
            uint32_t entry = root + next;
            if (entry + 8 > size)
                return NULL;
            uint32_t at = raw + (U32(entry) - va);
            *len = U32(entry + 4);
            return at + *len <= size ? pe + at : NULL;
        }
    }
    return NULL;
#undef U32
#undef U16
}

/* the game's icon (the original engine's icon 1000, its 32x32 entry) as a PNG */
static int save_icon(const char *png)
{
    char src[1200];
    join(src, sizeof src, g_game, "Rtlib32_orig.dll");
    size_t size = 0;
    uint8_t *pe = SDL_LoadFile(src, &size);
    uint32_t len = 0, ilen = 0;
    const uint8_t *group = pe ? pe_resource(pe, size, 14, 1000, &len) : NULL;
    if (!group || len < 6) {
        SDL_free(pe);
        return 0;
    }
    uint32_t count = group[4] | group[5] << 8, best = 0, best_score = 0xffffffffu;
    for (uint32_t i = 0; i < count && 6 + i * 14 + 14 <= len; i++) {
        const uint8_t *e = group + 6 + i * 14;
        uint32_t w = e[0] ? e[0] : 256, bpp = (uint32_t)(e[6] | e[7] << 8);
        uint32_t score = (w > 32 ? w - 32 : 32 - w) * 64 + (32 - (bpp > 32 ? 32 : bpp));
        if (score < best_score)
            best_score = score, best = (uint32_t)(e[12] | e[13] << 8);
    }
    const uint8_t *dib = pe_resource(pe, size, 3, best, &ilen);
    int ok = 0;
    if (dib && ilen >= 40) {
        int32_t w = (int32_t)(dib[4] | dib[5] << 8 | dib[6] << 16 | (uint32_t)dib[7] << 24);
        int32_t h = (int32_t)(dib[8] | dib[9] << 8 | dib[10] << 16 | (uint32_t)dib[11] << 24) / 2;
        uint32_t bpp = (uint32_t)(dib[14] | dib[15] << 8), used = (uint32_t)(dib[32] | dib[33] << 8);
        uint32_t head = (uint32_t)(dib[0] | dib[1] << 8), colors = bpp <= 8 ? (used ? used : 1u << bpp) : 0;
        const uint8_t *pal = dib + head, *xr = pal + colors * 4;
        uint32_t xp = (((uint32_t)w * bpp + 31) / 32) * 4, ap = (((uint32_t)w + 31) / 32) * 4;
        const uint8_t *ar = xr + xp * (uint32_t)h;
        if (w > 0 && h > 0 && w <= 256 && (bpp == 4 || bpp == 8 || bpp == 24 || bpp == 32) &&
            (size_t)(ar - dib) + ap * (uint32_t)h <= ilen) {
            SDL_Surface *s = SDL_CreateSurface(w, h, SDL_PIXELFORMAT_ARGB8888);
            for (int32_t y = 0; s && y < h; y++)
                for (int32_t x = 0; x < w; x++) {
                    const uint8_t *row = xr + (size_t)(h - 1 - y) * xp, *mask = ar + (size_t)(h - 1 - y) * ap;
                    uint32_t r, g, b, a = (mask[x / 8] >> (7 - x % 8)) & 1 ? 0 : 0xff;
                    if (bpp <= 8) {
                        uint32_t i = bpp == 4 ? (row[x / 2] >> (x % 2 ? 0 : 4)) & 15 : row[x];
                        b = pal[i * 4], g = pal[i * 4 + 1], r = pal[i * 4 + 2];
                    } else {
                        const uint8_t *p = row + (size_t)x * (bpp / 8);
                        b = p[0], g = p[1], r = p[2];
                    }
                    ((uint32_t *)((uint8_t *)s->pixels + (size_t)y * (size_t)s->pitch))[x] = a << 24 | r << 16 | g << 8 | b;
                }
            ok = s && SDL_SavePNG(s, png);
            SDL_DestroySurface(s);
        }
    }
    SDL_free(pe);
    return ok;
}

/* a menu entry for the game, with its icon */
static void desktop_entry(void)
{
    const char *data = SDL_getenv("XDG_DATA_HOME"), *home = SDL_getenv("HOME");
    char apps[1024], file[1200], text[2048];
    if (data && *data)
        SDL_snprintf(apps, sizeof apps, "%s/applications", data);
    else
        SDL_snprintf(apps, sizeof apps, "%s/.local/share/applications", home ? home : ".");
    SDL_CreateDirectory(apps);
    join(file, sizeof file, apps, "dominion-sog3.desktop");
    SDL_snprintf(text, sizeof text,
                 "[Desktop Entry]\nType=Application\nName=Dominion: Storm Over Gift 3\nComment=Real-time strategy (Ion Storm, "
                 "1998), remastered\nExec=\"%s/dominion\"\nPath=%s\nIcon=%s/dominion.png\nCategories=Game;StrategyGame;\n"
                 "Terminal=false\n",
                 g_game, g_game, g_game);
    if (SDL_SaveFile(file, text, strlen(text)))
        say("menu entry: %s", file);
}
#endif

/* ---- shortcuts ---- */

#ifdef _WIN32
#define COBJMACROS
#include <windows.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <objbase.h>

/* a shortcut to the game (folder: CSIDL_PROGRAMS or CSIDL_DESKTOPDIRECTORY), with the
 * original's icon (the engine's icon 1000) */
static int shortcut(int folder)
{
    char dir[MAX_PATH], lnk[MAX_PATH + 64], exe[1200], icon[1200];
    WCHAR wlnk[MAX_PATH + 64];
    if (SHGetFolderPathA(NULL, folder, NULL, 0, dir) != S_OK)
        return 0;
    SDL_snprintf(lnk, sizeof lnk, "%s\\Dominion - Storm Over Gift 3.lnk", dir);
    join(exe, sizeof exe, g_game, "dominion.exe");
    join(icon, sizeof icon, g_game, "Rtlib32_orig.dll");
    IShellLinkA *link = NULL;
    IPersistFile *file = NULL;
    int ok = 0;
    if (CoCreateInstance(&CLSID_ShellLink, NULL, CLSCTX_INPROC_SERVER, &IID_IShellLinkA, (void **)&link) == S_OK) {
        IShellLinkA_SetPath(link, exe);
        IShellLinkA_SetWorkingDirectory(link, g_game);
        IShellLinkA_SetIconLocation(link, icon, -1000);
        IShellLinkA_SetDescription(link, "Dominion: Storm Over Gift 3 (remastered)");
        if (IShellLinkA_QueryInterface(link, &IID_IPersistFile, (void **)&file) == S_OK) {
            MultiByteToWideChar(CP_ACP, 0, lnk, -1, wlnk, MAX_PATH + 64);
            ok = IPersistFile_Save(file, wlnk, TRUE) == S_OK;
            IPersistFile_Release(file);
        }
        IShellLinkA_Release(link);
    }
    if (ok)
        say("shortcut: %s", lnk);
    return ok;
}

static void shortcuts(int menu, int desktop)
{
    CoInitialize(NULL);
    if (menu)
        shortcut(CSIDL_PROGRAMS);
    if (desktop)
        shortcut(CSIDL_DESKTOPDIRECTORY);
    CoUninitialize();
}
#else
/* the menu entry, and a copy on the desktop (the user's XDG desktop folder) */
static void shortcuts(int menu, int desktop)
{
    char icon[1200];
    join(icon, sizeof icon, g_game, "dominion.png");
    save_icon(icon);
    if (menu)
        desktop_entry();
    if (!desktop)
        return;
    const char *home = SDL_getenv("HOME");
    char dir[1024] = "", path[1200], line[1200];
    /* ~/.config/user-dirs.dirs: XDG_DESKTOP_DIR="$HOME/Desktop" */
    SDL_snprintf(path, sizeof path, "%s/.config/user-dirs.dirs", home ? home : ".");
    char *dirs = SDL_LoadFile(path, NULL);
    const char *d = dirs ? SDL_strstr(dirs, "XDG_DESKTOP_DIR=\"") : NULL;
    if (d) {
        d += 17;
        size_t n = 0;
        while (d[n] && d[n] != '"' && n < sizeof line - 1)
            line[n] = d[n], n++;
        line[n] = 0;
        if (!SDL_strncmp(line, "$HOME", 5))
            SDL_snprintf(dir, sizeof dir, "%s%s", home ? home : "", line + 5);
        else
            SDL_strlcpy(dir, line, sizeof dir);
    }
    SDL_free(dirs);
    if (!dir[0])
        SDL_snprintf(dir, sizeof dir, "%s/Desktop", home ? home : ".");
    SDL_PathInfo info;
    if (!SDL_GetPathInfo(dir, &info) || info.type != SDL_PATHTYPE_DIRECTORY)
        return;
    char src[1200];
    const char *data = SDL_getenv("XDG_DATA_HOME");
    if (data && *data)
        SDL_snprintf(src, sizeof src, "%s/applications/dominion-sog3.desktop", data);
    else
        SDL_snprintf(src, sizeof src, "%s/.local/share/applications/dominion-sog3.desktop", home ? home : ".");
    join(path, sizeof path, dir, "dominion-sog3.desktop");
    if (!menu)
        desktop_entry(); /* (the desktop's copy is the menu entry's file) */
    if (SDL_CopyFile(src, path) && chmod(path, 0755) == 0)
        say("desktop: %s", path);
    if (!menu)
        SDL_RemovePath(src);
}
#endif

/* ---- the program ---- */

int main(int argc, char **argv)
{
    const char *disc1 = NULL, *disc2 = NULL, *dest = NULL;
    int no_music = 0, music_only = 0;
    for (int i = 1; i < argc; i++) {
        if (!SDL_strcmp(argv[i], "--disc1") && i + 1 < argc)
            disc1 = argv[++i];
        else if (!SDL_strcmp(argv[i], "--disc2") && i + 1 < argc)
            disc2 = argv[++i];
        else if (!SDL_strcmp(argv[i], "--dest") && i + 1 < argc)
            dest = argv[++i];
        else if (!SDL_strcmp(argv[i], "--no-music"))
            no_music = 1;
        else if (!SDL_strcmp(argv[i], "--music"))
            music_only = 1;
        else if (!SDL_strcmp(argv[i], "--yes"))
            g_yes = 1;
        else {
            SDL_Log("usage: dominion-setup [--disc1 PATH] [--disc2 PATH] [--dest DIR] [--no-music] [--music] [--yes]");
            return 2;
        }
    }
    SDL_SetAppMetadata(TITLE, "1.0.0", "dominion-sog3-setup");
    if (!SDL_Init(SDL_INIT_VIDEO))
        SDL_Log("no display (%s): answering with the defaults", SDL_GetError()), g_yes = 1;

    /* the folders: the settings root (the program's C: drive on Linux) */
#ifdef _WIN32
    const char *local = SDL_getenv("LOCALAPPDATA");
    SDL_snprintf(g_root, sizeof g_root, "%s\\dominion-sog3", local ? local : ".");
#else
    const char *xdg = SDL_getenv("XDG_DATA_HOME"), *home = SDL_getenv("HOME");
    if (xdg && *xdg)
        SDL_snprintf(g_root, sizeof g_root, "%s/dominion-sog3", xdg);
    else
        SDL_snprintf(g_root, sizeof g_root, "%s/.local/share/dominion-sog3", home ? home : ".");
#endif
    if (dest)
        SDL_strlcpy(g_game, dest, sizeof g_game);
    else
        join(g_game, sizeof g_game, g_root, "game");
    join(g_windows, sizeof g_windows, g_root, "windows");
    SDL_CreateDirectory(g_root);

    if (music_only) {
        music();
        return 0;
    }
    char text[2048];
    if (!dest && find_installed()) {
        SDL_snprintf(text, sizeof text,
                     "Dominion is already installed in:\n%s\n\n"
                     "Update it to this version? Only the program is replaced: the discs are not needed, "
                     "and your settings, saves and music stay.\n\n"
                     "Or install it again from the discs.",
                     g_game);
        static const char *const how[] = {"Update", "Install again...", "Cancel"};
        int b = ask(SDL_MESSAGEBOX_INFORMATION, text, 3, how);
        if (b == 0) {
            if (!update())
                return 1;
            SDL_snprintf(text, sizeof text, "Dominion is updated.\n\nStart it with:\n%s%s", g_game,
#ifdef _WIN32
                         "\\dominion.exe"
#else
                         "/dominion"
#endif
            );
            tell(SDL_MESSAGEBOX_INFORMATION, text);
            SDL_Quit();
            return 0;
        }
        if (b != 1)
            return 1;
    }
    for (;;) {
        SDL_snprintf(text, sizeof text,
                     "This installs Dominion: Storm Over Gift 3 (remastered) from your game discs or disc images.\n\n"
                     "The game goes to:\n%s\n\nThe settings (and nothing else) to:\n%s",
                     g_game, g_windows);
        static const char *const go[] = {"Install", "Choose folder...", "Cancel"};
        int b = ask(SDL_MESSAGEBOX_INFORMATION, text, 3, go);
        if (b == 0)
            break;
        if (b != 1)
            return 1;
        char folder[1024];
        if (choose(1, g_root, folder, sizeof folder)) /* (the game gets a folder of its own in it) */
            join(g_game, sizeof g_game, folder, "Dominion");
    }
    Disc *d1 = get_disc(1, disc1), *d2 = d1 ? get_disc(2, disc2) : NULL;
    if (!d1 || !d2) {
        disc_close(d1);
        say("cancelled");
        return 1;
    }
    int ok = install(d1, d2);
    disc_close(d1);
    disc_close(d2);
    if (!ok)
        return 1;
    if (!no_music)
        music();
    static const char *const links[] = {
#ifdef _WIN32
        "Start menu and desktop", "Start menu only", "None"};
    int which = ask(SDL_MESSAGEBOX_INFORMATION, "Add shortcuts to the game?", 3, links);
#else
        "Menu and desktop", "Menu only", "None"};
    int which = ask(SDL_MESSAGEBOX_INFORMATION, "Add the game to the application menu, and to the desktop?", 3, links);
#endif
    if (g_yes) /* (no questions: the menu entry) */
        which = 1;
    if (which == 0 || which == 1)
        shortcuts(1, which == 0);
    SDL_snprintf(text, sizeof text, "Dominion is installed.\n\nStart it with:\n%s%s", g_game,
#ifdef _WIN32
                 "\\dominion.exe"
#else
                 "/dominion"
#endif
    );
    tell(SDL_MESSAGEBOX_INFORMATION, text);
    SDL_Quit();
    return 0;
}
