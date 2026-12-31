// PurrNavMeshLink: what defineEntity and spawn say of one, set and read by its own entity's code, by another's and by a helper,
// the lists of them code gives and takes away, and what an agent says of the one it's on and the one ahead
import {
    command, defineEntity, Events, Geometry, Match, Navigation, on, PurrNavMeshAgent, PurrNavMeshLink, PurrNavMeshObstacle, Simulated, simulate, Vec2, Vec3, view,
    type EntityHandle, type i32, type OffMeshLinkData, type PurrNavMeshLinkOptions, type Sender,
} from "@purrnet/cheetah";

const LADDER = { startPoint: new Vec3(0, 0, 0.6), endPoint: new Vec3(0, 4, -0.6) };
const WATER = 3;

export class Floor extends Simulated {
    @on(Events.Spawned) lay() {
        const mesh = new Geometry.Mesh();
        mesh.addGrid(Vec3.zero, new Vec2(12, 12), 6, 6);
        Navigation.setGround(this, Navigation.NavMesh.fromMesh(mesh), 0.3, 0.2);
    }

    /** For those who climb higher. */
    @simulate steps() { Navigation.setGround(this, new Navigation.NavMesh(), 0.5, this.position.y); }
}

/** A bridge: broken, nobody goes over it. */
export class Bridge extends Simulated {
    broken = false;
    way = Vec3.zero;
    where: i32 = 0;
    busy = false;

    @command mend(sender: Sender) { this.broken = !this.broken; }

    @simulate check(link: PurrNavMeshLink) { link.activated = !this.broken; }

    @simulate change(link: PurrNavMeshLink) {
        link.enabled = !link.enabled;
        link.startPoint = this.way;
        link.endPoint = link.endPoint.add(Vec3.up);
        if (link.endTransform) this.way = link.endTransform.position;
        link.startTransform = this;
        link.endTransform = null;
        link.width *= 2;
        link.bidirectional = this.broken || link.occupied;
        link.costModifier = 2.5;
        link.costModifier = link.costModifier < 0 ? this.way.x : -1;
        link.area = WATER;
        link.area = this.where;
        link.area += 1;
        link.activated = false;
        link.activated = !link.activated;
        this.where = link.area;
        this.busy = link.occupied && link.activated;
        if (link.width > 1) this.shut(link);
    }

    /** A helper is given the link itself, whichever entity's it is. */
    shut(link: PurrNavMeshLink) {
        link.activated = false;
        link.width -= 1;
    }

    @on(Events.Spawned) start(link: PurrNavMeshLink) { link.costModifier = 3; }

    @view show(link: PurrNavMeshLink) { document.title = `${link.activated} ${link.occupied} ${link.endPoint.y} ${link.width} ${link.costModifier} ${link.area} ${link.enabled}`; }
}

export class Thing extends Simulated {}
export const Bank = defineEntity({ thing: Thing });
/** A way up from where its entity is, and back down. */
export const Ladder = defineEntity({ bridge: Bridge, link: new PurrNavMeshLink({ startPoint: new Vec3(0, 0, 0), endPoint: new Vec3(0, 4, 1), bidirectional: true }) });
export const BridgeEntity = defineEntity({
    bridge: Bridge,
    link: new PurrNavMeshLink({ startPoint: new Vec3(0, 0, -3), endPoint: new Vec3(0, 0, 3), width: 2, bidirectional: false, activated: false, costModifier: 2, area: WATER, enabled: true }),
});
/** Where it leads is said as it's spawned or by code. */
export const Rope = defineEntity({ bridge: Bridge, link: new PurrNavMeshLink() });
export const Climb = defineEntity({ thing: Thing, link: new PurrNavMeshLink(LADDER) });
export const Drop = defineEntity({ thing: Thing, link: new PurrNavMeshLink({ ...LADDER, costModifier: -1 }), obstacle: new PurrNavMeshObstacle({ radius: 0.2 }) });

