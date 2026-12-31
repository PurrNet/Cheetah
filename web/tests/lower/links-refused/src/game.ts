// What a link's code can't say, or would say to no end
import {
    command, defineEntity, Events, Geometry, Navigation, on, Input, PurrNavMeshAgent, PurrNavMeshLink, Simulated, simulate, Vec3, view,
    type f32, type OffMeshLinkData, type PurrNavMeshLinkOptions, type Sender,
} from "@purrnet/cheetah";

const FAR = 40;

export class Floor extends Simulated {
    @on(Events.Spawned) lay() { Navigation.setGround(this, Navigation.NavMesh.fromMesh(new Geometry.Mesh()), 0.5, -1); } // expect: PTS0002 includes: can't be below 0, and this is -1. Use 0.4 for most, or leave it out
}

export class Bridge extends Simulated {
    link: PurrNavMeshLink | null = null; // expect: PTS0001 includes: link can't keep a link
    data!: OffMeshLinkData; // expect: PTS0001
    ways: PurrNavMeshLinkOptions[] = [];
    wide = 2;
    size?: f32;

    @simulate change(link: PurrNavMeshLink) {
        link.occupied = true; // expect: PTS0010 PTS0002 // expect: PTS0002 includes: PurrNavMeshLink.occupied is read-only. The match works out whether an agent is on it. Remove this line.
        link.area = FAR; // expect: PTS0002 includes: PurrNavMeshLink.area goes from 0 to 31, and this is 40. Use 31
        link.area = -1; // expect: PTS0002 includes: and this is -1. Use 0
        link.area = this.wide; // expect: PTS0005 includes: Use Math.trunc(this.wide)
        link.width = -2; // expect: PTS0002 includes: PurrNavMeshLink.width goes from 0 up, and this is -2. Use 0
        link.startPoint.x = 2; // expect: PTS0010 PTS0002
        link.updateLink(); // expect: PTS0010 PTS0002 // expect: PTS0002 includes: PurrNavMeshLink.updateLink isn't needed: a link always moves with its entity. Remove this line.
        link.autoUpdate = true; // expect: PTS0010 PTS0002 // expect: PTS0002 includes: isn't needed: a link always moves with its entity
        if (link.agentTypeID > 0) return; // expect: PTS0010 PTS0002 // expect: PTS0002 includes: leave that out of the areaMask of those who can't take it
        if (link.length > 0) return; // expect: PTS0010 PTS0002 // expect: PTS0002 includes: PurrNavMeshLink has no field length. It has startPoint, endPoint
        link.activated(); // expect: PTS0010 PTS0002 // expect: PTS0002 includes: PurrNavMeshLink.activated is no method. Read it
    }

    @simulate twice(a: PurrNavMeshLink, b: PurrNavMeshLink) {} // expect: PTS0008 includes: takes PurrNavMeshLink twice

    @command place(way: PurrNavMeshLinkOptions, sender: Sender) {} // expect: PTS0001

    @simulate gives() {
        Navigation.setLinks(this, [{}]); // expect: PTS0004 includes: This link has no ends, so it's no way to anywhere. Give it an endPoint, in its entity's own space, like endPoint: new Vec3(0, 0, 3)
        Navigation.setLinks(this, [{ startPoint: Vec3.up, endPoint: new Vec3(0, 1, 0) }]); // expect: PTS0004 includes: This link begins where it leads, so it's no way to anywhere
        Navigation.setLinks(this, [{ endPoint: Vec3.up, endTransform: this }]); // expect: PTS0004 includes: endPoint does nothing here: the link leads at the endTransform. Remove one of the two.
        Navigation.setLinks(this, [{ endPoint: Vec3.up, area: 32 }]); // expect: PTS0002 includes: and this is 32. Use 31
        Navigation.setLinks(this, [{ endPoint: Vec3.up, occupied: true }]); // expect: PTS0010 PTS0002 // expect: PTS0002 includes: PurrNavMeshLink.occupied is read-only
        Navigation.setLinks(this, [{ endPoint: Vec3.up, autoUpdate: true }]); // expect: PTS0010 PTS0002 // expect: PTS0002 includes: a link always moves with its entity
        Navigation.setLinks(this, [{ endPoint: Vec3.up, speed: 2 }]); // expect: PTS0010 PTS0002 // expect: PTS0002 includes: PurrNavMeshLink has no option speed. It has startPoint
        Navigation.setLinks(this, { endPoint: Vec3.up }); // expect: PTS0010 PTS0002 // expect: PTS0002 includes: Navigation.setLinks takes a list of them, however many there are: Navigation.setLinks(this, [{ endPoint: Vec3.up }])
        this.ways[0]!.width = 2; // expect: PTS0010 PTS0002 // expect: PTS0002 includes: Assign them whole: this.ways[0] = { ...this.ways[0], width: ... }

        Navigation.setLinks(this, [{ endPoint: Vec3.up, width: this.size }]); // expect: PTS0002 includes: this.size can be undefined. Say what width is then, like this.size ?? 1.
        this.ways.push({ endPoint: Vec3.zero }); // expect: PTS0004 includes: This link begins where it leads
        if (this.ways.includes({ endPoint: Vec3.up })) return; // expect: PTS0002
    }


