// Each player's camera, which every input carries (PlayerCamera.of): read in a @simulate method and an @on handler,
// each member of it, and the way it looks (a Three.js camera looks along its own -z).
import { Events, Input, noPlayer, on, PlayerCamera, simulate, Simulated, Vec3, type Devices, type PlayerID } from "@purrnet/cheetah";

export class Controls extends Input {
    jump = false;

    sample(devices: Devices) {
        this.jump = devices.keyboard.space.pressed;
    }
}

export class Watcher extends Simulated {
    watching: PlayerID = noPlayer;
    eye = Vec3.zero;
    forward = Vec3.zero;
    fov = 0;
    aspect = 0;
    near = 0;
    far = 0;
    flat = false;
    size = 0;
    /** Half the height the camera sees at its far plane. */
    halfHeight = 0;

    @on(Events.PlayerJoined) static join(joined: Events.PlayerJoined) {
        const cam = PlayerCamera.of(joined.player);
        Watcher.spawn({ watching: joined.player, eye: cam.position });
    }

    @simulate look(controls: Controls) {
        const cam = PlayerCamera.of(this.watching);
        this.eye = cam.position;
        this.forward = cam.quaternion.rotate(new Vec3(0, 0, -1));
        this.fov = cam.fov;
        this.aspect = cam.aspect;
        this.near = cam.near;
        this.far = PlayerCamera.of(this.watching).far;
        this.flat = cam.orthographic;
        this.size = cam.size;
        this.halfHeight = cam.orthographic ? cam.size : cam.far * Math.tan(cam.fov * 0.5 * Math.PI / 180);
        if (controls.jump) this.eye = this.eye.add(Vec3.up);
    }
}
