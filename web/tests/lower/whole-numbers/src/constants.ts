// A constant whose numbers are all whole goes into an i32 by a key that is worked out, whatever type it's written with.
import { Events, on, Simulated, type i32 } from "@purrnet/cheetah";

type Wave = { count: number; gap: number };
const PRICES: Record<string, number> = { bow: 3, sword: 5 };
const WAVES: Wave[] = [{ count: 3, gap: 0.5 }, { count: 8, gap: 0.25 }];
const MAP = [[0, 1, 1], [1, 0, 0]];

export class Shop extends Simulated {
    gold: i32 = 20;
    tile: i32 = 0;
    item = "bow";
    wave: i32 = 0;

    @on(Events.Started) static start() { Shop.spawn({}); }

    @on(Events.Spawned) buy() {
        this.gold -= PRICES[this.item];
        this.gold += WAVES[this.wave]!.count;
        this.tile = MAP[this.wave]![2]!;
        for (const { count } of WAVES) this.gold += count;
        for (const row of MAP) for (const tile of row) this.tile += tile;
    }
}
