// No line of simulated TypeScript is lost without a word: the lowering is broken on purpose, a way at a time, and purrc
// says which line of web/tests/lost_lines the match would be without (tools/lost_lines.mjs).
//
//   node web/tests/lost_lines.mjs --purr <an installed purr>
//   node web/tests/lost_lines.mjs --purrc build/sanitize/bin/purrc

import { cpSync, mkdirSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { fileURLToPath, pathToFileURL } from 'node:url';
import { broken, check, done, expected, said } from '../../tools/lost_lines.mjs';

const web = resolve(fileURLToPath(new URL('..', import.meta.url)));
const [by, program] = process.argv.slice(2);
if (!['--purr', '--purrc'].includes(by) || !program) throw new Error('lost_lines.mjs --purr <an installed purr>, or --purrc <purrc>');
const game = join(web, 'tests', 'lost_lines'), source = join(game, 'src', 'gate.ts');
const out = join(web, 'tests', '.out', 'lost_lines');
const sources = [[source, readFileSync(source, 'utf8')]];

// Each: what is wrong with the lowering, as edits of dist/lower/code.js
const breaks = {
    nothing: [],
    // A kind of statement that is given up on, with no error said: a line of its own, and with all that's in it
    early: [['if (ts.isWhileStatement(node)) {', 'if (ts.isWhileStatement(node)) { return;']],
    // A list of statements that isn't gone through whole
    skips: [['for (const s of node.statements)', 'for (const s of node.statements.length > 1 ? node.statements.slice(1) : node.statements)']],
    // A part of a statement that is left out of it
    half: [['            if (node.elseStatement) {\n                this.out.line(indent, "else"', '            if (false) {\n                this.out.line(indent, "else"']],
    // A refusal whose error nobody said
    refused: [['    expressionStatement(e, node, indent) {', '    expressionStatement(e, node, indent) {\n        if (ts.isCallExpression(e)) throw new Refused("");']],
    // A side of an `&&` that is worked out and then left out of the line, with a call in it that does something
    one_side: [['const both = joined(this.condition(at.left), at.operatorToken.getText(), this.condition(at.right), BOOL);',
        'const left = this.condition(at.left), right = this.condition(at.right), op = at.operatorToken.getText();\n            const both = op === "&&" ? left : joined(left, op, right, BOOL);']],
    // Purr that doesn't compile
    misnames: [['abs: { purr: "Math.Abs"', 'abs: { purr: "Math.Abz"']],
};

rmSync(out, { recursive: true, force: true });
for (const [name, edits] of Object.entries(breaks)) {
    const folder = join(out, name);
    cpSync(join(web, 'packages', 'vite', 'dist'), join(folder, 'dist'), { recursive: true });
    writeFileSync(join(folder, 'package.json'), '{ "type": "module" }');
    const code = join(folder, 'dist', 'lower', 'code.js');
    writeFileSync(code, broken(readFileSync(code, 'utf8').replace(/\r\n/g, '\n'), edits, name));
    const { Frontend } = await import(pathToFileURL(join(folder, 'dist', 'lower', 'index.js')));
    const lowered = new Frontend(game).lower({ title: 'Gate' });
    if (lowered.problems.length) throw new Error(`${name}: ${JSON.stringify(lowered.problems[0])}`);
    mkdirSync(join(folder, 'purr'), { recursive: true });
    writeFileSync(join(folder, 'purr', 'game.purr'), lowered.purr);
    writeFileSync(join(folder, 'purr', 'game.purr.map'), lowered.map);
    check('TypeScript', name, expected(sources, name), said(resolve(program), by === '--purr' ? ['schedule', join(folder, 'purr')]
        : ['--schedule', join(folder, 'purr', 'game.purr'), '--packages', resolve(web, '..', 'packages')]));
}
done();
