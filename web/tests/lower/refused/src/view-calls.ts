// What the lowering refuses of a View with a name, each at its line with its code.
import { MatchEvent, on, simulate, Simulated, verified, view, viewCall, type i32 } from "@purrnet/cheetah";

const LATER = { verified: true };

export class Rang extends MatchEvent {
    times: i32 = 1;
}

export class Bell extends Simulated {
    rung: i32 = 0;
    pitch: i32 = 3;

    @viewCall @verified waits() {} // expect: PTS0004

    @viewCall(LATER) options() {} // expect: PTS0004

    @viewCall @simulate both() {} // expect: PTS0004

    @viewCall async fades() {} // expect: PTS0004

    @viewCall gives(): i32 { return 1; } // expect: PTS0004

    @viewCall counted() { return this.rung; } // expect: PTS0004

    @viewCall left(times?: i32) {} // expect: PTS0002

    @viewCall whole(rang: Rang) {} // expect: PTS0001

    @viewCall worked(times: i32 = this.pitch) {} // expect: PTS0002

    @viewCall writes(times: i32) {
        this.rung = times; // expect: PTS0009
        this.swing(); // expect: PTS0007
    }

    @viewCall ring(times: i32) {}

    swing() { this.rung += 1; }

    @simulate tick() {
        const done = this.ring(1); // expect: PTS0002
    }
}

export class Gong extends Bell {
    @view override ring(times: i32) {} // expect: PTS0004

    @simulate strike() {
        super.ring(2); // expect: PTS0007
    }
}
