// Physics settings files of a project's (DynamicsManager.asset, Physics2DSettings.asset, TagManager.asset) that the bake
// can't read, for the tests of what it says of each.
#pragma once

#include <stdio.h>

// A settings file of a project's the bake can't read, or not to its end, by what is in it in place of Unity's text, and
// what the bake says is wrong with it and what to do. The matrix is after what a merge's markers leave unread
#define SETTINGS_HEAD "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n--- !u!55 &1\nSettings:\n  m_ObjectHideFlags: 0\n"
#define SETTINGS_AS_TEXT "Set Asset Serialization to Force Text in Project Settings > Editor and save the project, or " \
                         "restore the file"
#define SETTINGS_MATRIX "  m_LayerCollisionMatrix: 00000000\n"
static const struct settings_unread {
    const char *text, *what, *fix;
} settings_unread[] = {
    {SETTINGS_HEAD "<<<<<<< HEAD\n  m_SleepThreshold: 1\n=======\n  m_SleepThreshold: 2\n>>>>>>> theirs\n" SETTINGS_MATRIX,
     "has merge conflict markers", "Resolve the conflict and build again"},
    {"<<<<<<< HEAD\n" SETTINGS_HEAD "=======\n" SETTINGS_HEAD ">>>>>>> theirs\n",
     "has merge conflict markers", "Resolve the conflict and build again"},
    {"version https://git-lfs.github.com/spec/v1\noid sha256:7e57\nsize 4096\n",
     "is a Git LFS pointer", "Run `git lfs pull` and build again"},
    {"\x01\x02 a binary asset", "can't be read", SETTINGS_AS_TEXT},
    {"", "can't be read", SETTINGS_AS_TEXT},
    {"%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n", "can't be read", SETTINGS_AS_TEXT},
};
enum { SETTINGS_UNREAD = sizeof settings_unread / sizeof settings_unread[0] };

// What the bake says of `file` where its text is `of`'s, and `defaults` which of Unity's it has then
static inline const char *settings_unread_said(char *out, const size_t size, const struct settings_unread *of, const char *file,
                                               const char *defaults)
{
    snprintf(out, size, "ProjectSettings/%s: warning: this file %s, so the simulation may use Unity's default %s. %s\n", file,
             of->what, defaults, of->fix);
    return out;
}
