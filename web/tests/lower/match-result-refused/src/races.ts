import { command, Input, local, matchResult, Match, noPlayer, simulate, Simulated, type Devices, type i32, type PlayerID, type Sender } from "@purrnet/cheetah";

export type Tally = { winner: PlayerID; rounds: i32 };
export type Podium = { first: Racer | null };
export type Season = { races: Podium[]; name: string };

export class Aim extends Input {
    @matchResult won = false; // expect: PTS0016 includes: An input is one player's, and the result is the match's. Move won to a class that extends Simulated.

    sample(_devices: Devices) {
        Match.finish(); // expect: PTS0002 includes: An input's sample can only read devices
    }
}

export class Racer extends Simulated {
    @matchResult static winner = noPlayer; // expect: PTS0016 includes: Put it in one: type RacerResult = { winner: PlayerID }, then @matchResult static result: RacerResult.
    @matchResult static rounds: i32 = 0; // expect: PTS0016 includes: needs a type of your own, and rounds is an i32. Put it in one: type RacerResult = { rounds: i32 }
    @matchResult static season: Season = { races: [], name: "" }; // expect: PTS0016 includes: Podium.first is an object of the match (Racer), which is gone when the match is over. Store its player (PlayerID)
    @matchResult static result: Tally = { winner: noPlayer, rounds: 0 };
    @matchResult static second: Tally = { winner: noPlayer, rounds: 0 }; // expect: PTS0016 includes: A match has one result, and Racer.result is it (races.ts line 19). Put both in one type
    @matchResult mine: Tally = { winner: noPlayer, rounds: 0 }; // expect: PTS0016 includes: Every Racer has its own mine, and a match has one result. Make it static: @matchResult static mine.
    @matchResult @local static shown: Tally = { winner: noPlayer, rounds: 0 }; // expect: PTS0016 includes: Use @matchResult alone, without parentheses, on a static field.
    laps: i32 = 0;

    @simulate run() {
        Racer.result.rounds++;
    }

    @matchResult @command stop(_sender: Sender) { // expect: PTS0004 PTS0010
        this.laps = 0;
    }
}
