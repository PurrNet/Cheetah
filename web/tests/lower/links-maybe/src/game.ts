// Links and agents beside what may be missing: a link's settings kept or none, a helper that takes one or none, and settings made of what may be none
import {
    defineEntity, Events, Geometry, Navigation, on, PurrNavMeshAgent, PurrNavMeshLink, Simulated, simulate, Vec3, view,
    type EntityHandle, type f32, type i32, type PurrNavMeshLinkOptions,
} from "@purrnet/cheetah";

export class Bridge extends Simulated {
    aim?: Vec3;
    size?: f32;
    where: i32 | null = null;
    jump: PurrNavMeshLinkOptions = { endPoint: new Vec3(0, 0, 4), width: 1 };
    spare?: PurrNavMeshLinkOptions;
    old: PurrNavMeshLinkOptions | null = null;

    @simulate change(link: PurrNavMeshLink) {
        link.endPoint = this.aim ?? Vec3.up;
        link.width = this.size ?? 2;
        link.area = this.where ?? 3;
        if (this.aim) link.startPoint = this.aim;
        this.aim = link.endPoint;
        this.size = link.width;
        this.where = link.area;
        this.shut(link);
        this.shut(link, 2);
        this.shut(undefined, 2);
        this.size = this.jump.width;
        this.size = this.jump.width ?? 3;
        this.aim = this.jump.endPoint;
        if (this.jump.width !== undefined) this.size = this.jump.width;
        this.jump = { ...this.jump, width: this.size ?? 1, endPoint: this.aim ?? Vec3.up };
        Navigation.setLinks(this, [this.jump, { endPoint: this.aim ?? Vec3.up, width: this.size }]);
        this.spare = this.jump;
        this.spare = undefined;
        this.old = this.old ? null : { endPoint: Vec3.up };
        if (this.spare) Navigation.setLinks(this, [this.spare]);
        if (this.old) this.jump = this.old;
        this.jump = this.old ?? this.jump;
    }

    shut(link?: PurrNavMeshLink, by?: f32) {
        if (link) link.activated = false;
        if (link && by !== undefined) link.width -= by;
        const w = link?.width ?? 0;
        if (link?.occupied) this.size = w;
        this.size = link?.width;
    }

    @view show(link: PurrNavMeshLink) { document.title = `${this.size} ${this.aim?.x} ${link.width} ${this.jump.width}`; }
}

export class Floor extends Simulated {
    speed?: f32;
    @on(Events.PlayerJoined) static joined() {
        Ground.spawn({});
        BridgeEntity.spawn({});
        Who.spawn({});
    }

    @on(Events.Spawned) lay() { Navigation.setGround(this, Navigation.NavMesh.fromMesh(new Geometry.Mesh()), 0.5, 0.2); }

    slow(agent?: PurrNavMeshAgent) {
        const w = agent?.speed ?? 0;
        if (agent?.isStopped) this.speed = w;
        this.speed = agent?.speed;
    }
}

export const Ground = defineEntity({ floor: Floor });

export class Walker extends Simulated {
    at?: Vec3;
    by: EntityHandle | null = null;

    @simulate go(agent: PurrNavMeshAgent) {
        const link = agent.currentOffMeshLinkData;
        this.at = agent.isOnOffMeshLink ? link.endPos : undefined;
        this.by = link.owner;
        if (agent.isOnOffMeshLink && link.owner !== null) agent.completeOffMeshLink();
        this.at = link.valid ? link.startPos : this.at;
        for (const f of Floor.findAll()) f.slow(agent);
    }
}

export const BridgeEntity = defineEntity({ bridge: Bridge, link: new PurrNavMeshLink({ endPoint: new Vec3(0, 0, 3) }) });
export const Who = defineEntity({ walker: Walker, agent: new PurrNavMeshAgent({}) });
