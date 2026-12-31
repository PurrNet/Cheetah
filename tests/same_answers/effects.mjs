// Programs that put a call with an effect in every place an expression can stand in: an argument, an index, what a
// member is asked of, a guard, the size of a new list. Each call notes its own number as it runs, and a program says
// the numbers in the order they came, so a call that a front end drops, does twice or does too early shows in the
// answer, whatever became of the call's value.
//
// Where a call can stand is what each language has of its own: hosts/<host>/effects.mjs has a table of its places, and
// this file puts calls into them (E1, E2, ...), and places into places (M1, M2, ... as many as --count). Two places may
// not go together in the language, or divide by nothing: such a one of the M's, which says nothing there, is left out.
//
//   places     { line: [place, ...], int: [place, ...], ... }: statements, and the expressions of each type. A place is
//              its source, where #int is a hole for an expression of that type. A line may be [members, line], with
//              members its class needs; ~ in their names is a number of its own. One that starts with ? is refused by
//              the front end, which must stay so: one that is taken now has its mark left out.
//   calls      { int: [call, ...], ... }: what fills a hole where no place does, with @ for its number. The first is a
//              plain call, which each place is tried with once
//   reads      { int: [read, ...], ... }: what does nothing: a field that the calls change, a value, another object's reference.
//              Each place is tried with it in one hole and calls in the others, so what is read too late shows, and a call that
//              is only made for some values of what is beside it
//   nothing    { found: call, ... }: a call that gives none of what it looks for. Each place with a hole of the type is
//              tried with it too, as most languages then leave out what comes after it in the line
//   shows      { int: line, ... }: the statement that an expression of a type is tried in
//   source     [{ name, members, lines }, ...] => a program that runs each of these by itself, from the same start, and
//              says lines that each begin with its name and a space
//   changes    What an expression that changes what others read matches, for a language that gives the parts of one no order:
//              such a one is in no other, as the language itself may then answer either way
//   declares   What a line that declares a name begins with, where the language has none under an `if` without braces of its own
//   comment    What starts a comment. Every line of a place has its name in one, as errors are told apart by it
//   names      What the names of its places and of its mixes start with, for a host with several tables
import { randomOf } from "./generate.mjs";

const TOGETHER = 12; // Places in one program: most of a program is the same in all, and takes long to build
const HOLE = /(?<!\w\.)#(\w+)/g; // (this.#name is a name of the language's)
const parts = place => (Array.isArray(place) ? place : ["", place]);
const holes = place => parts(place).flatMap(text => [...text.matchAll(HOLE)].map(m => m[1]));
// An expression with an operator of its own, and a hole where one needs no parentheses
const loose = place => /[ +]/.test(place.replace(/\((?:[^()]|\((?:[^()]|\([^()]*\))*\))*\)|\[[^\]]*\]|"[^"]*"/g, ""));
const alone = (part, from, to) => /(?:[(\[]|, |[^=!<>]= |\breturn )$/.test(part.slice(0, from)) && /^(?:[)\],;\n]|$)/.test(part.slice(to));

