// What purr refuses of a call for what the method called reaches, each at its line.
import { command, Events, Input, on, simulate, Simulated, Physics3D, Vec3, type Devices, type i32, type Sender } from "@purrnet/cheetah";

export class Crate extends Simulated {
    hp: i32 = 5;
    static full: i32 = 0;
    wear(by: i32): i32 { this.hp -= by; return this.hp; }
    kept(): i32 { return 1; }
    static any(): boolean { return Crate.counted() > 0; }
    static counted(): i32 {
        let n: i32 = 0;
        for (const crate of Crate.findAll()) n += crate.hp;
        return n;
    }
    /** What its owner had in sight: another crate's owner isn't who this code runs for. */
    aimed(): boolean { return Physics3D.raycast(this.position, this.position.add(new Vec3(0, 0, 9)), { rewind: true }) !== null; }
    static isFull(): boolean { return Crate.full > 3; }
}

export class Keys extends Input {
    near = false;
    full = false;
    sample(d: Devices) {
        this.near = d.keyboard.space.down && Crate.any(); // expect: PURR includes: is an input, read from the devices alone, and this needs
        this.full = Crate.isFull(); // expect: PURR includes: is an input, read from the devices alone, and this needs
    }
}

export class Maker extends Simulated {
    x: i32 = 0;
    crate: Crate | null = null;

    @on(Events.PlayerJoined) static joined(_e: Events.PlayerJoined) { Maker.spawn({}); }

    @simulate go(keys: Keys) {
        const crate = Crate.spawn({});
        crate.wear(2); // expect: PURR includes: finds nothing here: what it's called on is spawned at the end of the tick
        this.x += Crate.spawn({}).wear(2); // expect: PURR includes: finds nothing here
        this.x += crate.kept();
        if (keys.near) this.x += 1;
        if (this.crate !== null && this.crate.aimed()) this.x += 1; // expect: PURR includes: uses the world as its player saw it
    }
}
