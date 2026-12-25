#include "runtimes.h"

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "fetch.h"
#include "purr/sha256.h"
#include "say.h"
#include "sys.h"
#include "unzip.h"

// Where its own makers have it: the list that says an archive's hash, and the archive. A list is .NET's JSON of a
// version's releases, or lines of `<hash>  <file>`, and its hashes are SHA-256 or SHA-512 by their length.
typedef struct runtime {
    const char *name, *shown, *program;
    char list[256], archive[256], file[128];
} runtime;

// ---------------------------------------------------------------------------
// SHA-512 (FIPS 180-4), which .NET's and Godot's lists give

static const uint64_t sha512_k[80] = {
    0x428a2f98d728ae22, 0x7137449123ef65cd, 0xb5c0fbcfec4d3b2f, 0xe9b5dba58189dbbc, 0x3956c25bf348b538, 0x59f111f1b605d019,
    0x923f82a4af194f9b, 0xab1c5ed5da6d8118, 0xd807aa98a3030242, 0x12835b0145706fbe, 0x243185be4ee4b28c, 0x550c7dc3d5ffb4e2,
    0x72be5d74f27b896f, 0x80deb1fe3b1696b1, 0x9bdc06a725c71235, 0xc19bf174cf692694, 0xe49b69c19ef14ad2, 0xefbe4786384f25e3,
    0x0fc19dc68b8cd5b5, 0x240ca1cc77ac9c65, 0x2de92c6f592b0275, 0x4a7484aa6ea6e483, 0x5cb0a9dcbd41fbd4, 0x76f988da831153b5,
    0x983e5152ee66dfab, 0xa831c66d2db43210, 0xb00327c898fb213f, 0xbf597fc7beef0ee4, 0xc6e00bf33da88fc2, 0xd5a79147930aa725,
    0x06ca6351e003826f, 0x142929670a0e6e70, 0x27b70a8546d22ffc, 0x2e1b21385c26c926, 0x4d2c6dfc5ac42aed, 0x53380d139d95b3df,
    0x650a73548baf63de, 0x766a0abb3c77b2a8, 0x81c2c92e47edaee6, 0x92722c851482353b, 0xa2bfe8a14cf10364, 0xa81a664bbc423001,
    0xc24b8b70d0f89791, 0xc76c51a30654be30, 0xd192e819d6ef5218, 0xd69906245565a910, 0xf40e35855771202a, 0x106aa07032bbd1b8,
    0x19a4c116b8d2d0c8, 0x1e376c085141ab53, 0x2748774cdf8eeb99, 0x34b0bcb5e19b48a8, 0x391c0cb3c5c95a63, 0x4ed8aa4ae3418acb,
    0x5b9cca4f7763e373, 0x682e6ff3d6b2b8a3, 0x748f82ee5defb2fc, 0x78a5636f43172f60, 0x84c87814a1f0ab72, 0x8cc702081a6439ec,
    0x90befffa23631e28, 0xa4506cebde82bde9, 0xbef9a3f7b2c67915, 0xc67178f2e372532b, 0xca273eceea26619c, 0xd186b8c721c0c207,
    0xeada7dd6cde0eb1e, 0xf57d4f7fee6ed178, 0x06f067aa72176fba, 0x0a637dc5a2c898a6, 0x113f9804bef90dae, 0x1b710b35131c471b,
    0x28db77f523047d84, 0x32caab7b40c72493, 0x3c9ebe0a15c9bebc, 0x431d67c49c100d4c, 0x4cc5d4becb3e42b6, 0x597f299cfc657e2a,
    0x5fcb6fab3ad6faec, 0x6c44198c4a475817,
};

static uint64_t rotated(const uint64_t x, const int n) { return x >> n | x << (64 - n); }

