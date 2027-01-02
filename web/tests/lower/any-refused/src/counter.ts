import { Simulated } from "@purrnet/cheetah";

/** Its file has no i32 yet, which an editor's fix brings in. */
export class Counter extends Simulated {
    n: any = 0; // expect: PTS0001 includes: n has the type any. Write n: i32.
}
