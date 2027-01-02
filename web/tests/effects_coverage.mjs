// A call that does something in every place a member of TypeScript's own types, or of Cheetah's, takes a value: what the
// member is asked of, and each of its arguments. tests/same_answers puts such calls in every place of the language, and runs
// both. A match's entities it can't run, and the Purr a member becomes may name what it's given twice, in another order, or
// not at all. So each member simulated code can write is used by itself, alone, for a local, and in a condition nothing can
// be written before, with a call in each place. The Purr has each call once, in TypeScript's order, or the line is refused.
// The other hosts have the same (compiler/csharp/Cli/EffectsCoverage.cs, godot/tests/effects_coverage.gd).
//
//   node web/tests/effects_coverage.mjs --purr <an installed purr>
//   node web/tests/effects_coverage.mjs --purrc build/sanitize/bin/purrc [--why]
//
// The program compiles the Purr too. --why says what the lowering refuses, and how often.

import { mkdirSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { dirname, join, resolve } from 'node:path';
import { fileURLToPath, pathToFileURL } from 'node:url';
import { sometimes } from '../../tests/same_answers/sometimes.mjs';
import { said as saidBy } from '../../tools/lost_lines.mjs';

const [by, program] = process.argv.slice(2);
if (!['--purr', '--purrc'].includes(by) || !program) throw new Error('effects_coverage.mjs --purr <an installed purr>, or --purrc <purrc>');
const web = resolve(fileURLToPath(new URL('..', import.meta.url)));
const { Frontend } = await import(pathToFileURL(join(web, 'packages', 'vite', 'dist', 'lower', 'index.js')));
const { originAt } = await import(pathToFileURL(join(web, 'packages', 'vite', 'dist', 'lower', 'out.js')));
const { harmlessNames, isHarmless } = await import(pathToFileURL(join(web, 'packages', 'vite', 'dist', 'lower', 'harmless.js')));
const { actingNames } = await import(pathToFileURL(join(web, 'packages', 'vite', 'dist', 'lower', 'filters.js')));
const { default: ts } = await import(pathToFileURL(join(web, 'node_modules', '@typescript', 'typescript6', 'lib', 'typescript.js')));
const game = join(web, 'tests', '.out', 'effects_coverage'), file = join(game, 'src', 'uses.ts');
const cheetah = join(web, 'packages', 'cheetah', 'dist', 'index.d.ts').replaceAll('\\', '/');
const options = { target: 'ES2022', module: 'ESNext', moduleResolution: 'Bundler', lib: ['ES2022'], types: [], strict: true, noEmit: true, skipLibCheck: true,
    paths: { '@purrnet/cheetah': [cheetah] } };
rmSync(game, { recursive: true, force: true });
for (const folder of [dirname(file), join(game, 'purr')]) mkdirSync(folder, { recursive: true });
writeFileSync(join(game, 'tsconfig.json'), JSON.stringify({ compilerOptions: options, include: ['src'] }));

// ---------------------------------------------------------------------------
// The members, as they're declared

const module = ts.createProgram([cheetah], ts.parseJsonConfigFileContent({ compilerOptions: options }, ts.sys, game).options);
const checker = module.getTypeChecker();
const types = [];                // What the calls give: t0(), t1(), ...
const uses = [];                 // { member, code, calls, refused }
let calls = 100000, through = false, turned = false;

// A call that gives a `type`, and does something: it's found by its number. `through`: one that gives an entity, whose field
// of that type is asked
function callOf(type) {
    if (type === 'NavMesh') type = 'Navigation.NavMesh';
    // What an entity has beside its class is asked for in a method's parameters, and a mesh is made where it's used
    if (/^(Physics\dD\.(Body|\w*Collider|CharacterController|Car|\w*Joint)|PurrNavMesh(Agent|Obstacle)|PurrAnimator|PlayerCamera)$/.test(type)) return `its${type.replaceAll('.', '')}`;
    if (/^(Geometry\.Mesh|Navigation\.NavMesh)$/.test(type)) return `made${type.replaceAll('.', '')}`;
    calls++;
    if (type === 'Uses') return `this.of(${calls})`;
    if (!types.includes(type)) types.push(type);
    return through ? `this.of(${calls}).w${types.indexOf(type)}` : `this.t${types.indexOf(type)}(${calls})`;
}

const ASKED = { boolean: x => x, i32: x => `${x} > 0`, f32: x => `${x} > 0`, string: x => `${x} !== ""`, Vec2: x => `${x}.x > 0`, Vec3: x => `${x}.x > 0`, Quat: x => `${x}.x > 0` };

const parts = new Map(); // A type's first field that a condition can ask: ['distance', 'f32']

function use(member, gives, code, alone = true) {
    const add = line => {
        for (through of [false, true]) {
            const from = calls + 1, text = line(code());
            if (calls >= from) uses.push({ member, code: text, calls: Array.from({ length: calls + 1 - from }, (_, i) => from + i), refused: '' });
        }
    };
    if (alone) add(x => `${x};`);
    if (gives === null || gives === 'void') return;
    add(x => `const kept = ${x};`);
    if (ASKED[gives]) add(x => `if (this.number > 1 && ${ASKED[gives](x)}) this.number += 1;`);
    // What a query found, asked for a part of it
    const [part, of] = parts.get(gives) ?? [];
    if (part) {
        add(x => `if (${ASKED[of](`${x}!.${part}`)}) this.number += 1;`);
        add(x => `if (${x} === null) this.number += 1;`);
        add(x => `if (this.number > 1 && ${ASKED[of](`${x}!.${part}`)}) this.number += 1;`);
    }
}

// How a type is said in a game's own file: null for one no value of the match has
function said(node, given) {
    if (!node) return null;
    if (ts.isParenthesizedTypeNode(node) || ts.isTypeOperatorNode(node)) return said(node.type, given);
    if (ts.isTypePredicateNode(node)) return 'boolean';
    if (node.kind === ts.SyntaxKind.ThisType) return given.this ?? null;
    if (ts.isUnionTypeNode(node)) {
        const some = node.types.filter(t => t.kind !== ts.SyntaxKind.UndefinedKeyword && !(ts.isLiteralTypeNode(t) && t.literal.kind === ts.SyntaxKind.NullKeyword));
        if (some.length === 1) return said(some[0], given);
        return some.every(t => ts.isLiteralTypeNode(t)) ? node.getText() : said(some[0], given);
    }
    if (ts.isArrayTypeNode(node)) {
        const of = said(node.elementType, given);
        return of && `${of}[]`;
    }
    if (ts.isTypeReferenceNode(node)) {
        const name = node.typeName.getText();
        if (given[name] !== undefined) return given[name];
        if (['EntityHandle', 'EntityTarget', 'Simulated', 'OrderTarget', 'EntityInstance', 'InstanceType'].includes(name)) return 'Uses';
        if (name === 'f32' || name === 'i32') return name;
        const symbol = checker.getSymbolAtLocation(node.typeName);
        const at = symbol && (symbol.flags & ts.SymbolFlags.Alias ? checker.getAliasedSymbol(symbol) : symbol);
        if (!at || at.flags & ts.SymbolFlags.TypeParameter) return null;
        const args = (node.typeArguments ?? []).map(a => said(a, given));
        return args.includes(null) ? null : checker.symbolToString(at, undefined, ts.SymbolFlags.Type, 8) + (args.length ? `<${args.join(', ')}>` : '');
    }
    const word = { [ts.SyntaxKind.NumberKeyword]: 'f32', [ts.SyntaxKind.StringKeyword]: 'string', [ts.SyntaxKind.BooleanKeyword]: 'boolean', [ts.SyntaxKind.VoidKeyword]: 'void' }[node.kind];
    return word ?? null;
}

// What is written for a parameter: a call; for options, an object with one in each; for a function, one that does nothing
function argument(node, given, most) {
    if (ts.isParenthesizedTypeNode(node)) return argument(node.type, given, most);
    if (ts.isFunctionTypeNode(node)) {
        const back = said(node.type, given);
        return () => `(${node.parameters.slice(0, 2).map((p, i) => 'ab'[i]).join(', ')}) => ${node.parameters.length > 1 && back === 'f32' ? 'a - b' : back === 'boolean' || back === null && !given.U ? 'a !== a' : 'a'}`;
    }
    const type = checker.getTypeFromTypeNode(node), at = type.getSymbol()?.declarations?.[0];
    const given_as = ts.isTypeReferenceNode(node) && node.typeName.getText();
    if (given_as === 'SimulatedClass') return () => 'Uses';
    const fields = at && (ts.isInterfaceDeclaration(at) && /Options$/.test(at.name.text) || ts.isTypeLiteralNode(at)) ? at.members.filter(m => ts.isPropertySignature(m) && ts.isIdentifier(m.name)) : null;
    if (fields) {
        // (an obstacle is given a `size`, or how wide and high it is)
        const either = fields.some(m => m.name.text === 'size') && fields.some(m => m.name.text === 'radius') ? turned ? ['radius', 'height', 'shape'] : ['size', 'shape'] : [];
        const some = fields.filter(m => (most || !m.questionToken) && !either.includes(m.name.text)).map(m => [m.name.text, argument(m.type, given, most)]);
        if (some.some(([, made]) => !made) && !most) return null;
        return () => {
            const its = some.filter(([, made]) => made);
            return `{ ${(turned ? its.reverse() : its).map(([name, made]) => `${name}: ${made()}`).join(', ')} }`;
        };
    }
    const name = said(node, given);
    return name && name !== 'void' ? () => callOf(name) : null;
}

function called(member, method, on, given, make) {
    const least = method.parameters.filter(p => !p.questionToken && !p.dotDotDotToken && !p.initializer).length;
    // With all it takes, with an object's in the other order too, and with the least
    for (const [count, most, other] of [[method.parameters.length, true, false], [method.parameters.length, true, true], [least, false, false]]) {
        const objects = method.parameters.some(p => p.type && /Options$|^\{/.test(p.type.getText()));
        if (!objects && (other || !most && least === method.parameters.length)) continue;
        turned = other;
        const takes = method.parameters.slice(0, count).map(p => p.dotDotDotToken ? argument(p.type.elementType ?? p.type.type?.elementType ?? p.type, given, most) : argument(p.type, given, most));
        if (takes.includes(null)) { turned = false; continue; }
        use(member, make ? make : said(method.type, given), () => `${make ? 'new ' : ''}${on()}(${takes.map(t => t()).join(', ')})`, !make);
        turned = false;
    }
}

const readOnly = m => ts.getCombinedModifierFlags(m) & ts.ModifierFlags.Readonly;
const hidden = m => ts.getCombinedModifierFlags(m) & (ts.ModifierFlags.Private | ts.ModifierFlags.Protected) || !m.name || !ts.isIdentifier(m.name) || m.name.text.startsWith('_');

function members(name, list, on, given) {
    for (const m of list) {
        if (ts.isConstructorDeclaration(m)) called(`new ${name}`, m, () => name, given, name);
        if (hidden(m)) continue;
        const isStatic = ts.getCombinedModifierFlags(m) & ts.ModifierFlags.Static, whose = isStatic ? () => name : on, member = `${name}.${m.name.text}`;
        if (ts.isMethodDeclaration(m) || ts.isMethodSignature(m)) called(member, m, () => `${whose()}.${m.name.text}`, given);
        else if (m.type && ts.isFunctionTypeNode(m.type)) called(member, m.type, () => `${whose()}.${m.name.text}`, given);
        else if (ts.isPropertyDeclaration(m) || ts.isPropertySignature(m) || ts.isGetAccessorDeclaration(m)) field(member, m, () => `${whose()}.${m.name.text}`, given);
    }
}

function field(member, m, whole, given) {
    if (m.type && ts.isTypeLiteralNode(m.type)) return members(member, m.type.members, whole, given);
    const gives = said(m.type, given);
    if (!gives) return;
    use(member, gives, whole, false);
    if (!readOnly(m) && !ts.isGetAccessorDeclaration(m)) {
        use(`${member} set`, null, () => `${whole()} = ${callOf(gives)}`);
        if (gives === 'f32' || gives === 'i32') use(`${member} set`, null, () => `${whole()} += ${callOf(gives)}`);
    }
}

function declared(name, symbol) {
    if (symbol.flags & ts.SymbolFlags.Alias) symbol = checker.getAliasedSymbol(symbol);
    for (const at of symbol.declarations ?? []) {
        if (ts.isClassDeclaration(at)) {
            const its = name === 'Simulated' ? 'Uses' : name;
            members(its, at.members, () => callOf(its), { this: its, T: 'Uses' });
        } else if (ts.isInterfaceDeclaration(at) && !/Options$/.test(name)) members(name, at.members, () => callOf(name), { this: name, T: 'Uses' });
        else if (ts.isFunctionDeclaration(at)) called(name, at, () => name, { T: 'Uses' });
        else if (ts.isVariableDeclaration(at) && at.type) {
            if (ts.isTypeLiteralNode(at.type)) members(name, at.type.members, () => name, { T: 'Uses' });
            else field(name, at, () => name, {});
        }
    }
    if (symbol.flags & ts.SymbolFlags.Namespace) for (const one of checker.getExportsOfModule(symbol)) declared(`${name}.${one.name}`, one);
}

const exported = checker.getExportsOfModule(checker.getSymbolAtLocation(module.getSourceFile(cheetah)));
function partsIn(name, symbol) {
    const at = symbol.flags & ts.SymbolFlags.Alias ? checker.getAliasedSymbol(symbol) : symbol;
    for (const d of at.declarations ?? []) {
        const one = ts.isInterfaceDeclaration(d) && d.members.find(m => ts.isPropertySignature(m) && ASKED[said(m.type, {})]);
        if (one) parts.set(name, [one.name.text, said(one.type, {})]);
    }
    if (at.flags & ts.SymbolFlags.Namespace) for (const inner of checker.getExportsOfModule(at)) partsIn(`${name}.${inner.name}`, inner);
}
for (const one of exported) partsIn(one.name, one);
for (const one of exported) declared(one.name, one);
// TypeScript's own
const own = { Math: ['Math', {}], Array: ['i32[]', { T: 'i32', U: 'i32', S: 'i32' }], String: ['string', {}], Number: ['f32', {}], Map: ['Map<i32, i32>', { K: 'i32', V: 'i32' }], Set: ['Set<i32>', { T: 'i32' }] };
for (const source of module.getSourceFiles().filter(f => module.isSourceFileDefaultLibrary(f))) {
    for (const at of source.statements) {
        if (!ts.isInterfaceDeclaration(at) || !own[at.name.text]) continue;
        const [type, given] = own[at.name.text];
        members(at.name.text, at.members, type === 'Math' ? () => 'Math' : () => callOf(type), { ...given, this: type });
    }
}
for (const [type, name] of [['i32[]', 'Array'], ['string', 'String']]) use(`${name}[]`, 'i32', () => `${callOf(type)}[${callOf('i32')}]`, false);
use('Array[] set', null, () => `${callOf('i32[]')}[${callOf('i32')}] = ${callOf('i32')}`);
use('Array[] set', null, () => `${callOf('i32[]')}[${callOf('i32')}] += ${callOf('i32')}`);
for (const [type, signs] of [['i32', ['+', '-', '*', '%', '&', '|', '^', '<<', '>>', '===', '<']], ['f32', ['+', '-', '*', '/', '===', '<']], ['boolean', ['&&', '||', '===']], ['string', ['+', '===', '<']]]) {
    for (const sign of signs) use(`${type} ${sign}`, null, () => `const kept = ${callOf(type)} ${sign} ${callOf(type)}`);
}
use('Navigation.setObstacle', null, () => `Navigation.setObstacle(${callOf('Uses')}, (new PurrNavMeshObstacle({ radius: ${callOf('f32')}, center: ${callOf('Vec3')}, height: ${callOf('f32')} })))`);
use('text', 'string', () => `\`\${${callOf('i32')}} \${${callOf('f32')}} \${${callOf('Vec3')}}\``, false);

// ---------------------------------------------------------------------------
// The one list of what does nothing (lower/harmless.ts): each name is a member there is, and what isn't on it does something.
// What a @shouldPredict method can't call (lower/filters.ts) is there too

function onlyListedIsHarmless() {
    const there = new Set();
    const under = (node, names, source, holder) => ts.forEachChild(node, at => {
        const name = at.name && !ts.isParameter(at) ? at.name.text : ts.isCallSignatureDeclaration(at) ? '()' : null;
        const full = [...names, name].join('.');
        if (name) there.add(full);
        if (name && holder) there.add(`${holder}.${full}`); // (`Match.send`, of `const Match: { send ... }`)
        // One that is given a list or an object it may write in: these only read it, and so do Vec3's and the like
        if (name && ts.isFunctionLike(at) && harmlessNames.includes(full) && !/^(?:Readonly)?Array\.(?:concat|flat)$|^String\.(?:localeCompare|replace|split)$/.test(full))
            for (const { type, dotDotDotToken: rest } of at.parameters) if (type && !rest && !ts.isFunctionTypeNode(type) && !ts.isConstructorTypeNode(type) && /\[\]|^\{|^(?:Array|Map|Set|Record|Uint8Array)\b|\bobject\b/.test(type.getText(source))) wrong.push(`FAIL harmless.ts lists \`${full}\`, which may write in what it's given`);
        if (!ts.isFunctionLike(at)) under(at, name && !ts.isVariableDeclaration(at) ? [...names, name] : names, source, ts.isVariableDeclaration(at) ? name : holder);
    });
    for (const source of ts.createProgram([cheetah], ts.parseJsonConfigFileContent({ compilerOptions: { ...options, lib: ['ESNext'] } }, ts.sys, game).options).getSourceFiles()) under(source, [], source);
    for (const name of harmlessNames) if (!there.has(name.replace('new ', ''))) wrong.push(`FAIL harmless.ts lists \`${name}\`, which is nowhere`);
    for (const name of actingNames) if (!there.has(name)) wrong.push(`FAIL filters.ts lists \`${name}\`, which is nowhere`);

    // The game's own with a listed name, and members that no list has
    const at = join(game, 'src', 'unlisted.ts');
    writeFileSync(at, `import { Vec3 as Its, Physics3D, Navigation, PurrAnimator, Simulated, type i32 } from "@purrnet/cheetah";
class Vec3 { n = trunc(1); add(by: number) { return this.n += by; } }
class Plain { n = 0; }
const Set = class { constructor() { console.log("made"); } };
declare const own: Vec3, list: i32[], map: Map<i32, i32>, set: globalThis.Set<i32>, animator: PurrAnimator, its: Its;
declare function trunc(x: number): number;
class Listed extends Simulated { includes(x: i32) { return x; } go() {
    [Math.abs(1), list.includes(1), map.get(1), set.has(1), its.add(its), "a".trim(), new Its(1, 2, 3), new Map(), new Physics3D.Body(), new Plain()];
    [Math.random(), trunc(1), own.add(1), this.includes(1), list.push(1), list.pop(), list.sort(), list.forEach(x => x), map.set(1, 1), map.delete(1), map.clear(), map.forEach(x => x), set.add(1), set.delete(1),
        animator.play("a"), animator.setBool("a", true), Navigation.nextPosition(this), Physics3D.addForce(this, its), new Vec3(), new Set(), new Date(), Date.now(), its["set"](1, 2, 3)];
} }`);
    const asked = ts.createProgram([at], ts.parseJsonConfigFileContent({ compilerOptions: options }, ts.sys, game).options), of = asked.getTypeChecker();
    const [listed, others] = asked.getSourceFile(at).statements.at(-1).members.at(-1).body.statements.map(s => s.expression.elements);
    for (const [some, is] of [[listed, true], [others, false]]) for (const node of some) if (isHarmless(of, node) !== is) wrong.push(`FAIL \`${node.getText()}\` ${is ? 'is listed, and' : "isn't listed, but"} counts as ${is ? 'doing something' : 'harmless'}`);
}

// ---------------------------------------------------------------------------
// Lowered, and looked at

const firsts = { i32: '0', f32: '0', boolean: 'false', string: '""' };
const first = type => firsts[type] ?? (type.endsWith('[]') ? '[]' : /^".*"/.test(type) ? type.split('|')[0].trim() : /^(Map|Set)</.test(type) || /^(Vec\d|Quat|Int3|Physics\dD\.\w+|Purr\w+)$/.test(type) ? `new ${type}()` : 'undefined!');
const without = new Map(), reasons = new Map(), wrong = [];
const asks = (code, part) => code.split(part).slice(1).some(rest => part.endsWith('(') || !/^\d/.test(rest));
const parted = (code, how) => [...new Set(code.match(new RegExp(`\\b${how}(Physics\\dD|Geometry|Navigation|Purr|Player)\\w*`, 'g')) ?? [])].map(word => [word, word.slice(how.length).replace(/^(Physics\dD|Geometry|Navigation)/, '$1.')]);
const imported = exported.map(s => s.name).filter(n => n !== 'default');

function lowered(some) {
    const text = [], of = [];
    const line = (code, whose) => code.split('\n').forEach(l => { text.push(l); of.push(whose); });
    const left = some.filter(u => !u.refused), all = left.map(u => u.code).join('\n');
    const used = types.map((type, i) => ({ type, i, call: new RegExp(`\\.t${i}\\(`).test(all), field: new RegExp(`\\.w${i}\\b`).test(all) }));
    line(`import { ${imported.filter(n => new RegExp(`\\b(?:its|made)?${n}(?![a-z])`).test(all + ' ' + used.filter(u => u.call || u.field).map(u => u.type).join(' '))).concat('Simulated', 'simulate', 'on', 'Events', 'Navigation', 'type i32', 'type f32').filter((n, i, l) => l.indexOf(n) === i && !(['i32', 'f32'].includes(n))).join(', ')} } from "@purrnet/cheetah";`);
    line('export class Uses extends Simulated {\n    number: i32 = 0;\n    other: Uses | null = null;\n    of(n: i32): Uses { this.number += n; return this.other!; }\n    @on(Events.Spawned) lies() { Navigation.setGround(this, new Navigation.NavMesh()); }');
    for (const { type, i, call, field } of used) {
        if (field) line(`    w${i}: ${type} = ${first(type)};`, `.w${i}`);
        if (call) line(`    of${i}: ${type} = ${first(type)};\n    t${i}(n: i32): ${type} { this.number += n; return this.of${i}; }`, `.t${i}(`);
    }
    for (const u of left) {
        const takes = parted(u.code, 'its').map(([word, type]) => `${word}: ${type}`), makes = parted(u.code, 'made').map(([word, type]) => `const ${word} = new ${type}(); `);
        line(`    @simulate case${uses.indexOf(u)}(${takes.join(', ')}) {\n        ${makes.join('')}${u.code}\n    }`, u);
    }
    line('}');
    writeFileSync(file, text.join('\n') + '\n');
    const made = new Frontend(game).lower({ title: 'Uses' });
    const problems = made.problems.map(p => ({ line: p.line, why: `${p.code} ${p.message}` }));
    if (!problems.length) {
        made.purr.split('\n').forEach((l, i) => { if (l.trim() === '//purr:lost') problems.push({ line: originAt(made.map, i + 1).line, why: 'PUR0001' }); });
    }
    let refused = 0;
    for (const { line, why } of problems) {
        const whose = of[line - 1];
        if (typeof whose === 'string') {
            if (!without.has(whose)) { without.set(whose, why); refused++; }
        } else if (whose && !whose.refused) { whose.refused = why; refused++; }
    }
    if (!refused && problems.length) throw Error(`the uses don't lower: ${JSON.stringify(problems[0])}: ${text[problems[0].line - 1]}`);
    return refused ? null : made.purr;
}

// (a game has 3D physics or 2D)
const flat = uses.filter(u => u.code.includes('Physics2D')), games = [];
for (const list of [uses.filter(u => !flat.includes(u)), flat]) for (let at = 0; at < list.length; at += 400) games.push(list.slice(at, at + 400));
for (const some of games) {
    let purr = null;
    while (purr === null) {
        for (const u of some) for (const [part, why] of without) if (!u.refused && asks(u.code, part)) u.refused = `(${part} ${why})`;
        purr = lowered(some);
    }
    writeFileSync(join(game, 'purr', 'game.purr'), purr);
    const { stderr } = saidBy(resolve(program), by === '--purr' ? ['schedule', join(game, 'purr')] : ['--schedule', join(game, 'purr', 'game.purr'), '--packages', resolve(web, '..', 'packages')]);
    for (const { line, text = '', severity } of stderr.split(/\r?\n/).filter(l => l.startsWith('{')).map(l => JSON.parse(l))) {
        // (nothing here spawns one with a body: what asks for it is never there)
        if (severity === 'error' && !text.includes('so this is never there')) wrong.push(`FAIL ${text}\n    ${purr.split('\n')[line - 1]}`);
    }
    const bodies = new Map([...purr.replaceAll('\r', '').matchAll(/^system \w*?_case(\d+)\b[^\n]*\n\{\n([^]*?)^\}/gm)].map(m => [Number(m[1]), m[2]]));
    for (const u of some.filter(u => !u.refused)) {
        const body = bodies.get(uses.indexOf(u)) ?? '';
        let after = -1;
        for (const call of u.calls) {
            const came = [...body.matchAll(new RegExp(`\\b${call}\\b`, 'g'))].map(m => m.index);
            const what = came.length === 0 ? 'loses a call' : came.length > 1 ? 'makes a call more than once' : came[0] < after ? 'makes its calls in another order'
                : sometimes(body, came[0]) && !sometimes(u.code, u.code.search(new RegExp(`\\b${call}\\b`))) ? 'makes a call only sometimes' : '';
            if (what) { wrong.push(`FAIL ${u.member}: \`${u.code}\` ${what}:\n${body}`); break; }
            after = came[0];
        }
    }
}
onlyListedIsHarmless();
for (const one of wrong) console.error(one);
if (process.argv.includes('--why')) {
    for (const u of uses.filter(u => u.refused)) {
        const why = u.refused.slice(0, 150);
        reasons.set(why, [...(reasons.get(why) ?? []), u]);
    }
    for (const [why, list] of [...reasons].sort((a, b) => b[1].length - a[1].length)) console.log(`${String(list.length).padStart(5)}  ${why}\n         ${list[0].member}: ${list[0].code}`);
}
console.log(`${uses.length} uses of the members: ${uses.filter(u => u.refused).length} refused, ${wrong.length} wrong, the others with each call once and in order`);
process.exitCode = wrong.length ? 1 : 0;
