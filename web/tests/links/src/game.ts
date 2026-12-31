import {
    command, defineEntity, Events, Geometry, Navigation, on, PathStatus, PurrNavMeshAgent, PurrNavMeshLink, Simulated, simulate, Vec2, Vec3, View,
    type EntityHandle, type i32, type OffMeshLinkData, type PurrNavMeshLinkOptions, type Sender,
} from "@purrnet/cheetah";

/** Two banks, 10 m by 12, with 4 m of nothing between them. */
export class Banks extends Simulated {
    @on(Events.Spawned) lay() {
        const mesh = new Geometry.Mesh();
        mesh.addGrid(new Vec3(-7, 0, 0), new Vec2(10, 12), 1, 1);
        mesh.addGrid(new Vec3(7, 0, 0), new Vec2(10, 12), 1, 1);
        Navigation.setGround(this, Navigation.NavMesh.fromMesh(mesh), 0.4);
    }
}

const OVER = { startPoint: new Vec3(-2.3, 0, 0), endPoint: new Vec3(2.3, 0, 0) };
const ROPES = 3;

/** What simulated code has of a link, kept for the page to hold its own reading against. */
type Seen = { start: Vec3; end: Vec3; width: number; both: boolean; activated: boolean; cost: number; area: i32; enabled: boolean; occupied: boolean; from: boolean; to: boolean };

/** A bridge over the gap: broken, nobody goes over it. */
export class Bridge extends Simulated {
    broken = false;
    seen: Seen = { start: Vec3.zero, end: Vec3.zero, width: 0, both: false, activated: false, cost: 0, area: 0, enabled: false, occupied: false, from: false, to: false };

    @simulate check(link: PurrNavMeshLink) {
        link.activated = !this.broken;
        this.seen = {
            start: link.startPoint, end: link.endPoint, width: link.width, both: link.bidirectional, activated: link.activated, cost: link.costModifier, area: link.area,
            enabled: link.enabled, occupied: link.occupied, from: link.startTransform !== null, to: link.endTransform !== null,
        };
    }
    @command toggle(_sender: Sender) { this.broken = !this.broken; }
    @command change(link: PurrNavMeshLink, area: i32, cost: number, _sender: Sender) {
        link.area = area;
        link.costModifier = cost;
        link.width = 1.5;
        link.bidirectional = false;
    }
    @command carry(to: Vec3, _sender: Sender) { this.position = to; }
}
export const BridgeEntity = defineEntity({ bridge: Bridge, link: new PurrNavMeshLink(OVER) });

/** One that says of itself whether it's open. */
export class Gate extends Simulated {}
export const GateEntity = defineEntity({ gate: Gate, link: new PurrNavMeshLink({ startPoint: new Vec3(-2.3, 0, 0), endPoint: new Vec3(2.3, 0, 0), bidirectional: true }) });

/** What a View on the page was given of a runner's link. */
export const shown: string[] = [];

type Data = { valid: boolean; activated: boolean; from: Vec3; to: Vec3; owner: EntityHandle | null };

/** One who goes somewhere, and counts how it went. */
export class Walker extends Simulated {
    name: i32 = 0;
    goal = Vec3.zero;
    ticks: i32 = 0;
    crossed: i32 = 0;
    high = 0;
    /** How far it went in a tick, at the most. */
    fastest = 0;
    before = Vec3.zero;

    on = false;
    current: Data = { valid: false, activated: false, from: Vec3.zero, to: Vec3.zero, owner: null };
    next: Data = { valid: false, activated: false, from: Vec3.zero, to: Vec3.zero, owner: null };
    left = 0;
    status: PathStatus = PathStatus.Invalid;
    corners: Vec3[] = [];
    turn = Vec3.zero;
    end = Vec3.zero;
    to = Vec3.zero;

    @on(Events.Spawned) start(agent: PurrNavMeshAgent) {
        agent.destination = this.goal;
        this.before = this.position;
    }

    data(of: OffMeshLinkData): Data { return { valid: of.valid, activated: of.activated, from: of.startPos, to: of.endPos, owner: of.owner }; }

    @simulate walk(agent: PurrNavMeshAgent) {
        this.ticks += 1;
        this.high = Math.max(this.high, this.position.y);
        this.fastest = Math.max(this.fastest, this.position.distance(this.before));
        this.before = this.position;
        if (this.on && !agent.isOnOffMeshLink) this.crossed += 1;
        this.on = agent.isOnOffMeshLink;
        this.current = this.data(agent.currentOffMeshLinkData);
        this.next = this.data(agent.nextOffMeshLinkData);
        this.left = agent.remainingDistance;
        this.status = agent.pathStatus;
        this.corners = agent.corners;
        this.turn = agent.steeringTarget;
        this.end = agent.pathEndPosition;
        this.to = agent.destination;
    }

    @command lead(goal: Vec3, agent: PurrNavMeshAgent, _sender: Sender) { agent.destination = goal; }
}
export const WalkerEntity = defineEntity({ walker: Walker, agent: new PurrNavMeshAgent({ radius: 0.4 }) });

/** One who leaps over a link in its own way, and shuts it behind itself. */
export class Leaper extends Simulated {
    from = Vec3.zero;
    leap = 0;
    shuts = false;

