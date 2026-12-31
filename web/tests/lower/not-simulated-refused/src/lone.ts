import { simulate, type i32 } from "@purrnet/cheetah";

export class Lone {
    lit: i32 = 0;
    @simulate tick() { this.lit += 1; } // expect: PTS0004

    // A class inside a method is held to the same
    make() {
        class Inside {
            lit: i32 = 0;
            @simulate tick() { this.lit += 1; } // expect: PTS0004
        }
        return new Inside();
    }
}
