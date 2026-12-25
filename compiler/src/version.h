#pragma once

#include <stdbool.h>

// purr's version, which `#if PURR_0_3_OR_NEWER` and a package's `purr 0.3`
// line compare with. Only its numbers count: a pre-release, like
// 0.3.0-nightly.2, has what 0.3.0 will, so far.

// The version as written, like "0.3.0-nightly.2".
const char *purr_version_text(void);
const char *purr_simulation_runtime(void);

// Whether this purr is major.minor.patch or newer.
bool purr_version_at_least(int major, int minor, int patch);

// Reads "0.3" or "0.3.1" (with nothing after it) into `out`, a missing patch
// as 0. False if `text` isn't one.
bool purr_version_parse(const char *text, int len, int out[3]);
