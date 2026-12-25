import { matchResult, Match, noPlayer, simulate, Simulated, type PlayerID } from "@purrnet/cheetah";

export type RaceResult = { winner: PlayerID };

export class Runner extends Simulated {
    @matchResult static result: RaceResult = { winner: noPlayer }; // expect: PTS0016 includes: No simulated code sets result, so every match would end with the same result. Set it before the match finishes, in a @simulate or @on method: Runner.result.winner = ...
    lap = 0;

    @simulate run() {
        this.lap++;
        if (Runner.result.winner !== noPlayer) Match.finish();
    }
}
