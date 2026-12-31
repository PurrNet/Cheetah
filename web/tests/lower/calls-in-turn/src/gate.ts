// What the engine's own members are given is worked out once, in TypeScript's order, whatever the Purr they become does with it
import { AnimatorController, defineEntity, Events, Geometry, on, Physics3D, PurrAnimator, Simulated, simulate, Vec2, Vec3, type i32 } from "@purrnet/cheetah";

export const Moves = AnimatorController.define({
    params: { Ready: "bool" },
    layers: [{ name: "Base", states: { Idle: { duration: 1, loop: true } } }],
});

export class Gate extends Simulated {
    shots: i32 = 0;
    way = Vec3.zero;

    bump(by: i32): i32 { this.shots = this.shots * 10 + by; return by; }
    say(by: i32): string { this.bump(by); return "Idle"; }
    side(by: i32): Vec3 { this.bump(by); return new Vec3(by, 0, 0); }
    layer(): i32 { return this.shots; }

    @on(Events.Started) static begin() { GateEntity.spawn({}); }

    // Where from comes after which way, and an option comes where it's written
    @simulate looks() {
        if (Physics3D.sweep(this, this.side(1), { from: this.side(2) }) !== null) this.shots = 0;
        Physics3D.sweepAll(this, this.way, { includeStart: this.bump(1) > 0, from: this.way });
        const hit = Physics3D.raycast(this.way, this.side(1), { mask: this.bump(2), category: this.bump(3) });
        if (hit) this.shots = 1;
    }

    // The layer is asked for once, though a state is looked for in it, and one that only reads may be asked twice
    @simulate plays(animator: PurrAnimator) {
        animator.play(this.say(1), this.bump(2));
        animator.crossFade(this.say(1), this.bump(2), this.bump(3));
        animator.play("Idle", this.layer());
        if (animator.hasState(this.bump(1), this.say(2))) this.shots = 0;
        if (this.shots > 1 && animator.hasState(this.layer(), "Idle")) this.shots = 0;
    }

    // What nothing takes is worked out all the same
    @simulate leaves(animator: PurrAnimator) {
        animator.getBool(this.say(1));
        const mesh = new Geometry.Mesh();
        mesh.addGrid(this.bump(1), this.bump(2), new Vec2(this.bump(3), 4));
        this.shots = mesh.triangleCount();
        animator.play("Idle", Math.random() > 0.5 ? 1 : 0);
    }
}

export const GateEntity = defineEntity({ gate: Gate, body: new Physics3D.Body(), box: new Physics3D.BoxCollider(), animator: new PurrAnimator({ controller: Moves }) });
