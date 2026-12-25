import { absolute, dontExtrapolate, Input, Simulated } from '@purrnet/cheetah';

export class Steering extends Input {
    @absolute @dontExtrapolate wheel = 0; // expect: PTS0004 includes: can't have both @absolute and @dontExtrapolate
    @absolute @absolute pedal = 0; // expect: PTS0004 includes: already has @absolute
    @dontPredict horn = false; // expect: PTS0004 PTS0010 (now @dontExtrapolate, and TypeScript knows no such name)
}

export class Racer extends Simulated {
    @absolute lap = 0; // expect: PTS0004 includes: goes on an input's fields
}
