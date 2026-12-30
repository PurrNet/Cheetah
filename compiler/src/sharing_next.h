#pragma once
// TEMP until T1's sharing.h has these
#include "find.h"
#include "sharing.h"
typedef struct looking { const sharing_found *found; const decl *code; loc at; const stmt *l; bool is; bool puts; } looking;
static inline void look(looking *k, loc at)
{
    int n; const sharing_turn *t = sharing_turns(k->found, k->code, at, &n);
    for (int i = 0; i < n; i++) {
        const bool me = t[i].local.line == k->at.line && t[i].local.col == k->at.col && t[i].local.file == k->at.file;
        k->is |= me && t[i].kind != SHARING_TAKES;
        k->puts |= me && t[i].kind == SHARING_PUTS;
    }
    if (!k->l) return;
    const sharing_is is = sharing_binds(k->found, k->code, k->l, at);
    k->is |= is == SHARING_NAME || is == SHARING_EITHER;
}
static inline void look_expr(const expr *e, void *with) { look(with, e->at); }
static inline void look_stmt(const stmt *s, void *with) { look(with, s->at); }
static inline bool sharing_follows(const sharing_found *found, const decl *code, const stmt *l)
{
    const sharing_is is = sharing_binds(found, code, l, l->at);
    if (is == SHARING_NAME || is == SHARING_EITHER) return true;
    looking k = {found, code, l->at, l, false, false};
    if (code->body) each_in_stmt(code->body, &(each_in){look_expr, look_stmt, &k});
    return k.is;
}
static inline bool sharing_param_follows(const sharing_found *found, const decl *code, int index)
{
    looking k = {found, code, code->params.items[index].at, NULL, false, false};
    if (code->body) each_in_stmt(code->body, &(each_in){look_expr, look_stmt, &k});
    return k.puts;
}
static inline bool sharing_param(const sharing_found *found, const decl *code, int index, int depth) { (void)found; (void)code; (void)index; (void)depth; return false; }