    @simulate cross(agent: PurrNavMeshAgent) {
        if (!agent.isOnOffMeshLink) return;
        const link = agent.currentOffMeshLinkData;
        if (this.leap === 0) this.from = this.position;
        this.leap = Math.min(this.leap + 0.05, 1);
        this.position = this.from.lerp(link.endPos, this.leap).add(new Vec3(0, Math.sin(this.leap * Math.PI) * 2, 0));
        if (this.leap < 1) return;
        this.leap = 0;
        this.position = link.endPos;
        if (this.shuts) agent.activateCurrentOffMeshLink(false);
        agent.completeOffMeshLink();
        const owner = link.owner instanceof Gate, y = link.endPos.x;
        View(() => { shown.push(`${owner} ${y.toFixed(1)}`); });
    }
}
export const LeaperEntity = defineEntity({ walker: Walker, leaper: Leaper, agent: new PurrNavMeshAgent({ radius: 0.4, autoTraverseOffMeshLink: false }) });

/** Ropes over a gap that code gives and takes, with those the match keeps. */
export class Ropes extends Simulated {
    kept: PurrNavMeshLinkOptions = { ...OVER, width: 2, activated: false, area: ROPES };
    all: PurrNavMeshLinkOptions[] = [];

    @on(Events.Spawned) hang() {
        for (let i = 0; i < 2; i++) this.all.push({ startPoint: new Vec3(-2.3, 0, i * 6 - 3), endPoint: new Vec3(2.3, 0, i * 6 - 3), costModifier: i === 0 ? 2 : -1 });
        Navigation.setLinks(this, this.all);
    }
    @command cut(_sender: Sender) { Navigation.setLinks(this, []); }
    @command one(_sender: Sender) {
        this.kept = { ...this.kept, activated: true };
        Navigation.setLinks(this, [this.kept]);
    }
}

/** Something that a link goes from or to. */
export class Post extends Simulated {
    @command move(to: Vec3, _sender: Sender) { this.position = to; }
}

/** The banks are 100 m from each other. */
export class Yard extends Simulated {
    /** What findPath says of the way over the second bridge: for everyone, and for who can't take its area. */
    status: PathStatus = PathStatus.Invalid;
    barred: PathStatus = PathStatus.Invalid;
    corners: Vec3[] = [];
    most: i32 = 0;
    made = "";

    @simulate asks() {
        const way = Navigation.findPath(new Vec3(-6, 0, 200), new Vec3(6, 0, 200));
        this.status = way.status;
        this.corners = [...way.corners];
        this.barred = Navigation.findPath(new Vec3(-6, 0, 200), new Vec3(6, 0, 200), ~(1 << 5)).status;
        let over: i32 = 0;
        for (const one of WalkerEntity.findAll()) if (one.agent.isOnOffMeshLink && one.position.z > 250 && one.position.z < 350) over++;
        this.most = Math.max(this.most, over);
    }


    @on(Events.PlayerJoined) static joined() {
        for (let at = 0; at < 6; at++) Banks.spawn({ position: new Vec3(0, 0, at * 100) });
        const yard = Yard.spawn({});
        // One crosses by itself, and one in its own way
        BridgeEntity.spawn({});
        WalkerEntity.spawn({ position: new Vec3(-7, 0, 0), walker: { name: 1, goal: new Vec3(7, 0, 0) } });
        GateEntity.spawn({ position: new Vec3(0, 0, 100) });
        LeaperEntity.spawn({ position: new Vec3(-7, 0, 100), walker: { name: 2, goal: new Vec3(7, 0, 100) }, leaper: { shuts: true } });
        // One on its way to a link that's switched off
        BridgeEntity.spawn({ position: new Vec3(0, 0, 200) });
        WalkerEntity.spawn({ position: new Vec3(-11, 0, 200), walker: { name: 3, goal: new Vec3(7, 0, 200) } });
        // Three over a wide one, all at once
        BridgeEntity.spawn({ position: new Vec3(0, 0, 300), link: new PurrNavMeshLink({ ...OVER, width: 6 }) });
        for (let i = 0; i < 3; i++) WalkerEntity.spawn({ position: new Vec3(-6, 0, 298 + i * 2), walker: { name: 4 + i, goal: new Vec3(6, 0, 298 + i * 2) } });
        // Links that code gives
        Ropes.spawn({ position: new Vec3(0, 0, 400) });
        WalkerEntity.spawn({ position: new Vec3(-7, 0, 399), walker: { name: 7, goal: new Vec3(7, 0, 399) } });
        // One that's nowhere near any ground
        BridgeEntity.spawn({ position: new Vec3(0, 0, 1000) });
        // One from an entity to another, made and changed on the next line
        const near = Post.spawn({ position: new Vec3(-2.5, 0, 500) }), other = Post.spawn({ position: new Vec3(2.5, 0, 500) });
        const rope = BridgeEntity.spawn({ position: new Vec3(0, 0, 500), link: { startTransform: near } });
        rope.link.endTransform = other;
        rope.link.area = 5;
        rope.link.costModifier = 3;
        yard.made = `${rope.link.area} ${rope.link.costModifier} ${rope.link.endTransform === other} ${rope.link.activated} ${rope.link.occupied}`;
        WalkerEntity.spawn({ position: new Vec3(-7, 0, 500), walker: { name: 8, goal: new Vec3(7, 0, 500) } });
    }
}
