// The lowering's golden test (web/tests/lower.mjs): one of each construct simulated TypeScript lowers, which
// expected.purr is the Purr of, and which purr then builds with no warning.
import {
    after, before, command, Events, local, Match, MatchEvent, noPlayer, on, Quat, simulate, Simulated, Stages, Vec2, Vec3, verified, View, withOwnership, secret,
    type i32, type PlayerID, type Sender,
} from "@purrnet/cheetah";
import { Aim } from "./aim.js";

const SPEED = 4;
const CALLED = "bumper";
const RINGS = 3;

/** The page's: what a hit shows. */
function flash(_at: Vec3, _hp: number, _size: number): void {}

/** A tower's shot, which the bumper it hits hears. */
export class Struck extends MatchEvent {
    by: i32 = 1;
    from = Vec3.zero;
}

/** A round of the match, heard once. */
export class Round extends MatchEvent {
    number: i32 = 0;
}

/** One of the arena's towers: it turns, and hurts what comes near. */
export class Tower extends Simulated {
    /** Its health. */
    hp: i32 = 10;
    reach = 2.5;
    turn = Quat.identity;
    /** What it aims at, while it does. */
    target: Bumper | null = null;
    shots: i32 = 0;
    heat = 0;
    home = new Vec3(0, 1, 0);

    static built: i32 = 0;
    static total = 0;

    /** Cools, before the tick's other methods. */
    @simulate @before(Stages.Tick) vent() {
        this.heat = this.heat * 0.9;
    }

    /** Turns, and aims at the nearest bumper in reach. */
    @simulate @after(() => Tower.prototype.vent) aimAt() {
        this.rotation = this.rotation.mul(Quat.axisAngle(Vec3.up, Match.deltaTime));
        let nearest: Bumper | null = null;
        let best = this.reach;
        for (const bumper of Bumper.findAll()) {
            const away = bumper.position.distance(this.position);
            if (away >= best) continue;
            if (bumper.hp <= 0 || bumper.worn() >= 1) continue;
            best = away;
            nearest = bumper;
        }
        this.target = nearest;
        if (this.target !== null) {
            this.target.send(Struck, { by: 1, from: this.position });
            this.target.shove(this.position, 0.25);
            this.target.said.push(`shot by a tower ${this.shots} times`);
            this.heat += this.target.worn();
            this.shots++;
            this.heat = this.cooled(this.heat + 1);
        }
        if (this.target !== null && this.target.hp <= 0) this.target.destroy();
    }

    /** Heat, less what a tick cools. */
    cooled(heat: number): number {
        return Math.max(0, heat - this.rate() * Match.deltaTime);
    }

    rate(): number {
        return this.hp / 2 + Tower.total;
    }

    cool(by: number): void {
        this.heat = Math.max(0, this.heat - by);
    }

    @on(Events.Spawned) placed() {
        Tower.built += 1;
        this.home = this.position;
    }

    @on(Events.Destroyed) fell() {
        Tower.built -= 1;
    }

    /** The match began: towers in rings. */
    @on(Events.Started) static start() {
        for (let ring: i32 = 0; ring < RINGS; ring++) {
            let i: i32 = 0;
            while (i < ring * 2 + 1) {
                const angle = i * Math.PI * 2 / (ring * 2 + 1);
                const at = new Vec3(Math.cos(angle) * (ring + 1) * 4, 0, Math.sin(angle) * (ring + 1) * 4);
                Tower.spawn({ hp: 10 - ring, position: at, rotation: Quat.euler(0, angle, 0) });
                i += 1;
                if (i > 20) break;
            }
        }
        Tower.total = Tower.built * 0.5;
        Match.send(Round, { number: 1 });
    }

    @on(Round) static async begin(round: Round) {
        Tower.total += round.number;
        await Match.nextTick();
        await Match.wait(0.5);
        Tower.total += 1;
    }

    /** Anyone may cool every tower. */
    @command static coolAll(by: number, sender?: Sender) {
        if (sender === noPlayer) return;
        for (const tower of Tower.findAll()) {
            if (tower.heat > by) Tower.total -= by;
            tower.cool(by);
            Tower.total += tower.heat;
            Tower.total += tower.rate();
        }
    }
}

/** A player's bumper: their aim pushes it. */
export class Bumper extends Simulated {
    hp: i32 = 3;
    player: PlayerID = noPlayer;
    speed = SPEED;
    kicks: i32 = 0;
    facing = Vec2.zero;
    /** What it's called: a player may rename it. */
    name = CALLED;
    /** The ticks of its last four hits. */
    hitTicks: i32[] = [];
    /** What happened to it, said in words. */
    said: string[] = ["made"];
    /** Scores by player (insertion order). */
    scores = new Map<PlayerID, i32>();
    /** Opened door IDs (insertion order). */
    opened = new Set<i32>();
    static names: string[] = ["red", "blue"];
    static spots: Vec3[] = [];

