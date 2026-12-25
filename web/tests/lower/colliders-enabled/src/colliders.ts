// Colliders turned off and on by `enabled`: a method's own, a second of a kind by its name, another entity's, and one
// that starts off. It is read back. A layer set as the game runs, and a lock, which the definition says nothing of, have a
// component to be set in, and each of the body's colliders has its layer.
import { command, defineEntity, on, Events, Physics3D, simulate, Simulated, Vec3, view, type Sender } from "@purrnet/cheetah";

declare function show(...values: unknown[]): void;

export class Door extends Simulated {
    ticks = 0;
    open = false;

    @simulate
    swing(body: Physics3D.Body, box: Physics3D.BoxCollider, lintel: Physics3D.BoxCollider, knob: Physics3D.SphereCollider) {
        this.ticks += 1;
        box.enabled = this.ticks < 60;
        lintel.enabled = false;
        knob.enabled = !box.enabled && knob.radius > 1;
        this.open = !box.enabled || !lintel.enabled;
        body.layer = 2;
        if (this.shut(box)) box.enabled = true;
    }

    shut(box: Physics3D.BoxCollider): boolean {
        return !box.enabled;
    }

    @on(Events.Started)
    static begin() {
        Gate.spawn({ position: Vec3.zero, box: { enabled: false }, lintel: { enabled: Keys.found } });
    }

    @view
    static draw(box: Physics3D.BoxCollider) {
        show(box.enabled);
    }
}

export const Gate = defineEntity({
    door: Door,
    body: new Physics3D.Body({ type: "static" }),
    box: new Physics3D.BoxCollider({ size: new Vec3(2, 3, 0.2) }),
    lintel: new Physics3D.BoxCollider({ size: new Vec3(3, 0.5, 0.5), offset: new Vec3(0, 3, 0), enabled: true }),
    knob: new Physics3D.SphereCollider({ radius: 0.1, enabled: false }),
    floor: new Physics3D.MeshCollider({ vertices: [], indices: [] }),
    ramp: new Physics3D.HullCollider({ vertices: [] }),
});

export class Keys extends Simulated {
    static found = false;

    @command
    static unlock(_sender: Sender) {
        for (const gate of Gate.findAll()) {
            gate.box.enabled = false;
            gate.lintel.enabled = gate.box.enabled;
            gate.floor.enabled = false;
            gate.body.lockRotationX = true;
            if (gate.ramp.enabled) gate.ramp.enabled = false;
        }
    }
}
