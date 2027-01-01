// Fields declared again that are no field of the class above, or another type's.
import { local, position, Simulated, Vec3, type i32 } from "@purrnet/cheetah";

export class Enemy extends Simulated {
    speed: number = 2;
    static count: i32 = 0;
    at = Vec3.zero;
    @local flash = 0;
    look = 0;
    low: i32 | null = null;
}

export class Rat extends Enemy {
    speed: i32 = 3; // expect: PTS0008
    static count: i32 = 1; // expect: PTS0008
    @position at = Vec3.zero; // expect: PTS0008
    flash = 1; // expect: PTS0008
    @local look = 1; // expect: PTS0008
    declare low: i32; // expect: PTS0008
}

export class Bag {
    size: number = 1;
}

export class Sack extends Bag {
    size: i32 = 2; // expect: PTS0001
}

export class Den extends Simulated {
    bag: Bag = new Sack();
}
