// The game the page test plays (web/tests/typescript.mjs): a simulated class, which the page reads and commands, an
// event it sends itself, and what this machine shows of it.
import {
    accumulate, after, before, command, dev, Events, Input, local, Match, MatchEvent, matchResult, noPlayer, on, onChanged, simulate, Simulated, Stages, Vec2, Vec3, verified, view, View, viewCall, withOwnership, type i32, type PlayerID,
    type Sender,
} from "@purrnet/cheetah";
import type { Object3D } from "three";

/** What this machine heard and showed, which the page checks (main.ts): the page's own, outside the match. */
class Overlay {
    label = "";
    @dev @command @local labelHud(text: string, visible: boolean) { this.label = visible ? text : ""; }
}
export const overlay = new Overlay();

export const seen = {
    hits: [] as Hit[],
    views: [] as { left: number; speed: number; ball: Ball; kind: string; said: string; ticks: readonly number[] }[],
    changed: [] as { ball: Ball; old: number; value: number }[],
    staticFrames: 0,
    staticShown: [] as Ball[],
    spawned: 0,
    destroyed: 0,
    ballGone: 0,
    joined: [] as PlayerID[],
    /** What was heard once the server confirmed its tick (@verified, View({ verified: true }, ...)). */
    verifiedHits: [] as Hit[],
    verifiedViews: [] as number[],
    /** What the @viewCall methods were handed: a ball's, the static one, and the one that waits for the server. */
    rang: [] as { ball: Ball; left: number; said: string; loud: boolean }[],
    tolled: [] as number[],
    verifiedTolls: [] as number[],
    /** What this machine started and stopped showing (Events.Shown, Events.Hidden). */
    ballShown: 0,
    sparkShown: 0,
    sparkHidden: 0,
    rounds: [] as number[],
};

/** A match-wide event sent with Match.send(Round, { number }). */
export class Round extends MatchEvent {
    number: i32 = 0;
}

/** A hit, which the ball sends itself when a player hits it. */
export class Hit extends MatchEvent {
    by: i32 = 0;
    at = Vec3.zero;
    ball: Ball | null = null;
    /** Text an event carries. */
    why = "";
}

/** What a hit leaves for a moment: made mid-match, so this machine hears it made and destroyed. */
export class Spark extends Simulated {
    @view static look(ball: Ball) { if (ball) seen.staticFrames++; }
    @on(Events.Shown) @local static shownBall(ball: Ball) { seen.staticShown.push(ball); }
    life: i32 = 20;
    /** The ball whose hit made it, which it lifts each tick: a method of another entity's. */
    ball: Ball | null = null;
    /** What the ball had left, read through its method. */
    left: i32 = 0;

    @simulate fade() {
        this.position = this.position.add(new Vec3(0, 0.05, 0));
        if (this.ball !== null) {
            this.ball.lift(0.01);
            this.left = this.ball.remaining();
        }
        this.life -= 1;
        if (this.life <= 0) this.destroy();
    }

    @on(Events.Spawned) @local appeared() { seen.spawned += 1; }

    @on(Events.Destroyed) @local gone() { seen.destroyed += 1; }

    @on(Events.Shown) @local shown() { seen.sparkShown += 1; }

    /** A destruction isn't a hiding: heard as this machine stops showing it otherwise (a rollback, out of sight). */
    @on(Events.Hidden) @local hidden() { seen.sparkHidden += 1; }
}

/** The player's input, with no `sample`: the page sets it (sim.setInput). */
export class Aim extends Input {
    yaw = 0;
    stick = Vec2.zero;
    weapon: i32 = 1;
    /** A word of Purr's, which the game names otherwise. */
    in = 0;
    fire = false;
    /** What the page adds up between ticks. */
    @accumulate nudge = Vec2.zero;
    @accumulate tap = false;
}

/** Another of the player's inputs, which the page sets on its own. */
export class Stride extends Input {
    forward = 0;
    hop = false;
}

/** An input class the game hasn't. */
export class Unused { fire = false; }

export class Seat extends Simulated {
    side: i32 = 0;
    observed: i32 = 0;
    claimedBy: i32 = 0;
    static claims: i32 = 0;

    static tryFirstSeat(player: i32) {
        let free: Seat | null = null;
        for (const seat of Seat.findAll()) {
            if (seat.side === 1 && seat.claimedBy === 0) free = seat;
        }
        if (free !== null) {
            free.claimedBy = player;
            Seat.claims++;
        }
    }

    static order(): i32 {
        let digits: i32 = 0;
        for (const seat of Seat.findAll()) digits = digits * 10 + seat.side;
        return digits;
    }

    static addSides() {
        for (const seat of Seat.findAll()) {
            for (const board of Board.findAll()) board.score += seat.side;
        }
    }

    static removeSeats() {
        for (const seat of Seat.findAll()) seat.destroy();
    }
}

export type Outcome = { winner: PlayerID; score: i32; order: PlayerID[]; said: string };

