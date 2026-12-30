// What a page has of the project's .purr files: a game that's .purr files alone, whose page hears its events, reads its
// components and sends its commands, on the dev server (and again after an edit, with the match going on) and built; and a
// TypeScript game whose simulated code sends and hears them beside its own.
//
//   node web/tests/purr_page.mjs --purr <an installed purr> --browser <chrome or edge>   (after `npm run build` in web/)
import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import { mkdirSync, mkdtempSync, rmSync, writeFileSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { build, createServer, preview } from 'vite';
import { isolated, posted, until as eventually } from '../../tools/test_program.mjs';
import { resolveBrowser, showPage } from './browser.mjs';
import purr from '../packages/vite/dist/index.js';

const option = name => process.argv.includes(name) ? process.argv[process.argv.indexOf(name) + 1] : undefined;
const exe = resolve(option('--purr')), browser = resolveBrowser(option('--browser'));
const base = join(import.meta.dirname, '.out');
mkdirSync(base, { recursive: true });
const scratch = mkdtempSync(join(base, 'purr-page-'));

const duel = `namespace Duel;
enum Item { Potion, Sword = 4 }
struct Bill { Item item = Item.Sword; int count = 1; float3 at = float3(1, 2, 3); string why = "it's \\"x\\""; long id = 7; Entity of; }
/// A fighter
component Player { int health = 100; Item holds; Bill last; List<int> hits; }
event Hit { int damage; Bill bill; Entity by; Item @with; }
event RoundOver { int number; }
command(int amount) Heal(mut Player player, with ownership) { if (amount > 0 && amount <= 20) player.health += amount; }
command(Bill bill, string note = "none\\n", float3 at = float3(4, 5, 6), int times = 3) Buy(mut Player player, PlayerID sender)
{
    player.last = bill;
    player.holds = bill.item;
    player.hits.Add(note.length);
    this.Send(Hit { damage = times, bill = bill, by = this, @with = bill.item });
}
command(int map = 2) Restart(PlayerID sender) { Send(RoundOver { number = map }); }
int Half(int of) { return of / 2; }
`;
// Whom each player plays, which the .purr files spawn: a class of TypeScript's own can't have a component of theirs
const rig = `event(PlayerJoined joined) Take()
{
    Entity fighter = Spawn(Duel.Player);
    fighter.Add(Owner { player = joined.player });
}
`;
const tsconfig = { compilerOptions: { target: 'ES2022', module: 'ESNext', moduleResolution: 'Bundler', lib: ['ES2022', 'DOM', 'DOM.Iterable'],
    types: ['vite/client'], strict: true, noEmit: true, verbatimModuleSyntax: true }, include: ['src'] };
// The page posts what it has now, and is answered with what to do
const main = `import { Session, Simulation } from "@purrnet/cheetah";
import { game } from "./game/game.js";
import { now, orders, watch } from "./hud";
const sim = await Simulation.load(game, { hosting: "single-player" });
Session.start();
watch(sim);
let frame = 0;
setInterval(async () => {
    sim.frame();
    if (++frame % 10) return;
    const order = await report({ loads: Number(sessionStorage.loads), ...now(sim) });
    if (order) orders[order]!();
}, 16);
`;
const html = `<html><head><script>
sessionStorage.loads = Number(sessionStorage.loads || 0) + 1;
window.report = body => fetch("/result", { method: "POST", body: JSON.stringify(body) }).then(r => r.text());
onerror = e => report({ error: String(e) });
onunhandledrejection = e => report({ error: String(e.reason && e.reason.stack || e.reason) });
</script></head><body><script type="module" src="/src/main.ts"></script></body></html>`;

function project(name, files) {
    const root = join(scratch, name);
    mkdirSync(join(root, 'src'), { recursive: true });
    writeFileSync(join(root, 'tsconfig.json'), JSON.stringify(tsconfig));
    writeFileSync(join(root, 'index.html'), html);
    writeFileSync(join(root, 'src/page.d.ts'), 'declare function report(body: object): Promise<string>;\n');
    for (const [file, text] of Object.entries({ 'duel.purr': duel, 'rig.purr': rig, 'main.ts': main, ...files })) writeFileSync(join(root, 'src', file), text);
    return root;
}

/** What TypeScript says of a project, its generated declarations among them. */
function typed(root) {
    const { stdout } = spawnSync(process.execPath, [join(import.meta.dirname, '../node_modules/typescript/bin/tsc'), '-p', root, '--pretty', 'false'], { encoding: 'utf8' });
    return stdout.split(/\r?\n/).filter(line => /: error /.test(line)).map(line => line.replace(/^.*?([\w.]+)\(\d+,\d+\): error TS\d+/, '$1'));
}

/** The page of `served`, a server Vite made with `take`'s plugin in it. */
function pageOf(name) {
    const page = { now: null, order: '', failures: [] };
    const receive = async (req, res) => {
        const result = JSON.parse(await posted(req));
        if (result.error) page.failures.push(result.error);
        else page.now = result;
        res.end(page.order);
        page.order = '';
    };
    const take = server => void server.middlewares.use('/result', receive);
    page.plugin = { name: 'results', enforce: 'pre', configureServer: take, configurePreviewServer: take };
    page.show = served => {
        served.config.logger.error = text => { page.failures.push(text); };
        assert.deepEqual(page.failures, []);
        page.browser = showPage(browser, join(scratch, name + '-profile'), served.resolvedUrls.local[0], []);
        ends.push(() => page.browser.stop());
    };
    page.until = (what, test) => eventually(`${name}: ${what}`, () => page.now && test(page.now),
        { seconds: 90, sees: () => JSON.stringify([page.failures, page.now]), wrong: () => page.failures.length && page.failures.join('\n') });
    return page;
}
const vite = (root, page) => ({ root, configFile: false, logLevel: 'error', cacheDir: join(root, '.vite'), server: { host: '127.0.0.1', port: 0 },
    plugins: [page.plugin, purr({ title: 'Duel', purr: exe })] });
const ends = [];

/** Presses what the page of the .purr game has, and checks what each does. */
async function plays(page) {
    await page.until('its player is there', now => now.health === 100);
    assert.deepEqual(page.now.start, { item: 4, count: 1, at: [1, 2, 3], why: 'it\'s "x"', id: '7', of: null }, 'a struct starts as in Purr');
    assert.deepEqual([page.now.holds, page.now.owner, page.now.at, page.now.names], [0, 1, [0, 0, 0], ['Potion', 'Sword', 4]]);
    assert.match(page.now.half, /Duel\.half\(\.\.\.\) only works in simulated code/);
    page.order = 'heal';
    await page.until('player.heal(20)', now => now.health === 120);
    page.order = 'buy';
    await page.until('player.buy(...), with what a command starts with and one of a struct', now => now.hits.length === 2);
    const { said, last, hits, holds } = page.now;
    assert.deepEqual(hits, [5, 1], 'a text left out is the .purr file\'s');
    assert.deepEqual([last, holds], [{ item: 0, count: 4, at: [1, 2, 3], why: 'it\'s "x"', id: '7', of: null }, 0]);
    assert.deepEqual(said, [['hit', 3, 4, 'it\'s "x"', null], ['hit', 5, 0, 'it\'s "x"', null]], 'sim.on(Duel.Hit) has the event, whom it was sent to and an entity in it');
    page.order = 'restart';
    await page.until('Duel.restart(), heard', now => now.said.length >= 6);
    assert.deepEqual(page.now.said.slice(2).sort(), [['over', 2], ['over', 9], ['verified', 2], ['verified', 9]]);
}

try {
    const root = project('pure', { 'hud.ts': `import type { Simulation } from "@purrnet/cheetah";
const said: unknown[] = [];
let player: Duel.Player | undefined;
let half = "";
const said_ = (bill: Duel.Bill) => ({ ...bill, at: [bill.at.x, bill.at.y, bill.at.z], id: String((bill as unknown as { id: bigint }).id) });
export function watch(sim: Simulation): void {
    sim.on(Duel.Hit, (hit, target) => { said.push(["hit", hit.damage, hit.with, hit.bill.why, target === player?.entity && hit.by === target && hit.bill.of]); });
    sim.on(Duel.RoundOver, round => { said.push(["over", round.number]); });
    sim.on(Duel.RoundOver, round => { said.push(["verified", round.number]); }, { verified: true });
    const never = sim.on(Duel.Hit, () => { said.push("never"); });
    never();
    try { (globalThis as any).Duel.half(4); } catch (error) { half = String(error); } // The build refuses it by its type
}
export function now(sim: Simulation) {
    player = sim.entities(Duel.Player).find(p => p.isOwner);
    return { said, half, health: player?.health, holds: player?.holds, hits: player?.hits, last: player && said_(player.last), owner: player?.owner,
        at: player && [player.position.x, player.position.y, player.position.z], start: said_(new Duel.Bill()), extra: player && (player as unknown as { extra?: number }).extra,
        names: [Duel.Item[0], Duel.Item[4], Duel.Item.Sword], same: player instanceof Duel.Player };
}
export const orders: Record<string, () => void> = {
    heal: () => player?.heal(20),
    buy: () => {
        player?.buy(new Duel.Bill());
        player?.buy({ ...new Duel.Bill(), item: Duel.Item.Potion, count: 4 }, "y", undefined, 5);
    },
    restart: () => {
        Duel.restart();
        Duel.restart(9);
    },
};
` });
    const page = pageOf('a page of a .purr game'), dev = await createServer(vite(root, page));
    ends.push(() => dev.close());
    await dev.listen();
    page.show(dev);
    await plays(page);
    assert.deepEqual(typed(root), [], 'TypeScript takes the page');
    const wrong = join(root, 'src/wrong.ts');
    writeFileSync(wrong, 'export const made = [new Duel.Player(), new Duel.Hit(), Duel.restart("a")], hidden = (Duel as any).x ?? Duel.$MatchEvent;');
    assert.deepEqual(typed(root), ['wrong.ts: Cannot create an instance of an abstract class.', 'wrong.ts: Cannot create an instance of an abstract class.',
        "wrong.ts: Argument of type 'string' is not assignable to parameter of type 'number'.",
        "wrong.ts: Property '$MatchEvent' does not exist on type 'typeof Duel'."]);
    rmSync(wrong);
    // An edit of the .purr file goes into the running match: what the page heard and held before is right still
    writeFileSync(join(root, 'src/duel.purr'), duel.replace('int health = 100;', 'int health = 100; int extra = 6;').replace('player.health += amount;', 'player.health += amount * 2;')
        .replace('Potion, ', 'Potion, Shield, '));
    await page.until('the edit in the same match', now => now.extra !== undefined && now.health === 120);
    page.order = 'heal';
    await page.until('player.heal(20) of the new build', now => now.health === 160);
    page.order = 'restart';
    await page.until('what it heard before', now => now.said.length === 10);
    assert.deepEqual([page.now.loads, page.now.same], [1, true], 'the page is the one it was, and its class too');
    await page.browser.stop();
    // Built, in a folder of its own
    writeFileSync(join(root, 'src/duel.purr'), duel);
    await dev.close();
    const shown = pageOf('a built page of a .purr game');
    await build({ ...vite(root, shown), build: { target: 'esnext' } });
    const served = await preview({ root, configFile: false, preview: { host: '127.0.0.1', port: 0, headers: isolated }, plugins: [shown.plugin] });
    ends.push(() => served.close());
    shown.show(served);
    await plays(shown);
    await shown.browser.stop();

    const mixed = project('mixed', { 'fighter.ts': `import { Events, Match, on, local, Simulated, simulate, type i32 } from "@purrnet/cheetah";
export const shown: string[] = [];
export class Fighter extends Simulated {
    ticks: i32 = 0;
    hurt: i32 = 0;
    static rounds: i32 = 0;

    @on(Events.Started) static start() { Fighter.spawn(); }
    @on(Duel.Hit) hit(hit: Duel.Hit) { if (hit.by === this) this.hurt += hit.damage + hit.bill.count; }
    @on(Duel.RoundOver) static over(round: Duel.RoundOver) { Fighter.rounds += round.number; }
    @on(Duel.Hit) @local flash(hit: Duel.Hit) { shown.push(\`hit \${hit.damage}\`); }
    @on(Duel.RoundOver) @local static banner(round: Duel.RoundOver) { shown.push(\`over \${round.number}\`); }
    @simulate tick() {
        this.ticks += 1;
        if (this.ticks === 5) this.send(Duel.Hit, { damage: Duel.half(8), with: Duel.Item.Sword, by: this });
        if (this.ticks === 6) Match.send(Duel.RoundOver, { number: 30 });
        if (this.ticks === 7) Duel.restart(7);
        if (this.ticks === 8) Duel.restart();
    }
}
`, 'hud.ts': `import type { Simulation } from "@purrnet/cheetah";
import { Fighter, shown } from "./fighter";
const heard: unknown[] = [];
let player: Duel.Player | undefined;
export function watch(sim: Simulation): void {
    sim.on(Duel.Hit, (hit, target) => { heard.push([hit.damage, hit.with, target === sim.entities(Fighter)[0], target === player?.entity]); });
}
export function now(sim: Simulation) {
    player = sim.entities(Duel.Player).find(p => p.isOwner);
    return { heard, shown, hurt: sim.entities(Fighter)[0]?.hurt, rounds: Fighter.rounds, health: player?.health };
}
export const orders: Record<string, () => void> = { buy: () => player?.buy(new Duel.Bill(), "x") };
` });
    const both = pageOf('a TypeScript game with .purr files'), server = await createServer(vite(mixed, both));
    ends.push(() => server.close());
    await server.listen();
    both.show(server);
    await both.until('its simulated code sends and hears them', now => now.rounds === 39 && now.health === 100);
    both.order = 'buy';
    await both.until('and the page', now => now.heard.length === 2);
    assert.deepEqual([both.now.heard, both.now.shown, both.now.hurt], [[[4, 4, true, false], [3, 4, false, true]], ['hit 4', 'over 30', 'over 7', 'over 2'], 5]);
    assert.deepEqual(typed(mixed), []);
    await both.browser.stop();
    console.log('ok: a page hears, reads and commands what the .purr files have, and simulated TypeScript too');
} finally {
    for (const end of ends) await Promise.resolve(end()).catch(() => {});
    if (!process.env.PURR_KEEP) rmSync(scratch, { recursive: true, force: true, maxRetries: 10, retryDelay: 100 });
}
process.exit(0);
