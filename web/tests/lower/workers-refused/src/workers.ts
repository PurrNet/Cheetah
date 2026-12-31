import {
    after, command, Events, Match, on, simulate, Simulated, View, view, viewCall, worker, Workers, type f32, type i32, type Sender,
} from "@purrnet/cheetah";

let pageCount = 0;

export class Target extends Simulated {
    hp: i32 = 3;
}

/** A struct that holds what is the match's: no worker takes or returns it. */
type Aimed = { at: i32; target: Target | null };
type Squad = { name: string; aims: Aimed[] };

export class Jobs extends Simulated {
    static total: i32 = 0;
    done: i32 = 0;

    @worker static async good(seed: i32): Promise<i32> {
        return Jobs.twice(seed);
    }

    static twice(value: i32): i32 { return value * 2; }

    @worker static async readTargets(): Promise<i32> {
        return Jobs.targets();
    }

    static targets(): i32 {
        let sum: i32 = 0;
        for (const target of Target.findAll()) sum += target.hp; // expect: PTS0013
        return sum;
    }

    // A @viewCall is the match's to send
    @viewCall static beep(amount: i32) { pageCount = amount; }
    @worker static async beeps(seed: i32): Promise<i32> {
        Jobs.beep(seed); // expect: PTS0013
        return seed;
    }

    // The shape: static, async, a Promise of what it made, one mark
    @worker async onEntity(seed: i32): Promise<i32> { return seed; } // expect: PTS0013
    @worker static plain(seed: i32): i32 { return seed; } // expect: PTS0013
    @worker static async untyped(seed: i32) { return seed; } // expect: PTS0013
    @worker static async empty(): Promise<void> {} // expect: PTS0013
    @worker static async bare(): i32 { return 1; } // expect: PTS0013
    @worker @view static async both(): Promise<i32> { return 1; } // expect: PTS0004
    @worker @after(() => Jobs) static async ordered(): Promise<i32> { return 1; } // expect: PTS0004

    // What crosses: plain values
    @worker static async takesEntity(target: Target): Promise<i32> { return 1; } // expect: PTS0013
    @worker static async takesEntities(targets: Target[]): Promise<i32> { return 1; } // expect: PTS0013
    @worker static async takesSender(sender: Sender): Promise<i32> { return 1; } // expect: PTS0004
    @worker static async maybeEntity(target?: Target): Promise<i32> { return 1; } // expect: PTS0013
    @worker static async named(priority: i32): Promise<i32> { return priority; } // expect: PTS0013
    @worker static async returnsEntity(): Promise<Target | null> { return null; } // expect: PTS0013
    @worker static async takesAimed(aimed: Aimed): Promise<i32> { return aimed.at; } // expect: PTS0013
    @worker static async returnsSquad(seed: i32): Promise<Squad> { return { name: "", aims: [] }; } // expect: PTS0013

    // Its priority is one of three words
    @worker({ priority: "urgent" }) static async soon(seed: i32): Promise<i32> { return seed; }
    @worker({}) static async noWord(seed: i32): Promise<i32> { return seed; } // expect: PTS0004
    @worker({ priority: "high" }) static async wrongWord(seed: i32): Promise<i32> { return seed; } // expect: PTS0004
    @worker({ priority: 1 }) static async aNumber(seed: i32): Promise<i32> { return seed; } // expect: PTS0004
    @worker({ priority: "urgent", verified: true }) static async twoOptions(seed: i32): Promise<i32> { return seed; } // expect: PTS0004 PTS0010
    @worker("urgent") static async bareWord(seed: i32): Promise<i32> { return seed; } // expect: PTS0004 PTS0010
    @worker() static async empty2(seed: i32): Promise<i32> { return seed; } // expect: PTS0004 PTS0010

    // Only what it is passed: nothing of the match, of the page, or of time
    @worker static async reaches(seed: i32): Promise<f32> {
        let sum: f32 = this.total; // expect: PTS0013
        sum += Jobs.total; // expect: PTS0013
        Jobs.total = seed; // expect: PTS0013
        sum += Match.time; // expect: PTS0013
        sum += Match.timeScale; // expect: PTS0013
        sum += Math.random(); // expect: PTS0013
        sum += pageCount; // expect: PTS0013
        Match.send(Events.Started, {}); // expect: PTS0013
        Target.spawn({}); // expect: PTS0013
        for (const target of Target.findAll()) sum += 1; // expect: PTS0013
        View(() => { pageCount++; }); // expect: PTS0013
        console.log(sum); // expect: PTS0013
        return sum;
    }

    // It runs to its end: no await, no other worker
    @worker static async waits(seed: i32): Promise<i32> {
        await Match.wait(1); // expect: PTS0013
        const other: i32 = await Jobs.good(seed); // expect: PTS0013
        Jobs.good(seed); // expect: PTS0013
        await Jobs.slow(); // expect: PTS0013
        Workers.start(Jobs.good, {}, seed); // expect: PTS0013
        const task = Workers.start(Jobs.good, { priority: "urgent" }, seed); // expect: PTS0013
        return other + Jobs.starts(seed); // expect: PTS0013 includes: call starts, which uses Workers (workers.ts:
    }

    static starts(seed: i32): i32 {
        Workers.start(Jobs.good, {}, seed);
        return seed;
    }

    static async slow() { await Match.nextTick(); }

    // What it calls is held to the same, at its own lines
    @worker static async calls(seed: i32): Promise<i32> {
        Jobs.count(); // expect: PTS0013
        return Jobs.viaStatics(seed) + Jobs.deeper(seed);
    }

    static viaStatics(seed: i32): i32 {
        return seed + Jobs.total; // expect: PTS0013
    }

    static deeper(seed: i32): i32 { return Jobs.deepest(seed); }

    static deepest(seed: i32): i32 {
        const made = Target.spawn({}); // expect: PTS0013
        return seed;
    }

    @simulate static count() { Jobs.total++; }

    // The match can't start one: every machine would finish it at a different time
    @simulate tick() {
        Jobs.good(this.done); // expect: PTS0014
    }

    @command start(sender?: Sender) {
        Jobs.good(1); // expect: PTS0014
    }

    @on(Events.Spawned) async spawned() {
        this.done = await Jobs.good(1); // expect: PTS0014
    }

    async helper() {
        await Jobs.good(2);
    }

    @simulate callsHelper() {
        this.helper(); // expect: PTS0007 includes: calls the @worker method good (workers.ts:
    }

    // ...with a task as with a plain call
    @simulate tasks() {
        Workers.start(Jobs.good, { priority: "urgent" }, this.done); // expect: PTS0014
        const task = Workers.start(Jobs.good, {}, 1); // expect: PTS0014
        task.cancel(); // expect: PTS0003
    }
}
