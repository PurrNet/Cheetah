// A call that would be done in another order in the match, where no line can go before the one it's in
import { Physics3D, Simulated, simulate, Vec3, type i32 } from "@purrnet/cheetah";

export class Gate extends Simulated {
    shots: i32 = 0;
    side(by: i32): Vec3 { this.shots = this.shots * 10 + by; return new Vec3(by, 0, 0); }

    @simulate looks() {
        if (this.shots > 1 && Physics3D.sweep(this, this.side(1), { from: this.side(2) }) !== null) this.shots = 0; // expect: PTS0002 includes: TypeScript works out this.side(1) once here, before what is written after it, and the match wouldn't. Keep it in a variable on a line before
    }
}
