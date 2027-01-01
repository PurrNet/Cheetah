// What another object spawned earlier in the same tick: it is there for an `if` once its fields can be read, never
// before, when they would read 0 and what is written would be lost
import { Events, on, Simulated, simulate, type i32 } from "@purrnet/cheetah";

export class Bullet extends Simulated {
    speed: i32 = 7;
}

export class Gun extends Simulated {
    kept: Bullet | null = null;
    any: Simulated | null = null;
    mine: i32 = 0;

    @on(Events.Started) static begin() { Gun.spawn({}); Watcher.spawn({}); }

    @simulate tick() {
        this.kept = Bullet.spawn({ speed: 5 });
        this.any = this.kept;
        if (this.kept) this.mine = this.kept.speed; // Its own is there at once
        for (const watcher of Watcher.findAll()) watcher.gun = this;
    }
}

export class Watcher extends Simulated {
    gun: Gun | null = null;
    read: i32 = -1;
    none: i32 = 0;
    any: i32 = 0;

    @simulate late() {
        const gun = this.gun;
        if (!gun) return;
        if (gun.kept) this.read = gun.kept.speed;
        if (gun.kept !== null) gun.kept.speed = 9;
        if (gun.kept === null) this.none++;
        if (gun.any) this.any++; // Of no class, there is no field to wait for
    }
}
