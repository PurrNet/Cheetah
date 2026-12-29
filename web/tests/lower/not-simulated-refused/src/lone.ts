import { simulate, type i32 } from "@purrnet/cheetah";

export class Lone {
    lit: i32 = 0;
    @simulate tick() { this.lit += 1; } // expect: PTS0004
}
