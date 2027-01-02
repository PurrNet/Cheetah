// The same in 2D: the constructor sets where the body is and how it's turned, by Vec3 and Quat. A spawn of the entity or of
// the class sets what it gives after the constructor.
import { defineEntity, Events, on, Physics2D, Quat, simulate, Simulated, Vec2, Vec3, type f32 } from "@purrnet/cheetah";

export class Bullet extends Simulated {
    from = Vec3.zero;

    constructor(x: f32 = 0, y: f32 = 0, public speed: f32 = 5) {
        super();
        this.position = new Vec3(x, y, 0);
        this.rotation = Quat.axisAngle(Vec3.forward, x);
        this.from = this.position;
    }

    ahead(): Vec3 {
        return this.position.add(Vec3.right);
    }

    @simulate fly(body: Physics2D.Body) {
        body.velocity = new Vec2(this.speed, 0);
    }

    @on(Events.Started) static open() {
        const one = new Bullet(1, 2, 300);
        one.speed += 1;
        BulletEntity.spawn({ position: new Vec2(4, 5), bullet: { speed: 7 } });
        BulletEntity.spawn();
        BulletEntity.spawn({ rotation: Quat.axisAngle(Vec3.forward, 1) });
        Bullet.spawn({ position: one.ahead(), rotation: one.rotation, speed: 9 });
        Wall.spawn({ position: new Vec3(1, 1, 0) });
        new Wall();
    }
}

/** With no constructor, in an entity that says where its body is. */
export class Wall extends Simulated {}

export const BulletEntity = defineEntity({
    bullet: Bullet,
    body: new Physics2D.Body({ position: new Vec2(9, 9), gravityScale: 0 }),
    circle: new Physics2D.CircleCollider({ radius: 0.2 }),
});

export const WallEntity = defineEntity({
    wall: Wall,
    body: new Physics2D.Body({ type: "static", position: new Vec2(0, -4) }),
    box: new Physics2D.BoxCollider({ size: new Vec2(20, 1) }),
});
