// A page's packets (Session.sendPacket, Session.onPacket): what @purrnet/vite reads of their classes, what the page writes
// of each kind of field and reads back, and what it does with bytes no page wrote and with what can't be sent. The program
// is a stand-in: two of web/tests/shared_play.mjs's pages send real ones.
//
//   node web/tests/packets.mjs        (after `npm run build` in web/)
import assert from 'node:assert/strict';
import { mkdirSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { basename, join, resolve } from 'node:path';
import { fileURLToPath, pathToFileURL } from 'node:url';
import MagicString from 'magic-string';
import ts from '@typescript/typescript6';
import { bindPacket, Frontend } from '../packages/vite/dist/lower/index.js';
import { boundPackage } from '../packages/vite/dist/packaged.js';

const web = resolve(fileURLToPath(new URL('..', import.meta.url)));
const from = join(web, 'tests', 'lower', 'packets'), to = join(web, 'tests', '.out', 'packets');
rmSync(to, { recursive: true, force: true });
mkdirSync(join(to, 'node_modules', 'voice-chat'), { recursive: true });

// What the build reads of them
const lowered = new Frontend(from).lower({ title: 'packets' });
assert.deepEqual(lowered.problems, []);
const bindings = new Map([...lowered.files].map(([file, list]) => [basename(file), list.flatMap(b => b.packet ?? [])]));
const read = new Map([...bindings.values()].flat().map(packet => [packet.name, packet]));
assert.deepEqual([...read.keys()].sort(), ['Everything', 'NumberedText', 'Radio.Frame', 'Unnamed', 'VoiceFrame'], 'each class by its name, but one others extend');
assert.deepEqual(read.get('VoiceFrame').shape, { data: 'Uint8Array', sequence: 'i32' }, 'no static, private or worked out field');
assert.deepEqual(read.get('NumberedText').shape, { number: 'i32', value: 'text', words: 'text' }, "those of the class it's under too");
const place = { at: 'vec3', near: ['optional', ['again', 1]], turn: 'quat' };
assert.deepEqual(read.get('Everything').shape, {
    anything: 'any', both: ['tuple', 'i32', 'text'], channel: 'i32', either: 'any', float: 'f32', floats: 'Float32Array', heard: ['set', 'text'],
    large: 'i64', made: 'i32', marker: ['maybe', ['class', 0, { next: ['maybe', ['again', 1]], x: 'i32', y: 'i32' }]], maybe: ['optional', 'i32'],
    named: ['record', 'f32'], number: 'f64', on: 'Date', pair: { a: 'f64', b: 'f64' }, place, pose: ['maybe', ['one', 'idle', 'run']],
    samples: ['list', 'f32'], scores: ['map', 'player', 'i32'], shade: ['one', 'dark', 'light'], slots: ['list', ['class', 1, { count: 'i32', item: 'text' }]],
    speaker: ['entity', 'Speaker'], text: 'text', who: 'player', whole: 'i32', whole2: ['class', 2, { size: 'i32' }], yes: 'bool',
});

// The page's files as the bundle has them
const compile = (name, code) => writeFileSync(join(to, name.replace(/\.ts$/, '.js')), ts.transpileModule(code,
    { fileName: name, compilerOptions: { target: ts.ScriptTarget.ES2022, module: ts.ModuleKind.ESNext, verbatimModuleSyntax: true } }).outputText);
writeFileSync(join(to, 'package.json'), '{ "type": "module" }');
for (const name of ['voice.ts', 'things.ts']) {
    const s = new MagicString(readFileSync(join(from, 'src', name), 'utf8')), lines = [];
    bindPacket(s, bindings.get(name) ?? [], line => lines.push(line));
    compile(name, `${s}\n${lines.join('\n')}\n`);
}
const load = file => import(pathToFileURL(join(to, file)).href);
const { Quat, Session, Vec3, Int3, MatchPacket, PurrError } = await import(new URL('../packages/cheetah/dist/index.js', import.meta.url).href);
const { bindPacket: bind, PacketEntity } = await import(new URL('../packages/cheetah/dist/binding.js', import.meta.url).href);
const { hearPackets, sendPacket } = await import(new URL('../packages/cheetah/dist/packets.js', import.meta.url).href);
const { Everything, NumberedText, Radio, Unnamed, VoiceFrame } = await load('voice.js');
const { Ping, Slot, Whole } = await load('things.js');

// A program that gives a page back what it sends, from player 2
const types = new Map(), said = [];
let hears = [], came = [], sent = [], refuses = 0;
const words = bytes => [...new Uint32Array(bytes.slice().buffer)];
const host = () => ({
    ready: () => true,
    refused: () => new TextEncoder().encode('the program says why.'),
    packetType: (name, shape) => {
        const key = `${name} ${shape}`;
        if (!types.has(key)) types.set(key, types.size + 1);
        return name === 'Radio.Frame' ? 0 : types.get(key);
    },
    hearPackets: bytes => { hears = words(bytes); return 1; },
    sendPacket: (type, players, value) => {
        if (refuses) return 0;
        sent.push({ type, players: players && words(players), value: value.slice() });
        if (hears.includes(type)) arrives(type, value);
        return 1;
    },
    packetNext: () => came.shift() ?? null,
});
const arrives = (type, value) => came.push(new Uint8Array([2, 0, 0, 0, type, 0, 0, 0, ...value]));
const here = host(), tower = new PacketEntity(false, [7, 0, 9, 1], null);
const entityAt = (...given) => given.slice(0, 4).join() === tower.words.join() ? tower : null;
const frame = () => hearPackets(here, entityAt);
const warn = console.warn, error = console.error;
console.warn = console.error = text => said.push(text);
const failed = [];
globalThis.reportError = e => failed.push(e);

/** The packet as the other page has it. */
function heardBack(packet) {
    let got = null;
    const stop = Session.onPacket(packet.constructor, (sender, one) => { assert.equal(sender, 2); got = one; });
    frame();
    assert.equal(sendPacket(here, packet, []), true, said.at(-1));
    frame();
    stop();
    return got;
}

// A page that hears none never asks its program for them, and one that stopped says so
const told = [], another = { ...host(), hearPackets: bytes => told.push(words(bytes).length), packetNext: () => assert.fail('it hears none') };
hearPackets(another, entityAt);
assert.deepEqual(told, []);
Session.onPacket(VoiceFrame, () => {})();
hearPackets(another, entityAt);
assert.deepEqual(told, []);
{
    const stop = Session.onPacket(VoiceFrame, () => {});
    another.packetNext = () => null;
    hearPackets(another, entityAt);
    stop();
    hearPackets(another, entityAt);
    hearPackets(another, entityAt);
    assert.deepEqual(told, [1, 0]);
}

const everything = new Everything(5);
Object.assign(everything, {
    yes: false, whole: -70000, float: 0.5, number: 0.1, large: -(2n ** 40n), text: 'háy 🐾', who: 12, channel: 4, shade: 'dark', pose: 'run',
    place: { at: new Vec3(1, 2, 3), turn: new Quat(0, 1, 0, 0), near: { at: new Vec3(4, 5, 6), turn: Quat.identity } },
    slots: [Object.assign(new Slot(), { item: 'rope', count: 3 }), new Slot()], marker: Object.assign(new Ping(3, 4), { next: new Ping(5, 6) }),
    whole2: new Whole(9), scores: new Map([[1, 10], [2, -20]]), heard: new Set(['a', 'b']), named: { a: 1, ["__proto__"]: 2 }, pair: { a: 1, b: 2.25 },
    both: [7, 'seven'], samples: [0.25, -1], floats: new Float32Array([1.5, -2]), on: new Date(86400000), maybe: 0, either: new Vec3(7, 8, 9),
    anything: { list: [1, 0.1, 0.5, -0, 'x', null, undefined, true, 9n, new Uint8Array([1, 2])], at: new Int3(1, -2, 3), of: new Map([['k', new Set([1])]]) }, speaker: tower,
});
const back = heardBack(everything);
assert(back instanceof Everything && back !== everything);
assert.deepEqual({ ...back }, { ...everything });
assert.equal(back.page(), 1, 'what a # field starts with is there');
assert(back.slots[0] instanceof Slot && back.slots[0].open() === 1 && back.marker instanceof Ping && back.marker.next.sum() === 11 && back.whole2 instanceof Whole);
assert(Object.is(back.anything.list[3], -0), 'a -0 stays one');
const plain = heardBack(new Everything());
assert.deepEqual({ ...plain }, { ...new Everything() }, 'and with nothing set');
assert.equal(plain.maybe, undefined);
assert.deepEqual({ ...heardBack(Object.assign(new NumberedText('w'), { number: 3, value: 'v' })) }, { number: 3, value: 'v', words: 'w' }, 'one whose constructor needs a value');
assert.equal(heardBack(new Unnamed()).a, 1);

// Voice: its bytes, few beside the sound, and a copy each listener may keep
const voice = Object.assign(new VoiceFrame(), { sequence: 300, data: new Uint8Array(80).fill(7) });
sent = [];
const heard = [[], []];
const stops = heard.map(list => Session.onPacket(VoiceFrame, (_, one) => list.push(one)));
frame();
assert.equal(hears.length, 1, 'a class two listen to is told once');
assert(sendPacket(here, voice, []));
assert.equal(sent[0].value.length, 1 + 80 + 2, "a voice frame's own bytes");
assert.equal(sent[0].players, null, 'no player is everyone else');
frame();
assert.deepEqual(heard[0][0].data, voice.data);
assert(heard[0][0].data.buffer.byteLength === 80 && heard[0][0] !== heard[1][0], 'one of its own for each');
stops[0](); stops[0]();
assert(sendPacket(here, voice, []));
frame();
assert.deepEqual(heard.map(list => list.length), [1, 2], 'one that stopped hears no more');

// To whom
for (const [given, players] of [[3, [3]], [[], []], [[3, 4], [3, 4]], [new Set([5]), [5]]]) {
    sent = [];
    assert.equal(sendPacket(here, voice, [given]), true);
    assert.deepEqual(sent[0].players, players);
}
came = [];
const refusal = (does, pattern, ms = 6000) => {
    const now = performance.now;
    performance.now = () => now.call(performance) + (refusal.at = (refusal.at ?? 0) + ms); // Each reason is said once in 5 seconds
    said.length = 0;
    sent = [];
    assert.equal(does(), false, `${pattern}`);
    performance.now = now;
    assert.equal(sent.length, 0);
    assert(said.some(line => pattern.test(line)), `${pattern}: ${said.join('\n')}`);
};
for (const given of [undefined, null, 'everyone', {}]) refusal(() => sendPacket(here, voice, [given]), /VoiceFrame was sent to .*, which is no player\. Give one of Session\.players/);
for (const given of [0, [1, 0], [undefined], [1.5]]) refusal(() => sendPacket(here, voice, [given]), /is no player, so VoiceFrame wasn't sent/);
refusal(() => Session.sendPacket(voice), /this page is in no match, so VoiceFrame wasn't sent/);
said.length = 0;
assert.equal(Session.sendPacket(voice), false);
assert.equal(said.length, 0, 'said once in a while, not each frame');

// What a field can't be, by its place
const bad = (fields, pattern) => refusal(() => sendPacket(here, Object.assign(new Everything(), fields), []), pattern);
bad({ whole: 1.5 }, /Everything\.whole is 1\.5, and it takes a whole number from -2147483648 to 2147483647, so it wasn't sent/);
bad({ number: NaN }, /Everything\.number is NaN or infinite/);
bad({ float: 1e300 }, /Everything\.float is 1e\+300, which is too large for an f32/);
bad({ slots: [new Slot(), { item: 3, count: 1 }] }, /Everything\.slots\[1\]\.item takes a string, not 3/);
bad({ slots: [new (class Big extends Slot {})()] }, /Everything\.slots\[0\] is a Big, and only a Slot itself can be sent there/);
bad({ scores: new Map([[1, 'x']]) }, /Everything\.scores\[0\]'s value takes a whole number/);
bad({ pose: 'jump' }, /Everything\.pose takes one of "idle", "run", not "jump"/);
bad({ floats: new Float32Array([Infinity]) }, /Everything\.floats has a number that is NaN or infinite/);
bad({ anything: { of: new Slot() } }, /Everything\.anything\.of is a Slot, whose class a packet can't say here/);
bad({ anything: () => {} }, /Everything\.anything is a function/);
bad({ speaker: {} }, /Everything\.speaker takes a Speaker of the match, not an object/);
bad({ speaker: new PacketEntity(true, [1, 0, 0, 0], null) }, /Everything\.speaker is an entity only this machine has/);
const loop = { at: Vec3.zero, turn: Quat.identity };
loop.near = loop;
bad({ place: loop }, /nested more than 16 levels deep/);
assert.throws(() => sendPacket(here, {}, []), e => e instanceof PurrError && e.code === 'PWB0010' && /not an object$/.test(e.message));
assert.throws(() => sendPacket(here, null, []), /not null$/);
assert.throws(() => Session.onPacket(Slot, () => {}), /PWB0010: Session\.onPacket needs a class that extends MatchPacket.*, not a function \(Slot\)/);
assert.throws(() => Session.onPacket(VoiceFrame), /PWB0010: Session\.onPacket needs a function/);
assert.throws(() => Session.onPacket(class Lost extends MatchPacket {}, () => {}), /PWB0016: Session\.onPacket: the build read no fields for Lost/);
said.length = 0;
assert.equal(sendPacket(here, new Radio.Frame(), []), false);
assert.match(said[0], /Radio\.Frame can't be sent or heard: the program says why\./);

// Bytes no page wrote: a packet is whole or it isn't heard. Each prefix of a good one, more after it, and noise
came = []; sent = [];
let whole = 0;
const stop = Session.onPacket(Everything, () => { whole++; });
sendPacket(here, everything, []);
const { type, value } = sent[0];
came = [];
for (let size = 0; size < value.length; size++) arrives(type, value.subarray(0, size));
arrives(type, new Uint8Array([...value, 0]));
frame();
assert.equal(whole, 0, 'part of one, or more than one');
let seed = 1;
const random = n => (seed = Math.imul(seed, 48271) >>> 0) % n;
for (let i = 0; i < 20000; i++) {
    const noise = i % 2 ? value.slice() : new Uint8Array(random(512));
    for (let k = i % 2 ? 1 + random(4) : noise.length; k > 0; k--) noise[random(noise.length || 1)] = random(256);
    arrives(type, noise);
    frame();
}
assert.deepEqual(failed, [], 'none of it throws');
stop();

// A listener's mistake is its own, and what it does to who hears counts at once
const order = [];
const first = Session.onPacket(Unnamed, () => { order.push('first'); throw new Error('mine'); });
const second = Session.onPacket(Unnamed, () => { order.push('second'); third(); });
const third = Session.onPacket(Unnamed, () => { order.push('third'); });
frame();
sendPacket(here, new Unnamed(), []);
frame();
assert.deepEqual(order, ['first', 'second']);
assert.equal(failed.length, 1);
first(); second();
stops[1]();
frame();
assert.deepEqual(hears, [], 'with no listener left this page is sent none');

// The next build's program is told again
Session.onPacket(VoiceFrame, () => {});
frame();
hears = [];
hearPackets(host(), entityAt);
assert.equal(hears.length, 1);

// 32 classes at most
const many = [];
for (let i = 0; i < 31; i++) {
    const made = class extends MatchPacket {};
    bind(made, `Many${i}`, {});
    many.push(Session.onPacket(made, () => {}));
}
assert.throws(() => Session.onPacket(Unnamed, () => {}), /a page hears 32 classes of packet at most/);
for (const one of many) one();

// An installed package's, compiled: its name has the package's, and each value says its own kind
const folder = join(to, 'node_modules', 'voice-chat');
writeFileSync(join(folder, 'package.json'), '{ "name": "voice-chat", "version": "1.0.0", "type": "module" }');
const code = `import { MatchPacket as Base } from "@purrnet/cheetah";
import * as cheetah from "@purrnet/cheetah";
class Frame extends Base { sequence = 0; data = new Uint8Array(); static rate = 1; #kept = 0; get kept() { return this.#kept; } }
export class Older extends Base { constructor() { super(...arguments); this.at = null; Object.defineProperty(this, "text", { value: "", writable: true, enumerable: true }); } }
export class Under extends Frame { more = [1] }
export const Whole = class extends cheetah.MatchPacket { a = 1 };
export { Frame };
`;
const file = join(folder, 'index.js'), bound = boundPackage(code, `${file}?v=1`, from);
assert.equal(boundPackage('import { MatchPacket } from "@purrnet/cheetah"; export { MatchPacket };', file, from), null, 'nothing to bind');
assert.equal(boundPackage('class A extends MatchPacket {}', file, from), null, "another library's");
assert.match(bound.code, /__purrBindPacket\(this, "voice-chat\/Frame", \{"data":"any","sequence":"any"\}\)/);
assert.match(bound.code, /"voice-chat\/Older", \{"at":"any","text":"any"\}/);
assert.match(bound.code, /"voice-chat\/Under", \{"data":"any","more":"any","sequence":"any"\}/);
assert.match(bound.code, /"voice-chat\/Whole", \{"a":"any"\}/);
writeFileSync(file, bound.code);
const chat = await load('node_modules/voice-chat/index.js');
const packaged = heardBack(Object.assign(new chat.Under(), { sequence: 9, data: new Uint8Array([1, 2, 3]), more: ['x'] }));
assert(packaged instanceof chat.Under && packaged.sequence === 9 && packaged.data[2] === 3 && packaged.more[0] === 'x' && packaged.kept === 0);
assert.deepEqual({ ...heardBack(Object.assign(new chat.Older(), { at: new Vec3(1, 2, 3), text: 'hi' })) }, { at: new Vec3(1, 2, 3), text: 'hi' });

console.warn = warn;
console.error = error;
console.log('passed: packets on a page');
