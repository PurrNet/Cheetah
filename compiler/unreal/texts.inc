// FString and TCHAR in simulated code, by their own names: Purr's string and char, with Unreal's
// rules where its are others. What looks for text ignores case unless it's told not to, and what's past an end is
// nothing. The functions it calls are sums.c's. Included by lower.c ahead of body_call.

static value lower_operator(lowering *l, const expr *e, value a, value b, const char *sign);
static char *in_small(value v);
static bool can_change(lowering *l, const expr *e, value v);
static char *held(lowering *l, const expr *call, int i, const type *to);
static value read_now(lowering *l, const expr *call, const char *what, const type *t);
static value every_one(lowering *l, const expr *e);
static value listed_now(lowering *l, loc at, value v);
static void write_to(lowering *l, value to);

// ---------------------------------------------------------------------------
// Literals

static int hex_of(const char c)
{
    return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
}

static void put_code_point(sb *out, const unsigned c)
{
    if (c < 0x80) sb_printf(out, "%c", (int)c);
    else if (c < 0x800) sb_printf(out, "%c%c", (int)(0xC0 | c >> 6), (int)(0x80 | (c & 0x3F)));
    else if (c < 0x10000) sb_printf(out, "%c%c%c", (int)(0xE0 | c >> 12), (int)(0x80 | (c >> 6 & 0x3F)), (int)(0x80 | (c & 0x3F)));
    else sb_printf(out, "%c%c%c%c", (int)(0xF0 | c >> 18), (int)(0x80 | (c >> 12 & 0x3F)), (int)(0x80 | (c >> 6 & 0x3F)), (int)(0x80 | (c & 0x3F)));
}

static void say_no_letter(lowering *l, const loc at, const unsigned long long code)
{
    SAY(l, at, "PUE0005: the match's text has no character %llu", code);
    NOTE(l, "of what isn't written it has \\n, \\r and \\t, and any letter by its number, as \\u00e9");
}

// What is between a literal's quotes, with C++'s escapes as Purr's
static char *text_of(lowering *l, const loc at, const str s, const bool one)
{
    sb out = {0};
    sb_put(&out, "");
    for (int i = 0; i < s.len; i++) {
        const char c = s.ptr[i];
        if (((unsigned char)c < 0x20 && c != '\t') || c == 0x7F) { // Written as it is, and not by its number: a mark of effects.inc's is one
            say_no_letter(l, at, (unsigned char)c);
            return (char *)(uintptr_t)"";
        }
        if (c != '\\' || i + 1 >= s.len) {
            if (c == (one ? '\'' : '"')) sb_put(&out, "\\");
            sb_putn(&out, &c, 1);
            continue;
        }
        const char e = s.ptr[++i];
        const int digits = e == 'x' ? 8 : e == 'u' ? 4 : e == 'U' ? 8 : 0;
        if (digits || (e >= '0' && e <= '7')) {
            unsigned long long code = 0;
            int n = 0;
            if (digits)
                for (; n < digits && i + 1 < s.len && hex_of(s.ptr[i + 1]) >= 0; n++) code = code * 16 + (unsigned)hex_of(s.ptr[++i]);
            else
                for (i--; n < 3 && i + 1 < s.len && s.ptr[i + 1] >= '0' && s.ptr[i + 1] <= '7'; n++) code = code * 8 + (unsigned)(s.ptr[++i] - '0');
            if (one && code == 0) sb_put(&out, "\\0");
            else if (code == '"' || code == '\'' || code == '\\' || code == '\n' || code == '\r' || code == '\t')
                sb_put(&out, code == '\n' ? "\\n" : code == '\r' ? "\\r" : code == '\t' ? "\\t" : code == '\\' ? "\\\\" : code == '"' ? (one ? "\"" : "\\\"") : one ? "\\'" : "'");
            else if (code < 0x20 || code == 0x7F || code > 0x10FFFF || (code >= 0xD800 && code < 0xE000)) {
                say_no_letter(l, at, code);
                return (char *)(uintptr_t)"";
            } else put_code_point(&out, (unsigned)code);
        } else if (e == '\'' || e == '"') sb_printf(&out, "%s%c", (e == '\'') == one ? "\\" : "", e);
        else if (strchr("nrt\\", e)) sb_printf(&out, "\\%c", e);
        else {
            SAY(l, at, "PUE0005: the match's text has no \\%c", e);
            NOTE(l, "of what isn't written it has \\n, \\r and \\t, and any letter by its number, as \\u00e9");
            return (char *)(uintptr_t)"";
        }
    }
    return out.data;
}

static value text_value(lowering *l, const expr *e)
{
    return (value){.s = text("\"%s\"", text_of(l, e->at, e->name, false)), .type = &t_string, .simple = true, .is_constant = true};
}

static value char_value(lowering *l, const expr *e)
{
    const char *s = text_of(l, e->at, e->name, true);
    int letters = 0;
    for (const char *c = s; *c; c++) letters += ((unsigned char)*c & 0xC0) != 0x80 && !(*c == '\\' && c[1] && ++c);
    if (letters != 1 && s[0]) SAY(l, e->at, "PUE0005: a TCHAR is one character, and text is in double quotes: TEXT(\"%s\")", s);
    return (value){.s = text("'%s'", letters == 1 ? s : "?"), .type = &t_char, .simple = true, .is_constant = true};
}

// ---------------------------------------------------------------------------
// A Printf's text

