import { local, onChanged, Simulated, type f32, type i32 } from "@purrnet/cheetah";

export class BadChanged extends Simulated {
    static count: i32 = 0;
    heat: f32 = 0;
    label = "";
    @local clientOnly = 0;

    @onChanged("missing") // expect: PTS0004
    badMissing() {}

    @onChanged("clientOnly") // expect: PTS0004
    badLocal() {}

    @onChanged("label") // expect: PTS0004
    badString() {}

    @onChanged("count") // expect: PTS0004
    badStaticMismatch() {}

    @onChanged("heat")
    badType(_v: i32) {} // expect: PTS0004

    @onChanged("heat")
    badTooMany(_a: f32, _b: f32, _c: f32) {} // expect: PTS0004

    @onChanged("heat")
    @local
    badLocalType(_v: boolean) {} // expect: PTS0004
}
