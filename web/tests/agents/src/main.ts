import { Scene } from "three";
import { Simulation } from "@purrnet/three";
import { ObstacleAvoidanceType, PathStatus, PurrError, PurrNavMeshAgent, Vec3 } from "@purrnet/cheetah";
import { DogEntity, PupEntity, Shepherd, shown, WalkerEntity } from "./game.js";
import { game } from "./game/game.js";

const report = (route: string, value: string) => fetch("/" + route, { method: "POST", body: value });
const near = (a: Vec3, b: Vec3) => a.distance(b) < 0.001;
const check = (what: string, ok: boolean, got?: unknown) => {
    if (!ok) throw new Error(`${what}: ${JSON.stringify(got)}`);
};
type One = ReturnType<Simulation["entities"]>[number] & { dog: any; agent: PurrNavMeshAgent; position: Vec3; alive: boolean };

/** The page's agent against what simulated code had of it, once nothing moves. */
function same(what: string, one: One) {
    const { dog, agent } = one;
    check(`${what}: how far it has to go`, Math.abs(agent.remainingDistance - dog.left) < 0.001, [agent.remainingDistance, dog.left]);
    check(`${what}: its path`, agent.pathStatus === dog.status && agent.hasPath === dog.has && !agent.pathPending && agent.isOnNavMesh === dog.stands,
        [agent.pathStatus, dog.status, agent.hasPath, dog.has]);
    check(`${what}: its corners`, agent.corners.length === dog.corners.length && agent.corners.every((c, i) => near(c, dog.corners[i])), [agent.corners, dog.corners]);
    check(`${what}: its places`, near(agent.destination, dog.to) && near(agent.nextPosition, dog.next) && near(agent.steeringTarget, dog.turn) && near(agent.pathEndPosition, dog.end),
        [agent.destination, dog.to, agent.nextPosition, dog.next, agent.steeringTarget, dog.turn, agent.pathEndPosition, dog.end]);
    check(`${what}: its entity is where it says`, near(agent.nextPosition, one.position), [agent.nextPosition, one.position]);
}

