// What a @shouldPredict method may do: it only reads the match, and so does all it calls.
import {
    Events, Match, MatchEvent, noPlayer, on, local, Physics3D, PlayerCamera, Session, shouldPredict, simulate, Simulated, Vec3, View, view, viewCall, command,
    type f32, type i32, type PlayerID, type Sender,
} from "@purrnet/cheetah";

class Ping extends MatchEvent { n: i32 = 0; }
class Shot extends Simulated { }
class Stats { hp: i32 = 10; hurt(): void { this.hp -= 1; } low(): boolean { return this.hp < 3; } }

export class Enemy extends Simulated {
    static total: i32 = 0;
    target: PlayerID = noPlayer;
    hp: i32 = 3;
    speed: f32 = 1;
    marked: PlayerID[] = [];
    heat = new Map<PlayerID, f32>();
    stats = new Stats();
    other: Enemy | null = null;
    @local glow = 0;

    heal(): void { this.hp += 1; } // expect: PTS0017 includes: Enemy.heal is called by the @shouldPredict method Enemy.healed, which only reads the match, so it can't change hp. Do it in a @simulate method.
    next(): i32 { Enemy.total += 1; return Enemy.total; } // expect: PTS0017 includes: Enemy.next is called by the @shouldPredict method Enemy.counted
    nextOf(): i32 { return this.next(); }
    roll(): f32 { return Math.random(); } // expect: PTS0017 includes: so it can't call Math.random. Roll in a @simulate method, and keep the number in a field.
    async burn(): Promise<void> { await Match.wait(1); } // expect: PTS0017 includes: so it can't wait. It's asked again and again, so read how things are now.
    title(): boolean { return document.title === "hard"; }
    describe(): void { console.log("hp", this.hp); }
    paint(): void { document.title = "asked"; }
    @viewCall flash(): void { this.glow = 1; }
    @command shoot(sender?: Sender): void { this.hp -= 1; }
    @simulate tick() { this.hp += 1; }

    // Changes
    @shouldPredict set(player: PlayerID): boolean { this.hp = 2; return true; } // expect: PTS0017 includes: A @shouldPredict method only reads the match, so set can't change hp. Do it in a @simulate method.
    @shouldPredict step(player: PlayerID): boolean { return this.hp++ > 2; } // expect: PTS0017 includes: can't change hp
    @shouldPredict both(player: PlayerID): boolean { [this.hp, this.speed] = [1, 2]; return true; } // expect: PTS0017 includes: can't change hp
    @shouldPredict marks(player: PlayerID): boolean { this.marked.push(player); return true; } // expect: PTS0017 includes: can't change marked
    @shouldPredict first(player: PlayerID): boolean { this.marked[0] = player; return true; } // expect: PTS0017 includes: can't change marked
    @shouldPredict alias(player: PlayerID): boolean { const all = this.marked; all.push(player); return true; } // expect: PTS0017 includes: can't change marked
    @shouldPredict warms(player: PlayerID): boolean { this.heat.set(player, 1); return true; } // expect: PTS0017 includes: can't change heat
    @shouldPredict hurts(player: PlayerID): boolean { this.stats.hurt(); return this.stats.low(); } // expect: PTS0017 includes: can't change stats
    @shouldPredict adds(player: PlayerID): boolean { Enemy.total += 1; return true; } // expect: PTS0017 includes: can't change total
    @shouldPredict moves(player: PlayerID): boolean { this.position = new Vec3(0, 0, 0); return true; } // expect: PTS0017 includes: can't change position
    @shouldPredict theirs(player: PlayerID): boolean { for (const enemy of Enemy.findAll()) enemy.hp = 0; return true; } // expect: PTS0017 includes: can't change hp
    @shouldPredict push(body: Physics3D.Body, player: PlayerID): boolean { body.velocity = new Vec3(0, 1, 0); return true; } // expect: PTS0017 includes: can't change velocity
    @shouldPredict healed(player: PlayerID): boolean { this.heal(); return true; }
    @shouldPredict counted(player: PlayerID): boolean { return this.nextOf() > 2; }

