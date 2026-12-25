// A page function or a method that isn't there, called from simulated code, and names the game keeps for itself: what
// each message tells the developer to write instead.
import { Physics3D, simulate, Simulated, Vec3 } from "@purrnet/cheetah";
import { steer } from "./helpers-page.js";

function clampSpeed(value: number): number {
    return Math.min(value, 10);
}
const half = (value: number) => value / 2;

export class Glider extends Simulated {
    speed = 1;

    @simulate glide(body: Physics3D.Body) {
        this.speed = clampSpeed(this.speed); // expect: PTS0003 includes: static method of a Simulated class
        this.speed = half(this.speed); // expect: PTS0003 includes: static method of a Simulated class
        this.speed = steer(this.speed); // expect: PTS0003 includes: static method of a Simulated class
        body.addForce(Vec3.up); // expect: PTS0010 PTS0002 // expect: PTS0002 includes: Set body.force or body.impulse
        body.wobble(); // expect: PTS0010 PTS0002 // expect: PTS0002 includes: It has type, position, rotation, velocity
        this.speed.wobble(); // expect: PTS0010 PTS0002 // expect: PTS0002 includes: has no method wobble
    }
}

export class World extends Simulated { score = 0; } // expect: PTS0006 includes: World is reserved
export class Main extends Simulated { score = 0; } // expect: PTS0006 includes: like GameMain
export class purr_Score extends Simulated { score = 0; } // expect: PTS0006 includes: purr_ is reserved
