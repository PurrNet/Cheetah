#pragma once

#include "common.h"

// The names the language has for itself, for what writes Purr with names from another language.
// purrc --words prints them.

// A keyword: written '@name' wherever it's declared or stands alone. After a '.' it needs nothing.
bool lex_is_keyword(str name);
// A keyword, or a name that's special only before another name ('input', 'event'), where it names a type or a function.
bool lex_is_word(str name);
const char *lex_keyword_at(int index);      // NULL after the last
const char *lex_leading_word_at(int index); // The others

// What the language has built in, which a type or a function can't be named and a local would hide: a type (float3), a
// form that takes types (List), a group of functions (Math).
bool is_language_name(str name);