// What one % of a format is given: a hole, `{...}`. `flags`: as they're written after the %
static bool put_hole(lowering *l, sb *out, const expr *given, const str said, const char *flags, const int width, const int decimals, const char kind)
{
    const value v = lower_expr(l, given);
    const type *t = v.type;
    if (t->kind == K_BAD) return false;
    const bool real = t->kind == K_FLOAT || t->kind == K_DOUBLE, letter = kind == 's';
    const char *s = v.compound || strchr(v.s, ':') ? text("(%s)", v.s) : v.s, *form = "";
    char *hole = NULL; // Already text
    const char *takes = NULL, *instead = NULL;
    if (kind == 's') {
        if (t->kind != K_STRING) {
            takes = "text";
            instead = t->kind == K_BOOL ? "bOpen ? TEXT(\"yes\") : TEXT(\"no\")" : t->kind == K_ENUM ? "*UEnum::GetValueAsString(Mode)" : t->kind == K_CHAR ? "%c for one character"
                : whole(t) ? "%d for a whole number" : real ? "%f for a number with a fraction, as %.2f" : vector(t) || t->kind == K_TURN ? "*Where.ToString()" : "*FString";
        } else if (decimals >= 0) hole = text("%s.Substring(0, %d)", wrap(v), decimals);
        else hole = v.s;
    } else if (kind == 'c') {
        if (!whole(t)) takes = "one character", instead = "%s for text";
        else if (t->kind != K_CHAR) s = text("char(%s)", v.s);
    } else if (strchr("dixXu", kind)) {
        if (t->kind == K_BOOL) s = text("(%s ? 1 : 0)", wrap(v)); // As C++ passes it
        else if (!whole(t)) {
            takes = "a whole number";
            instead = t->kind == K_ENUM ? "static_cast<int32>(Mode), or %s and *UEnum::GetValueAsString(Mode) for its name" : real ? "%f, as %.2f, or FMath::RoundToInt(...)" : t->kind == K_STRING ? "%s" : "a number";
        } else if (t->kind == K_CHAR) s = text("int(%s)", v.s);
        else if (kind == 'u' && t->kind == K_LONG) takes = "a number that's never below 0", instead = "%lld";
        else if (kind == 'u' && t->kind == K_INT) s = text("(long(%s) & 4294967295)", v.s);
        if (kind == 'x' || kind == 'X') {
            form = decimals > 0 ? text(":X%d", decimals) : ":X";
            if (kind == 'x') hole = text("$\"{%s%s}\".ToLower()", t->kind == K_BYTE ? text("int(%s)", v.s) : s, form);
            else if (t->kind == K_BYTE) s = text("int(%s)", v.s);
        } else if (decimals >= 0) form = text(":D%d", decimals);
    } else { // f
        if (!real) takes = "a number with a fraction", instead = whole(t) ? "%d" : t->kind == K_STRING ? "%s" : "a number";
        else {
            if (t->kind == K_FLOAT) s = text("double(%s)", v.s); // As C++ passes it, and Unreal writes its digits
            form = text(":F%d", decimals < 0 ? 6 : decimals);
        }
    }
    if (takes) {
        SAY(l, given->at, "PUE0005: %%" STR_FMT " takes %s, and this is " STR_FMT, STR_ARG(said), takes, STR_ARG(said_name(t)));
        NOTE(l, "write %s", instead);
        return false;
    }
    if (strchr(flags, '+') && !letter && kind != 'c') {
        hole = text("UnrealSigned(%s)", hole ? hole : text("$\"{%s%s}\"", s, form));
        unreal_sum_need("UnrealSigned(", &l->sums);
    }
    if (width > 0) {
        const char *shown = hole == v.s ? wrap(v) : hole ? hole : text("$\"{%s%s}\"", s, form);
        if (strchr(flags, '-')) hole = text("%s.PadRight(%d)", shown, width);
        else if (!strchr(flags, '0') || letter || kind == 'c') hole = text("%s.PadLeft(%d)", shown, width);
        else {
            hole = text("UnrealPadZeros(%s, %d)", shown, width);
            unreal_sum_need("UnrealPadZeros(", &l->sums);
        }
    }
    if (hole) sb_printf(out, "{%s}", hole != v.s && !strchr(hole, '?') ? hole : hole == v.s ? s : text("(%s)", hole));
    else sb_printf(out, "{%s%s}", s, form);
    return true;
}

// "..." with each % of a Printf a hole
static char *format(lowering *l, const expr *call, const int first)
{
    const expr *f = call->args.count > first ? call->args.items[first] : NULL;
    if (!f || f->kind != E_STRING) {
        SAY(l, f ? f->at : call->at, "PUE0005: the format is written here, as TEXT(\"...\")");
        if (f) NOTE(l, "to write a text as it is: TEXT(\"%%s\"), *Text");
        return "\"\"";
    }
    sb out = {0};
    sb_put(&out, "$\"");
    int next = first + 1;
    const str s = str_from(text_of(l, f->at, f->name, false));
    for (int i = 0; i < s.len; i++) {
        const char c = s.ptr[i];
        if (c == '{' || c == '}') {
            sb_putn(&out, &c, 1);
            sb_putn(&out, &c, 1);
            continue;
        }
        if (c != '%') {
            sb_putn(&out, &c, 1);
            continue;
        }
        const int from = i + 1;
        if (from < s.len && s.ptr[from] == '%') {
            sb_put(&out, "%");
            i++;
            continue;
        }
        char flags[8] = "";
        int k = from, width = 0, decimals = -1;
        for (size_t n = 0; k < s.len && strchr("-+0 #", s.ptr[k]); k++)
            if (n < sizeof flags - 1) flags[n++] = s.ptr[k];
        const bool given = k < s.len && s.ptr[k] == '*';
        for (; k < s.len && s.ptr[k] >= '0' && s.ptr[k] <= '9'; k++) width = width < 1000 ? width * 10 + s.ptr[k] - '0' : width;
        if (k < s.len && s.ptr[k] == '.')
            for (decimals = 0, k++; k < s.len && s.ptr[k] >= '0' && s.ptr[k] <= '9'; k++) decimals = decimals < 1000 ? decimals * 10 + s.ptr[k] - '0' : decimals;
        while (k < s.len && (strchr("lhzjt", s.ptr[k]) || (s.ptr[k] == 'I' && k + 2 < s.len && (k += 2)))) k++;
        const char kind = k < s.len ? s.ptr[k] : '\0';
        const str said = {s.ptr + from, (k < s.len ? k + 1 : k) - from};
        const int most = kind == 'f' || kind == 'F' ? 17 : strchr("xX", kind) ? 8 : 32;
        if (given || (k < s.len && s.ptr[k] == '*') || !kind || !strchr("dixXufFsc", kind) || strchr(flags, ' ') || strchr(flags, '#') || width > 999 || (kind != 's' && decimals > most)) {
            SAY(l, f->at, "PUE0005: the match's text has no %%" STR_FMT, STR_ARG(said));
            NOTE(l, "%s", given || kind == '*' ? "write how wide it is in the format, as %5d, or use Text.LeftPad(Width) and RightPad(Width)"
                : strchr("eEgGaA", kind) && kind ? "write %f, or its decimals, as %.2f. FString::SanitizeFloat(X) leaves out the 0s at its end"
                : kind == 'p' ? "where something is in memory is this machine's" : decimals > most ? text("write %d decimals at most", most)
                : "it has %s, %d, %f, %x, %u, %c and %%, a width as in %5d, %-5s and %02d, a sign as in %+d, and decimals as in %.2f");
            return "\"\"";
        }
        if (next >= call->args.count) {
            SAY(l, f->at, "PUE0005: the format has more values than are given");
            break;
        }
        if (!put_hole(l, &out, call->args.items[next++], said, flags, width, decimals, kind == 'F' ? 'f' : kind)) return "\"\"";
        i = k;
    }
    if (next < call->args.count) SAY(l, call->args.items[next]->at, "PUE0005: the format has no %% for this value");
    sb_put(&out, "\"");
    return out.data;
}

