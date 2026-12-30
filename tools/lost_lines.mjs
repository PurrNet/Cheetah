// What the front ends' tests of lost lines share (web/tests, godot/tests, compiler/csharp/lost_lines, compiler/unreal/lost_lines). Each
// breaks its lowerer on purpose, by edits of a copy of its source, lowers a game with it, and holds purrc to the rule:
// a line of the game that the match would be without is PUR0001 at that line, and one written as Purr that doesn't
// compile is PUR0002 there. The game's own comments say which break does what to a line: `// lost: early, skips`.

import { spawnSync } from 'node:child_process';
import { basename } from 'node:path';

/** `text` with each edit's words replaced. An edit that isn't there exactly once fails: the lowerer has changed, and so must the test. */
export function broken(text, edits, what) {
    for (const [from, to] of edits) {
        const times = text.split(from).length - 1;
        if (times !== 1) throw new Error(`${what} breaks the lowerer at \`${from}\`, which is there ${times} times. Name another place in the test.`);
        text = text.replace(from, () => to);
    }
    return text;
}

/** The lines the game's comments say `name` loses and spoils, as `PUR0001 gate.ts:12`, or `gate.ts:12:9` where one says a column (`one_side:9`). */
export function expected(sources, name) {
    const all = [];
    for (const [file, text] of sources) {
        text.split(/\r?\n/).forEach((line, i) => {
            for (const [word, code] of [['lost', 'PUR0001'], ['wrong', 'PUR0002']]) {
                const names = new RegExp(`(?://|#) ?${word}: ([\\w:, ]+)`).exec(line)?.[1].split(',').map(n => n.trim().split(':')) ?? [];
                for (const [of, column] of names) {
                    if (of === name) all.push(`${code} ${basename(file)}:${i + 1}${column ? `:${column}` : ''}`);
                }
            }
        });
    }
    return all.sort();
}

/** What purrc (or purr, which has one) says of a game whose map is beside it: each error's code and place, and its text. */
export function said(program, given) {
    const { stderr, error } = spawnSync(program, [...given, '--messages', 'json'], { encoding: 'utf8', timeout: 60000, maxBuffer: 1 << 28 });
    if (error) throw error;
    const events = stderr.split(/\r?\n/).filter(l => l.startsWith('{')).map(l => JSON.parse(l)).filter(e => e.event === 'message' && e.severity === 'error');
    return { places: events.map(e => `${e.code ?? 'no code'} ${basename(e.file ?? '')}:${e.line}:${e.column}`).sort(), stderr };
}

let failed = 0;

/** Holds one break to what the game's comments say of it, and the lowerer as it is to nothing at all. */
export function check(front, name, want, { places, stderr }) {
    // A place is held to its column where the comments say one of that line
    const asked = new Set(want);
    places = places.map(p => asked.has(p) ? p : p.replace(/:\d+$/, '')).sort();
    const ok = JSON.stringify(want) === JSON.stringify(places) && (name === 'nothing' ? !want.length : want.length > 0);
    console.log(`${ok ? 'ok: ' : 'FAILED: '}${front}, ${name} broken: ${want.length ? want.join(', ') : 'no error'}`);
    if (ok) return;
    failed++;
    console.log(`  purrc said: ${places.join(', ') || 'nothing'}\n${stderr}`);
}

/** Ends the test. */
export function done() {
    process.exit(failed ? 1 : 0);
}
