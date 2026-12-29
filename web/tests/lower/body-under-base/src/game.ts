// A base class whose only objects are of classes under it that have a body: its own methods, and what reads one of it,
// have that body's place. compiler/tests/e2e/web_body_under_base_run_test.c runs it
import { defineEntity, Events, Match, on, Physics3D, Quat, simulate, Simulated, Vec3, type i32 } from "@purrnet/cheetah";

export abstract class Pickup extends Simulated {
    spins: i32 = 0;
    touches: i32 = 0;
    at = Vec3.zero;

    @simulate spin() {
        this.spins += 1;
        this.rotation = this.rotation.mul(Quat.axisAngle(Vec3.up, Match.deltaTime));
    }

    @on(Physics3D.Touched) touched() {
        this.touches += 1;
        this.at = this.position;
    }

    lift() { this.position = this.position.add(new Vec3(0, 0.5, 0)); }
}

export class Coin extends Pickup {
    points: i32 = 1;
    risen: i32 = 0;

    @simulate rise() {
        if (this.risen > 3) return;
        this.risen += 1;
        this.lift();
    }
}

export class Finder extends Simulated {
    found = Vec3.zero;

    @simulate look() {
        for (const p of Pickup.findAll()) this.found = p.position;
    }

    @on(Events.Started) static start() {
        CoinBox.spawn({ position: new Vec3(3, 0, 0) });
        Finder.spawn();
    }
}

export const CoinBox = defineEntity({
    coin: Coin,
    body: new Physics3D.Body({ type: "static" }),
    feel: new Physics3D.SphereCollider({ trigger: true }),
});
