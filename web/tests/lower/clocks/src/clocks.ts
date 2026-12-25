import { Events, Match, on, simulate, Simulated, type i32 } from "@purrnet/cheetah";

export class ClockReader extends Simulated {
    step = 0;
    fixedStep = 0;
    now = 0;
    fixedNow = 0;
    scale = 0;
    rawDt = 0;
    rawT = 0;
    unscaledStep = 0;
    unscaledNow = 0;
    ticks: i32 = 0;

    @on(Events.Started) static start() {
        ClockReader.spawn();
    }

    @simulate sample() {
        this.step = Match.deltaTime;
        this.fixedStep = Match.fixedDeltaTime;
        this.now = Match.time;
        this.fixedNow = Match.fixedTime;
        this.scale = Match.timeScale;
        this.rawDt = Match.dt;
        this.rawT = Match.t;
        this.unscaledStep = Match.unscaledDeltaTime; // The ticks' own, in a game that never sets the scale too
        this.unscaledNow = Match.unscaledTime;
        this.ticks = Match.tick;
    }
}
