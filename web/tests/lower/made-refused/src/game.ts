// What waits for an entity's own @on(Events.EarlySpawned), on the tick that spawns it: its class's methods.
import { defineEntity, Events, Match, on, Physics3D, simulate, Simulated, type i32 } from "@purrnet/cheetah";

export class Crate extends Simulated {
    hp: i32 = 5;
    wear(by: i32): i32 { this.hp -= by; return this.hp; }
    kept(): i32 { return 1; }
}

export const Barrel = defineEntity({ crate: Crate, body: new Physics3D.Body({ mass: 2 }), box: new Physics3D.BoxCollider() });

export class Maker extends Simulated {
    x: i32 = 0;
    crate: Crate | null = null;
    last: Crate | null = null;

    @simulate go() {
        const crate = Crate.spawn({});
        crate.hp = 3;
        crate.wear(2); // expect: PTS0002 includes: This Crate spawns at the end of the tick, and its @on(Events.EarlySpawned) runs then, so wear() can't be called on it yet.
        this.x += Crate.spawn({}).wear(2); // expect: PTS0002 includes: Call wear() in an @on(Events.EarlySpawned) method of Crate, or here after await Match.nextTick().
        this.x += crate.kept();
        const barrel = Barrel.spawn({});
        barrel.crate.wear(1); // expect: PTS0002 includes: This Barrel spawns
        const its = barrel.crate;
        its.wear(1); // expect: PTS0002
    }

    /** By any name it has, and until each is another's. */
    @simulate names() {
        const crate = Crate.spawn({});
        this.crate = crate;
        this.crate.wear(2); // expect: PTS0002
        let other = this.last;
        if (this.x > 3) other = crate;
        else if (other !== null) other.wear(2);
        this.crate = this.last;
        if (this.crate !== null) this.crate.wear(2);
    }

    /** A wait is over once the tick is, on every way to a line. */
    @on(Events.EarlySpawned) async waits() {
        const crate = Crate.spawn({});
        if (this.x > 3) {
            await Match.nextTick();
            crate.wear(1);
        }
        crate.wear(2); // expect: PTS0002
        await Match.wait(0.1);
        crate.wear(3);
    }
}
