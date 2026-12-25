// pointAtHeight's null, each way TypeScript checks it: an early return, === null, a non-null assertion
import { Events, Input, on, simulate, Simulated, Vec3, type Devices } from "@purrnet/cheetah";

export class Aim extends Input {
    ground = Vec3.zero;
    ceiling = Vec3.zero;
    missed = false;

    sample(devices: Devices) {
        const ray = devices.camera.pointerRay();
        const top = ray.pointAtHeight(10);
        this.missed = top === null;
        this.ceiling = ray.pointAtHeight(10)!;
        const ground = ray.pointAtHeight(0);
        if (!ground) return;
        this.ground = ground.add(new Vec3(0, 0.5, 0));
    }
}

export class Marker extends Simulated {
    at = Vec3.zero;

    @on(Events.PlayerJoined) static join(joined: Events.PlayerJoined) {
        Marker.spawn({}).giveOwnership(joined.player);
    }

    @simulate follow(aim: Aim) {
        if (!aim.missed) this.at = aim.ground;
    }
}
