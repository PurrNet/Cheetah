// The same gun in 2D, in the page's pixels. Its classes and what defines their entities are in one file here.
import { defineEntity, Events, Input, on, Physics2D, simulate, Simulated, Vec2, Vec3, type Devices, type f32, type i32 } from "@purrnet/cheetah";

export class Trigger extends Input {
    fire = false;

    sample({ keyboard }: Devices) {
        this.fire = keyboard.space.pressed;
    }
}

export class Bullet extends Simulated {
    from = Vec3.zero;

    constructor(x: f32 = 0, y: f32 = 0, public speed: f32 = 0, public damage: i32 = 1) {
        super();
        this.position = new Vec3(x, y, 0);
        this.from = this.position;
    }

    @simulate fly(body: Physics2D.Body) {
        body.velocity = new Vec2(this.speed, 0);
    }

    @on(Physics2D.Touched) hit(e: Physics2D.Touched) {
        if (!(e.other instanceof Target)) return;
        e.other.hp -= this.damage;
        Gun.landed.push(this.position.x - this.from.x);
        this.destroy();
    }
}

export class Target extends Simulated {
    constructor(public lane: i32 = 0, public hp: i32 = 100) {
        super();
        this.position = new Vec3(500, 100 + lane * 100, 0);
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
        const lane: i32 = Gun.fired % 3;
        if (lane === 2) Bullet.spawn({ position: new Vec3(40, 300, 0), speed: 900, damage: 2 });
        else new Bullet(40, 100 + lane * 100, 900 - lane * 100);
        Gun.fired++;
    }
}

export const Shot = defineEntity({
    bullet: Bullet,
    body: new Physics2D.Body({ gravityScale: 0, bullet: true }),
    circle: new Physics2D.CircleCollider({ radius: 5 }),
});

export const Board = defineEntity({
    target: Target,
    body: new Physics2D.Body({ type: "static" }),
    box: new Physics2D.BoxCollider({ size: new Vec2(40, 60) }),
});
