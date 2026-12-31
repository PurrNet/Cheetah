// Links in a game that has none: what takes them away takes nothing
import { defineEntity, Events, Geometry, Navigation, on, PurrNavMeshAgent, Simulated, simulate, Vec2, Vec3 } from "@purrnet/cheetah";

export class Floor extends Simulated {
    @on(Events.PlayerJoined) static joined() { Floor.spawn({}); DogEntity.spawn({}); }

    @on(Events.Spawned) lay() {
        const mesh = new Geometry.Mesh();
        mesh.addGrid(Vec3.zero, new Vec2(4, 4), 2, 2);
        Navigation.setGround(this, Navigation.NavMesh.fromMesh(mesh));
    }

    @simulate none() { Navigation.setLinks(this, []); } // expect: PTS0004
}

export class Dog extends Simulated {
    crossing = false;
    /** What an agent says of links is asked in any game: there it's on none. */
    @simulate look(agent: PurrNavMeshAgent) { this.crossing = agent.isOnOffMeshLink; }
}
export const DogEntity = defineEntity({ dog: Dog, agent: new PurrNavMeshAgent() });