// `v` as LexToString writes it. NULL where it writes none
static char *lexed(const value v)
{
    const char *s = v.compound ? text("(%s)", v.s) : v.s;
    switch (v.type->kind) {
    case K_STRING: return v.s;
    case K_BOOL: return text("(%s ? \"true\" : \"false\")", wrap(v));
    case K_BYTE: case K_INT: case K_LONG: return text("$\"{%s}\"", s);
    case K_FLOAT: return text("$\"{double(%s):F6}\"", v.s);
    case K_DOUBLE: return text("$\"{%s:F6}\"", s);
    default: return NULL;
    }
}

// ---------------------------------------------------------------------------
// What a method is given

// The name of `e` where it's one of `scope`'s, NULL for anything else
static const char *named_in(const expr *e, const char *scope)
{
    return e && e->kind == E_SCOPE && str_eq_c(e->scope, scope) ? str_to_cstr(e->name) : NULL;
}

// Whether the argument at `at` says to tell cases apart: 0 no, 1 yes, -1 once an error is said. `unsaid` where it's left out
static int cased(lowering *l, const expr *call, const int at, const int unsaid)
{
    if (call->args.count <= at) return unsaid;
    const char *said = named_in(call->args.items[at], "ESearchCase");
    if (said && strcmp(said, "CaseSensitive") == 0) return 1;
    if (said && strcmp(said, "IgnoreCase") == 0) return 0;
    SAY(l, call->args.items[at]->at, "PUE0005: write ESearchCase::CaseSensitive or ESearchCase::IgnoreCase here");
    return -1;
}

// ...and whether it says to look from the end
static int from_end(lowering *l, const expr *call, const int at)
{
    if (call->args.count <= at) return 0;
    const char *said = named_in(call->args.items[at], "ESearchDir");
    if (said && strcmp(said, "FromStart") == 0) return 0;
    if (said && strcmp(said, "FromEnd") == 0) return 1;
    SAY(l, call->args.items[at]->at, "PUE0005: write ESearchDir::FromStart or ESearchDir::FromEnd here");
    return -1;
}

static bool is_literal(const value v)
{
    const size_t size = strlen(v.s);
    return v.type->kind == K_STRING && v.s[0] == '"' && strchr(v.s + 1, '"') == v.s + size - 1;
}

// `v`, a text or a name, as an FName: "None" is none, and one that is a map's key or a set's item is in small letters, as
// Unreal's names are the same in either
static char *name_of(lowering *l, const value v, const type *to)
{
    const bool key = to == &cpp_name_key;
    if (is_fname(v.type)) return key && v.type != to ? in_small(v) : v.s;
    if (is_literal(v)) return strcmp(in_small(v), "\"none\"") == 0 ? (char *)(uintptr_t)"\"\"" : key ? in_small(v) : v.s;
    own_need(l, "UnrealName(");
    return text("UnrealName(%s)", key ? in_small(v) : v.s);
}

// An FName as text
static value name_text(lowering *l, const value v)
{
    if (is_literal(v)) return (value){.s = strcmp(v.s, "\"\"") == 0 ? (char *)(uintptr_t)"\"None\"" : v.s, .type = &t_string, .simple = true, .is_constant = true};
    own_need(l, "UnrealNameText(");
    return made(text("UnrealNameText(%s)", v.s), &t_string);
}

// Whether text has the same letters in either case: a literal with none
static bool caseless(const value v)
{
    if (!is_literal(v)) return false;
    for (const char *c = v.s + 1; c[0]; c++) {
        if (c[0] == '\\' && c[1]) c++;
        else if ((c[0] >= 'a' && c[0] <= 'z') || (c[0] >= 'A' && c[0] <= 'Z')) return false;
    }
    return true;
}

// The text at `at`, one character or more
static value text_arg(lowering *l, const expr *call, const int at)
{
    return lower_as(l, call->args.items[at], &t_string);
}

// ...where a character goes too, as in InsertAt
static char *text_or_char(lowering *l, const expr *call, const int at)
{
    const value v = lower_expr(l, call->args.items[at]);
    if (v.type->kind == K_CHAR) return text("$\"{%s}\"", v.s);
    return as(l, v, &t_string, call->args.items[at]->at);
}

// `v`, worked out once where what reads it reads it twice
static value steady(lowering *l, value v, const loc at)
{
    if (v.simple || v.is_constant || v.own || v.local || is_literal(v)) return v;
    const char *name = text("purrText%d", ++l->made);
    put(l, at, "string %s = %s;", name, v.s);
    return (value){.s = (char *)(uintptr_t)name, .type = v.type, .simple = true};
}

// Where `what` is in `in`, -1 where it isn't
static char *where_in(lowering *l, const value in, const value what, const bool exact, const bool last, const char *from)
{
    const bool same_case = exact || caseless(what);
    char *a = same_case ? wrap(in) : in_small(in), *b = same_case ? what.s : in_small(what);
    if (!last && !from) return text("%s.IndexOf(%s)", a, b);
    char *found = text("%s(%s, %s, %s)", last ? "UnrealFindLast" : "UnrealFindFrom", a, b, from ? from : "-1");
    unreal_sum_need(found, &l->sums);
    return found;
}

// What a method of Unreal's writes its answer in, as FindChar's index: a name to hand the match's function, which writes
// there. One in another Actor, or in a container, is written once the function is done
typedef struct lent {
    value to;
    char *name;
    bool later;
} lent;

