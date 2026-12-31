// What is marked in a class that isn't simulated, which no match runs
import { command, dev, Events, local, matchResult, on, onChanged, simulate, Simulated, worker, type f32, type i32 } from "@purrnet/cheetah";

export class Gate extends Simulated {
    open: i32 = 0;
    slot: Slot = new Slot();
    @simulate tick() { this.open += this.slot.at; }
}

export class Lamp {
    @matchResult lit: i32 = 0; // expect: PTS0004
    @simulate tick() { this.lit += 1; } // expect: PTS0004
    @on(Events.Spawned) made() { this.lit += 1; } // expect: PTS0004
    @onChanged("lit") @local shine() {} // expect: PTS0004
    @command turn() { this.lit += 1; } // expect: PTS0004
    @dev @command @local dim() { this.lit = 0; }
    @worker static async twice(all: f32[]): Promise<f32[]> { return all.map(one => one * 2); }
    plain() { this.lit += 1; }
}

export class Slot {
    at: i32 = 0;
    @simulate tick() { this.at += 1; } // expect: PTS0004
}

export function made() {
    return class Inner {
        @simulate tick() {} // expect: PTS0004
    };
}
