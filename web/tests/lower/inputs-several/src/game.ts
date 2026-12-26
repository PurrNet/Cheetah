import { absolute, Events, Input, on, simulate, Simulated, Vec2, Vec3, type Devices } from '@purrnet/cheetah';

/** One of the game's inputs, which the page sets on its own. */
export class Move extends Input {
    direction = Vec2.zero;
    jump = false;
}

/** ...and one read off the devices. */
export class Aim extends Input {
    @absolute yaw = 0;
    fire = false;

    sample(devices: Devices) {
        this.fire = devices.mouse.left.pressed;
    }
}

export class Pilot extends Simulated {
    gone = 0;
    shots = 0;

    @on(Events.PlayerJoined)
    static joined(e: Events.PlayerJoined) {
        Pilot.spawn({ position: Vec3.zero, owner: e.player });
    }

    @simulate
    walk(move: Move) {
        this.gone += move.direction.y;
    }

    // Those it wants, in any order
    @simulate
    shoot(aim: Aim, move: Move) {
        if (aim.fire && !move.jump) this.shots += aim.yaw;
    }
}
