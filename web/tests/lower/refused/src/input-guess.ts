import { absolute, accumulate, dontExtrapolate, Input, noPlayer, Simulated, Vec2, type PlayerID } from '@purrnet/cheetah';

export class Steering extends Input {
    @absolute @dontExtrapolate wheel = 0; // expect: PTS0004 includes: can't have both @absolute and @dontExtrapolate
    @absolute @absolute pedal = 0; // expect: PTS0004 includes: already has @absolute
    @accumulate @absolute turn = 0; // expect: PTS0004 includes: can't have both @accumulate and @absolute: a guess has an @accumulate one at zero and keeps an @absolute field
    @accumulate() gear = 0; // expect: PTS0004 PTS0010 PTS0010 (without parentheses, and TypeScript says so its way)
    @accumulate target: PlayerID = noPlayer; // expect: PTS0004 includes: adds up numbers, booleans and vectors, and target is a PlayerID
    @accumulate gas = 1; // expect: PTS0004 includes: starts at 0, which a tick with nothing new has. Write gas = 0
    @accumulate look = Vec2.one; // expect: PTS0004 includes: Write look = Vec2.zero
    @dontPredict horn = false; // expect: PTS0004 PTS0010 (now @dontExtrapolate, and TypeScript knows no such name)
}

export class Racer extends Simulated {
    @absolute lap = 0; // expect: PTS0004 includes: goes on an input's fields
    @accumulate fuel = 0; // expect: PTS0004 includes: it says that each sim.setInput adds to one until a tick takes it
}
