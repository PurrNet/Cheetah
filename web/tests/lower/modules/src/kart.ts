// Functions outside the classes, called by a match's own code: here, of another file, under another name, by a module's name
import { Events, on, Simulated, simulate, view, type i32 } from "@purrnet/cheetah";
import hurt, { boost, clamp, show, wrap as round } from "./util.js";
import * as Util from "./util.js";
import { Gear, Laps } from "./numbers.js";
import { step } from "./lap-times.js";
import { step as long } from "./lap_times.js";

function toward(from: number, to: number, by: number) { return from < to ? Math.min(from + by, to) : Math.max(from - by, to); }
const isFast = (speed: number) => speed > 4;

export class Kart extends Simulated {
    hp: i32 = 3;
    speed = 0;
    angle = 0;
    lap: i32 = 0;
    gear: i32 = 1;
    times: number[] = [0, 0, 0];
    fast: i32 = 0;

    @on(Events.Started) static start() { Kart.spawn({}); }

    @simulate drive() {
        this.speed = clamp(toward(this.speed, 5, 0.1), 0, 5);
        this.angle = Util.wrapAngle(this.angle + this.speed);
        this.times[round(this.lap + 1, this.times.length)] = Util.mean(this.times);
        this.fast = this.times.filter(isFast).length;
        if (Laps.isLast(this.lap) || Laps.left(this.lap) < 1) hurt(this, 1);
        if (this.gear < Gear.top) this.gear = Gear.next(this.gear);
        this.speed *= Gear.ratio(this.gear);
        if (this.hp === 1) boost(this, step(1) + long(0.5));
    }

    @view draw() { show(`${clamp(this.speed, 0, 9)} ${Laps.left(this.lap)}`); }
}
