// What the match reads from outside its classes: numbers worked out of others, parts of objects, and lists by a changing place.
import { Events, Simulated, Vec3, on, simulate, view, type i32 } from "@purrnet/cheetah";
import turns, { BACK, Kind, Limits, RULES, SPEED as FAST, TICKS, type Rules } from "./rules";
import * as All from "./rules";

const TAU = Math.PI * 2, SPIN = TAU / TICKS;
const BOARD = { size: 20, rock: { speed: 1.5, points: [10, 20, 40] }, names: ["ann", "bob"] };
const { points } = BOARD.rock;
const STEPS = [4, 6, 9] as const;
const MAP = [[1, 0, 1], [0, 1], []];
interface Enemy { hp: i32; name: string; drops?: Kind[] }
const ENEMIES: readonly Enemy[] = [{ hp: 3, name: "rat" }, { hp: 9, name: "orc", drops: [Kind.Rat] }];
interface Spot { at: Vec3; wide: number }
const SPOTS: Spot[] = [{ at: new Vec3(1, 0, 2), wide: 2 }, { at: Vec3.zero, wide: BOARD.size / 8 }];
const LUCKY = new Set([3, 7]);

export class Game extends Simulated {
    turns: i32 = turns.turns;
    angle = TAU / 4;
    rules: Rules = { ...RULES, lives: 5 };
    spots: Spot[] = [...SPOTS];
    level: i32 = 1;
    sum = 0;
    said: string[] = [];

    @on(Events.Started) static start() { Game.spawn(); }
    @simulate tick() {
        this.sum = FAST + All.SPEED - BACK + SPIN * Limits.TOP + Limits.LIST[this.level]!;
        this.sum += BOARD.size + BOARD.rock.speed + points.length + points[this.level]! + STEPS[this.level]!;
        this.sum += MAP[this.level]![0]! + MAP[this.level]!.length;
        this.sum += ENEMIES[this.level]!.hp + SPOTS[this.level]!.wide + SPOTS[0]!.at.x;
        for (const step of STEPS) this.sum += step;
        for (const enemy of ENEMIES) this.said.push(enemy.name);
        const enemy = ENEMIES[this.level]!;
        this.said.push(`${enemy.name} ${BOARD.names[this.level]} ${RULES.title} ${LUCKY.has(this.level)}`);
        this.pay(RULES);
        this.sum += this.total(BOARD.rock.points);
        if (this.rules.kind === RULES.kind) this.level = RULES.lives;
    }
    pay(rules: Rules) { this.sum += rules.speed * TICKS; }
    total(of: number[]): number { return of.reduce((a, b) => a + b, 0); }
    @on(Events.Spawned) begin() { this.level = STEPS.length; }
    @view show() { document.title = `${RULES.title} ${ENEMIES[this.level]!.name}`; }
}