static bool lend(lowering *l, const expr *e, const value to, lent *out)
{
    *out = (lent){.to = to, .name = to.s};
    if (!can_change(l, e, to)) return false;
    if (!to.entity && !to.in) {
        write_to(l, to);
        return true;
    }
    out->later = true;
    out->name = text("purrText%d", ++l->made);
    put(l, e->at, "mut %s %s = %s;", type_name(l, to.type, e->at), out->name, to.s);
    return true;
}

// `made_of`, which writes in what was lent: its value, after those that are written later
static value given_back(lowering *l, const expr *call, char *made_of, const type *t, const lent *all, const int count)
{
    unreal_sum_need(made_of, &l->sums);
    bool later = false;
    for (int i = 0; i < count; i++) later |= all[i].later;
    if (!later) return made(made_of, t);
    const char *name = l->line == call ? NULL : text("purrText%d", ++l->made);
    if (name) put(l, call->at, "%s %s = %s;", type_name(l, t, call->at), name, made_of);
    else if (made_of[strlen(made_of) - 1] == ')') put(l, call->at, "%s;", made_of); // Else nothing asks for it
    for (int i = 0; i < count; i++)
        if (all[i].later) put_change(l, call->at, all[i].to, "", text(" = %s", all[i].name));
    return !name ? made("", &t_void) : (value){.s = (char *)(uintptr_t)name, .type = t, .simple = true};
}

// The argument at `at` as somewhere to write a `t`. False once an error is said
static bool lend_arg(lowering *l, const expr *call, const int at, const type *t, lent *out)
{
    const expr *e = call->args.items[at];
    if (e->kind == E_UNARY && str_eq_c(e->name, "&")) e = e->a;
    const value to = lower_place(l, e, NULL);
    if (to.type->kind == K_BAD) return false;
    if (!same(to.type, t)) {
        SAY(l, e->at, "PUE0005: this is " STR_FMT ", and " STR_FMT " goes here", STR_ARG(said_name(to.type)), STR_ARG(said_name(t)));
        return false;
    }
    return lend(l, e, to, out);
}

// ---------------------------------------------------------------------------
// FString's methods

static value text_refused(lowering *l, const expr *call, const str n)
{
    SAY(l, call->at, "PUE0002: simulated code can't call FString::" STR_FMT " this way", STR_ARG(n));
    if (str_eq_c(n, "GetCharArray") || str_eq_c(n, "GetData")) NOTE(l, "read a character as Text[Index], and go through them by for (const TCHAR C : Text)");
    else NOTE(l, "it has Len, IsEmpty, [Index], Contains, StartsWith, EndsWith, Find, FindChar, FindLastChar, Equals, Compare, MatchesWildcard, IsNumeric, ToBool, Left, Right, Mid, LeftChop, RightChop, "
        "ToUpper, ToLower, TrimStart, TrimEnd, TrimStartAndEnd, Replace, Reverse, LeftPad, RightPad, Split, ParseIntoArray, Append, AppendChar, AppendInt, Appendf, InsertAt, RemoveAt, "
        "RemoveFromStart, RemoveFromEnd, Empty and those that end in Inline, and the static Printf, FromInt, SanitizeFloat, FormatAsNumber, Join, Chr and ChrN");
    return lost(l);
}

// The methods that give a new text. NULL for another. `on`: what it's called on, which may be read twice
static char *new_text(lowering *l, const expr *call, const value on, const str n)
{
    const int args = call->args.count;
    const char *s = wrap(on);
#define ONE(name) (str_eq_c(n, name) && takes(l, call, 1, 1))
    if (str_eq_c(n, "Left") && takes(l, call, 1, 1)) return text("%s.Substring(0, %s)", s, arg(l, call, 0, &t_int));
    if (str_eq_c(n, "RightChop") || (str_eq_c(n, "Mid") && args == 1)) return takes(l, call, 1, 1) ? text("%s.Substring(%s)", s, arg(l, call, 0, &t_int)) : s ? text("%s", s) : NULL;
#undef ONE
    if ((str_eq_c(n, "Right") || str_eq_c(n, "LeftChop")) && takes(l, call, 1, 1)) {
        const value count = lower_as(l, call->args.items[0], &t_int);
        return text("%s.Substring(%s%s.length - %s)", s, str_eq_c(n, "Right") ? "" : "0, ", s, wrap(count));
    }
    char *out = NULL;
    if (str_eq_c(n, "Mid") && takes(l, call, 1, 2)) {
        const char *from = arg(l, call, 0, &t_int);
        out = text("UnrealMid(%s, %s, %s)", on.s, from, arg(l, call, 1, &t_int));
    } else if (str_eq_c(n, "ToUpper") && takes(l, call, 0, 0)) out = text("%s.ToUpper()", s);
    else if (str_eq_c(n, "ToLower") && takes(l, call, 0, 0)) out = text("%s.ToLower()", s);
    else if (str_eq_c(n, "TrimStartAndEnd") && takes(l, call, 0, 0)) out = text("%s.Trim()", s);
    else if (str_eq_c(n, "TrimStart") && takes(l, call, 0, 0)) out = text("UnrealTrimStart(%s)", on.s);
    else if (str_eq_c(n, "TrimEnd") && takes(l, call, 0, 0)) out = text("UnrealTrimEnd(%s)", on.s);
    else if (str_eq_c(n, "Reverse") && takes(l, call, 0, 0)) out = text("UnrealReverse(%s)", on.s);
    else if ((str_eq_c(n, "LeftPad") || str_eq_c(n, "RightPad")) && takes(l, call, 1, 1))
        out = text("%s.%s(%s)", s, str_eq_c(n, "RightPad") ? "PadRight" : "PadLeft", arg(l, call, 0, &t_int));
    else if (str_eq_c(n, "Replace") && takes(l, call, 2, 3)) {
        const int exact = cased(l, call, 2, 0);
        const value from = text_arg(l, call, 0);
        const char *to = text_arg(l, call, 1).s;
        if (exact > 0 || caseless(from)) out = text("%s.Replace(%s, %s)", s, from.s, to);
        else out = text("UnrealReplace(%s, %s, %s)", on.s, from.s, to);
    }
    if (out) unreal_sum_need(out, &l->sums);
    return out;
}

