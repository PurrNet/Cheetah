// A method that changes the match, has no mark and is called by nothing never runs. `// expect:` names the ones that say so.
import { BehaviorStatus, BehaviorTree, command, Events, onChanged, local, Match, MatchEvent, on, Physics3D, simulate, Simulated, StateMachine, Vec3, view, type i32, type Sender } from "@purrnet/cheetah";

export class Ping extends MatchEvent {
    size: i32 = 1;
}

export class Drifter extends Simulated {
    heat = 0;
    marks: i32[] = [];
    static rounds: i32 = 0;
    @local glow = 0;

    update() { // expect: PTS0015 includes: Nothing calls update, so it never runs. Mark it @simulate to run it every tick.
        this.position = this.position.add(Vec3.right);
    }

    measure(body: Physics3D.Body) { // expect: PTS0015 includes: Nothing calls measure
        this.heat = body.velocity.length();
    }

    static count() { // expect: PTS0015 includes: Nothing calls count
        Drifter.rounds++;
    }

    /** Changes the match through what it calls. */
    tick() { // expect: PTS0015 includes: Nothing calls tick
        this.warm();
        this.warm();
    }

    leave() { // expect: PTS0015 includes: Nothing calls leave
        this.destroy();
    }

    record() { // expect: PTS0015 includes: Nothing calls record
        this.marks.push(1);
    }

    /** Only itself calls it. */
    again() { // expect: PTS0015 includes: Nothing calls again
        this.heat -= 1;
        if (this.heat > 0) this.again();
    }

    warm() { this.heat += 1; }

    // Asked for something, or giving something: what calls it says
    heal(by: number) { this.heat -= by; } // expect: PTS0015 includes: or mark it @command for a player to send.
    take(): number { this.heat -= 1; return this.heat; } // expect: PTS0015 includes: Call it from a @simulate, @on or @command method.

    // Changes nothing of the match: what it makes is its own
    total(): number { return this.heat; }
    near(): Vec3 {
        const found: i32[] = [];
        found.push(this.marks.length);
        return this.position.add(new Vec3(found[0]!, 0, 0));
    }
    idle() {}

    @simulate run() { this.cool(); Drifter.reset(); this.react(); }
    cool() { this.heat *= 0.5; }
    static reset() { Drifter.rounds = 0; }
    react() { this.heat += 2; }
    shove() { this.heat = 9; }

    @on(Ping) heard(ping: Ping) { this.heat += ping.size; }
    @command wave(sender: Sender) { this.heat = 0; }
    @view draw() { this.glow = this.heat; }
    @onChanged("heat") @local flash() { this.glow = 1; }
}

/** Its react runs where the class above calls it. */
export class Hot extends Drifter {
    override react() { this.heat += 3; }
}

enum Mode { Idle, Walk }

/** A machine that runs, and a machine and a tree that nothing runs. */
export class Walker extends Simulated {
    mode: Mode = Mode.Idle;
    steps: i32 = 0;
    static readonly runs = StateMachine.of<Walker, Mode>(w => w.mode).state(Mode.Walk, { simulate: w => w.walk() });
    static readonly stands = StateMachine.of<Walker, Mode>(w => w.mode).state(Mode.Walk, { enter: w => w.halt() });
    static readonly mind: BehaviorTree<Walker> = BehaviorTree.selector<Walker>(w => w.think());

    @simulate tick() { Walker.runs.run(this); }
    walk() { this.steps++; }
    halt() { this.steps = 0; } // expect: PTS0015 includes: Nothing runs Walker.stands, which calls halt, so halt never runs. Call Walker.stands.run(this) in a @simulate method.
    think(): BehaviorStatus { this.steps--; return BehaviorStatus.Success; } // expect: PTS0015 includes: Nothing runs Walker.mind, which calls think
}

export class Starter extends Simulated {
    age = 0;
    @on(Events.Started) static start() {
        Starter.spawn();
        Drifter.spawn();
        Hot.spawn();
        Walker.spawn();
    }
    @simulate step() {
        this.age += Match.deltaTime;
        for (const one of Drifter.findAll()) {
            one.shove();
            one.send(Ping, { size: 1 });
        }
    }
}
