// What the camera hasn't, and what can't be changed of it
import { Input, Vec3, type Devices } from "@purrnet/cheetah";

export class Look extends Input {
    zoom = 0;
    place = Vec3.zero;

    sample(devices: Devices) {
        this.zoom = devices.camera.zoom; // expect: PTS0010 PTS0002
        this.place = devices.camera.getWorldDirection(Vec3.zero); // expect: PTS0010 PTS0002
    }
}