// Those that change the text they're called on. False for another
static bool text_change(lowering *l, const expr *given, const value on, const str n, value *gives)
{
    static const struct {
        const char *name, *as;
    } inlines[] = {
        {"ToUpperInline", "ToUpper"}, {"ToLowerInline", "ToLower"}, {"TrimStartInline", "TrimStart"}, {"TrimEndInline", "TrimEnd"}, {"TrimStartAndEndInline", "TrimStartAndEnd"},
        {"LeftInline", "Left"}, {"RightInline", "Right"}, {"MidInline", "Mid"}, {"LeftChopInline", "LeftChop"}, {"RightChopInline", "RightChop"}, {"ReverseString", "Reverse"},
    };
    expr *call = NEW(expr); // Without how its room shrinks, which is Unreal's
    *call = *given;
    if (call->args.count && named_in(call->args.items[call->args.count - 1], "EAllowShrinking")) call->args.count--;
    const int args = call->args.count;
    const expr *e = given->a->a;
    value in = on; // It, as a change of it reads it
    in.s = on.entity ? text("purrOther.%s", on.path) : on.s;
    const bool line = l->line == given;
    *gives = made("", &t_void);
    if ((str_eq_c(n, "Reserve") && args == 1) || (str_eq_c(n, "Shrink") && !args)) { // As for an array
        room_asked(l, call);
        because(l, keeps_room);
        return true;
    }
#define CHANGES() (can_change(l, e, on) || (*gives = lost(l), false))
#define SETS(...)                                                              \
    do {                                                                       \
        char *it = text(__VA_ARGS__);                                          \
        unreal_sum_need(it, &l->sums);                                         \
        put_change(l, call->at, on, "", it);                                   \
        return true;                                                           \
    } while (0)
    for (size_t i = 0; i < sizeof inlines / sizeof *inlines; i++) {
        if (!str_eq_c(n, inlines[i].name)) continue;
        if (!CHANGES()) return true;
        const char *it = new_text(l, call, in, str_from(inlines[i].as));
        if (it) put_change(l, call->at, on, "", text(" = %s", it));
        return true;
    }
    if ((str_eq_c(n, "Empty") || str_eq_c(n, "Reset")) && args <= 1) {
        if (!CHANGES()) return true;
        room_asked(l, call);
        put_change(l, call->at, on, "", " = \"\"");
        return true;
    }
    if ((str_eq_c(n, "Append") || str_eq_c(n, "AppendChar") || str_eq_c(n, "AppendInt")) && args == 1) {
        if (!CHANGES()) return true;
        char *more = str_eq_c(n, "AppendInt") ? text("$\"{%s}\"", arg(l, call, 0, &t_int)) : text_or_char(l, call, 0);
        put_change(l, call->at, on, "", text(" += %s", settled(l, on, more, &t_string, false, call->at)));
        if (!line) *gives = on;
        return true;
    }
    if (str_eq_c(n, "Appendf")) {
        if (CHANGES()) put_change(l, call->at, on, "", text(" += %s", settled(l, on, format(l, call, 0), &t_string, false, call->at)));
        return true;
    }
    if (str_eq_c(n, "InsertAt") && args == 2) {
        if (!CHANGES()) return true;
        const char *at = settled(l, on, arg(l, call, 0, &t_int), &t_int, false, call->at), *what = settled(l, on, text_or_char(l, call, 1), &t_string, false, call->at);
        SETS(" = %s.Insert(%s, %s)", wrap(in), at, what);
    }
    if (str_eq_c(n, "RemoveAt") && args >= 1 && args <= 2) {
        if (!CHANGES()) return true;
        const char *at = settled(l, on, arg(l, call, 0, &t_int), &t_int, false, call->at), *count = args == 2 ? settled(l, on, arg(l, call, 1, &t_int), &t_int, false, call->at) : "1";
        SETS(" = UnrealRemoveAt(%s, %s, %s)", in.s, at, count);
    }
    const bool start = str_eq_c(n, "RemoveFromStart"), replaces = str_eq_c(n, "ReplaceInline");
    if (((start || str_eq_c(n, "RemoveFromEnd")) && args >= 1 && args <= 2) || (replaces && args >= 2 && args <= 3)) {
        const int exact = cased(l, call, 1 + replaces, 0);
        const char *from = text_arg(l, call, 0).s, *to = replaces ? text_arg(l, call, 1).s : NULL;
        lent it;
        if (exact < 0 || !lend(l, e, on, &it)) return *gives = lost(l), true;
        char *made_of = replaces ? text("UnrealReplaceIn(%s, %s, %s, %s)", it.name, from, to, exact ? "true" : "false")
            : text("%s(%s, %s, %s)", start ? "UnrealRemoveFromStart" : "UnrealRemoveFromEnd", it.name, from, exact ? "true" : "false");
        *gives = given_back(l, given, made_of, replaces ? &t_int : &t_bool, &it, 1);
        return true;
    }
#undef CHANGES
#undef SETS
    return false;
}

// What an FName is asked
static value name_call(lowering *l, const expr *call, const value on, const str n)
{
    const int args = call->args.count;
    if (str_eq_c(n, "ToString") && !args) return name_text(l, on);
    if ((str_eq_c(n, "ToString") || str_eq_c(n, "AppendString")) && args == 1) {
        const value out = lower_expr(l, call->args.items[0]);
        if (out.type->kind != K_STRING || is_fname(out.type)) {
            if (out.type->kind != K_BAD) SAY(l, call->at, "PUE0005: " STR_FMT " fills an FString, and this is " STR_FMT, STR_ARG(n), STR_ARG(said_name(out.type)));
            return lost(l);
        }
        if (!can_change(l, call->args.items[0], out)) return lost(l);
        put_change(l, call->at, out, "", text(" %s %s", str_eq_c(n, "ToString") ? "=" : "+=", name_text(l, on).s));
        return made("", &t_void);
    }
    if (str_eq_c(n, "IsNone") && takes(l, call, 0, 0)) return (value){.s = text("%s.length == 0", wrap(on)), .type = &t_bool, .compound = true};
    if (str_eq_c(n, "IsValid") && takes(l, call, 0, 0)) return (value){.s = "true", .type = &t_bool, .simple = true, .is_constant = true};
    if (str_eq_c(n, "GetStringLength") && takes(l, call, 0, 0)) return (value){.s = text("%s.length", wrap(name_text(l, on))), .type = &t_int};
    if (str_eq_c(n, "IsEqual") && args >= 1 && args <= 2) {
        const char *said = args == 2 ? named_in(call->args.items[1], "ENameCase") : "IgnoreCase";
        if (!said || (strcmp(said, "CaseSensitive") != 0 && strcmp(said, "IgnoreCase") != 0)) {
            SAY(l, call->args.items[1]->at, "PUE0005: write ENameCase::IgnoreCase or ENameCase::CaseSensitive here");
            return lost(l);
        }
        const value with = lower_as(l, call->args.items[0], &t_name);
        const bool exact = strcmp(said, "CaseSensitive") == 0;
        return made(text("(%s == %s)", exact ? on.s : in_small(on), exact ? with.s : in_small(with)), &t_bool);
    }
    if ((str_eq_c(n, "Compare") || str_eq_c(n, "LexicalLess")) && takes(l, call, 1, 1)) {
        const char *order = text("%s.CompareTo(%s)", in_small(name_text(l, on)), in_small(name_text(l, lower_as(l, call->args.items[0], &t_name))));
        return str_eq_c(n, "Compare") ? made((char *)(uintptr_t)order, &t_int) : made(text("(%s < 0)", order), &t_bool);
    }
    SAY(l, call->at, "PUE0002: simulated code can't call FName::" STR_FMT, STR_ARG(n));
    NOTE(l, "%s", str_eq_c(n, "FastLess") || str_eq_c(n, "CompareIndexes") ? "its order is another on each machine: write LexicalLess, which goes by the letters"
        : "an FName has ToString, IsNone, IsEqual, Compare and LexicalLess, and == and !=. The rest is its text's: Name.ToString().Contains(TEXT(\"Boss\"))");
    return lost(l);
}

