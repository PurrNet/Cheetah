// Quat.axisAngle takes an axis of any length, as the page's does: one that has length 1 as it's written is given as it is.
import { defineEntity, Events, on, Quat, simulate, Simulated, Vec3 } from "@purrnet/cheetah";

export class Top extends Simulated {
    axis = new Vec3(1, 1, 0);

    @simulate spin() {
        this.rotation = this.rotation.mul(Quat.axisAngle(new Vec3(1, 1, 0), 0.5));
        this.rotation = this.rotation.mul(Quat.axisAngle(this.axis, 0.5));
        this.rotation = this.rotation.mul(Quat.axisAngle(Vec3.up, 0.5));
        this.rotation = this.rotation.mul(Quat.axisAngle(Vec3.one, 0.5));
    }

    @on(Events.Started) static start() { Spinner.spawn(); }
}

export const Spinner = defineEntity({ top: Top });
