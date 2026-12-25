// A sample that reads only the camera's own place, turn and lens (devices.camera.position, .quaternion, .fov,
// .getWorldDirection()): the camera every input carries, so the page writes no PurrPageCamera for it and Sample
// doesn't take one.
import { Input, Quat, Vec3, type Devices } from "@purrnet/cheetah";

export class Look extends Input {
    position = Vec3.zero;
    turn = Quat.identity;
    fov = 0;
    ahead = Vec3.zero;

    sample(devices: Devices) {
        const cam = devices.camera;
        this.position = cam.position;
        this.turn = cam.quaternion;
        this.fov = cam.fov;
        this.ahead = cam.getWorldDirection();
    }
}
