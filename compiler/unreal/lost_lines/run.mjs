// No line of simulated C++ is lost without a word: a purr whose lowerer is broken on purpose, a way at a time, lowers
// Gate.cpp, and purrc says which line the match would be without (tools/lost_lines.mjs).
//
//   node compiler/unreal/lost_lines/run.mjs --write <lower.c>              the lowerer with every break in it, each done
//                                                                          where PURR_BREAK is its name (compiler/cli/CMakeLists.txt)
//   node compiler/unreal/lost_lines/run.mjs --purr <that purr> --purrc <purrc> --work <folder>

import { spawnSync } from 'node:child_process';
import { mkdirSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { dirname, join, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';
import { broken, check, done, expected, said } from '../../../tools/lost_lines.mjs';

const here = dirname(fileURLToPath(import.meta.url));
const args = new Map();
for (let i = 2; i < process.argv.length; i += 2) args.set(process.argv[i], resolve(process.argv[i + 1]));

// Each: what is wrong with the lowerer, as an edit of lower.c
const breaks = {
    // A kind of statement that is given up on, with no error said: a line of its own, and with all that's in it
    early: ['    case S_WHILE: {', '    case S_WHILE: {\n        if (broken("early")) return;'],
    // A list of statements that isn't gone through whole
    skips: ['        const stmt *s = block->list.items[i];\n        l->block = block;', '        if (!i && block->list.count == 2 && broken("skips")) continue;\n        const stmt *s = block->list.items[i];\n        l->block = block;'],
    // A part of a statement that is left out of it
    half: ['        if (s->other) {\n            put(l, (loc){0}, "else");', '        if (s->other && !broken("half")) {\n            put(l, (loc){0}, "else");'],
    // An expression that comes to nothing, and nobody said why
    refused: ['static void lower_expr_stmt(lowering *l, const expr *e)\n{', 'static void lower_expr_stmt(lowering *l, const expr *e)\n{\n    if (e->kind == E_CALL && broken("refused")) return;'],
    // ...inside a line, as static_cast<uint16> once was
    gives_up: ['    const value v = lower_expr(l, e->a);\n    if (!e->type) return lost(l);', '    const value v = lower_expr(l, e->a);\n    if (!e->type || broken("gives_up")) return lost(l);'],
    // A side of an && that is worked out and then left out of the line, with a call in it that does something
    one_side: ['    const value b = lower_expr(l, e->b);\n    if (!put_any(l, had)) {\n        l->depth--;\n', '    const value b = lower_expr(l, e->b);\n    if (!put_any(l, had)) {\n        l->depth--;\n        if (and && broken("one_side")) return a;\n'],
    // ...only the second time the line is written: a lambda called twice, a method that two classes have
    again: ['    const value b = lower_expr(l, e->b);\n    if (!put_any(l, had)) {\n', '    const value b = lower_expr(l, e->b);\n    static VEC(const expr *) written;\n    bool before = false;\n    for (int i = 0; i < written.count; i++) before |= written.items[i] == e;\n    if (l->said) vec_push(written, e);\n    if (before && and && broken("again")) return a;\n    if (!put_any(l, had)) {\n'],
    // Purr that doesn't compile
    misnames: ['{"Clamp", "Clamp"}, {"Abs", "Abs"}};\n    const int args', '{"Clamp", "Clamp"}, {"Abs", broken("misnames") ? "Abz" : "Abs"}};\n    const int args'],
};

if (args.has('--write')) {
    let text = readFileSync(join(here, '..', 'lower.c'), 'utf8').replace(/\r\n/g, '\n');
    text = broken(text, Object.values(breaks), 'the test');
    text = broken(text, [['    static const named any[] = {{"Max", "Max"}', '    const named any[] = {{"Max", "Max"}'],
        ['#include "cpp.h"\n', '#include "cpp.h"\n#include <stdlib.h>\n\nstatic bool broken(const char *name)\n{\n    const char *is = getenv("PURR_BREAK");\n    return is && strcmp(is, name) == 0;\n}\n']], 'the test');
    mkdirSync(dirname(args.get('--write')), { recursive: true });
    writeFileSync(args.get('--write'), text);
    process.exit(0);
}

const sources = ['Gate.h', 'Gate.cpp'].map((file) => [file, readFileSync(join(here, file), 'utf8')]);
const purr = args.get('--purr'), purrc = args.get('--purrc'), work = args.get('--work');
for (const name of ['nothing', ...Object.keys(breaks)]) {
    const out = join(work, name);
    rmSync(out, { recursive: true, force: true });
    mkdirSync(out, { recursive: true });
    const lowered = spawnSync(purr, ['unreal', here, '-o', out, '--title', 'Gate'], { encoding: 'utf8', env: { ...process.env, PURR_BREAK: name } });
    if (lowered.error || lowered.status !== 0) throw lowered.error ?? new Error(`${name}: purr unreal ended with ${lowered.status}\n${lowered.stderr}`);
    check("Unreal's C++", name, expected(sources, name), said(purrc, ['--schedule', join(out, 'game.purr'), '--packages', join(here, '..', '..', '..', 'packages')]));
}
done();
