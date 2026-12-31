import type { Simulated } from "./authoring.js";
import type { Simulation } from "./simulation.js";
import { Vec2, Vec3 } from "./math.js";
import { ConsoleMode } from "./embed.g.js";

interface Argument { name: string; type: string; values?: Record<string, number | string> }
interface Entry {
    owner: Function;
    method: Function;
    args: Argument[];
    isStatic: boolean;
    page: boolean;
    receivers: Set<WeakRef<object>>;
}

const entries = new Map<string, Entry>();
let revision = 0;

// The Vite transform calls these only in development builds. A page object can be garbage collected.
export function bindLocal(owner: Function, key: string, args: Argument[], isStatic: boolean, page: boolean): void {
    const method = (isStatic ? owner : owner.prototype)[key.slice(key.lastIndexOf(".") + 1)];
    entries.set(key, { owner, method, args, isStatic, page, receivers: new Set() });
    revision++;
}

export function trackLocal(receiver: object, key: string): void {
    const entry = entries.get(key)!;
    for (const ref of entry.receivers) if (!ref.deref()) entry.receivers.delete(ref);
    entry.receivers.add(new WeakRef(receiver));
}

function value(arg: Argument, text: string) {
    if (arg.values) return arg.values[text];
    switch (arg.type) {
        case "string": return text;
        case "bool": return text === "true";
        case "float2": case "float3": {
            const [x, y, z] = text.split(",").map(n => Math.fround(Number(n)));
            return arg.type === "float2" ? new Vec2(x, y) : new Vec3(x, y, z);
        }
        case "float": return Math.fround(Number(text));
        default: return Number(text);
    }
}

function invoke(sim: Simulation, request: string): string {
    const [key, ...words] = request.slice(1).split("\n");
    const entry = entries.get(key);
    if (!entry) return "!Local command unavailable.";
    try {
        let target: object = entry.owner;
        if (!entry.isStatic) {
            const receivers = entry.page ? Array.from(entry.receivers, ref => ref.deref()).filter(Boolean)
                : sim.entities(entry.owner as abstract new (...args: never[]) => Simulated);
            if (!receivers.length) return "!No live receiver for " + key + ".";
            if (receivers.length !== 1) return "!Several live receivers for " + key + ". Use a static command or keep one instance.";
            target = receivers[0]!;
        }
        const result = entry.method.apply(target, entry.args.map((arg, i) => value(arg, words[i])));
        return "+" + (typeof result === "string" ? result : "Ran " + key);
    } catch (error) {
        return "!" + key + " failed. " + String(error);
    }
}

type Run = (line: string, mode: number) => string;

export function localConsole(sim: Simulation, run: Run): Run {
    let registered = -1;
    return (line, mode) => {
        if (revision !== registered || mode === ConsoleMode.Keys) { // What each program is told first (attachConsole)
            run("", 12);
            for (const [key, entry] of entries) {
                const error = run([key, ...entry.args.flatMap(a => [a.type, a.name])].join(" "), 11);
                if (error) throw new Error(key + "  " + error);
            }
            registered = revision;
        }
        const raw = run(line, mode);
        if ((mode !== 6 && mode !== 8 && mode !== 0) || !raw.startsWith("~")) return raw;
        const reply = invoke(sim, raw);
        if (mode === 6 && reply[0] === "+") run(line, 13);
        return mode === 6 ? reply : reply.slice(1);
    };
}
