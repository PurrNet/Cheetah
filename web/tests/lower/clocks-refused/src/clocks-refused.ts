import { local, Match, Match as Clock, MatchEvent, on, simulate, Simulated, verified, View, view, type i32 } from "@purrnet/cheetah";

export class NotePlayed extends MatchEvent {
    tick: i32 = 0;
}

export class ClockRefused extends Simulated {
    age = 0;

    @on(NotePlayed) @local heard(e: NotePlayed) {
        console.log(Match.tick); // expect: PTS0007 includes: include it in the event
        console.log(e.tick);
    }

    @on(NotePlayed) @local @verified confirmed() {
        console.log(Clock.time); // expect: PTS0007 includes: Match.time
    }

    @view show() {
        console.log(Clock["tick"]); // expect: PTS0007 includes: Match.tick
        const Match = { tick: 1 };
        console.log(Match.tick);
    }

    @simulate play() {
        this.send(NotePlayed, { tick: Match.tick });
        View(() => console.log(Match.tick));
    }

    @simulate tick() {
        Match.time = 1; // expect: PTS0010 PTS0002
    }
}
