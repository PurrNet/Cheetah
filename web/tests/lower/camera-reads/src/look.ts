// The camera every input carries, read in sample by Three.js's names (devices.camera.position, .quaternion, .fov,
// .aspect, .near, .far, .getWorldDirection()): this frame's, as the page wrote it, so the input's fields set from it
// are what PlayerCamera.of says of the same tick. Beside pointerRay, which still asks the page's own camera.
import { Events, Input, on, Quat, simulate, Simulated, Vec3, type Devices } from "@purrnet/cheetah";

export class Look extends Input {
    position = Vec3.zero;
    turn = Quat.identity;
    fov = 0;
    aspect = 0;
    near = 0;
    far = 0;
    ahead = Vec3.zero;
    /** Half the height the camera sees at its far plane. */
    halfHeight = 0;
    origin = Vec3.zero;

    sample(devices: Devices) {
        const cam = devices.camera;
        this.position = cam.position;
        this.turn = devices.camera.quaternion;
        this.fov = cam.fov;
        this.aspect = cam.aspect;
        this.near = cam.near;
        this.far = devices.camera.far;
        this.ahead = cam.position.add(cam.getWorldDirection().scale(10));
        this.halfHeight = this.far * Math.tan(this.fov * 0.5 * Math.PI / 180);
        this.origin = cam.pointerRay().origin;
    }
}

export class Eye extends Simulated {
    ahead = Vec3.zero;
    turn = Quat.identity;

    @on(Events.PlayerJoined) static join(joined: Events.PlayerJoined) {
        Eye.spawn({}).giveOwnership(joined.player);
    }

    @simulate follow(look: Look) {
        this.position = look.position;
        this.ahead = look.ahead;
        this.turn = look.turn;
    }
}