static void sha512_block(uint64_t h[8], const uint8_t *p)
{
    uint64_t w[80];
    for (int i = 0; i < 16; i++) {
        w[i] = 0;
        for (int b = 0; b < 8; b++) w[i] = w[i] << 8 | p[8 * i + b];
    }
    for (int i = 16; i < 80; i++) {
        const uint64_t a = w[i - 15], b = w[i - 2];
        w[i] = w[i - 16] + (rotated(a, 1) ^ rotated(a, 8) ^ a >> 7) + w[i - 7] + (rotated(b, 19) ^ rotated(b, 61) ^ b >> 6);
    }
    uint64_t s[8];
    memcpy(s, h, sizeof s);
    for (int i = 0; i < 80; i++) {
        const uint64_t one = s[7] + (rotated(s[4], 14) ^ rotated(s[4], 18) ^ rotated(s[4], 41)) + ((s[4] & s[5]) ^ (~s[4] & s[6])) + sha512_k[i] + w[i];
        const uint64_t two = (rotated(s[0], 28) ^ rotated(s[0], 34) ^ rotated(s[0], 39)) + ((s[0] & s[1]) ^ (s[0] & s[2]) ^ (s[1] & s[2]));
        memmove(s + 1, s, 7 * sizeof *s);
        s[4] += one;
        s[0] = one + two;
    }
    for (int i = 0; i < 8; i++) h[i] += s[i];
}

static bool sha512_of(FILE *f, uint8_t out[64])
{
    uint64_t h[8] = {0x6a09e667f3bcc908, 0xbb67ae8584caa73b, 0x3c6ef372fe94f82b, 0xa54ff53a5f1d36f1,
                     0x510e527fade682d1, 0x9b05688c2b3e6c1f, 0x1f83d9abfb41bd6b, 0x5be0cd19137e2179};
    static uint8_t chunk[1 << 16];
    uint64_t size = 0;
    size_t n;
    while ((n = fread(chunk, 1, sizeof chunk, f)) == sizeof chunk) {
        for (size_t i = 0; i < n; i += 128) sha512_block(h, chunk + i);
        size += n;
    }
    size += n;
    size_t at = 0;
    for (; n - at >= 128; at += 128) sha512_block(h, chunk + at);
    uint8_t last[256] = {0};
    memcpy(last, chunk + at, n - at);
    last[n - at] = 0x80;
    const size_t end = n - at < 112 ? 128 : 256;
    for (int i = 0; i < 8; i++) last[end - 1 - (size_t)i] = (uint8_t)(size * 8u >> 8 * i);
    for (size_t i = 0; i < end; i += 128) sha512_block(h, last + i);
    for (int i = 0; i < 64; i++) out[i] = (uint8_t)(h[i / 8] >> (56 - 8 * (i % 8)));
    return !ferror(f);
}

static bool hash_matches(const char *path, const char *want)
{
    FILE *f = fopen(path, "rb");
    if (!f) return false;
    uint8_t hash[64];
    const size_t size = strlen(want) / 2u;
    bool ok = true;
    if (size == 64) {
        ok = sha512_of(f, hash);
    } else {
        purr_sha256 s;
        purr_sha256_init(&s);
        static uint8_t chunk[1 << 16];
        size_t n;
        while ((n = fread(chunk, 1, sizeof chunk, f)) > 0) purr_sha256_add(&s, chunk, n);
        ok = !ferror(f);
        purr_sha256_end(&s, hash);
    }
    fclose(f);
    for (size_t i = 0; ok && i < size; i++) {
        char hex[3];
        snprintf(hex, sizeof hex, "%02x", hash[i]);
        ok = hex[0] == want[2 * i] && hex[1] == want[2 * i + 1];
    }
    return ok;
}

// ---------------------------------------------------------------------------
// Where each is

static size_t hash_length(const char *at)
{
    const size_t n = strspn(at, "0123456789abcdefABCDEF");
    return n == 64 || n == 128 ? n : 0;
}

static void copy_hash(char out[129], const char *at, const size_t n)
{
    for (size_t i = 0; i < n; i++) out[i] = at[i] >= 'A' && at[i] <= 'F' ? (char)(at[i] - 'A' + 'a') : at[i];
    out[n] = '\0';
}

