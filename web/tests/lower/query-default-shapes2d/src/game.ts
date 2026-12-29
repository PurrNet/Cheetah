// A 2D query's shape with no options has the size a collider with none has, written in the call or kept in a variable.
import { defineEntity, Events, on, Physics2D, simulate, Simulated, Vec2, type i32 } from "@purrnet/cheetah";

export class Bomb extends Simulated {
    near: i32 = 0;

    @simulate look() {
        const to = new Vec2(0, -5);
        const ball = new Physics2D.CircleCollider();
        this.near = Physics2D.overlap(new Physics2D.CircleCollider(), Vec2.zero).length
            + Physics2D.overlap(new Physics2D.BoxCollider({}), Vec2.zero).length
            + Physics2D.overlap(ball, Vec2.zero).length
            + Physics2D.castAll(new Physics2D.CapsuleCollider(), Vec2.zero, to).length;
        if (Physics2D.cast(new Physics2D.BoxCollider(), Vec2.zero, to)) this.near += 1;
    }

    @on(Events.Started) static start() { Mine.spawn(); }
}

export const Mine = defineEntity({ bomb: Bomb });