/** Links a class keeps: one, and a list of them. */
export class Tower extends Simulated {
    jump: PurrNavMeshLinkOptions = { endPoint: new Vec3(0, 0, 4), width: 1, activated: false };
    ladder: PurrNavMeshLinkOptions = { ...LADDER, area: WATER };
    drop: PurrNavMeshLinkOptions = new PurrNavMeshLink(LADDER);
    ways: PurrNavMeshLinkOptions[] = [];
    cost = 1.5;
    area: i32 = 2;

    @on(Events.PlayerJoined) static joined() {
        Floor.spawn({});
        Tower.spawn({});
        KeeperEntity.spawn({});
        const near = Bank.spawn({}), further = Bank.spawn({ position: new Vec3(0, 0, 8) });
        Ladder.spawn({ link: new PurrNavMeshLink({ startPoint: new Vec3(0, 0, 0), endPoint: new Vec3(0, 4, 1), bidirectional: true }) });
        Ladder.spawn({ link: { endPoint: new Vec3(0, 6, 1) } });
        BridgeEntity.spawn({ link: { activated: true } });
        BridgeEntity.spawn({ link: new PurrNavMeshLink(LADDER) });
        Rope.spawn({ link: { startTransform: near, endTransform: further, width: 2 } });
        Rope.spawn({ link: LADDER });
        const rope = Rope.spawn({});
        rope.link.startTransform = near;
        rope.link.endTransform = further;
        rope.link.activated = false;
        RunnerEntity.spawn({ agent: new PurrNavMeshAgent({ speed: 5, autoTraverseOffMeshLink: false }) });
        RunnerEntity.spawn({ agent: { autoTraverseOffMeshLink: true } });
        Drop.spawn({ obstacle: new PurrNavMeshObstacle({ radius: 1 }) });
        Climb.spawn({});
    }

    /** A link's own settings, as they are now. */
    @simulate copies() {
        for (const one of Rope.findAll()) {
            this.jump = one.link;
            this.jump = { ...one.link, activated: true };
        }
        for (const one of BridgeEntity.findAll()) Navigation.setLinks(one, [one.link, { ...one.link, bidirectional: true }]);
    }

    /** Several of one entity, whose settings are these alone however often it's said, and none. */
    @simulate gives() {
        Navigation.setLinks(this, [{ endPoint: new Vec3(0, 0, 3) }, { ...LADDER, width: 2, bidirectional: false, costModifier: this.cost, area: WATER }]);
        const links = [LADDER, new PurrNavMeshLink({ endPoint: Vec3.up, area: this.area })];
        Navigation.setLinks(this, links);
        const more: PurrNavMeshLinkOptions[] = [];
        for (let i = 0; i < this.area; i++) more.push({ startPoint: new Vec3(i, 0, 0), endPoint: new Vec3(i, 0, 5), activated: this.cost > i, area: i });
        more.push(this.jump);
        const one = { endPoint: this.position };
        more.push(one);
        Navigation.setLinks(this, more);
        Navigation.setLinks(this, this.ways);
        Navigation.setLinks(this, []);
    }

    /** Those it keeps: read, and others made of them. */
    @simulate keeps() {
        this.cost = (this.jump.costModifier ?? -1) + this.jump.width!;
        this.area = this.jump.area ?? 0;
        this.ways.push(this.jump);
        for (const way of this.ways) if (way.bidirectional && way.activated) this.cost += way.endPoint!.y;
        this.put({ endPoint: Vec3.one, enabled: this.cost > 2 });
        this.jump = { ...this.jump, width: 2, activated: !this.jump.activated };
        this.jump = { ...this.jump, area: WATER, endTransform: this };
        const last = this.ways[0]!;
        this.ways[0] = { ...last, costModifier: this.cost };
        this.ways[0] = { ...this.next(), width: 2, startPoint: last.endPoint! };
        Rope.spawn({ link: this.jump });
        Rope.spawn({ link: { ...this.jump, enabled: true } });
        Rope.spawn({ link: { ...LADDER, width: 1 } });
    }

