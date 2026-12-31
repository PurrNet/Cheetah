// A class under a simulated class of another file, in a file that names none of the framework's classes: still read,
// and refused where it's wrong (web/tests/ts_plugin.mjs says it in the editor too).
import { type i32 } from "@purrnet/cheetah";
import { Beast } from "./inherit.js";

export class Bear extends Beast {
    naps: i32 = 0;
    static start = Math.random(); // expect: PTS0002

    bite(): i32 { return 4; }
    shown() {}
}