static value text_call(lowering *l, const expr *call, value on, const str n)
{
    if (is_fname(on.type)) return name_call(l, call, on, n);
    const int args = call->args.count;
    if (str_eq_c(n, "Len") && takes(l, call, 0, 0)) return (value){.s = text("%s.length", wrap(on)), .type = &t_int, .simple = on.simple};
    if (str_eq_c(n, "IsEmpty") && takes(l, call, 0, 0)) return (value){.s = text("%s.length == 0", wrap(on)), .type = &t_bool, .compound = true};
    value gives;
    if (text_change(l, call, on, n, &gives)) return gives;
    char *out = NULL;
    const type *t = &t_bool;
    if (str_eq_c(n, "Right") || str_eq_c(n, "LeftChop") || str_eq_c(n, "Split")) on = steady(l, on, call->at);
    if (str_eq_c(n, "IsNumeric") && takes(l, call, 0, 0)) out = text("UnrealIsNumeric(%s)", on.s);
    else if (str_eq_c(n, "MatchesWildcard") && takes(l, call, 1, 2)) {
        const int exact = cased(l, call, 1, 0);
        if (exact < 0) return lost(l);
        const value what = text_arg(l, call, 0);
        const bool same_case = exact || caseless(what);
        out = text("UnrealMatchesWildcard(%s, %s)", same_case ? on.s : in_small(on), same_case ? what.s : in_small(what));
    }
    else if (str_eq_c(n, "ToBool") && takes(l, call, 0, 0)) out = text("UnrealToBool(%s)", on.s);
    else if (str_eq_c(n, "IsValidIndex") && takes(l, call, 1, 1)) out = text("UnrealIsValidIndex(%s, %s)", on.s, arg(l, call, 0, &t_int));
    else if (str_eq_c(n, "Contains") && takes(l, call, 1, 3)) {
        const int exact = cased(l, call, 1, 0);
        if (exact < 0 || from_end(l, call, 2) < 0) return lost(l);
        const value what = text_arg(l, call, 0);
        const bool same_case = exact || caseless(what);
        out = text("%s.Contains(%s)", same_case ? wrap(on) : in_small(on), same_case ? what.s : in_small(what));
    } else if ((str_eq_c(n, "StartsWith") || str_eq_c(n, "EndsWith")) && takes(l, call, 1, 2)) {
        const int exact = cased(l, call, 1, 0);
        if (exact < 0) return lost(l);
        const value what = text_arg(l, call, 0);
        if (is_literal(what) && what.s[1] != '"' && (exact || caseless(what))) out = text("%s." STR_FMT "(%s)", wrap(on), STR_ARG(n), what.s);
        else out = text("Unreal" STR_FMT "(%s, %s, %s)", STR_ARG(n), on.s, what.s, exact ? "true" : "false");
    } else if (str_eq_c(n, "Equals") && takes(l, call, 1, 2)) {
        const int exact = cased(l, call, 1, 1);
        if (exact < 0) return lost(l);
        const value what = text_arg(l, call, 0);
        out = text("(%s == %s)", exact ? on.s : in_small(on), exact ? what.s : in_small(what));
    } else if (str_eq_c(n, "Compare") && takes(l, call, 1, 2)) {
        const int exact = cased(l, call, 1, 1);
        if (exact < 0) return lost(l);
        const value what = text_arg(l, call, 0);
        out = text("%s.CompareTo(%s)", exact ? wrap(on) : in_small(on), exact ? what.s : in_small(what));
        t = &t_int;
    } else if (str_eq_c(n, "Find") && takes(l, call, 1, 4)) {
        const int exact = cased(l, call, 1, 0), last = from_end(l, call, 2);
        if (exact < 0 || last < 0) return lost(l);
        const value what = text_arg(l, call, 0);
        out = where_in(l, on, what, exact, last, args == 4 ? arg(l, call, 3, &t_int) : NULL);
        t = &t_int;
    } else if ((str_eq_c(n, "FindChar") || str_eq_c(n, "FindLastChar")) && takes(l, call, 2, 2)) {
        const char *c = arg(l, call, 0, &t_char);
        lent at;
        if (!lend_arg(l, call, 1, &t_int, &at)) return lost(l);
        return given_back(l, call, text("Unreal" STR_FMT "(%s, %s, %s)", STR_ARG(n), on.s, c, at.name), &t_bool, &at, 1);
    } else if (str_eq_c(n, "Split") && takes(l, call, 3, 5)) {
        const int exact = cased(l, call, 3, 0), last = from_end(l, call, 4);
        if (exact < 0 || last < 0) return lost(l);
        const value by = steady(l, text_arg(l, call, 0), call->at);
        lent sides[2];
        int count = 0;
        const bool left = call->args.items[1]->kind != E_NULL, right = call->args.items[2]->kind != E_NULL;
        if (left && !lend_arg(l, call, 1, &t_string, &sides[count++])) return lost(l);
        if (right && !lend_arg(l, call, 2, &t_string, &sides[count++])) return lost(l);
        const char *at = where_in(l, on, by, exact, last, NULL);
        if (left && right) out = text("UnrealSplit(%s, %s, %s.length, %s, %s)", on.s, at, by.s, sides[0].name, sides[1].name);
        else if (left) out = text("UnrealSplitLeft(%s, %s, %s)", on.s, at, sides[0].name);
        else if (right) out = text("UnrealSplitRight(%s, %s, %s.length, %s)", on.s, at, by.s, sides[0].name);
        else out = text("(%s >= 0)", at);
        return given_back(l, call, out, &t_bool, sides, count);
    } else if (str_eq_c(n, "ParseIntoArray") && takes(l, call, 2, 3)) {
        const char *by = text_arg(l, call, 1).s, *cull = args == 3 ? arg(l, call, 2, &t_bool) : "true";
        type *list = NEW(type);
        *list = (type){.kind = K_LIST, .item = &t_string, .name = str_from("TArray<FString>")};
        lent into;
        if (!lend_arg(l, call, 0, list, &into)) return lost(l);
        return given_back(l, call, text("UnrealParseIntoArray(%s, %s, %s, %s)", on.s, by, cull, into.name), &t_int, &into, 1);
    } else {
        const char *it = new_text(l, call, on, n);
        if (!it) return text_refused(l, call, n);
        return made(text("%s", it), &t_string);
    }
    unreal_sum_need(out, &l->sums);
    return made(out, t);
}

