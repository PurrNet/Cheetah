// Classes under classes in files of their own (web/tests/lower.mjs): an abstract base
// here, the classes that give its method a body in coin.ts and jump_boost.ts, which name none of the framework's
// classes, and a class that finds them all and calls a method on one narrowed by instanceof in collector.ts.
import { Match, Quat, simulate, Simulated, Vec3, type i32 } from "@purrnet/cheetah";

export abstract class Pickup extends Simulated {
    abstract points(): i32;

    @simulate spin() {
        this.rotation = this.rotation.mul(Quat.axisAngle(Vec3.up, Match.deltaTime));
    }
}