    next(): PurrNavMeshLinkOptions { return { endPoint: this.position }; }

    put(way: PurrNavMeshLinkOptions) {
        this.jump = way;
        this.ways = [way, { endPoint: Vec3.right }];
    }

    @view show() { document.title = `${this.jump.width} ${this.ways.length}`; }
}

/** One with a crossing of its own. */
export class Runner extends Simulated {
    from = Vec3.zero;
    leap = 0;
    on: Bridge | null = null;
    any: EntityHandle | null = null;
    free = false;

    @simulate run(agent: PurrNavMeshAgent) {
        agent.autoTraverseOffMeshLink = false;
        if (!agent.isOnOffMeshLink) return;
        const data = agent.currentOffMeshLinkData;
        if (this.leap === 0) this.from = data.startPos;
        this.leap += 0.1;
        this.position = this.from.lerp(data.endPos, this.leap);
        if (this.leap < 1) return;
        this.leap = 0;
        agent.completeOffMeshLink();
        this.free = agent.nextOffMeshLinkData.valid && agent.nextOffMeshLinkData.activated;
    }

    @simulate who(agent: PurrNavMeshAgent) {
        this.any = agent.currentOffMeshLinkData.owner;
        const owner = agent.currentOffMeshLinkData.owner;
        if (owner instanceof Bridge) this.on = owner;
        agent.activateCurrentOffMeshLink(false);
        agent.activateCurrentOffMeshLink(this.free);
        agent.autoTraverseOffMeshLink = !agent.autoTraverseOffMeshLink;
        this.far(agent.nextOffMeshLinkData);
    }

    far(data: OffMeshLinkData) { if (data.valid) this.from = data.endPos; }

    @view show(agent: PurrNavMeshAgent) { document.title = `${agent.isOnOffMeshLink} ${agent.currentOffMeshLinkData.endPos.y} ${agent.nextOffMeshLinkData.valid}`; }
}
export const RunnerEntity = defineEntity({ runner: Runner, agent: new PurrNavMeshAgent({ autoTraverseOffMeshLink: true }) });

/** Another entity's: read, set, kept in a variable and in a list. */
export class Keeper extends Simulated {
    open: i32 = 0;
    ends = Vec3.zero;

    @simulate others() {
        const shut: PurrNavMeshLink[] = [];
        this.open = 0;
        for (const one of BridgeEntity.findAll()) {
            const link = one.link;
            if (!link.activated) shut.push(link);
            if (link.occupied) this.open++;
            link.activated = !one.bridge.broken;
            link.width += 1;
            link.area = this.open;
            link.costModifier *= 2;
            this.ends = link.endPoint;
            one.link.endPoint = this.ends;
        }
        for (const link of shut) link.enabled = false;
        for (const one of RunnerEntity.findAll()) {
            const agent = one.agent;
            if (agent.isOnOffMeshLink && agent.currentOffMeshLinkData.activated) {
                this.ends = agent.currentOffMeshLinkData.endPos;
                agent.completeOffMeshLink();
                agent.activateCurrentOffMeshLink(this.open > 1);
            }
        }
    }

    /** One's as it's made, with what's worked out here. */
    @command build(wide: number, sender: Sender) {
        const made = Ladder.spawn({ position: this.position, link: { width: wide, area: this.open, costModifier: wide, startTransform: wide > 2 ? this : null } });
        made.link.activated = wide > 1;
        this.ends = made.link.startPoint;
    }

    @command wait(sender: Sender) { this.later(); }

    async later() {
        const links = [{ endPoint: new Vec3(0, 0, 2) }];
        Navigation.setLinks(this, links);
        await Match.wait(1);
        Navigation.setLinks(this, []);
    }
}
export const KeeperEntity = defineEntity({ keeper: Keeper });