    @simulate @after(Tower) push(aim: Aim) {
        const flat = new Vec3(aim.at.x, 0, aim.at.y);
        if (flat.lengthSq() > 0.01) {
            this.facing = aim.at.normalized();
            this.rotation = Quat.lookRotation(flat);
        }
        this.position = this.position.add(flat.normalized().scale(this.speed * Match.deltaTime));
        const float = Math.floor(this.position.y * 10);
        this.kicks = Math.min(float, 3);
        if (aim.kick && this.kicks < 3) this.kicks = Math.trunc(this.kicks + Math.round(this.speed) / 2);
        const system = this.kicks % 2 === 0 ? -1 : 1;
        this.speed = SPEED + system * 0.5 + (this.kicks & 1);
    }

    /** Pushed away from a place. */
    shove(from: Vec3, by: number): void {
        this.position = this.position.add(this.position.sub(from).normalized().scale(by));
        this.kicks += 1;
    }

    /** How hurt it is: 0 whole, 1 done. */
    worn(): number {
        return (3 - this.hp) / 3;
    }

    /** The sum of the ticks it was hit at. */
    hitSum(): i32 {
        let sum: i32 = 0;
        for (const tick of this.hitTicks) sum += tick;
        for (const [, pts] of this.scores) sum += pts;
        for (const id of this.opened) sum += id;
        return sum;
    }

    async pulse(): Promise<void> {
        await Match.nextTick();
        await Match.wait(0.25);
        this.kicks += 1;
    }

    /** Any player names it, with no ! in the name, and twelve characters at most. */
    @command rename(to: string, sender: Sender) {
        if (sender === noPlayer || to.length === 0 || to.includes("!")) return;
        const prev = this.scores.get(sender) ?? 0;
        this.scores.set(sender, prev + 1);
        this.opened.add(prev + 1);
        const maybe = this.scores.get(sender);
        if (maybe !== undefined && maybe > 5) this.opened.delete(1);
        this.name = to.slice(0, 12).replaceAll(" ", "_");
        if (this.name < "m") this.said.sort();
        this.said.push("renamed " + to.charAt(0) + "…" + (to.startsWith("x") || to.endsWith("x")));
    }

    /** Only its owner kicks it. */
    @command @withOwnership kick(strength: number, toward: Vec3) {
        this.position = this.position.add(toward.normalized().scale(strength)).moveTowards(Vec3.zero, 0.5);
        this.kicks += 1;
        this.pulse();
    }

    /** Ownership transferred or cleared at any time. */
    @command claim(sender: Sender) {
        this.giveOwnership(sender);
    }

    @command @withOwnership @secret release() {
        this.removeOwnership();
    }

    /** A tower's shot: it hurts, and shows where it came from. */
    @on(Struck) struck(hit: Struck) {
        this.hp -= hit.by;
        this.hitTicks.push(Match.tick);
        if (this.hitTicks.length > 4) this.hitTicks.splice(0, 1);
        if (this.hitTicks.indexOf(Match.tick - 1) >= 0) this.hitTicks[0] = this.hitTicks[0]! + 1;
        const recent = [...this.hitTicks];
        recent.sort((a, b) => b - a);
        this.name = `${this.name.slice(0, -2)} ${this.hp}/${recent[0]} at ${this.speed.toFixed(1)} (${String(this.hitSum())})`;
        const wobble = Math.random();
        switch (this.hp) {
        case 0: this.kicks = 0; break;
        case 1: case 2: this.kicks += 1; break;
        default: break;
        }
        View(() => flash(hit.from, this.hp, wobble));
        View({ verified: true }, () => flash(hit.from, 0, 0));
    }

    /** Each spawned tower knows the bumpers before it places itself. */
    @on(Events.Spawned) @before(Tower.prototype.placed) ready() {
        this.kicks = 0;
    }

    /** After everything else in the tick. */
    @simulate @after(Stages.Tick, Tower.prototype.aimAt) static tally() {
        Bumper.spots.length = 0;
    }

    @on(Struck) @local felt(hit: Struck) {
        flash(hit.from, this.hp, 0);
    }

    @on(Events.Destroyed) @local burst() {
        flash(this.position, 0, 1);
    }

    @on(Struck) @local @verified sure(hit: Struck) {
        flash(hit.from, 0, 2);
    }

    @on(Events.Shown) @local shown() {
        flash(this.position, 1, 0);
    }

    @on(Events.Hidden) @local @verified hidden() {
        flash(this.position, 0, 0);
    }

    @on(Events.PlayerLeft) @local @verified static gone(e: Events.PlayerLeft) {
        flash(Vec3.zero, e.player, 0);
    }

    @on(Events.PlayerJoined) @local static came(e: Events.PlayerJoined) {
        flash(Vec3.zero, e.rejoined ? 1 : 0, 0);
    }

    @on(Events.PlayerJoined) static join(e: Events.PlayerJoined) {
        if (!e.rejoined) Bumper.spots.push(Vec3.zero);
        Bumper.spawn({ player: e.player, owner: e.player, position: new Vec3(0, 0.5, -8) });
    }

    @on(Events.PlayerLeft) static leave(e: Events.PlayerLeft) {
        const gone: string = Bumper.names.pop()!;
        if (gone === "red") Bumper.names.splice(0, 0, "red again");
        Bumper.spots.push(new Vec3(Bumper.names.length, 0, 0));
        if (Bumper.spots.length > 8) Bumper.spots.length = 0;
        for (const bumper of Bumper.findAll()) {
            if (bumper.player === e.player) bumper.destroy();
        }
    }
}
