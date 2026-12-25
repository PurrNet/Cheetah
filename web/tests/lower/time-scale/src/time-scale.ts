import { command, defineEntity, Events, Match, on, Physics3D, simulate, Simulated, Vec3, type i32, type Sender } from "@purrnet/cheetah";

export class ScaledClock extends Simulated {
    step = 0;
    fixedStep = 0;
    now = 0;
    fixedNow = 0;
    unscaledStep = 0;
    unscaledNow = 0;
    scale = 1;
    rawDt = 0;
    rawT = 0;
    ticks: i32 = 0;
    bumpStep = 0;
    bumpNow = 0;
    paced = 0;
    bumpPaced = 0;
    blinks: i32 = 0;

    @on(Events.Started) static start() {
        ScaledBody.spawn();
    }

    @command slow(value: number, _sender: Sender) {
        Match.timeScale = value;
    }

    @command halve(_sender: Sender) {
        Match.timeScale *= 0.5;
    }

    @simulate sample() {
        this.step = Match.deltaTime;
        this.fixedStep = Match.fixedDeltaTime;
        this.now = Match.time;
        this.fixedNow = Match.fixedTime;
        this.unscaledStep = Match.unscaledDeltaTime;
        this.unscaledNow = Match.unscaledTime;
        this.scale = Match.timeScale;
        this.rawDt = Match.dt;
        this.rawT = Match.t;
        this.ticks = Match.tick;
        this.paced += this.pace(2);
        if (Match.tick === 1) this.blink();
    }

    // Called every tick and by a touch: each has its own delta
    pace(speed: number): number {
        return speed * Match.deltaTime;
    }

    // Waits of the match's own time, one of none, which is a tick
    async blink() {
        while (true) {
            await Match.wait(0.5);
            this.blinks += 1;
            await Match.wait(0);
            this.blinks += 1;
        }
    }

    @on(Physics3D.Touched) touched(_e: Physics3D.Touched) {
        this.bumpStep = Match.deltaTime;
        this.bumpNow = Match.time;
        this.bumpPaced += this.pace(2);
    }
}

export const ScaledBody = defineEntity({
    clock: ScaledClock,
    body: new Physics3D.Body({ type: "dynamic" }),
    box: new Physics3D.BoxCollider({ size: new Vec3(1, 1, 1) }),
});
