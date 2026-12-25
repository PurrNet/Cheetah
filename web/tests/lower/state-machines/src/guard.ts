import { Events, Match, Quat, Simulated, StateMachine, Vec3, on, simulate, type i32 } from "@purrnet/cheetah";

export enum Mode { Patrol, Chase, Attack }

export class Guard extends Simulated {
    mode: Mode = Mode.Patrol;
    sees = false;
    shouts: i32 = 0;
    steps: i32 = 0;
    calms: i32 = 0;
    swings: i32 = 0;
    speed = 0;

    static readonly machine = StateMachine.of<Guard, Mode>(g => g.mode)
        .state(Mode.Patrol, { simulate: g => g.patrol() })
        .state(Mode.Chase, { enter: g => g.shout(), simulate: g => g.chase(), exit: g => g.calm() })
        .state(Mode.Attack, { simulate: g => g.swing() });

    @on(Events.Started)
    static start(): void {
        Guard.spawn({});
        Captain.spawn({});
    }

    @simulate
    tick(): void {
        this.look();
        Guard.machine.run(this);
        if (Guard.machine.ticksIn(this) > 100) Guard.machine.restart(this);
    }

    look(): void {
        this.sees = this.steps > 3;
    }

    patrol(): void {
        if (this.sees) this.mode = Mode.Chase;
    }

    shout(): void {
        this.shouts += 1;
        this.speed = 6;
    }

    chase(): void {
        this.steps += 1;
        this.rotation = this.rotation.mul(Quat.axisAngle(Vec3.up, this.speed * Match.deltaTime));
        if (Guard.machine.ticksIn(this) >= 30) this.mode = Mode.Attack;
    }

    calm(): void {
        this.calms += 1;
        this.speed = 0;
    }

    swing(): void {
        this.swings += 1;
        if (this.swings % 10 === 0) Guard.machine.restart(this);
        if (!this.sees) this.mode = Mode.Patrol;
    }
}

// Looks otherwise, so Guard's tick runs apart for it: the machine is still Guard's, in Guard's component
export class Captain extends Guard {
    override look(): void {
        this.sees = true;
    }
}
