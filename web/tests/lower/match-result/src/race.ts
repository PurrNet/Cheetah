import { Events, matchResult, Match, noPlayer, on, simulate, Simulated, type f32, type i32, type PlayerID } from "@purrnet/cheetah";

export enum Ending { Finished, TimeUp }

export type Placement = { player: PlayerID; time: f32 };

export type RaceResult = {
    winner: PlayerID;
    ending: Ending;
    placements: Placement[];
    laps: Map<PlayerID, i32>;
    track: string;
};

export class Runner extends Simulated {
    /** What the race came to. */
    @matchResult static result: RaceResult = { winner: noPlayer, ending: Ending.Finished, placements: [], laps: new Map(), track: "" };

    distance = 0;
    lap: i32 = 0;

    @on(Events.PlayerJoined) static join(e: Events.PlayerJoined) {
        Runner.spawn({ owner: e.player });
    }

    @simulate run() {
        this.distance += 40 * Match.deltaTime;
        if (this.distance < 100) return;
        this.distance -= 100;
        this.lap++;
        Runner.result.laps.set(this.owner, this.lap);
        if (this.lap === 1) Runner.result.track = "Harbour";
        if (this.lap < 3) return;
        Runner.result.placements.push({ player: this.owner, time: Match.time });
        if (Runner.result.winner === noPlayer) Runner.result.winner = this.owner;
        Match.finish();
    }

    @simulate static clock() {
        if (Match.time < 60) return;
        Runner.result.ending = Ending.TimeUp;
        Match.finish();
    }
}
