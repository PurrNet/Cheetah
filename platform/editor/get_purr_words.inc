// Written by tools/fetch_words.mjs from frontends/purr-fetch.json: change the table, and run it.
enum {
    FETCH_ATTEMPTS = 6,
    FETCH_SILENCE_SECONDS = 30,
    FETCH_REDIRECTS = 8,
    FETCH_RENAMES = 41,
    FETCH_RENAME_WAIT_MS = 250,
    FETCH_LOCK_WAIT_MS = 200,
    FETCH_LOCK_TRIES = 5,
    FETCH_WAITS = 3,
};
static const uint32_t fetch_wait_seconds[FETCH_WAITS] = {2, 4, 8};

typedef struct fetch_engine {
    const char *name, *file, *product, *retry, *setting;
} fetch_engine;

static const fetch_engine fetch_engines[] = {
    {"unity", "The package's Release~/purr.json", "the package", "Press Play or Build now to try again", "Project Settings > PurrNet Cheetah"},
    {"godot", "The addon's purr.json", "the addon", "Press Play to try again", "Editor Settings > Cheetah > Purr Path"},
    {"unreal", "The plugin's purr.json", "the plugin", "Press Play to try again", "Editor Preferences > Plugins > PurrNet Cheetah > Purr Path"},
    {"web", "@purrnet/vite's purr.json", "@purrnet/vite", "The next build tries again (a dev server start, a save or vite build)", "purr({ purr }) in vite.config"},
};

static inline void says_unread(char *out, const size_t size, const fetch_engine *e)
{
    snprintf(out, size, "%s can't be read. Install %s again, or set another purr in %s or the environment variable PURR_COMMAND.",
             e->file, e->product, e->setting);
}

static inline void says_invalid(char *out, const size_t size, const fetch_engine *e, const char *host)
{
    snprintf(out, size, "%s has an invalid archive for %s. Install %s again, or set another purr in %s or the environment variable PURR_COMMAND.",
             e->file, host, e->product, e->setting);
}

static inline void says_missing(char *out, const size_t size, const fetch_engine *e, const char *version, const char *host)
{
    snprintf(out, size, "purr %s has no release for this system (%s). Build purr from source and set its path in %s or the environment variable PURR_COMMAND.",
             version, host, e->setting);
}

static inline void says_failed(char *out, const size_t size, const fetch_engine *e, const char *version, const char *why, const char *url, const char *folder)
{
    snprintf(out, size, "purr %s, which builds the game, couldn't be downloaded: %s. %s. Or download %s, unpack it as the folder %s, or set another purr in %s or the environment variable PURR_COMMAND.",
             version, why, e->retry, url, folder, e->setting);
}

static inline void says_other(char *out, const size_t size, const fetch_engine *e, const char *named, const char *purr, const char *has, const char *version)
{
    snprintf(out, size, "%s names %s%s, but %s needs purr %s. Set a purr %s there, or clear it to use %s's own.",
             named, purr, has, e->product, version, version, e->product);
}

static inline void says_absent(char *out, const size_t size, const fetch_engine *e, const char *named, const char *purr)
{
    snprintf(out, size, "%s names %s, which isn't there. Set the path of a purr's bin/purr there, or clear it to use %s's own.",
             named, purr, e->product);
}

static inline void says_no_folder(char *out, const size_t size, const char *path)
{
    snprintf(out, size, "can't create %s. Check that the disk has room and that you may write there",
             path);
}

static inline void says_no_write(char *out, const size_t size, const char *path)
{
    snprintf(out, size, "can't write %s. Check that the disk has room and that you may write there",
             path);
}

static inline void says_no_read(char *out, const size_t size, const char *path)
{
    snprintf(out, size, "can't read %s",
             path);
}

static inline void says_no_rename(char *out, const size_t size, const char *from, const char *to)
{
    snprintf(out, size, "can't rename %s to %s",
             from, to);
}

static inline void says_address(char *out, const size_t size, const char *url)
{
    snprintf(out, size, "%s isn't an http or https address",
             url);
}

static inline void says_unreachable(char *out, const size_t size, const char *url, const char *why)
{
    snprintf(out, size, "can't reach %s (%s)",
             url, why);
}

static inline void says_no_tls(char *out, const size_t size, const char *url)
{
    snprintf(out, size, "%s has no secure connection this system trusts. Check this machine's date and certificates",
             url);
}

static inline void says_no_openssl(char *out, const size_t size, const char *url)
{
    snprintf(out, size, "%s needs OpenSSL for its secure connection, and this system has none that loads (libssl.so.4, libssl.so.3 or libssl.so.1.1). Install the system's openssl package",
             url);
}

static inline void says_insecure(char *out, const size_t size, const char *url, const char *to)
{
    snprintf(out, size, "%s redirects to %s, which isn't https",
             url, to);
}

static inline void says_nowhere(char *out, const size_t size, const char *url, const uint64_t status)
{
    snprintf(out, size, "%s redirects (%llu) without an address",
             url, (unsigned long long)status);
}

static inline void says_round(char *out, const size_t size, const char *url)
{
    snprintf(out, size, "%s redirects too many times",
             url);
}

static inline void says_gone(char *out, const size_t size, const char *url)
{
    snprintf(out, size, "%s isn't there (404), so that release may have been removed",
             url);
}

static inline void says_status(char *out, const size_t size, const char *url, const uint64_t status)
{
    snprintf(out, size, "%s answered with HTTP %llu",
             url, (unsigned long long)status);
}

static inline void says_no_resume(char *out, const size_t size, const char *url, const uint64_t start)
{
    snprintf(out, size, "%s can't be resumed from byte %llu",
             url, (unsigned long long)start);
}

static inline void says_wrong_part(char *out, const size_t size, const char *url)
{
    snprintf(out, size, "%s sent the wrong part of the file",
             url);
}

static inline void says_longer(char *out, const size_t size, const char *url, const uint64_t bytes)
{
    snprintf(out, size, "%s is longer than the expected %llu bytes",
             url, (unsigned long long)bytes);
}

static inline void says_cut(char *out, const size_t size, const char *url, const uint64_t got, const uint64_t bytes)
{
    snprintf(out, size, "%s ended after %llu of %llu bytes",
             url, (unsigned long long)got, (unsigned long long)bytes);
}

static inline void says_silent(char *out, const size_t size, const char *url, const uint64_t seconds)
{
    snprintf(out, size, "%s didn't answer for %llu seconds",
             url, (unsigned long long)seconds);
}

static inline void says_tried(char *out, const size_t size, const char *why, const uint64_t times)
{
    snprintf(out, size, "%s (asked %llu times)",
             why, (unsigned long long)times);
}

static inline void says_wrong_hash(char *out, const size_t size, const char *url, const char *hash, const char *expected)
{
    snprintf(out, size, "%s has the wrong SHA-256, %s instead of %s",
             url, hash, expected);
}

static inline void says_damaged(char *out, const size_t size, const char *url, const char *why)
{
    snprintf(out, size, "%s is damaged (%s)",
             url, why);
}

static inline void says_outside(char *out, const size_t size, const char *url, const char *name)
{
    snprintf(out, size, "%s has a file that would land outside its folder (%s)",
             url, name);
}

static inline void says_not_purr(char *out, const size_t size, const char *url, const char *program)
{
    snprintf(out, size, "%s has no bin/%s, so it isn't purr for this system",
             url, program);
}