    // What only a tick does
    @shouldPredict spawns(player: PlayerID): boolean { Shot.spawn(); return true; } // expect: PTS0017 includes: can't call Shot.spawn
    @shouldPredict dies(player: PlayerID): boolean { this.destroy(); return true; } // expect: PTS0017 includes: can't call this.destroy
    @shouldPredict gives(player: PlayerID): boolean { this.giveOwnership(player); return true; } // expect: PTS0017 includes: can't call this.giveOwnership
    @shouldPredict sends(player: PlayerID): boolean { this.send(Ping, { n: 1 }); return true; } // expect: PTS0017 includes: can't call this.send
    @shouldPredict tells(player: PlayerID): boolean { Match.send(Ping, { n: 1 }); return true; } // expect: PTS0017 includes: can't call Match.send
    @shouldPredict ends(player: PlayerID): boolean { Match.finish(); return true; } // expect: PTS0017 includes: can't call Match.finish
    @shouldPredict rolls(player: PlayerID): boolean { return Math.random() > 0.5; } // expect: PTS0017 includes: Roll in a @simulate method, and keep the number in a field.
    @shouldPredict rolled(player: PlayerID): boolean { return this.roll() > 0.5; }
    @shouldPredict burns(player: PlayerID): boolean { void this.burn(); return true; }
    @shouldPredict commands(player: PlayerID): boolean { this.shoot(); return true; } // expect: PTS0007 includes: Simulated code can't call shoot, a @command.
    @shouldPredict ticks(player: PlayerID): boolean { this.tick(); return true; } // expect: PTS0007 includes: Simulated code can't call tick
    @shouldPredict flashes(player: PlayerID): boolean { this.flash(); return true; } // expect: PTS0017 includes: can't call this.flash
    @shouldPredict shows(player: PlayerID): boolean { View(() => { document.title = "asked"; }); return true; } // expect: PTS0017 includes: can't call View. Show it from a @simulate or @view method.
    @shouldPredict paints(player: PlayerID): boolean { this.paint(); return true; } // expect: PTS0007 includes: which belongs to the page. A @shouldPredict method only reads the match.

    // A line in the log changes nothing: it has what the match can put in a text
    @shouldPredict logsRoll(player: PlayerID): boolean { console.log(Math.random()); return true; } // expect: PTS0017 includes: can't call Math.random
    @shouldPredict logsPlayer(player: PlayerID): boolean { console.log("asked", player); return true; } // expect: PTS0002 includes: A PlayerID can't be shown in simulated text. Show a comparison, like this.target === player.
    @shouldPredict logsFormat(player: PlayerID): boolean { console.log("hp %d", this.hp); return true; } // expect: PTS0002 includes: Simulated code can't fill in a % in a text. Use a template
    @shouldPredict logsTable(player: PlayerID): boolean { console.table([1]); return true; } // expect: PTS0002 includes: A @shouldPredict method can't call console.table. Use console.log.
    @shouldPredict logsIn(player: PlayerID): boolean { this.describe(); return true; } // expect: PTS0007 includes: which belongs to the page. Log in logsIn itself.

    // What is this machine's alone
    @shouldPredict glows(player: PlayerID): boolean { return this.glow > 0; } // expect: PTS0002 includes: Enemy.glow is @local.
    @shouldPredict mine(player: PlayerID): boolean { return this.isOwner; } // expect: PTS0002 includes: Compare owners here: this.owner === player
    @shouldPredict played(player: PlayerID): boolean { return Session.players.length > 1; } // expect: PTS0003 includes: A @shouldPredict method only reads the match.
    @shouldPredict wide(player: PlayerID): boolean { return window.innerWidth > 800; } // expect: PTS0003 includes: window belongs to the page. A @shouldPredict method only reads the match.
    @shouldPredict timed(player: PlayerID): boolean { return performance.now() > 1000; } // expect: PTS0003 includes: performance belongs to the page. A @shouldPredict method only reads the match.
    @shouldPredict titled(player: PlayerID): boolean { return this.title(); } // expect: PTS0007 includes: Simulated code can't call title: it uses document

    sees(player: PlayerID): boolean { return PlayerCamera.of(player).position.x > 1; } // expect: PTS0002 includes: or @shouldPredict method's own body (not a method it calls), and pass the camera on.
    @shouldPredict looked(player: PlayerID): boolean { return this.sees(player); }

    @on(Events.PlayerJoined) static join(e: Events.PlayerJoined) { Enemy.spawn({ target: e.player }); Boss.spawn(); }
}

// Its own in place of Enemy's is asked as Enemy's is, by its name alone
export class Boss extends Enemy {
    healed(player: PlayerID): boolean { this.speed = 2; return super.healed(player); } // expect: PTS0017 includes: so healed can't change speed
}
