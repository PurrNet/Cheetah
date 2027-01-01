// ...and its agents walk in 3D, so neither can they
import { defineEntity, Events, Geometry, Navigation, on, PurrNavMeshAgent, Simulated, Vec2, Vec3 } from "@purrnet/cheetah";

export class Walker extends Simulated {}

export class Floor extends Simulated {
    @on(Events.Spawned) lay() {
        const mesh = new Geometry.Mesh();
        mesh.addGrid(Vec3.zero, new Vec2(12, 12), 6, 6);
        Navigation.setGround(this, Navigation.NavMesh.fromMesh(mesh));
    }
}

export const WalkerBody = defineEntity({
    walker: Walker,
    agent: new PurrNavMeshAgent(), // expect: PTS0002 includes: can't use PurrNavMeshAgent. Remove `pixels` from purr() in your Vite config.
});
