// A module handed the object it's on, of whatever class: the place of one with a body is its Body's, and of any other its
// Transform's. Which it is is asked as the match runs
import { defineEntity, Events, on, Physics3D, Quat, simulate, Simulated, Vec3, type i32 } from "@purrnet/cheetah";

export class Lift {
    from = Vec3.zero;
    turn = Quat.identity;
    lifts: i32 = 0;

    tick(owner: Simulated): void {
        if (this.lifts === 0) this.from = owner.position;
        this.lifts++;
        owner.position = owner.position.add(new Vec3(0, 1, 0));
        this.turn = owner.rotation;
        owner.rotation = this.turn;
    }
}

export class CrateState extends Simulated {
    lift = new Lift();

    @simulate step(): void {
        this.lift.tick(this);
    }

    @on(Events.Started) static started(): void {
        Crate.spawn({ position: Vec3.zero });
        Ghost.spawn({ position: Vec3.zero });
    }
}

export const Crate = defineEntity({
    state: CrateState,
    body: new Physics3D.Body({}),
    sphere: new Physics3D.SphereCollider({ radius: 1 }),
});

export class Ghost extends Simulated {
    lift = new Lift();

    @simulate step(): void {
        this.lift.tick(this);
    }
}
