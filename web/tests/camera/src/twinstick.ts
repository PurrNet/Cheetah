// Aiming with the pointer through the camera the page draws with (devices.camera, devices.screen): a
// twin-stick shooter's aim. The ground
// under the pointer may be none (a pointer at the sky): pointAtHeight's null, checked. Each Shooter keeps its player's
// camera too, as every input carries it (PlayerCamera.of). Each player's machine predicts the Hunter that hunts them and
// the Lamps its camera is below (@shouldPredict), and shows the others as the match last confirmed them.
import { Events, Input, Match, noPlayer, on, PlayerCamera, Quat, shouldPredict, simulate, Simulated, Vec2, Vec3, type Devices, type f32, type i32, type PlayerID } from "@purrnet/cheetah";

export class Controls extends Input {
    move = Vec2.zero;
    /** The ground under the pointer, or (0, -1, 0) where the ray never reaches it. */
    aim = Vec3.zero;
    /** Whether the pointer's ray reaches the ground. */
    hits = false;
    /** Where it reaches the height of 100, or (0, -1, 0) where it never does. */
    above = Vec3.zero;
    origin = Vec3.zero;
    direction = Vec3.zero;
    /** The middle of the screen, 10 along the camera's view. */
    ahead = Vec3.zero;
    width = 0;
    height = 0;
    /** The camera every input carries, as sample reads it by Three.js's names. */
    seenEye = Vec3.zero;
    seenTurn = Quat.identity;
    seenFov = 0;
    seenLook = Vec3.zero;

    sample(devices: Devices) {
        const k = devices.keyboard;
        this.move = new Vec2((k.d.pressed ? 1 : 0) - (k.a.pressed ? 1 : 0), (k.w.pressed ? 1 : 0) - (k.s.pressed ? 1 : 0));
        const ray = devices.camera.pointerRay();
        const ground = ray.pointAtHeight(0);
        this.hits = ground !== null;
        if (ground) this.aim = ground;
        else this.aim = new Vec3(0, -1, 0);
        this.above = ray.pointAtHeight(100) ?? new Vec3(0, -1, 0);
        this.origin = ray.origin;
        this.direction = ray.direction;
        const screen = devices.screen;
        this.ahead = devices.camera.screenToWorld(new Vec2(screen.width / 2, screen.height / 2), 10);
        this.width = screen.width;
        this.height = devices.screen.height;
        this.seenEye = devices.camera.position;
        this.seenTurn = devices.camera.quaternion;
        this.seenFov = devices.camera.fov;
        this.seenLook = devices.camera.getWorldDirection();
    }
}

export class Shooter extends Simulated {
    who: PlayerID = noPlayer;
    aim = Vec3.zero;
    hits = false;
    above = Vec3.zero;
    origin = Vec3.zero;
    direction = Vec3.zero;
    ahead = Vec3.zero;
    width = 0;
    height = 0;
    /** Which way it faces on the ground: toward the ground under its player's pointer. */
    facing = new Vec3(0, 0, 1);
    /** Its player's camera, as their input carries it. */
    eye = Vec3.zero;
    turn = Quat.identity;
    fov = 0;
    aspect = 0;
    near = 0;
    far = 0;
    flat = false;
    /** Its player's camera, as their sample read it (devices.camera.position, ...). */
    seenEye = Vec3.zero;
    seenTurn = Quat.identity;
    seenFov = 0;
    seenLook = Vec3.zero;
    static joined = 0;

    @on(Events.PlayerJoined) static join(joined: Events.PlayerJoined) {
        const shooter = Shooter.spawn({ who: joined.player, position: new Vec3(Shooter.joined * 4 - 2, 0, 0) });
        shooter.giveOwnership(joined.player);
        Shooter.joined += 1;
    }

    @simulate aimAt(controls: Controls) {
        this.position = this.position.add(new Vec3(controls.move.x, 0, -controls.move.y).scale(0.1));
        this.aim = controls.aim;
        this.hits = controls.hits;
        this.above = controls.above;
        this.origin = controls.origin;
        this.direction = controls.direction;
        this.ahead = controls.ahead;
        this.width = controls.width;
        this.height = controls.height;
        const toward = new Vec3(controls.aim.x - this.position.x, 0, controls.aim.z - this.position.z);
        if (toward.lengthSq() > 0.0001) this.facing = toward.normalized();
        const cam = PlayerCamera.of(this.who);
        this.eye = cam.position;
        this.turn = cam.quaternion;
        this.fov = cam.fov;
        this.aspect = cam.aspect;
        this.near = cam.near;
        this.far = cam.far;
        this.flat = cam.orthographic;
        this.seenEye = controls.seenEye;
        this.seenTurn = controls.seenTurn;
        this.seenFov = controls.seenFov;
        this.seenLook = controls.seenLook;
    }
}

/** What its machine shows of it says when it is: a predicted one's tick is ahead of a confirmed one's. */
export class Hunter extends Simulated {
    hunts: PlayerID = noPlayer;
    tick: i32 = 0;

    @simulate stamp() { this.tick = Match.tick; }
    @shouldPredict chasesMe(player: PlayerID): boolean { return this.hunts === player; }

    @on(Events.PlayerJoined) static join(joined: Events.PlayerJoined) { Hunter.spawn({ hunts: joined.player }); }
}

export class Lamp extends Simulated {
    height: f32 = 0;
    tick: i32 = 0;

    @simulate stamp() { this.tick = Match.tick; }
    @shouldPredict static above(lamp: Lamp, player: PlayerID): boolean { return PlayerCamera.of(player).position.y < lamp.height; }

    @on(Events.Started) static hang() {
        Lamp.spawn({ height: 5 });
        Lamp.spawn({ height: 15 });
    }
}
