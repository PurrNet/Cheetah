// A query's shape with no options has the size a collider with none has, written in the call or kept in a variable.
import { defineEntity, Events, on, Physics3D, simulate, Simulated, Vec3, type i32 } from "@purrnet/cheetah";

export class Bomb extends Simulated {
    near: i32 = 0;

    @simulate look() {
        const to = new Vec3(0, -5, 0);
        const ball = new Physics3D.SphereCollider();
        this.near = Physics3D.overlap(new Physics3D.SphereCollider(), this.position).length
            + Physics3D.overlap(new Physics3D.BoxCollider({}), this.position).length
            + Physics3D.overlap(ball, this.position).length
            + Physics3D.castAll(new Physics3D.CapsuleCollider(), this.position, to).length;
        if (Physics3D.cast(new Physics3D.BoxCollider(), this.position, to)) this.near += 1;
    }

    @on(Events.Started) static start() { Mine.spawn(); }
}

export const Mine = defineEntity({ bomb: Bomb });
