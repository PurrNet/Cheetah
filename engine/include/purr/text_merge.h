// Two changes to one text made one, line by line, as version control merges them: what a tool offers a match whose
// players all edit (purr/share.h). It needs nothing of the engine, so a host's editor side can be built with it alone.

#ifndef PURR_TEXT_MERGE_H
#define PURR_TEXT_MERGE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// `theirs` with what `mine` changed of `base` in it. Where both changed the same lines and not alike it has mine, and
// `clean` is false. The bytes are the caller's to free(). NULL where there is no memory for them.
uint8_t *purr_text_merge(const uint8_t *base, size_t base_size, const uint8_t *mine, size_t mine_size, const uint8_t *theirs,
                         size_t theirs_size, size_t *size, bool *clean);

#endif
