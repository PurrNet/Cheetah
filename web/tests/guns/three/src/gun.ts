// A gun fired with the space bar at three targets. It makes its bullets with `new`, and now and then with `Bullet.spawn`, and
// imports no defineEntity: the one that has Bullet (entities.ts) is what both make, with the body that alone moves it.
import { Events, Input, on, Physics3D, simulate, Simulated, Vec3, type Devices, type f32, type i32 } from "@purrnet/cheetah";

export class Trigger extends Input {
    fire = false;

    sample({ keyboard }: Devices) {
        this.fire = keyboard.space.pressed;
    }
}

export class Smoke extends Simulated {
    puffs: i32;

    constructor(puffs: i32 = 3) {
        super();
        this.puffs = puffs;
    }
}

export class Bullet extends Simulated {
    from = Vec3.zero;

    constructor(at: Vec3 = Vec3.zero, public speed: f32 = 0, public damage: i32 = 1) {
        super();
        this.position = at;
        this.from = at;
    }

    @simulate fly(body: Physics3D.Body, smoke: Smoke) {
        body.velocity = new Vec3(this.speed, 0, 0);
        if (smoke.puffs > 0) smoke.puffs--;
    }

    @on(Physics3D.Touched) hit(e: Physics3D.Touched) {
        if (!(e.other instanceof Target)) return;
        e.other.hp -= this.damage;
        Gun.landed.push(this.position.x - this.from.x);
        this.destroy();
    }
}

export class Target extends Simulated {
    constructor(public lane: i32 = 0, public hp: i32 = 100) {
        super();
        this.position = new Vec3(10, 0, lane * 3);
    }
}

export class Gun extends Simulated {
    static ticks: i32 = 0;
    static fired: i32 = 0;
    static landed: f32[] = [];
    wait: i32 = 0;

    @on(Events.Started) static open() {
        new Gun();
        for (let lane: i32 = 0; lane < 3; lane++) new Target(lane, 50 + lane);
    }

    @simulate static count() {
        Gun.ticks++;
    }

    @simulate shoot(trigger: Trigger) {
        if (this.wait > 0) this.wait--;
        if (!trigger.fire || this.wait > 0) return;
        this.wait = 6;
        const lane: i32 = Gun.fired % 3, at = new Vec3(0, 0, lane * 3);
        if (lane === 2) Bullet.spawn({ position: at, speed: 30, damage: 2 });
        else new Bullet(at, 300 / (lane + 10));
        Gun.fired++;
    }
}