// ---------------------------------------------------------------------------
// What isn't called on a text

static value text_static(lowering *l, const expr *call, const str n)
{
    if (str_eq_c(n, "Printf")) return made(format(l, call, 0), &t_string);
    if (str_eq_c(n, "FromInt") && takes(l, call, 1, 1)) return made(text("$\"{%s}\"", hole_of(lower_as(l, call->args.items[0], &t_int))), &t_string);
    if (str_eq_c(n, "FormatAsNumber") && takes(l, call, 1, 1)) return made(text("$\"{%s:N0}\"", hole_of(lower_as(l, call->args.items[0], &t_int))), &t_string);
    if (str_eq_c(n, "Chr") && takes(l, call, 1, 1)) return made(text("$\"{%s}\"", hole_of(lower_as(l, call->args.items[0], &t_char))), &t_string);
    if (str_eq_c(n, "SanitizeFloat") && takes(l, call, 1, 2)) {
        const expr *digits = call->args.count == 2 ? call->args.items[1] : NULL;
        const long least = !digits ? 1 : digits->kind == E_NUMBER ? strtol(str_to_cstr(digits->name), NULL, 0) : -1;
        if (least < 0 || least > 6) {
            SAY(l, digits->at, "PUE0005: write how many decimals it has at least here, 0 to 6");
            return lost(l);
        }
        value x = lower_expr(l, call->args.items[0]);
        x = made(x.type->kind == K_FLOAT ? text("double(%s)", x.s) : as(l, x, &t_double, call->args.items[0]->at), &t_double); // Unreal writes a float's digits as a double's
        return made(text("$\"{%s:0%s%.*s%.*s}\"", hole_of(x), ".", (int)least, "000000", (int)(6 - least), "######"), &t_string);
    }
    char *out = NULL;
    if (str_eq_c(n, "ChrN") && takes(l, call, 2, 2)) {
        const char *count = arg(l, call, 0, &t_int);
        out = text("$\"{%s}\".Repeat(%s)", hole_of(lower_as(l, call->args.items[1], &t_char)), count);
    } else if (str_eq_c(n, "Join") && takes(l, call, 2, 2)) {
        const value of = lower_expr(l, call->args.items[0]);
        if (of.type->kind == K_BAD) return lost(l);
        if (of.type->kind != K_LIST || of.type->item->kind != K_STRING) {
            SAY(l, call->args.items[0]->at, "PUE0005: FString::Join joins a TArray<FString>");
            return lost(l);
        }
        out = text("UnrealJoin(%s, %s)", of.s, text_arg(l, call, 1).s);
    }
    if (!out) return text_refused(l, call, n);
    unreal_sum_need(out, &l->sums);
    return made(out, &t_string);
}

static const type t_texts = {.kind = K_LIST, .item = &t_string, .name = {"TArray<FString>", 15}};

