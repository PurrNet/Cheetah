// Links asked of an agent, in a game that has none
import { defineEntity, Events, Geometry, Navigation, on, PurrNavMeshAgent, Simulated, simulate, Vec2, Vec3 } from "@purrnet/cheetah";
export class Floor extends Simulated {
    @on(Events.PlayerJoined) static joined() { Floor.spawn({}); DogEntity.spawn({}); }
    @on(Events.Spawned) lay() {
        const mesh = new Geometry.Mesh();
        mesh.addGrid(Vec3.zero, new Vec2(4, 4), 2, 2);
        Navigation.setGround(this, Navigation.NavMesh.fromMesh(mesh), 0.5, 0.3);
    }
}
export class Dog extends Simulated {
    crossing = false; next = false;
    @simulate look(agent: PurrNavMeshAgent) { this.crossing = agent.isOnOffMeshLink; this.next = agent.nextOffMeshLinkData.valid; agent.completeOffMeshLink(); agent.autoTraverseOffMeshLink = false; }
}
export const DogEntity = defineEntity({ dog: Dog, agent: new PurrNavMeshAgent() });