// The archive's hash as the list says it, and for .NET, whose list says that too, where it is
static bool read_list(runtime *r, const char *list, char hash[129])
{
    if (list[strspn(list, " \t\r\n")] == '{') {
        char file[160];
        snprintf(file, sizeof file, "/%s\"", r->file);
        const char *at = strstr(list, file);
        const char *start = at;
        while (start && start > list && start[-1] != '"') start--;
        const char *end = at ? strchr(at, '}') : NULL, *key = at ? strstr(at, "\"hash\"") : NULL;
        if (!end || !key || key > end || strncmp(start, "https://", 8) != 0) return false;
        const size_t url = (size_t)(at - start) + strlen(file) - 1u;
        if (url >= sizeof r->archive) return false;
        memcpy(r->archive, start, url);
        r->archive[url] = '\0';
        const char *value = key + 6;
        value += strspn(value, ": \t\r\n\"");
        const size_t n = hash_length(value);
        if (n) copy_hash(hash, value, n);
        return n != 0;
    }
    for (const char *line = list; line && *line; line = strchr(line, '\n'), line = line ? line + 1 : NULL) {
        const size_t n = hash_length(line);
        if (!n) continue;
        const char *name = line + n + strspn(line + n, " *\t");
        const size_t size = strcspn(name, "\r\n");
        if (size != strlen(r->file) || strncmp(name, r->file, size) != 0) continue;
        copy_hash(hash, line, n);
        return true;
    }
    return false;
}

static bool find(runtime *r, const char *name, const char *version)
{
    *r = (runtime){.name = name};
    const int major_minor = (int)(strcspn(version, ".") + (strchr(version, '.') ? 1u + strcspn(strchr(version, '.') + 1, ".-") : 0u));
    if (strcmp(name, "dotnet") == 0) {
        r->shown = ".NET";
        r->program = "dotnet";
        snprintf(r->file, sizeof r->file, "dotnet-runtime-%s-linux-x64.tar.gz", version);
        snprintf(r->list, sizeof r->list, "https://builds.dotnet.microsoft.com/dotnet/release-metadata/%.*s/releases.json", major_minor, version);
    } else if (strcmp(name, "node") == 0) {
        r->shown = "Node";
        r->program = "node";
        snprintf(r->file, sizeof r->file, "node-v%s-linux-x64.tar.gz", version);
        snprintf(r->list, sizeof r->list, "https://nodejs.org/dist/v%s/SHASUMS256.txt", version);
        snprintf(r->archive, sizeof r->archive, "https://nodejs.org/dist/v%s/%s", version, r->file);
    } else if (strcmp(name, "godot") == 0) {
        r->shown = "Godot";
        r->program = "godot";
        snprintf(r->file, sizeof r->file, "Godot_v%s_linux.x86_64.zip", version);
        snprintf(r->list, sizeof r->list, "https://github.com/godotengine/godot-builds/releases/download/%s/SHA512-SUMS.txt", version);
        snprintf(r->archive, sizeof r->archive, "https://github.com/godotengine/godot-builds/releases/download/%s/%s", version, r->file);
    } else {
        return false;
    }
    // A studio's own copy, or a test's: <mirror>/<file>, with the hashes in <mirror>/SUMS
    const char *mirror = sys_env("PURR_RUNTIMES");
    if (mirror) {
        snprintf(r->list, sizeof r->list, "%s/SUMS", mirror);
        snprintf(r->archive, sizeof r->archive, "%s/%s", mirror, r->file);
    }
    return true;
}

// ---------------------------------------------------------------------------
// Fetching it

static bool godot_member(void *user, const char *name, char *to, const size_t size)
{
    (void)user;
    const size_t n = strlen(name);
    if (n < 7 || strcmp(name + n - 7, ".x86_64") != 0) return false;
    snprintf(to, size, "godot");
    return true;
}