// FCString::Atoi(*Text) and the rest, FChar::IsDigit(C), and what only Blueprint's String nodes do. False for another
static bool plain_text_call(lowering *l, const expr *call, const str of, const str n, value *v)
{
    static const struct {
        const char *of, *name, *form, *takes; // Each argument a letter: s text, c a character, b, i, f
        const type *gives;
        const char *rest[3]; // What the last of them are where they're left out
    } calls[] = {
        {"FCString", "Atoi", "UnrealAtoi($0)", "s", &t_int, {0}}, {"FCString", "Atoi64", "UnrealAtoi64($0)", "s", &t_long, {0}},
        {"FCString", "Atof", "float(UnrealAtod($0))", "s", &t_float, {0}}, {"FCString", "Atod", "UnrealAtod($0)", "s", &t_double, {0}},
        {"FCString", "IsNumeric", "UnrealIsNumeric($0)", "s", &t_bool, {0}}, {"FCString", "Strlen", "($0).length", "s", &t_int, {0}},
        {"FCString", "ToBool", "UnrealToBool($0)", "s", &t_bool, {0}},
        {"FCString", "Strcmp", "($0).CompareTo($1)", "ss", &t_int, {0}}, {"FCString", "Stricmp", "($0).ToLower().CompareTo(($1).ToLower())", "ss", &t_int, {0}},
        {"FChar", "IsDigit", "UnrealIsDigit($0)", "c", &t_bool, {0}}, {"FChar", "IsAlpha", "UnrealIsAlpha($0)", "c", &t_bool, {0}},
        {"FChar", "IsAlnum", "UnrealIsAlnum($0)", "c", &t_bool, {0}}, {"FChar", "IsUpper", "UnrealIsUpper($0)", "c", &t_bool, {0}},
        {"FChar", "IsLower", "UnrealIsLower($0)", "c", &t_bool, {0}}, {"FChar", "IsWhitespace", "UnrealIsWhitespace($0)", "c", &t_bool, {0}},
        {"FChar", "IsPunct", "UnrealIsPunct($0)", "c", &t_bool, {0}}, {"FChar", "IsHexDigit", "UnrealIsHexDigit($0)", "c", &t_bool, {0}},
        {"FChar", "ToUpper", "UnrealToUpper($0)", "c", &t_char, {0}}, {"FChar", "ToLower", "UnrealToLower($0)", "c", &t_char, {0}},
        {"FChar", "ConvertCharDigitToInt", "(($0) - '0')", "c", &t_int, {0}},
        {"UKismetStringLibrary", "FindSubstring", "UnrealFindSubstring($0, $1, $2, $3, $4)", "ssbbi", &t_int, {"false", "false", "-1"}},
        {"UKismetStringLibrary", "Contains", "(UnrealFindSubstring($0, $1, $2, $3, -1) >= 0)", "ssbb", &t_bool, {"false", "false"}},
        {"UKismetStringLibrary", "ParseIntoArray", "UnrealParsed($0, $1, $2)", "ssb", &t_texts, {"\" \"", "true"}},
        {"UKismetStringLibrary", "GetCharacterArrayFromString", "UnrealCharacters($0)", "s", &t_texts, {0}},
        {"UKismetStringLibrary", "TimeSecondsToString", "UnrealTimeText($0)", "f", &t_string, {0}},
    };
    if (!str_eq_c(of, "FCString") && !str_eq_c(of, "FChar") && !str_eq_c(of, "UKismetStringLibrary")) return false;
    for (size_t i = 0; i < sizeof calls / sizeof *calls; i++) {
        if (!str_eq_c(of, calls[i].of) || !str_eq_c(n, calls[i].name)) continue;
        const int most = (int)strlen(calls[i].takes);
        int least = most;
        for (size_t k = 0; k < sizeof calls[i].rest / sizeof *calls[i].rest; k++) least -= calls[i].rest[k] != NULL;
        if (!takes(l, call, least, most)) return *v = lost(l), true;
        const char *given[5] = {"", "", "", "", ""};
        for (int k = 0; k < most; k++) {
            const char c = calls[i].takes[k];
            given[k] = k >= call->args.count ? calls[i].rest[k - least] : arg(l, call, k, c == 's' ? &t_string : c == 'c' ? &t_char : c == 'b' ? &t_bool : c == 'i' ? &t_int : &t_float);
        }
        sb out = {0};
        for (const char *at = calls[i].form; *at; at++) {
            if (*at != '$') sb_printf(&out, "%c", *at);
            else sb_put(&out, given[*++at - '0']);
        }
        unreal_sum_need(calls[i].form, &l->sums);
        return *v = made(out.data, calls[i].gives), true;
    }
    SAY(l, call->at, "PUE0002: simulated code can't call " STR_FMT "::" STR_FMT, STR_ARG(of), STR_ARG(n));
    NOTE(l, "%s", str_eq_c(of, "FChar") ? "it has IsDigit, IsAlpha, IsAlnum, IsUpper, IsLower, IsWhitespace, IsPunct, IsHexDigit, ToUpper, ToLower and ConvertCharDigitToInt"
        : str_eq_c(of, "UKismetStringLibrary") ? "call FString's own, as Text.ToUpper(). Those Blueprint alone has are FindSubstring, Contains, ParseIntoArray, GetCharacterArrayFromString and TimeSecondsToString"
        : "it has Atoi, Atoi64, Atof, Atod, IsNumeric, ToBool, Strlen, Strcmp and Stricmp. The rest is FString's, as Text.Find(TEXT(\",\"))");
    return *v = lost(l), true;
}

// LexToString(Hp), LexFromString(Hp, *Text), LexTryParseString(Hp, *Text). False for another
static bool lex_call(lowering *l, const expr *call, const str n, value *v)
{
    if (str_eq_c(n, "LexToString")) {
        if (!takes(l, call, 1, 1)) return *v = lost(l), true;
        const value x = lower_expr(l, call->args.items[0]);
        char *s = x.type->kind == K_BAD ? NULL : lexed(is_fname(x.type) ? name_text(l, x) : x);
        if (!s && x.type->kind != K_BAD) {
            SAY(l, call->at, "PUE0005: LexToString writes a number, a bool or text, and this is " STR_FMT, STR_ARG(said_name(x.type)));
            NOTE(l, "write %s", x.type->kind == K_ENUM ? "UEnum::GetValueAsString(Mode)" : "FString::Printf(TEXT(\"...\"), ...)");
        }
        return *v = s ? made(s, &t_string) : lost(l), true;
    }
    const bool tries = str_eq_c(n, "LexTryParseString");
    if (!tries && !str_eq_c(n, "LexFromString")) return false;
    if (!takes(l, call, 2, 2)) return *v = lost(l), true;
    const value to = lower_expr(l, call->args.items[0]);
    const type *t = to.type;
    const char *reads = t->kind == K_BOOL ? "UnrealToBool" : t->kind == K_INT ? "UnrealAtoi" : t->kind == K_BYTE ? "UnrealAtoi" : t->kind == K_LONG ? "UnrealAtoi64"
        : t->kind == K_FLOAT || t->kind == K_DOUBLE ? "UnrealAtod" : NULL;
    if (!reads) {
        if (t->kind != K_BAD) SAY(l, call->args.items[0]->at, "PUE0005: " STR_FMT " reads a number or a bool, and this is " STR_FMT, STR_ARG(n), STR_ARG(said_name(t)));
        return *v = lost(l), true;
    }
    if (!can_change(l, call->args.items[0], to)) return *v = lost(l), true;
    const value from = steady(l, text_arg(l, call, 1), call->at);
    char *it = text("%s(%s)", reads, from.s);
    unreal_sum_need(it, &l->sums);
    if (t->kind == K_BYTE || t->kind == K_FLOAT) it = text("%s(%s)", type_name(l, t, call->at), it);
    put_change(l, call->at, to, "", text(" = %s", it));
    *v = made("", &t_void);
    if (!tries || l->line == call) return true;
    if (t->kind == K_BOOL) *v = made("true", &t_bool);
    else {
        unreal_sum_need("UnrealSaysZero(", &l->sums);
        *v = made(text("(%s != 0 || UnrealSaysZero(%s))", to.s, from.s), &t_bool);
    }
    return true;
}

// Text[Index]
static value char_at(lowering *l, const value of, const expr *e)
{
    return made(text("%s[%s]", wrap(of), lower_as(l, e->b, &t_int).s), &t_char);
}
