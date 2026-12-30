// The project's .purr files on the page: `Duel.Player`, `Duel.Hit` and what else a namespace of theirs has, which
// TypeScript knows from purr.generated.d.ts. @purrnet/vite ends game.js with a call of bindShared, so each is there for
// the page's own modules before they run.

import { bindEvent, bindSimulated, MatchEvent, SharedComponent, sendsToMatch } from "./authoring.js";
import { PurrError } from "./errors.js";
import { simulatedOnly } from "./simulated-only.js";
import type { Command, Game } from "./types.js";
import { numberEnum } from "./values.js";

/** @internal A command: its name in the game, its values in the order they're passed, and the texts of those that may be left out. */
export interface SharedCommand {
    readonly name: string;
    readonly values: readonly string[];
    readonly texts?: Readonly<Record<string, string>>;
}

/** @internal What the page has of the .purr files, each by its whole name (Duel.Player). */
export interface SharedInfo {
    /** The fields the page reads of each, and its commands by their names there. */
    readonly components: Readonly<Record<string, { readonly fields: readonly string[]; readonly commands: Readonly<Record<string, SharedCommand>> }>>;
    /** Their fields. */
    readonly events: Readonly<Record<string, readonly string[]>>;
    readonly enums: Readonly<Record<string, Readonly<Record<string, number>>>>;
    /** Makes a struct's fields as they start, or says which only the match works out. */
    readonly structs: Readonly<Record<string, (() => object) | string>>;
    /** Those for no entity. */
    readonly commands: Readonly<Record<string, SharedCommand>>;
    /** What only simulated code calls. */
    readonly functions: readonly string[];
}

type Space = Record<string, unknown>;

/** What the page has of each name: a page that takes the game's next build while it runs has the classes of before still. */
const bound = new Map<string, unknown>();

function lastOf(name: string): string { return name.slice(name.lastIndexOf(".") + 1); }

function put(name: string, value: unknown): void {
    const path = name.split("."), last = path.pop()!;
    const space = path.reduce((of: Space, one) => (Object.hasOwn(of, one) ? of[one] : of[one] = {}) as Space, globalThis as unknown as Space);
    space[last] = value;
    bound.set(name, value);
}

function drop(name: string): void {
    const path = name.split("."), last = path.pop()!;
    const space = path.reduce((of: Space | undefined, one) => of?.[one] as Space | undefined, globalThis as unknown as Space);
    delete space?.[last];
    bound.delete(name);
}

/** The class of `name` under `base`: the one there was, so the page's own hold on it stays right. */
function classOf<T extends abstract new () => object>(name: string, base: T): T {
    const was = bound.get(name);
    if (typeof was === "function" && was.prototype instanceof base) return was as T;
    const type = class extends (base as unknown as new () => object) {};
    Object.defineProperty(type, "name", { value: lastOf(name) });
    return type as unknown as T;
}

function commandOf(game: Game, { name, texts }: SharedCommand, perEntity: boolean): Command {
    return Object.freeze({ kind: "command", name, game, perEntity, ...(texts ? { texts } : {}) });
}

const named = (names: readonly string[]) => Object.fromEntries(names.map(name => [name, name]));

/** The game the names are of: the build the page started with, whose later ones the simulation knows it by (isOurGame). */
let first: Game | undefined;

/** @internal What @purrnet/vite's build ends game.js with, where the project has .purr files. */
export function bindShared(built: Game, info: SharedInfo): void {
    const game = first = first?.name === built.name ? first : built;
    const gone = new Set(bound.keys());
    const add = (name: string, value: unknown) => {
        gone.delete(name);
        put(name, value);
    };
    for (const [name, members] of Object.entries(info.enums)) {
        numberEnum(name);
        // As TypeScript's own: Item.Sword is its number, and Item[1] its name
        const numbers: Record<string, unknown> = {};
        for (const [member, number] of Object.entries(members)) numbers[numbers[member] = number] = member;
        add(name, Object.freeze(numbers));
    }
    for (const [name, start] of Object.entries(info.structs)) {
        const type = class {
            constructor() {
                if (typeof start === "string") {
                    throw new PurrError("PWB0015", `The page can't make a new ${name}(), as only the match works out how it starts: ${start}. ` +
                        `Write an object with each of its fields, or give it in the .purr file as a number, true or false, a text, an enum's member or a vector of numbers.`);
                }
                Object.assign(this, start());
            }
        };
        Object.defineProperty(type, "name", { value: lastOf(name) });
        add(name, type);
    }
    for (const [name, fields] of Object.entries(info.events)) {
        const type = classOf(name, MatchEvent);
        bindEvent(type, { name, game, fields: named(fields) });
        add(name, type);
    }
    for (const [name, { fields, commands }] of Object.entries(info.components)) {
        const type = classOf(name, SharedComponent);
        for (const member of Object.getOwnPropertyNames(type.prototype)) {
            if (member !== "constructor") delete (type.prototype as unknown as Space)[member];
        }
        bindSimulated(type, {
            name, game, component: Object.freeze({ kind: "component", name, game }), statics: null, fields: named(fields), staticFields: {},
            commands: Object.fromEntries(Object.entries(commands).map(([called, c]) => [called, { command: commandOf(game, c, true), values: named(c.values) }])),
            views: [], heard: [], shown: [],
        });
        add(name, type);
    }
    for (const [name, c] of Object.entries(info.commands)) add(name, sendsToMatch(name, commandOf(game, c, false), named(c.values)));
    for (const name of info.functions) {
        add(name, () => { throw simulatedOnly(`${name}(...)`, "Call it in simulated code, and read the result from a field on the page."); });
    }
    for (const name of gone) drop(name);
}
