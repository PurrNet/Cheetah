import { Scene } from "three";
import { Simulation } from "@purrnet/three";
import { NavMeshObstacleShape, PathStatus, PurrError, PurrNavMeshAgent, PurrNavMeshObstacle, Vec3 } from "@purrnet/cheetah";
import { Barrel, Box, DoorEntity, GuardEntity, Post, shown, Wall, WalkerEntity, Yard } from "./game.js";
import { game } from "./game/game.js";

const report = (route: string, value: string) => fetch("/" + route, { method: "POST", body: value });
const near = (a: Vec3, b: Vec3) => a.distance(b) < 0.001;
const check = (what: string, ok: boolean, got?: unknown) => {
    if (!ok) throw new Error(`${what}: ${JSON.stringify(got)}`);
};
type One = { walker: any; agent: PurrNavMeshAgent; position: Vec3 };
type Thing = { crate: any; obstacle: PurrNavMeshObstacle; position: Vec3 };

try {
    const sim = await Simulation.load(game, { scene: new Scene(), start: true });
    const walkers = () => sim.entities(WalkerEntity) as unknown as One[];
    const until = async (what: string, done: () => boolean) => {
        for (let frame = 0; !done(); ++frame) {
            check(`${what} in time`, frame < 1500, walkers().map(({ walker: w, position: p }) => [w.name, w.ticks, w.left, w.status, w.stale, p]));
            sim.frame();
            await new Promise(resolve => setTimeout(resolve, 6));
        }
    };
    const ticks = async (count: number) => {
        const [one] = walkers(), to = one!.walker.ticks + count;
        await until("time goes on", () => one!.walker.ticks >= to);
    };
    const seen = (what: string, { crate: { seen: s }, obstacle: o }: Thing) => check(`${what}: the page has of it what simulated code has`,
        o.enabled === s.enabled && o.shape === s.shape && near(o.center, s.center) && near(o.size, s.size) && o.radius === s.radius && o.height === s.height
        && o.carving === s.carving && o.carveOnlyStationary === s.only && o.carvingMoveThreshold === s.threshold && o.carvingTimeToStationary === s.time, [o, s]);
    const same = (what: string, { walker: w, agent }: One) => check(`${what}: the page has of its way what simulated code has`,
        Math.abs(agent.remainingDistance - w.left) < 0.001 && agent.pathStatus === w.status && agent.isPathStale === w.stale && agent.pathPending === w.pending && agent.hasPath === w.has
        && agent.corners.length === w.corners.length && agent.corners.every((c, i) => near(c, w.corners[i])) && near(agent.destination, w.to) && near(agent.steeringTarget, w.turn)
        && near(agent.pathEndPosition, w.end), [agent.remainingDistance, w.left, agent.steeringTarget, w.turn, agent.isPathStale, w.stale, agent.corners, w.corners]);

    await until("all there", () => walkers().length === 4);
    const [through, round, by, asks] = walkers().sort((a, b) => a.walker.name - b.walker.name) as [One, One, One, One];
    const [door] = sim.entities(DoorEntity) as unknown as [{ door: any; obstacle: PurrNavMeshObstacle }];
    const [barrel] = sim.entities(Barrel) as unknown as [Thing], [post] = sim.entities(Post) as unknown as [Thing], [box] = sim.entities(Box) as unknown as [Thing];
    check("a PurrNavMeshObstacle, the same object", door.obstacle instanceof PurrNavMeshObstacle && door.obstacle === door.obstacle && door.obstacle !== barrel.obstacle);
    check("a door as it was made", door.obstacle.enabled && door.obstacle.shape === NavMeshObstacleShape.Box && near(door.obstacle.size, new Vec3(0.3, 2, 3)) && near(door.obstacle.center, new Vec3(0, 1, 0))
        && Math.abs(door.obstacle.radius - 0.15) < 1e-6 && door.obstacle.height === 2 && door.obstacle.carving && door.obstacle.carveOnlyStationary, door.obstacle);
    check("one with a radius is round, and as wide each way", barrel.obstacle.shape === NavMeshObstacleShape.Capsule && barrel.obstacle.radius === 1 && near(barrel.obstacle.size, new Vec3(2, 1, 2)), barrel.obstacle);
    const [yard] = sim.entities(Yard) as unknown as [any];
    check("one made and changed on the next line", yard.made === 4 && yard.held && near(box.obstacle.size, new Vec3(2, 3, 4)) && box.obstacle.height === 3, [yard.made, yard.held, box.obstacle]);

    // One goes round a barrel's hole by its path, and one round a post as it comes near
    await until("both by", () => round.walker.ticks > 60 && !round.agent.hasPath && !by.agent.hasPath);
    check("its path goes round the hole, no further than it has to", round.walker.nearest > 1.35 && round.walker.nearest < 1.6 && round.walker.aside < 2, [round.walker.nearest, round.walker.aside]);
    check("...and it's there", near(round.position, new Vec3(5, 0, 100)), round.position);
    check("one is gone around where it cuts no hole", by.walker.nearest > 0.85 && by.walker.nearest < 2.5 && near(by.position, new Vec3(5, 0, 200)), [by.walker.nearest, by.position]);

    // Shut, a door ends the way at it. As it opens, who waits goes on
    await until("one stands at the door", () => through.walker.ticks > 150 && through.agent.velocity.length() === 0);
    check("...on its side, where its way ended", through.walker.partial && through.position.x < -0.5 && through.position.x > -0.7, [through.walker.partial, through.position]);
    same("at the door", through);
    door.door.toggle();
    await until("it goes through once it's open", () => near(through.position, new Vec3(6, 0, 0)));
    check("...and the door says so", !door.obstacle.enabled && door.door.open, door.obstacle);
    through.walker.lead(new Vec3(-6, 0, 0));
    await until("it's on its way back", () => through.position.x < 5 && through.agent.pathStatus === PathStatus.Complete);
    door.door.toggle();
    await until("shut before it's there, it has no way", () => through.agent.pathStatus === PathStatus.Partial);
    check("...which it's told of at once", through.position.x > 1, through.position);
    await ticks(150);
    check("...and stays on its side", through.position.x > 0.4 && through.position.x < 1.5, through.position);
    // A wall taken away by code is another way through
    const wall = (sim.entities(Wall) as unknown as { fall(): void; position: Vec3 }[]).find(w => w.position.z > 0)!;
    wall.fall();
    await until("it goes where a wall was", () => near(through.position, new Vec3(-6, 0, 0)));
    check("...and not through the door", through.walker.aside > 1, through.walker.aside);

    // One whose path isn't looked for again keeps it when it's stale, until its own code asks
    await ticks(2);
    asks.walker.lead(new Vec3(6, 0, 404));
    await until("its way is by the box", () => asks.agent.hasPath && asks.agent.pathStatus === PathStatus.Complete);
    check("autoRepath is what it was made with", !asks.agent.autoRepath && through.agent.autoRepath, [asks.agent.autoRepath, through.agent.autoRepath]);
    const straight = asks.agent.corners.length;
    box.crate.square(new Vec3(2, 3, 16));
    await until("a hole on its way makes it stale", () => asks.agent.isPathStale);
    await until("...which it goes to the end of", () => asks.position.x > -3 && asks.agent.velocity.length() === 0);
    await ticks(3);
    check("...and nothing looks for another", asks.agent.isPathStale && asks.agent.corners.length <= straight && asks.position.x < -1, [asks.agent.isPathStale, asks.agent.corners, asks.position]);
    same("stale", asks);
    asks.walker.ask();
    await until("its own code asks for the same place again", () => !asks.agent.isPathStale);
    await until("...and it's there by another way", () => near(asks.position, new Vec3(6, 0, 404)));
    check("......round the whole of it", asks.walker.aside > 4, asks.walker.aside);

    // One a hole is cut around has to get out of it before anything else
    by.walker.pin();
    by.walker.lead(new Vec3(-5, 0, 200));
    await until("it's sent", () => by.agent.speed === 0 && by.agent.velocity.length() === 0 && near(by.agent.destination, new Vec3(-5, 0, 200)));
    yard.drop(new Vec3(4.5, 0, 200));
    await until("it's to leave the hole", () => by.agent.steeringTarget.x > 5.5);
    await ticks(3);
    same("in a hole", by);
    check("...by its nearest side, and then around", by.agent.steeringTarget.x < 6.5 && by.agent.remainingDistance > 11, [by.agent.steeringTarget, by.agent.remainingDistance]);

    // What a command sets, and how fast one goes
    post.crate.push(1.5);
    await until("it's as it was set", () => post.obstacle.carvingMoveThreshold === 0.25 && post.obstacle.velocity.z > 1.4 && post.obstacle.velocity.y === 0); // (Its center went up)
    check("its velocity is the match's", Math.abs(post.obstacle.velocity.z - 1.5) < 0.05 && post.obstacle.velocity.x === 0, post.obstacle.velocity);
    seen("moving", post);
    check("...with all that was set", !post.obstacle.carveOnlyStationary && post.obstacle.carvingTimeToStationary === 2 && near(post.obstacle.center, new Vec3(0, 0.5, 0)), post.obstacle);
    post.crate.grow(1.5, 4);
    await until("a radius sets its size too", () => near(post.obstacle.size, new Vec3(3, 4, 3)));
    post.crate.square(new Vec3(1, 2, 3));
    await until("...and a size its radius and height", () => post.obstacle.shape === NavMeshObstacleShape.Box && post.obstacle.radius === 0.5 && post.obstacle.height === 2);
    await ticks(1);
    seen("square", post);

    const [guard] = sim.entities(GuardEntity) as unknown as [{ guard: any; agent: PurrNavMeshAgent; obstacle: PurrNavMeshObstacle }];
    check("one who walks is in nobody's way", guard.agent.enabled && !guard.obstacle.enabled);
    guard.guard.stand();
    await until("...and is once it stands", () => !guard.agent.enabled && guard.obstacle.enabled && shown.length > 0);
    check("what a View has of it", shown[0] === "true 0.5 3", shown);

    const no = (run: () => void) => { try { run(); return ""; } catch (error) { return error instanceof PurrError ? error.message : String(error); } };
    const set = no(() => { door.obstacle.enabled = false; }), pace = no(() => { (door.obstacle as { velocity: Vec3 }).velocity = Vec3.one; });
    check("a change is refused with where to make it", /PWB0015.*obstacle\.enabled.*@simulate or @command/.test(set) && /PWB0015.*obstacle\.velocity.*works out/.test(pace), [set, pace]);
    sim.close();
    await report("log", "passed: a door shuts a way and opens it, a barrel and a post are gone around, and a page reads its obstacles as simulated code does");
    await report("result", "0");
} catch (error) {
    await report("log", String(error instanceof Error ? error.stack : error));
    await report("result", "1");
}
