// A game's own classes with the names of the 2D physics package's: each is its own, the package's is written Box2D.Hit.
import { defineEntity, Events, MatchEvent, on, Physics2D, simulate, Simulated, Vec2, type i32 } from "@purrnet/cheetah";

export class Hit extends MatchEvent { damage: i32 = 1; }
export class Circle extends Simulated { radius: i32 = 1; }
export class Box extends Simulated { size: i32 = 3; }

export class Ball extends Simulated {
    bumps: i32 = 0;
    near: i32 = 0;

    @on(Physics2D.Hit) bump(h: Physics2D.Hit) { if (h.speed > 0) this.send(Hit, { damage: 2 }); }
    @on(Hit) hit(h: Hit) { this.bumps += h.damage; }

    @simulate look() {
        this.near = Physics2D.overlap(new Physics2D.CircleCollider({ radius: 2 }), Vec2.zero).length;
    }

    @on(Events.Started) static start() {
        Level.spawn();
        Marble.spawn();
        Circle.spawn();
        Box.spawn();
    }
}

export const Level = defineEntity({
    body: new Physics2D.Body({ type: "static" }),
    tiles: new Physics2D.TilemapCollider({ columns: 3, rows: 2, tileSize: new Vec2(1, 1), solid: [1, 1, 1, 1, 0, 1] }),
});
export const Marble = defineEntity({ ball: Ball, body: new Physics2D.Body(), round: new Physics2D.CircleCollider() });
