// The page changes one part of a constant, and the match reads that one, a part that may be that one, or all of it.
import { Simulated, simulate, type i32 } from "@purrnet/cheetah";

interface Level { hp: i32; seen: boolean; gaps: i32[] }
interface Music { track: i32; on: boolean }
const SETTINGS: { speed: number; volume: number; music: Music } = { speed: 4, volume: 1, music: { track: 1, on: true } };
const ANY = { speed: 4, volume: 1 }, NAMED = { speed: 4, volume: 1 }, SET = { speed: 4, volume: 1 }, MERGED = { speed: 4, volume: 1 }, PANEL = { ship: { speed: 4, size: 1 } };
const LEVELS: Level[] = [{ hp: 3, seen: false, gaps: [1] }, { hp: 4, seen: true, gaps: [] }], BASE = { a: 1, b: 2 }, OVER = { ...BASE, c: 3 };
declare function slider(on: object, name: string): void;
export function page(key: "speed" | "volume", to: { volume: number }) {
    SETTINGS.volume = 2;
    SETTINGS.music.track += 1;
    ANY[key] = 9;
    NAMED["volume"] = 3;
    Reflect.set(SET, "volume", 3);
    Object.assign(MERGED, to);
    slider(PANEL.ship, "size");
    for (const level of LEVELS) level.seen = true;
    BASE.b = 3;
}

export class Parts extends Simulated {
    n = 0; at: i32 = 0; level: Level = { hp: 1, seen: false, gaps: [] };
    @simulate changed() {
        this.n = SETTINGS.volume; // expect: PTS0003 includes: SETTINGS changes while the game runs. Make it a static field of a simulated class.
        this.n = SETTINGS.music.track; // expect: PTS0003 includes: SETTINGS changes while the game runs.
        this.n = ANY.speed; // expect: PTS0003 includes: ANY changes while the game runs.
        this.n = NAMED.volume; // expect: PTS0003 includes: NAMED changes while the game runs.
        this.n = SET.volume; // expect: PTS0003 includes: SET changes while the game runs.
        this.n = MERGED.volume; // expect: PTS0003 includes: MERGED changes while the game runs.
        this.n = PANEL.ship.size; // expect: PTS0003 includes: PANEL changes while the game runs.
        const { speed, volume } = SETTINGS; // expect: PTS0003 includes: SETTINGS changes while the game runs.
        this.n = speed + volume;
        if (LEVELS[this.at]!.seen) this.n = 1; // expect: PTS0003 includes: LEVELS changes while the game runs.
        this.n = OVER.b; // expect: PTS0003
    }
    @simulate whole() {
        this.n = LEVELS.find(l => l.hp > 3)!.hp; // expect: PTS0003 includes: LEVELS changes while the game runs.
        for (const level of LEVELS) this.n += level.hp; // expect: PTS0003 includes: LEVELS changes while the game runs.
        this.level = LEVELS[1]!; // expect: PTS0003 includes: LEVELS changes while the game runs.
    }
}
