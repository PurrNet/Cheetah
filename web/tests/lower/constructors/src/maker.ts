import { Events, on, simulate, Simulated, Vec3, type i32 } from "@purrnet/cheetah";
import { Elite, Flag, Scout, Ship, Unit } from "./units.js";

export class Maker extends Simulated {
    ticks: i32 = 0;
    unit: Unit | null = null;
    spawned: Elite | null = null;
    made: Elite | null = null;
    scout: Scout | null = null;
    flags: Flag[] = [];
    read: i32 = 0;
    hull: i32 = 0;

    @simulate go() {
        this.ticks++;
        if (this.ticks !== 1) return;

        this.unit = new Unit(2.5);
        this.read = this.unit.hp; // 11, at once
        this.unit.hp = 30;
        this.unit.position = new Vec3(1, 2, 3);
        this.made = new Elite(this.unit);
        this.scout = new Scout(4, 20);

        // The place that each gives, and under another
        const under = new Unit(0);
        under.position = new Vec3(100, 0, 0);
        this.flags.push(new Flag(), new Flag(new Vec3(8, 0, 0)), Flag.spawn({ position: new Vec3(9, 9, 9) }), Flag.spawn({ parent: under }));

        // The spawn's own values come after the constructor's
        const ship = Ship.spawn({ position: new Vec3(0, 50, 0), hull: { size: 7 }, engine: { kept: 8 } });
        this.hull = ship.hull.size * 100 + ship.hull.twice;
        ship.body.velocity = new Vec3(0, 0, 1);
        Ship.spawn();
        new Scout(1); // Kept by no one
    }

    @on(Events.PlayerJoined) static joined(e: Events.PlayerJoined) {
        new Flag(new Vec3(0, 0, 60), e.player);
    }
    @on(Events.Started) static start() { new Maker(); }
}