export class Board extends Simulated {
    /** What the match came to, which the page reads during it and once it's over. */
    @matchResult static outcome: Outcome = { winner: noPlayer, score: 0, order: [], said: "" };

    @command finish(score: i32, sender?: Sender) {
        Board.outcome.score = score;
        Match.finish();
        Board.outcome.winner = sender!;                      // the finishing tick's own changes are in it
        Board.outcome.order.push(sender!);
        Board.outcome.said = `won with ${score}`;
    }

    players: i32 = 0;
    score: i32 = 0;
    history: i32[] = [];

    count(): i32 { return this.players; }
    bonus() { this.score += 10; }

    @on(Events.Started) static start() { Board.spawn({}); }

    static last: i32 = 0;
    static sum: i32 = 0;
    static order: i32 = 0;
    static observed: i32 = 0;

    /** A seat, kept while clearSeats destroys it: it equals null from the next tick, and so does one never set. */
    kept: Seat | null = null;
    empty: i32 = 0;
    @simulate lookAtKept() {
        this.empty = (this.kept === null ? 1 : 0) + (this.kept !== null ? 10 : 0) + (null === this.kept ? 100 : 0);
    }

    seats(): i32 { return Seat.order(); }
}

export class Ball extends Simulated {
    hits: i32 = 0;
    @onChanged("hits") @local
    static changed(old: i32, value: i32, ball: Ball) { seen.changed.push({ old, value, ball }); }
    speed = 2;
    /** A name that is a word of Purr's (offset, like by below): the game says it offset_, the page offset. */
    offset = 0;
    /** Rolled as it starts: the match's random number, the same on every machine. */
    wobble = 0;
    lifted: i32 = 0;
    /** Text and lists of the match's, which the page reads. */
    name = "ball";
    hitTicks: i32[] = [];
    /** Maps and Sets in the match (insertion order preserved). */
    scores = new Map<string, i32>();
    opened = new Set<i32>();
    /** Async wait + time scale checks. */
    waitSteps: i32 = 0;
    ownerBumps: i32 = 0;
    sortedNames: string[] = [];
    named: string[][] = [[], ["none"]];
    static names: string[] = ["first"];
    /** A list of references: the page reads each as its Ball. */
    static all: Ball[] = [];
    static bounces: i32 = 0;
    static roundNumber: i32 = 0;
    /** This machine's: the frames its view ran. */
    @local frames = 0;
    /** Each tick, the order its methods ran in: first, roll, third, last, each said so and written in another order. */
    ran: i32 = 0;

    @simulate @after(Stages.Tick) last() { this.ran = this.ran * 10 + 4; }

    /** Its own class's method, named by an arrow; and a method of a class declared above, named plainly. */
    @simulate @after(() => Ball.prototype.roll) @before(Spark.prototype.fade) third() { this.ran = this.ran * 10 + 3; }

    @simulate @before(Stages.Tick) first() { this.ran = 1; }

    @simulate @after(() => Ball.prototype.first) roll() {
        this.ran = this.ran * 10 + 2;
        if (this.wobble === 0) this.wobble = 0.25 + Math.random() * 0.5;
        this.position = this.position.add(new Vec3(this.speed * Match.deltaTime, 0, 0));
    }

    /** What its owner's input said (Aim), and the ticks that had `fire`. */
    aimYaw = 0;
    aimStick = Vec2.zero;
    aimWeapon: i32 = 0;
    aimIn = 0;
    shots: i32 = 0;
    nudged = Vec2.zero;
    taps: i32 = 0;

    @simulate takeAim(aim: Aim) {
        if (this.owner === noPlayer) return;
        this.aimYaw = aim.yaw;
        this.aimStick = aim.stick;
        this.aimWeapon = aim.weapon;
        this.aimIn = aim.in;
        if (aim.fire) this.shots++;
        this.nudged = this.nudged.add(aim.nudge);
        if (aim.tap) this.taps++;
    }

    /** What its owner's other input said, beside the one above. */
    strode = 0;
    strodeAt = 0;
    hops: i32 = 0;

    @simulate stride(stride: Stride, aim: Aim) {
        if (this.owner === noPlayer) return;
        this.strode = stride.forward;
        this.strodeAt = aim.yaw;
        if (stride.hop) this.hops++;
    }

    @local fov = 0;
    @dev @command @local setFov(degrees: number) { this.fov = degrees; }
    @dev @command givePoints(amount: i32, _sender?: Sender) { this.lifted = amount; }

    @command takeSeat(_sender?: Sender) {
        for (const b of Board.findAll()) {
            b.players++;
            Seat.spawn({ side: b.players, observed: b.count() });
        }
        for (const b of Board.findAll()) {
            b.history.push(b.players);
            b.score = b.history.length;
            b.bonus();
            Board.last = b.score;
        }
    }

    @command repeat(_sender?: Sender) {
        for (const b of Board.findAll()) {
            for (let i: i32 = 0; i < 2; i++) {
                Board.sum += b.score;
                b.score++;
            }
        }
    }

