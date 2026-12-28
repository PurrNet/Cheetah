// What a shared module can't be handed, in a game with 2D physics
import { defineEntity, Events, on, Physics2D, Quat, simulate, Simulated, Vec2, type i32 } from "@purrnet/cheetah";

export class Turn {
    turn = Quat.identity;
    turns: i32 = 0;

    tick(owner: Simulated): void {
        this.turns++;
        this.turn = owner.rotation; // expect: PTS0002 includes: Narrow it first with x instanceof MyClass
    }

    then(done: () => void): void { // expect: PTS0001
        done();
    }
}

export class CrateState extends Simulated {
    turn = new Turn();

    @simulate step(): void {
        this.turn.tick(this);
        this.turn.then(() => { this.turn.turns = 0; });
    }

    @on(Events.Started) static started(): void {
        Crate.spawn({ position: new Vec2(0, 0) });
    }
}

export const Crate = defineEntity({
    state: CrateState,
    body: new Physics2D.Body({}),
    box: new Physics2D.BoxCollider({ size: new Vec2(1, 1) }),
});