static bool unpack(const runtime *r, const char *version, const char *archive, const char *files)
{
    if (strcmp(r->name, "godot") == 0) return unzip(archive, files, godot_member, NULL);
    if (strcmp(r->name, "dotnet") == 0) {
        const char *const tar[] = {sys_tool("tar"), "-xzf", archive, "-C", files, NULL};
        return sys_run(tar, NULL, false) == 0;
    }
    // Node's program alone: npm's links can't be made on a Windows with no developer mode
    char node[96], licence[96];
    snprintf(node, sizeof node, "node-v%s-linux-x64/bin/node", version);
    snprintf(licence, sizeof licence, "node-v%s-linux-x64/LICENSE", version);
    const char *const tar[] = {sys_tool("tar"), "-xzf", archive, "-C", files, "--strip-components=1", node, licence, NULL};
    if (sys_run(tar, NULL, false) != 0) return false;
    char *from = path_join(files, "bin/node"), *to = path_join(files, "node"), *bin = path_join(files, "bin");
    const bool ok = sys_rename(from, to) && sys_remove_tree(bin);
    free(from);
    free(to);
    free(bin);
    return ok;
}

static bool whole(const runtime *r, const char *dir)
{
    char *mark = path_join(dir, PACKAGES_FETCHED), *program = path_join(dir, r->program);
    const bool ok = sys_exists(mark) && sys_exists(program);
    free(mark);
    free(program);
    return ok;
}

static bool get(runtime *r, const char *version, const char *dir)
{
    char *work = fetch_work_folder();
    char *list_path = path_join(work, "list"), *archive = path_join(work, "archive"), *files = path_join(work, "files");
    char hash[129] = "", failed[1024] = "";
    bool ok = false;
    size_t size = 0;
    char *list = fetch_file(r->list, list_path, "60") ? sys_read_file(list_path, &size) : NULL;
    if (!list) {
        say_error("couldn't read %s, which lists the Linux builds of %s %s", r->list, r->shown, version);
    } else if (!read_list(r, list, hash)) {
        say_error("%s has no %s, so there's no %s %s for Linux. Use a released version", r->list, r->file, r->shown,
                  version);
    } else if (!fetch_file(r->archive, archive, "1800")) {
        say_error("couldn't download %s", r->archive);
    } else if (!hash_matches(archive, hash)) {
        say_error("the download of %s is damaged (its hash doesn't match %s). Try again", r->archive, r->list);
    } else if (!sys_mkdirs(files) || !unpack(r, version, archive, files)) {
        say_error("couldn't unpack %s into %s. Check that the disk has space and tar works, then try again", r->archive,
                  files);
    } else if (!fetch_place(files, dir, failed, sizeof failed)) {
        say_error("can't write %s. Close any program that has it open, then try again", failed);
    } else if (!whole(r, dir)) {
        say_error("%s has no %s in it, so it isn't a %s build", r->archive, r->program, r->shown);
    } else {
        ok = true;
    }
    if (!ok) {
        say_note("to work offline, put %s in a folder with a SUMS file that has the line `<SHA-256 or SHA-512>  %s`, "
                 "and set PURR_RUNTIMES to file:///<folder>. Or build on Linux", r->file, r->file);
    }
    sys_remove_tree(work);
    free(list);
    free(list_path);
    free(archive);
    free(files);
    free(work);
    return ok;
}

int purr_runtime(const int argc, char **argv)
{
    runtime r;
    const char *version = argc == 4 ? argv[3] : "";
    const bool plain = version[0] >= '0' && version[0] <= '9' && strlen(version) < 48
                       && strspn(version, "0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ.-") == strlen(version);
    if (!plain || !find(&r, argv[2], version)) {
        say_error("runtime needs dotnet, godot or node and a version, like `purr runtime node 24.22.1` or "
                  "`purr runtime godot 4.7.2-stable`");
        return 2;
    }
    char name[96];
    snprintf(name, sizeof name, ".runtimes/%s-%s-linux-x86_64", r.name, version);
    char *cache = packages_cache(), *at = path_join(cache, name), *dir = path_absolute(at);
    const bool ok = whole(&r, dir) || get(&r, version, dir);
    if (ok) puts(dir);
    free(cache);
    free(at);
    free(dir);
    return ok ? 0 : 1;
}