    // Both contenders run in the same tick, independent of browser or network timing.
    @command contest(first: i32, second: i32, _sender?: Sender) {
        for (const seat of Seat.findAll()) seat.claimedBy = 0;
        Seat.tryFirstSeat(first);
        Seat.tryFirstSeat(second);
    }

    @command static addSum(n: i32, _sender?: Sender) { Board.sum += n; }

    @command keepSeat(_sender?: Sender) {
        for (const board of Board.findAll()) for (const seat of Seat.findAll()) board.kept = seat;
    }

    @command countSeats(_sender?: Sender) {
        this.gatherScores();
    }

    @command clearSeats(_sender?: Sender) { Seat.removeSeats(); }

    gatherScores() {
        for (const b of Board.findAll()) {
            Board.order = b.seats();
            Board.observed = b.score;
            Seat.addSides();
            Board.observed = Board.observed * 100 + b.score;
        }
    }

    @command hit(by: i32, sender?: Sender) {
        if (sender === this.owner) return; // Nobody owns it: every player's hit counts
        this.send(Hit, { by, at: this.position, ball: this, why: `hit ${by} by a player` });
    }

    /** Any player names it: the page sends text. */
    @command rename(to: string, sender?: Sender) {
        if (sender === this.owner || to.length === 0) return;
        this.name = `${to.slice(0, 10)} (${to.length})`;
        Ball.names.push(to);
        const list: string[] = ["c", "a", "b"];
        list.sort();
        this.sortedNames = [...list];
        this.named[0]!.push(...list);
        const prev = this.scores.get("second") ?? 0;
        this.scores.set("second", prev + 2);
        this.scores.set("first", 1);
        this.opened.add(30);
        this.opened.add(10);
        this.opened.add(20);
        Match.send(Round, { number: 2 });
    }

    /** Ownership transfer & @withOwnership command checks. */
    @command claim(sender?: Sender) {
        this.giveOwnership(sender!);
    }

    @command @withOwnership bumpOwned() {
        this.ownerBumps += 1;
    }

    @command @withOwnership release() {
        this.removeOwnership();
    }

    /** Match.timeScale + async Match.wait / Match.nextTick checks. */
    @command setScale(scale: number, _sender?: Sender) {
        Match.timeScale = scale;
    }

    @command startWait(_sender?: Sender) {
        this.runWait();
    }

    async runWait(): Promise<void> {
        this.waitSteps = 1;
        await Match.nextTick();
        this.waitSteps = 2;
        await Match.wait(0.05);
        this.waitSteps = 3;
    }

    @on(Round) static onRound(r: Round) {
        Ball.roundNumber = r.number;
    }

    /** A View with a name: the page's code, played on this ball's object with what the call handed it. */
    @viewCall rang(left: i32, said: string, loud: boolean = false) {
        seen.rang.push({ ball: this, left, said, loud });
    }

    @viewCall static tolled(hits: i32) {
        seen.tolled.push(hits);
    }

    @viewCall({ verified: true }) static tolledForSure(hits: i32) {
        seen.verifiedTolls.push(hits);
    }

    @on(Round) @local static heardRound(r: Round) {
        seen.rounds.push(r.number);
    }

    @on(Hit) struck(hit: Hit) {
        this.hits += hit.by;
        this.hitTicks.push(Match.tick);
        const said = hit.why + "!";
        const ticks = [...this.hitTicks];
        Ball.bounces += 1;
        const left: i32 = 3 - this.hits;
        let kind: i32 = 0;
        switch (this.hits) {
        case 1: kind = 1; break;
        case 2: case 3: kind = 2; break;
        default: kind = 3;
        }
        View(() => {
            seen.views.push({ left, speed: this.speed, ball: this, kind: ["none", "first", "more", "past"][kind]!, said, ticks });
        });
        View({ verified: true }, () => { seen.verifiedViews.push(left); });
        this.rang(left, said);
        Ball.tolled(this.hits);
        Ball.tolledForSure(this.hits);
        if (this.hits === 1) Spark.spawn({ position: hit.at, ball: this });
        if (this.hits >= 3) this.destroy();
    }

    /** Called by a Spark, on this ball: it moves, and counts it. */
    lift(by: number): void {
        this.position = this.position.add(new Vec3(0, by, 0));
        this.lifted += 1;
    }

    remaining(): i32 {
        return 3 - this.hits;
    }

    @on(Hit) @local heard(hit: Hit) {
        seen.hits.push(hit);
    }

    @on(Hit) @local @verified confirmed(hit: Hit) {
        seen.verifiedHits.push(hit);
    }

    @on(Events.Destroyed) @local gone() { seen.ballGone += 1; }

    @on(Events.Shown) @local appeared() { seen.ballShown += 1; }

    @on(Events.PlayerJoined) @local static welcome(e: Events.PlayerJoined) { seen.joined.push(e.player); }

    @view shown(model: Object3D) {
        this.frames += 1;
        model.userData.hits = this.hits;
    }

    @on(Events.Started) static start() {
        const made = Ball.spawn({ position: new Vec3(0, 1, 0), speed: 3, offset: 0.5 });
        Ball.all.push(made);
    }
}
