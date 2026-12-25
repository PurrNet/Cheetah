// A 2D body turns by an angle and is placed by a Vec2: its object's Vec3 and Quat can't set it, and its Quat can't be read.
import { defineEntity, Physics2D, Quat, simulate, Simulated, Vec2, Vec3 } from "@purrnet/cheetah";

export class CrateState extends Simulated {
    turn = Quat.identity;

    @simulate move() {
        this.position = new Vec3(1, 2, 0); // expect: PTS0002
    }

    @simulate spin() {
        this.rotation = Quat.identity; // expect: PTS0002
    }

    @simulate look() {
        this.turn = this.rotation; // expect: PTS0002
    }

    @simulate others() {
        for (const crate of Crate.findAll()) {
            this.turn = crate.rotation; // expect: PTS0002
        }
    }
}

export const Crate = defineEntity({
    state: CrateState,
    body: new Physics2D.Body({}),
    box: new Physics2D.BoxCollider({ size: new Vec2(1, 1) }),
});

export class Magnet extends Simulated {
    turn = Quat.identity;

    @simulate pull() {
        for (const crate of CrateState.findAll()) {
            crate.position = Vec3.zero; // expect: PTS0002
        }
    }

    @simulate copy() {
        for (const crate of CrateState.findAll()) {
            this.turn = crate.rotation; // expect: PTS0002
        }
    }
}
