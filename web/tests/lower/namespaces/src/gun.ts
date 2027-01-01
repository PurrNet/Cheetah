// A file of the game's imported whole, `import * as units`, and asked for its classes, their statics, its functions and its
// constants. Physics3D is imported and nothing uses it: the game has the 2D physics of units.ts
import { Events, on, Physics2D, Physics3D, simulate, Simulated, Vec3, View, type f32, type i32 } from "@purrnet/cheetah";
import * as units from "./units.js";

export class Gun extends Simulated {
    last: units.Bullet | null = null;
    bag: units.Bag = new units.Bag();
    shots: units.Shot[] = [];
    kind: units.Kind = units.Kind.Fast;
    fast: f32 = 0;

    @on(Events.Started) static open() {
        new Gun();
        new Big(1);
        new units.Bullet(4);
        units.Bullet.spawn({ n: 3 });
        units.BulletEntity.spawn({ bullet: { n: 2 } });
    }

    @simulate shoot() {
        this.last = new units.Bullet(2);
        units.Bullet.made += 1;
        this.fast = units.clamp(units.SPEED, 2) + units.Bullet
            .total();
        this.bag.add(units.Bullet.made);
        this.bag = units.Bag.of(3);
        for (const one of units.Bullet.findAll()) if (one.kind === units.Kind.Slow) one.hit(1);
        this.shots.push({ at: Vec3.zero, by: units.NAMES.length });
        View(() => console.log(units.Bullet.made, units.Bullet.name));
    }

    @on(Physics2D.Touched) met(e: Physics2D.Touched) { if (e.other instanceof units.Bullet) e.other.hit(1); }

    @simulate static near(other: units.Bullet) { if (other.n < 0) other.destroy(); }
}

export class Big extends units.Bullet { more: i32 = 1; }
