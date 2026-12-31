import { Scene } from "three";
import { Simulation } from "@purrnet/three";
import { PathStatus, PurrError, PurrNavMeshAgent, PurrNavMeshLink, Vec3, type OffMeshLinkData } from "@purrnet/cheetah";
import { BridgeEntity, GateEntity, LeaperEntity, Post, Ropes, shown, WalkerEntity, Yard } from "./game.js";
import { game } from "./game/game.js";

const report = (route: string, value: string) => fetch("/" + route, { method: "POST", body: value });
const near = (a: Vec3, b: Vec3, by = 0.001) => a.distance(b) < by;
const check = (what: string, ok: boolean, got?: unknown) => {
    if (!ok) throw new Error(`${what}: ${JSON.stringify(got)}`);
};
const said: string[] = [];
for (const kind of ["log", "info", "warn", "error"] as const) {
    const say = console[kind].bind(console);
    console[kind] = (...what: unknown[]) => { said.push(`${kind}: ${what.join(" ")}`); say(...what); };
}
type One = { walker: any; agent: PurrNavMeshAgent; position: Vec3 };
type Span = { bridge: any; link: PurrNavMeshLink; position: Vec3 };

try {
    const sim = await Simulation.load(game, { scene: new Scene(), start: true });
    const walkers = () => [...sim.entities(WalkerEntity), ...sim.entities(LeaperEntity)] as unknown as One[];
    const named = (name: number) => walkers().find(w => w.walker.name === name)!;
    const until = async (what: string, done: () => boolean) => {
        for (let frame = 0; !done(); ++frame) {
            check(`${what} in time`, frame < 1500, walkers().map(({ walker: w, position: p }) => [w.name, w.ticks, w.left, w.status, w.on, p]));
            sim.frame();
            await new Promise(resolve => setTimeout(resolve, 6));
        }
    };
    const ticks = async (count: number) => {
        const to = named(1).walker.ticks + count;
        await until("time goes on", () => named(1).walker.ticks >= to);
    };
    /** How far one goes in a tick: a frame is between two of them, and a list of the match's is the last one's. */
    const TICK = 0.13;
    const data = (of: OffMeshLinkData, s: any) => of.valid === s.valid && of.activated === s.activated && near(of.startPos, s.from) && near(of.endPos, s.to) && of.owner === s.owner;
    const same = (what: string, { walker: w, agent }: One) => check(`${what}: the page has of its way what simulated code has`,
        agent.isOnOffMeshLink === w.on && data(agent.currentOffMeshLinkData, w.current) && data(agent.nextOffMeshLinkData, w.next)
        && Math.abs(agent.remainingDistance - w.left) < TICK && agent.pathStatus === w.status && agent.corners.length === w.corners.length && agent.corners.every((c, i) => near(c, w.corners[i], TICK))
        && near(agent.steeringTarget, w.turn) && near(agent.pathEndPosition, w.end) && near(agent.destination, w.to),
        [agent.isOnOffMeshLink, w.on, agent.currentOffMeshLinkData, w.current, agent.nextOffMeshLinkData, w.next, agent.remainingDistance, w.left, agent.corners, w.corners, agent.steeringTarget, w.turn, agent.pathEndPosition, w.end]);
    const seen = (what: string, { bridge: { seen: s }, link: l }: Span) => check(`${what}: the page has of it what simulated code has`,
        near(l.startPoint, s.start) && near(l.endPoint, s.end) && l.width === s.width && l.bidirectional === s.both && l.activated === s.activated && l.costModifier === s.cost && l.area === s.area
        && l.enabled === s.enabled && l.occupied === s.occupied && (l.startTransform !== null) === s.from && (l.endTransform !== null) === s.to, [l, s]);

    await until("all there", () => walkers().length === 8);
    const span = (z: number) => (sim.entities(BridgeEntity) as unknown as Span[]).find(b => b.position.z === z)!;
    const [first, second, wide, rope] = [0, 200, 300, 500].map(span) as [Span, Span, Span, Span];
    const [gate] = sim.entities(GateEntity) as unknown as [{ link: PurrNavMeshLink }];
    const [yard] = sim.entities(Yard) as unknown as [any], [ropes] = sim.entities(Ropes) as unknown as [any];
    const alone = named(1), leaper = named(2), late = named(3), roped = named(7), tied = named(8);
    check("a PurrNavMeshLink, the same object", first.link instanceof PurrNavMeshLink && first.link === first.link && first.link !== second.link);
    check("a link as it was made", near(first.link.startPoint, new Vec3(-2.3, 0, 0)) && near(first.link.endPoint, new Vec3(2.3, 0, 0)) && first.link.width === 0 && first.link.bidirectional && first.link.activated
        && first.link.costModifier === -1 && first.link.area === 0 && first.link.enabled && first.link.startTransform === null, first.link);
    check("one made and changed on the next line", yard.made === "5 3 true true false" && rope.link.area === 5 && rope.link.costModifier === 3 && rope.link.endTransform !== null, [yard.made, rope.link]);

    // One goes over by itself, at its own pace, and says so on the way
    await until("it's on its way to a link", () => alone.agent.hasPath && alone.agent.nextOffMeshLinkData.valid);
    await ticks(3);
    same("before it", alone);
    const next = alone.agent.nextOffMeshLinkData;
    check("...which it's told of", next.activated && near(next.startPos, new Vec3(-2.3, 0, 0)) && near(next.endPos, new Vec3(2.3, 0, 0)) && next.owner === first.bridge && !alone.agent.currentOffMeshLinkData.valid, next);
    check("its way is over it", alone.agent.pathStatus === PathStatus.Complete && Math.abs(alone.agent.remainingDistance) > 5, [alone.agent.pathStatus, alone.agent.remainingDistance]);
    // ...and one that's on its way to another is switched off
    second.bridge.toggle();
    await until("one stops where its link was", () => !second.link.activated && late.walker.status === PathStatus.Partial);
    check("...on its side", late.position.x < -1.99, late.position);
    await until("it's on the first", () => alone.agent.isOnOffMeshLink);
    await ticks(2);
    same("on it", alone);
    await until("...in the middle of nothing", () => alone.position.x > -0.5);
    same("over the gap", alone);
    seen("with one on it", first);
    check("...which is occupied", first.link.occupied && !second.link.occupied && alone.agent.currentOffMeshLinkData.owner === first.bridge, [first.link.occupied, second.link.occupied]);
    await until("it gets where it goes", () => near(alone.position, new Vec3(7, 0, 0)));
    check("...in one crossing, no faster than it walks", alone.walker.crossed === 1 && alone.walker.fastest < 0.2 && alone.walker.high < 0.01 && !first.link.occupied, [alone.walker.crossed, alone.walker.fastest, alone.walker.high]);
    same("there", alone);

    // One leaps in its own way, and shuts the link behind itself
    await until("it lands and goes on", () => near(leaper.position, new Vec3(7, 0, 100)));
    check("...as high as it leaps", leaper.walker.high > 1.8 && leaper.walker.crossed === 1 && !leaper.agent.autoTraverseOffMeshLink, [leaper.walker.high, leaper.walker.crossed]);
    check("...with nobody after it", !gate.link.activated && gate.link.enabled, gate.link);
    check("what a View has of it", shown.join() === "true 2.3", shown);
    leaper.walker.lead(new Vec3(-7, 0, 100));
    await until("nor itself", () => leaper.walker.status === PathStatus.Partial);
    await ticks(60);
    check("......it stays", leaper.walker.crossed === 1 && leaper.position.x > 2, leaper.position);

    // The one whose link was switched off waits there until it's on
    check("it waits on its side", late.walker.crossed === 0 && late.position.x < -1.99 && late.position.x > -3 && yard.status === PathStatus.Partial, [late.position, yard.status]);
    same("with no way over", late);
    seen("off", second);
    second.bridge.toggle();
    await until("...and goes once it's on", () => near(late.position, new Vec3(7, 0, 200)));
    check("findPath leads over it, by both its ends", yard.status === PathStatus.Complete && yard.barred === PathStatus.Complete
        && yard.corners.some((c: Vec3) => near(c, new Vec3(-2.3, 0, 200))) && yard.corners.some((c: Vec3) => near(c, new Vec3(2.3, 0, 200))), [yard.status, yard.barred, yard.corners]);
    second.bridge.change(5, 2.5);
    await until("...and not for who can't take its area", () => yard.barred === PathStatus.Partial && yard.status === PathStatus.Complete);
    await ticks(2);
    seen("changed", second);
    check("...as it was set", second.link.area === 5 && second.link.costModifier === 2.5 && second.link.width === 1.5 && !second.link.bidirectional, second.link);
    late.walker.lead(new Vec3(-7, 0, 200));
    await until("one way, it doesn't lead back", () => late.walker.status === PathStatus.Partial);

    // Several at once over a wide one, each straight over
    await until("three are over", () => [4, 5, 6].every(name => near(named(name).position, new Vec3(6, 0, 290 + name * 2), 0.05)));
    check("...at once", yard.most > 1 && [4, 5, 6].every(name => named(name).walker.crossed === 1), yard.most);
    seen("wide", wide);

    // Those that code gives: the cheaper of two is taken, none is no way, and one the match kept is another
    await until("one takes a rope", () => near(roped.position, new Vec3(7, 0, 399)));
    check("what the match keeps of a link reads as it was written", ropes.all.length === 2 && ropes.all[0].costModifier === 2 && ropes.all[1].costModifier === -1 && near(ropes.all[1].endPoint, new Vec3(2.3, 0, 3))
        && ropes.kept.width === 2 && !ropes.kept.activated && ropes.kept.area === 3 && ropes.kept.bidirectional && ropes.kept.enabled, [ropes.all, ropes.kept]);
    ropes.cut();
    roped.walker.lead(new Vec3(-7, 0, 401));
    await until("no ropes, no way", () => roped.walker.status === PathStatus.Partial);
    ropes.one();
    await until("another is one", () => near(roped.position, new Vec3(-7, 0, 401)));
    check("...the match's own", ropes.kept.activated && roped.walker.crossed === 2, [ropes.kept, roped.walker.crossed]);

    // One from an entity to another goes with them
    await until("one goes from a post to a post", () => near(tied.position, new Vec3(7, 0, 500)));
    const post = (sim.entities(Post) as unknown as { move(to: Vec3): void; position: Vec3 }[]).find(p => p.position.x > 0)!;
    post.move(new Vec3(2.5, 0, 504));
    await ticks(3);
    tied.walker.lead(new Vec3(-7, 0, 500));
    await until("...from where that is now", () => tied.agent.isOnOffMeshLink);
    // (In the frame it goes onto it, everything is of the crossing already)
    check("......with as far to go as over it", Math.abs(tied.agent.remainingDistance - 11.7) < 0.3 && near(tied.agent.steeringTarget, new Vec3(-2.5, 0, 500)) && tied.agent.corners.length === 3,
        [tied.agent.remainingDistance, tied.agent.steeringTarget, tied.agent.corners]);
    check("......on the way back, its end is its start", near(tied.agent.currentOffMeshLinkData.startPos, new Vec3(2.5, 0, 504)) && near(tied.agent.currentOffMeshLinkData.endPos, new Vec3(-2.5, 0, 500)), tied.agent.currentOffMeshLinkData);
    await ticks(2);
    same("on the way back", tied);
    await until("it's back", () => near(tied.position, new Vec3(-7, 0, 500)));
    // ...and one with its own ends goes with its entity
    first.bridge.carry(new Vec3(0, 0, 4));
    await ticks(3);
    alone.walker.lead(new Vec3(-7, 0, 0));
    await until("over a bridge where it is now", () => alone.agent.isOnOffMeshLink);
    check("...at its ends", near(alone.agent.currentOffMeshLinkData.startPos, new Vec3(2.3, 0, 4)), alone.agent.currentOffMeshLinkData);

    check("a link that joins no ground says so, and no other", said.filter(line => line.includes("joins nothing")).length === 1, said);

    const no = (run: () => void) => { try { run(); return ""; } catch (error) { return error instanceof PurrError ? error.message : String(error); } };
    const set = no(() => { first.link.activated = false; }), busy = no(() => { (first.link as { occupied: boolean }).occupied = true; });
    const complete = no(() => alone.agent.completeOffMeshLink()), itself = no(() => { alone.agent.autoTraverseOffMeshLink = false; });
    check("a change is refused with where to make it", /PWB0015.*link\.activated.*@simulate or @command/.test(set) && /PWB0015.*link\.occupied.*works out/.test(busy)
        && /PWB0015.*completeOffMeshLink/.test(complete) && /PWB0015.*autoTraverseOffMeshLink/.test(itself), [set, busy, complete, itself]);
    sim.close();
    await report("log", "passed: agents cross links by themselves, in their own way and side by side, wait at one that's off, and a page reads links as simulated code does");
    await report("result", "0");
} catch (error) {
    await report("log", String(error instanceof Error ? error.stack : error));
    await report("result", "1");
}
