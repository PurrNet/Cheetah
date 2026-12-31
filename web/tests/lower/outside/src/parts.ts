// The page changes one part of a constant, and the match reads another.
import { Events, on, Simulated, simulate, type i32 } from "@purrnet/cheetah";

interface Level { hp: i32; seen: boolean; gaps: i32[] }
interface Music { track: i32; on: boolean }
const SETTINGS: { speed: number; volume: number; music: Music } = { speed: 4, volume: 1, music: { track: 1, on: true } };
const NAMED = { speed: 4, volume: 1 }, SET = { speed: 4, volume: 1 }, MERGED = { speed: 4, volume: 1 }, PANEL = { ship: { speed: 4, size: 1 } };
const LEVELS: Level[] = [{ hp: 3, seen: false, gaps: [1] }, { hp: 4, seen: true, gaps: [] }], BASE = { a: 1, b: 2 }, OVER = { ...BASE, c: 3 };
declare function slider(on: object, name: string): void;
export function page(to: { volume: number }) {
    SETTINGS.volume = 2;
    SETTINGS.music.track += 1;
    NAMED["volume"] = 3;
    Reflect.set(SET, "volume", 3);
    Object.assign(MERGED, to);
    slider(PANEL.ship, "size");
    for (const level of LEVELS) level.seen = true;
    BASE.b = 3;
}

export class Parts extends Simulated {
    n = SETTINGS.speed; at: i32 = 0; list: i32[] = [];
    @on(Events.Started) static start() { Parts.spawn(); }
    @simulate reads() {
        this.n = SETTINGS.speed + SETTINGS["speed"] + NAMED.speed + SET.speed + MERGED.speed + PANEL.ship.speed + OVER.a + OVER.c;
        if (SETTINGS.music.on) this.n += 1;
        const { speed, music: { on } } = SETTINGS;
        this.n += on ? speed : 0;
        this.n += LEVELS[this.at]!.hp + LEVELS.length + LEVELS[1]!.hp + LEVELS[0]!.gaps[0]!;
        this.list = LEVELS[0]!.gaps;
        for (const gap of LEVELS[0]!.gaps) this.n += gap;
    }
}
