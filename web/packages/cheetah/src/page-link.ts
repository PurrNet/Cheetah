// The match's link as the page has it (`ladder.link`, a @view's parameter): a PurrNavMeshLink whose members are the last frame's. And
// what of a link an agent has (page-agent.ts), and a link's settings where a simulated class keeps them. What changes any of it is the
// match's (nav-link.ts).

import { entityOfObject, type SimulatedHost } from "./authoring.js";
import { PurrError } from "./errors.js";
import { Vec3 } from "./math.js";
import { NO_LINK, PurrNavMeshLink, type OffMeshLinkData } from "./nav-link.js";
import { bindPlain } from "./values.js";

export const LINK = "Navigation.Link";
/** Those that `Navigation.setLinks` gave an entity. */
const LINKS = "Navigation.Links";

const OF: unique symbol = Symbol("purr.link");
interface PageLink extends PurrNavMeshLink {
    readonly [OF]: { readonly host: SimulatedHost; readonly entity: object };
}

/** Whether a LinkInfo costs what its area does: its own `area` in link.purr is -1 where it doesn't, and its area as it's said is its mask's. */
const BY_AREA: unique symbol = Symbol("purr.byArea");

/** link.purr's LinkInfo, LinkSeen, Link, Links and LinkCrossing: the fields read here. */
interface Info {
    readonly enabled: boolean; readonly closed: boolean; readonly start: Vec3; readonly end: Vec3; readonly startOf: object | null; readonly endOf: object | null;
    readonly width: number; readonly bothWays: boolean; readonly mask: number; readonly [BY_AREA]: boolean; readonly cost: number;
}
interface Seen { readonly on: boolean; readonly start: Vec3; readonly end: Vec3; readonly aside: Vec3 }
interface LinkRow { readonly info: Info; readonly seen: Seen }
interface LinksRow { readonly all: readonly Info[]; readonly seen: readonly Seen[] }
export interface Crossing {
    readonly any: boolean; readonly link: object | null; readonly index: number; readonly back: boolean; readonly along: number; readonly from: Vec3;
}

/** Each setting as it's read of a LinkInfo, and what it is where the match has none of its entity any more. */
const SETTINGS: Readonly<Record<string, readonly [(info: Info) => unknown, unknown]>> = {
    startPoint: [info => info.start, Vec3.zero],
    endPoint: [info => info.end, Vec3.zero],
    startTransform: [info => info.startOf, null],
    endTransform: [info => info.endOf, null],
    width: [info => info.width, 0],
    bidirectional: [info => info.bothWays, true],
    activated: [info => !info.closed, false],
    costModifier: [info => info[BY_AREA] ? -1 : info.cost, -1],
    area: [info => 31 - Math.clz32(info.mask & -info.mask), 0],
    enabled: [info => info.enabled, false],
};

/** A LinkInfo by the names of PurrNavMeshLinkOptions, wherever the page reads one (`level.jumps[0].endPoint`). */
const PAGE_INFO = Object.create(Object.prototype, Object.fromEntries(Object.entries(SETTINGS)
    .filter(([name]) => name !== "width" && name !== "enabled") // (The same there)
    .map(([name, [read]]) => [name, {
        get(this: Info) { return read(this); },
        ...name === "area" ? { set(this: Info, area: number) { Object.defineProperty(this, BY_AREA, { value: area >= 0 }); } } : {},
    }]))) as object;
bindPlain({ prototype: PAGE_INFO }, "Navigation.LinkInfo");

const refused = (name: string): PurrError => new PurrError("PWB0015", `The page can't set link.${name}: the link is the match's. ` + (name === "occupied"
    ? "The match works out whether an agent is on it."
    : "Change it in a @simulate or @command method that asks for the PurrNavMeshLink, and call that command from here."));

const PAGE_LINK = Object.create(PurrNavMeshLink.prototype, {
    ...Object.fromEntries(Object.entries(SETTINGS).map(([name, [read, without]]) => [name, {
        enumerable: true,
        get(this: PageLink) {
            const { host, entity } = this[OF], row = host.valuesByName(entity, LINK) as unknown as LinkRow | undefined;
            return row ? read(row.info) : without;
        },
        set() { throw refused(name); },
    }])),
    occupied: {
        enumerable: true,
        get(this: PageLink) {
            const { host, entity } = this[OF];
            return host.entitiesOf("Navigation.Agent").some(agent => {
                const { any, by } = (host.valuesByName(agent, "Navigation.Agent") as unknown as { way: { over: { any: boolean; by: Crossing } } }).way.over;
                return any && by.index < 0 && rowOf(by.link) === entity;
            });
        },
        set() { throw refused("occupied"); },
    },
}) as PageLink;

/** The entity that an object of the page's stands for. */
const rowOf = (object: object | null): object | null => object && (entityOfObject(object) ?? object);

const links = new WeakMap<object, PageLink>();

/** An entity's PurrNavMeshLink, the same object for as long as it's there; undefined where it has none. */
export function linkView(host: SimulatedHost, entity: object): PurrNavMeshLink | undefined {
    if (host.componentField(entity, LINK, "zUp") === undefined) return undefined;
    let link = links.get(entity);
    if (!link || link[OF].host !== host) {
        links.set(entity, link = Object.create(PAGE_LINK, { [OF]: { value: { host, entity } } }) as PageLink);
    }
    return link;
}

/** A link that an agent has, from where on the ground it goes over it to where, as link.purr's Told and LinkOpen have it. */
export function linkData(host: SimulatedHost, by: Crossing | undefined, from: Vec3, to: Vec3): OffMeshLinkData {
    if (!by?.any) return NO_LINK;
    const on = rowOf(by.link), given = by.index >= 0;
    const row = on ? host.valuesByName(on, given ? LINKS : LINK) as unknown as (LinkRow & LinksRow) | undefined : undefined;
    const info = given ? row?.all[by.index] : row?.info, seen = given ? row?.seen[by.index] : row?.seen;
    let ends = by.back ? [to, from] as const : [from, to] as const;
    if (seen?.on) ends = [seen.start.add(seen.aside.scale(by.along)), seen.end.add(seen.aside.scale(by.along))];
    return Object.freeze({
        valid: true, activated: !!info && info.enabled && !info.closed, startPos: ends[by.back ? 1 : 0], endPos: ends[by.back ? 0 : 1],
        owner: by.link as OffMeshLinkData["owner"],
    });
}
