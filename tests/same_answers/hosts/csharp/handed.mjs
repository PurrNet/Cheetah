// C# programs whose methods are handed one object under several names, and change it and read it through each: `kept`,
// `GetComponent<ItBody>()`, `me.kept`, a parameter, a local. C# has one object behind them all, so whatever was changed
// through one name is read through the others. The match has a component that is passed, kept and read through the World,
// and has to say the same.
//
// Most programs are a few lines long: in a long one, some other change hides what one of them missed.
import { randomOf } from "../../generate.mjs";

// A statement is a line, or { head, body, other } with statements of its own
const text = (list, pad) => list.flatMap(s => (typeof s === "string" ? [pad + s]
    : [pad + s.head, pad + "{", ...text(s.body, pad + "    "), pad + "}", ...(s.other ? [pad + "else", pad + "{", ...text(s.other, pad + "    "), pad + "}"] : [])]));

export function source({ start, methods, go }) {
    return `public class ItBody { public int hp = ${start[0]}; public int most = ${start[1]}; public void Hit(int by) { hp -= by; most += by; } public int Both() => hp * 3 + most; }
public class It
{
    public It me;
    public ItBody kept;
    public int a = ${start[2]}, b = ${start[3]}, told;
    public void Poke(int by) { a += by; b -= by; }
${methods.map(m => `    ${m.head}\n    {\n${text([...m.first, ...m.body, m.last], "        ").join("\n")}\n    }`).join("\n")}
    void Run() { me = this; kept = GetComponent<ItBody>(); Go(); }
    void Go()
    {
${text(go, "        ").join("\n")}
    }
}
`;
}

// The programs with one statement less, or with an `if` that is only what it holds
export function smaller(body) {
    const less = list => list.flatMap((s, i) => {
        const instead = (...by) => [...list.slice(0, i), ...by, ...list.slice(i + 1)];
        return [instead(), ...(typeof s === "string" ? [] : [instead(...s.body), ...less(s.body).map(b => instead({ ...s, body: b })),
            ...(s.other ? less(s.other).map(o => instead({ ...s, other: o })) : [])])];
    });
    return [...less(body.go).map(go => ({ ...body, go })),
        ...body.methods.flatMap((m, i) => less(m.body).map(b => ({ ...body, methods: body.methods.map((o, k) => (k === i ? { ...m, body: b } : o)) })))];
}

export function handed(seed, count) {
    return Array.from({ length: count }, (_, i) => {
        const at = (Math.imul(seed, 0x9E3779B1) ^ Math.imul(i + 1, 0xC2B2AE35)) >>> 0;
        return { name: "H" + i, seed: at, body: program(randomOf(at), i % 4 !== 3) };
    });
}