export function effects({ places, calls, reads = {}, nothing = {}, shows, source, changes, declares, comment = "//", names = ["E", "M"] }) {
    const refused = new Set(); // Of the table's places, those marked with ?
    const unmarked = place => {
        if (parts(place)[0][0] !== "?" && place[0] !== "?") return place;
        const plain = Array.isArray(place) ? [place[0].slice(1), place[1]] : place.slice(1);
        refused.add(plain);
        return plain;
    };
    places = Object.fromEntries(Object.entries(places).map(([type, list]) => [type, list.map(unmarked)]));
    for (const place of [...Object.values(places).flat(), ...Object.values(shows)])
        for (const type of holes(place)) if (!calls[type]) throw Error(`no call gives a ${type}: ${parts(place).join(" ")}`);

    const filled = (place, fill = call) => ({ place, of: holes(place).map(fill) });
    const call = type => filled(calls[type][0]);
    const shown = (type, node) => (type === "line" ? node : { place: shows[type], of: holes(shows[type]).map((of, i) => (i ? call(of) : node)) });

    const mixes = type => place => !Array.isArray(place) && (type === "line" || !changes?.test(place));
    const inner = Object.fromEntries(Object.entries(places).map(([type, list]) => [type, list.filter(mixes(type))]));
    const leaves = Object.fromEntries(Object.entries(calls).map(([type, list]) => [type, changes ? list.slice(0, 1) : list]));

    function made(seed, count) {
        const every = [...Object.entries(places).flatMap(([type, list]) => list.map(place => ({ ...shown(type, filled(place)), refused: refused.has(place) }))),
            ...Object.entries(calls).flatMap(([type, list]) => list.slice(1).map(place => shown(type, filled(place)))),
            ...Object.entries(places).flatMap(([type, list]) => list.filter(place => holes(place).some(of => nothing[of])).map(place =>
                ({ ...shown(type, filled(place, of => (nothing[of] ? { place: nothing[of], of: [] } : call(of)))), refused: refused.has(place) }))),
            // (a place that is refused with calls in it may be taken with this)
            ...Object.entries(places).flatMap(([type, list]) => list.filter(place => !/^#\w+;?$/.test(place)).flatMap(place => holes(place).flatMap((read, i, all) =>
                (all.length > 1 || read === "gate" ? reads[read] ?? [] : []).map(text =>
                    ({ ...shown(type, filled(place, (of, k) => (k === i ? { place: text, of: [] } : call(of)))), either: refused.has(place), read: true })))))];
        const mixed = Array.from({ length: count }, (_, i) => {
            const pick = randomOf((Math.imul(seed, 0x9E3779B1) ^ Math.imul(i + 1, 0x27D4EB2F)) >>> 0);
            const one = list => list[pick(list.length)];
            // Mostly of what is taken, or nearly every one would be refused
            const taken = list => { const place = one(list); return refused.has(place) && pick(8) ? taken(list) : place; };
            // (a place in another has no members of its own)
            const node = depth => type => (depth && inner[type]?.length && pick(10) < 6 ? filled(taken(inner[type]), node(depth - 1)) : filled(one(leaves[type]), node(0)));
            return filled(taken([...places.line, ...Object.values(shows)]), node(2));
        });
        return [...every.map((body, i) => ({ name: names[0] + (i + 1), body, every: !body.either, mixed: body.read, either: body.either })), ...mixed.map((body, i) => ({ name: names[1] + (i + 1), body, mixed: true }))];
    }

    // A place with its holes filled, each call with the next number from 1 to 9
    function write(name, body) {
        let number = 0;
        // Lines put in a line that is under another are as far in as it is
        const under = (part, at, inner) => {
            const before = part.slice(part.lastIndexOf("\n", at - 1) + 1, at), tabs = /^\t*/.exec(before)[0];
            return before === tabs ? inner.replaceAll("\n", "\n" + tabs) : ("\n" + inner).replaceAll("\n", "\n\t" + tabs);
        };
        const text = (part, of) => part.replace(HOLE, (hole, type, at) => {
            const node = of.shift(), said = text(node.place, [...node.of]), inner = type === "line" && declares?.test(said) ? `{ ${said} }` : said;
            if (inner.includes("\n")) return under(part, at, inner);
            return type !== "line" && loose(node.place) && !alone(part, at, at + hole.length) ? `(${inner})` : inner;
        }).replace(/@/g, () => String(number++ % 9 + 1));
        const of = [...body.of];
        const [members, lines] = parts(body.place).map(part => text(part, of).replace(/(?<=\w)~/g, name).replace(/(?<=.)$/gm, ` ${comment} ${name}`));
        return { name, members, lines };
    }

    // The places each with a plain call instead of what a hole has
    function smaller(body) {
        const types = holes(body.place);
        return body.of.flatMap((node, i) => {
            const instead = by => ({ ...body, of: body.of.map((o, k) => (k === i ? by : o)) });
            return [...(node.place === calls[types[i]][0] ? [] : [instead(call(types[i]))]), ...smaller(node).map(instead)];
        });
    }

    const together = list => Array.from({ length: Math.ceil(list.length / TOGETHER) }, (_, i) => list.slice(i * TOGETHER, (i + 1) * TOGETHER));
    const program = list => source(list.map(c => write(c.name, c.body)));

    // Runs the programs until each place has an answer of its own: what is refused, or crashes, is left out of the next
    async function answers(ask, groups) {
        const found = new Map();
        for (let turn = 0; groups.length; turn++) {
            const asked = groups.map((list, i) => ({ name: `T${turn}x${i}`, source: program(list), list }));
            const said = await ask(asked);
            groups = [];
            for (const { name, list } of asked) {
                const answer = said.get(name) ?? {};
                if (Array.isArray(answer)) {
                    // One that stops with an exception takes those after it along: each is tried alone. What it said until then is no answer
                    const told = c => answer.filter(line => line.startsWith(c.name + " "));
                    const stops = answer.some(line => line.startsWith("throws ")) ? list.findLast(c => told(c).length) : undefined;
                    for (const c of list) {
                        const its = c === stops ? [] : told(c).map(line => line.slice(c.name.length + 1));
                        if (its.length || list.length === 1) found.set(c.name, its); else groups.push([c]);
                    }
                    continue;
                }
                // Whose line an error is at. Where that says nothing, each is tried alone
                const errors = answer.refused ?? answer.leaks ?? [];
                const wrong = new Map();
                for (const e of errors) {
                    const at = list.length === 1 ? list[0].name : new RegExp(`${comment} ([${names.join("")}S]\\d+)$`).exec(e.at?.trimEnd() ?? "")?.[1];
                    if (at) wrong.set(at, answer.refused ? { refused: [...(wrong.get(at)?.refused ?? []), e] } : { leak: e.message });
                }
                if (!wrong.size && list.length === 1) wrong.set(list[0].name, answer);
                for (const c of list) if (wrong.has(c.name)) found.set(c.name, wrong.get(c.name));
                const left = list.filter(c => !wrong.has(c.name));
                groups.push(...(wrong.size ? [left] : left.map(c => [c])).filter(some => some.length));
            }
        }
        return found;
    }

    const said = body => Object.values(write("", body)).join("\n").replaceAll(` ${comment} `, "").trim();

    // [{ name, body, source, answers, plays }, ...]
    async function both(adapter, list) {
        const [host, match] = [await answers(some => adapter.host(some), together(list)),
            await answers(some => adapter.match(some), [...together(list.filter(c => !c.body.refused)), ...together(list.filter(c => c.body.refused))])];
        return list.map(c => ({ ...c, answers: host.get(c.name), plays: match.get(c.name) }));
    }

    return { made, source: said, smaller, both, refusable: 0.5 };
}