try {
    const sim = await Simulation.load(game, { scene: new Scene(), start: true });
    const until = async (what: string, done: () => boolean) => {
        for (let frame = 0; !done(); ++frame) {
            check(`${what} in time`, frame < 1500, sim.entities(DogEntity).map(d => [(d as unknown as One).dog.ticks, (d as unknown as One).agent.remainingDistance]));
            sim.frame();
            await new Promise(resolve => setTimeout(resolve, 8));
        }
    };
    const dogs = () => sim.entities(DogEntity) as unknown as One[];
    await until("both there", () => dogs().length === 2);
    const [round, short] = dogs().sort((a, b) => b.agent.baseOffset - a.agent.baseOffset) as [One, One];
    check("a PurrNavMeshAgent, the same object", round.agent instanceof PurrNavMeshAgent && round.agent === round.agent && round.agent !== short.agent);

    let fastest = 0;
    await until("on its way", () => { fastest = Math.max(fastest, round.agent.velocity.length()); return round.dog.ticks > 40; });
    check("its speed is what was set from outside", round.agent.speed === 4 && fastest > 3.9 && fastest < 4.01, [round.agent.speed, fastest]);
    check("its settings", round.agent.radius === 0.25 && round.agent.angularSpeed === 120 && round.agent.areaMask === -1 && round.agent.autoBraking && round.agent.enabled
        && round.agent.baseOffset === 0.5 && short.agent.baseOffset === 0 && round.agent.avoidancePriority === 50
        && round.agent.obstacleAvoidanceType === ObstacleAvoidanceType.HighQualityObstacleAvoidance, round.agent);

    await until("both stopped", () => round.dog.ticks > 70 && short.dog.ticks > 70);
    check("sent, and stopped by a helper", round.dog.given && round.dog.halted && round.agent.isStopped, [round.dog.given, round.dog.halted]);
    same("on its way", round);
    check("its way bends round the gap", round.agent.hasPath && round.agent.pathStatus === PathStatus.Complete && round.agent.corners.length >= 3, round.agent.corners);
    same("on a way that ends short", short);
    check("...which is partial", short.agent.pathStatus === PathStatus.Partial, short.agent.pathStatus);

    const [sent, held, last] = (sim.entities(PupEntity) as unknown as (One & { pup: { age: number } })[]).sort((a, b) => b.agent.speed - a.agent.speed) as [One, One, One];
    await until("one spawned with a destination there", () => sent.agent.remainingDistance === 0 && near(sent.position, Shepherd.out(1, 6)));
    check("...as fast as it was made", sent.agent.speed === 6, sent.agent.speed);
    check("...and one spawned stopped has its path and stands", held.agent.isStopped && held.agent.hasPath && near(held.agent.destination, Shepherd.out(3, 6)) && near(held.position, Shepherd.out(3, 2)),
        [held.agent.isStopped, held.agent.hasPath, held.agent.destination, held.position]);

    const from = sim.entities(Shepherd)[0]!;
    check("...and one sent on the line after its spawn had its path on the next", from.sent && Math.abs(from.far - 4) < 0.01 && last.agent.speed === 1 && near(last.agent.destination, Shepherd.out(1, 6)),
        [from.sent, from.far, last.agent.speed, last.agent.destination]);

    // Two who walk at each other pass, and neither ever stands in the other: each is half a metre round
    type Walk = One & { walker: { lane: number; rank: number; ticks: number; nearest: number; aside: number; manner: { quality: number; status: number }; promote(rank: number): void; demote(by: number): void } };
    const lane = (n: number) => (sim.entities(WalkerEntity) as unknown as Walk[]).filter(w => w.walker.lane === n).sort((a, b) => a.walker.rank - b.walker.rank);
    const told = (all: Walk[]) => all.map(w => [w.walker.nearest, w.walker.aside, w.position, w.agent.hasPath]);
    await until("all who meet there", () => lane(1).length === 2 && lane(2).length === 2 && lane(3).length === 1);
    const equals = lane(1), [major, minor] = lane(2) as [Walk, Walk], [alone] = lane(3) as [Walk];
    check("spawned with its priority", major.agent.avoidancePriority === 0 && minor.agent.avoidancePriority === 50 && alone.agent.avoidancePriority === 10,
        [major.agent.avoidancePriority, minor.agent.avoidancePriority, alone.agent.avoidancePriority]);
    const across = (w: Walk) => w.walker.ticks > 60 && !w.agent.hasPath;
    await until("all across", () => [...equals, major, minor].every(across));
    check("two that matter the same both step aside, and pass", equals.every(w => w.walker.nearest > 0.95 && w.walker.nearest < 3 && w.walker.aside > 0.2), told(equals));
    check("one that matters more goes straight on, and the other all the way round it",
        major.walker.nearest > 0.95 && major.walker.aside < 0.01 && minor.walker.aside > 0.9, told([major, minor]));
    const High = ObstacleAvoidanceType.HighQualityObstacleAvoidance;
    check("what a struct and a View have of it are its numbers", major.walker.manner.quality === High && shown.length >= 4 && shown.every(s => s.quality === High)
        && shown.some(s => s.status === PathStatus.Complete), [major.walker.manner, shown]);

    alone.walker.promote(-20);
    await until("a priority below 0 is 0", () => alone.agent.avoidancePriority === 0);
    alone.walker.demote(300);
    await until("...and one above 99 is 99", () => alone.agent.avoidancePriority === 99 && alone.agent.obstacleAvoidanceType === ObstacleAvoidanceType.LowQualityObstacleAvoidance);

    const no = (run: () => void) => { try { run(); return ""; } catch (error) { return error instanceof PurrError ? error.message : String(error); } };
    const set = no(() => { round.agent.speed = 2; }), call = no(() => round.agent.setDestination(Vec3.zero));
    check("a change is refused with where to make it", /PWB0015.*agent\.speed.*@simulate or @command/.test(set) && /PWB0015.*setDestination/.test(call), [set, call]);

    round.dog.go();
    short.dog.go();
    await until("both arrived", () => !round.agent.hasPath && round.agent.velocity.length() === 0 && short.agent.remainingDistance < 0.01 && !round.agent.isStopped);
    for (let more = round.dog.ticks + 3; round.dog.ticks < more;) await until("another tick", () => round.dog.ticks >= more);
    same("arrived", round);
    check("there, half a metre above the ground", near(round.position, round.dog.goal.add(new Vec3(0, 0.5, 0))) && round.agent.remainingDistance === 0 && round.agent.corners.length === 1,
        [round.position, round.dog.goal]);
    sim.close();
    await report("log", "passed: a page reads its agents as simulated code does, and they go around each other");
    await report("result", "0");
} catch (error) {
    await report("log", String(error instanceof Error ? error.stack : error));
    await report("result", "1");
}