function program(pick, short) {
    const one = list => list[pick(list.length)];
    const chance = percent => pick(100) < percent;
    let named = 0;
    const name = start => start + ++named;

    // What names an ItBody, and an It, where `at` says what the code has
    const bodies = at => [...at.its.map(q => q + ".kept"), ...at.bodies, ...(at.shared ? [] : ["kept", "GetComponent<ItBody>()", "me.kept"])];
    const its = at => [...at.its, ...at.its.map(q => q + ".me"), ...(at.shared ? [] : ["me", "this", "me.me"])];

    function int(at, depth = 0) {
        const which = pick(100);
        if (which < 20 && at.ints.length) return one(at.ints);
        if (which < 55 && bodies(at).length) return `${one(bodies(at))}.${one(["hp", "most"])}`;
        if (which < 72 && its(at).length) return `${one(its(at))}.${one(["a", "b"])}`;
        if (which < 78 && bodies(at).length) return `${one(bodies(at))}.Both()`;
        if (which < 90 && depth < 2) return `(${int(at, depth + 1)} ${one(["+", "-"])} ${int(at, depth + 1)})`;
        return String(1 + pick(9));
    }
    const said = value => `acc = (acc * 7 + ${value}) % 9973;`;
    const passed = (method, at) => method.takes.map(type => one(type === "It" ? its(at) : bodies(at))).join(", ");

    function change(at) {
        const by = 1 + pick(9);
        if (chance(70) && bodies(at).length) {
            const body = one(bodies(at));
            return one([`${body}.${one(["hp", "most"])} ${one(["+=", "-="])} ${by};`, `${body}.Hit(${by});`, `${body}.hp = ${int(at)};`]);
        }
        const it = one(its(at));
        return it ? one([`${it}.${one(["a", "b"])} ${one(["+=", "-="])} ${by};`, `${it}.Poke(${by});`, `${it}.a = ${int(at)};`]) : said(int(at));
    }

    function statements(outer, depth) {
        const at = { ...outer, ints: [...outer.ints], bodies: [...outer.bodies], its: [...outer.its] }, out = [];
        for (let left = short ? (depth ? 1 : 2) + pick(depth ? 2 : 3) : (depth ? 2 : 4) + pick(4); left > 0; left--) {
            const which = pick(100);
            if (which < 28) out.push(said(int(at)));
            else if (which < 54) out.push(change(at));
            else if (which < 62) {
                const local = name("v");
                out.push(`int ${local} = ${int(at)};`);
                at.ints.push(local);
            } else if (which < 68) {
                const local = name("x"), body = chance(50) && bodies(at).length, from = body ? bodies(at) : its(at).filter(q => q !== "this");
                if (!from.length) continue;
                out.push(`var ${local} = ${one(from)};`);
                (body ? at.bodies : at.its).push(local);
            } else if (which < 86 && at.calls.length) {
                const method = one(at.calls);
                if (method.takes.includes("It") && !its(at).length) continue;
                if (method.takes.includes("ItBody") && !bodies(at).length) continue;
                const of = method.shared ? "" : one([...its(at).filter(q => q !== "this").map(q => q + "."), ...(at.shared ? [] : ["", "", ""])]);
                if (of === undefined) continue;
                out.push(`${of}${method.name}(${passed(method, at)});`);
            } else if (depth < 2) {
                const loop = chance(30), i = name("i");
                out.push({ head: loop ? `for (int ${i} = 0; ${i} < ${2 + pick(2)}; ${i}++)` : `if (${int(at)} % ${2 + pick(2)} ${one(["==", "!="])} 0)`,
                    body: statements(at, depth + 1), other: !loop && chance(40) ? statements(at, depth + 1) : undefined });
            }
        }
        return out;
    }

    const methods = [];
    for (let i = 0, count = 2 + pick(3); i < count; i++) {
        const shared = chance(25), takes = Array.from({ length: 1 + pick(3) }, () => one(["ItBody", "ItBody", "It"]));
        if (shared && !takes.includes("It")) takes.push("It"); // (It says what it came to through that)
        const names = takes.map((_, k) => "pqrs"[k] + i), given = names.filter((_, k) => takes[k] === "It");
        const at = { shared, ints: [], its: given, bodies: names.filter((_, k) => takes[k] === "ItBody"), calls: [...methods] };
        methods.push({ name: "M" + i, shared, takes, head: `${shared ? "static " : ""}void M${i}(${names.map((n, k) => takes[k] + " " + n).join(", ")})`,
            first: [...given.map(n => `if (${n} == null) return;`), `int acc = ${i};`], body: statements(at, 0), last: `${shared ? given[0] : "this"}.told = acc;` });
    }
    const at = { shared: false, ints: [], its: [], bodies: [], calls: methods }, go = [];
    for (const method of [...methods, ...methods])
        go.push(`${method.shared ? "" : one(["", "me."])}${method.name}(${passed(method, at)});`, 'Say($"{told} {a} {b} {kept.hp} {kept.most}");');
    return { start: [20 + pick(70), 20 + pick(70), 1 + pick(50), 1 + pick(50)], methods, go };
}