    @view show(link: PurrNavMeshLink) {
        link.activated = false; // expect: PTS0009 includes: activated is read-only here
    }
}

export class Aim extends Input {
    way: PurrNavMeshLinkOptions = {}; // expect: PTS0001
}

export class Runner extends Simulated {
    at = Vec3.zero;
    @simulate cross(agent: PurrNavMeshAgent) {
        agent.isOnOffMeshLink = true; // expect: PTS0010 PTS0002 // expect: PTS0002 includes: PurrNavMeshAgent.isOnOffMeshLink is read-only
        agent.currentOffMeshLinkData.endPos = this.at; // expect: PTS0010 PTS0002
        agent.currentOffMeshLinkData = agent.nextOffMeshLinkData; // expect: PTS0010 PTS0002 // expect: PTS0002 includes: PurrNavMeshAgent.currentOffMeshLinkData is read-only
        const data = agent.currentOffMeshLinkData;
        if (data.linkType === 0) return; // expect: PTS0010 PTS0002 // expect: PTS0002 includes: OffMeshLinkData.linkType isn't the match's
        if (data.offMeshLink) return; // expect: PTS0010 PTS0002 // expect: PTS0002 includes: Use owner, the entity whose link it is.
        if (data.length > 1) return; // expect: PTS0010 PTS0002 // expect: PTS0002 includes: OffMeshLinkData has no field length. It has valid, activated, startPos, endPos, owner.
        agent.completeOffMeshLink; // expect: PTS0002
        agent.activateCurrentOffMeshLink(); // expect: PTS0010 PTS0002
    }

    @view show(agent: PurrNavMeshAgent) { agent.completeOffMeshLink(); } // expect: PTS0007 includes: Call completeOffMeshLink in @simulate: it changes the agent
}

export const RunnerEntity = defineEntity({ runner: Runner, agent: new PurrNavMeshAgent() });
export const BridgeEntity = defineEntity({ bridge: Bridge, link: new PurrNavMeshLink({ endPoint: Vec3.up }) });
export const Two = defineEntity({
    bridge: Bridge, link: new PurrNavMeshLink({ endPoint: Vec3.up }),
    second: new PurrNavMeshLink({ endPoint: Vec3.right }), // expect: PTS0008 includes: Two can only have one PurrNavMeshLink. For more, give it a list of them in code: Navigation.setLinks(this, [
});
export const Wide = defineEntity({ bridge: Bridge, link: new PurrNavMeshLink({ endPoint: Vec3.up, width: -1 }) }); // expect: PTS0002 includes: and this is -1. Use 0
export const Busy = defineEntity({ bridge: Bridge, link: new PurrNavMeshLink({ endPoint: Vec3.up, occupied: true }) }); // expect: PTS0010 PTS0002 // expect: PTS0002 includes: PurrNavMeshLink.occupied
export const Moves = defineEntity({ bridge: Bridge, link: new PurrNavMeshLink({ endPoint: Vec3.up, autoUpdate: true }) }); // expect: PTS0010 PTS0002 // expect: PTS0002 includes: a link always moves with its entity

export class Maker extends Simulated {
    @on(Events.Spawned) make() {
        const near = RunnerEntity.spawn({});
        Wide.spawn({});
        Busy.spawn({});
        Moves.spawn({});
        BridgeEntity.spawn({ link: { area: FAR } }); // expect: PTS0002 includes: and this is 40. Use 31
        BridgeEntity.spawn({ link: { endPoint: Vec3.zero } }); // expect: PTS0004 includes: This link begins where it leads
        BridgeEntity.spawn({ link: new PurrNavMeshLink({}) }); // expect: PTS0004 includes: This link has no ends
        BridgeEntity.spawn({ link: { startPoint: Vec3.up, startTransform: near } }); // expect: PTS0004 includes: startPoint does nothing here: the link begins at the startTransform
        BridgeEntity.spawn({ link: near }); // expect: PTS0010 PTS0002
        near.agent.activateCurrentOffMeshLink(1); // expect: PTS0010 PTS0001
    }
}
