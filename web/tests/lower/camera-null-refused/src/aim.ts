// pointAtHeight's null used without a check
import { Input, Vec3, type Devices } from "@purrnet/cheetah";

export class Aim extends Input {
    ground = Vec3.zero;
    height = 0;

    sample(devices: Devices) {
        const ray = devices.camera.pointerRay();
        this.ground = ray.pointAtHeight(0); // expect: PTS0010 PTS0002
        this.height = ray.pointAtHeight(0).y; // expect: PTS0010 PTS0002
        const p = ray.pointAtHeight(1);
        this.ground = p.add(Vec3.one); // expect: PTS0010 PTS0002
    }
}
