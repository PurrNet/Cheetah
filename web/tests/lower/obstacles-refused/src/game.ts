import {
    defineEntity, Events, Geometry, Navigation, NavMeshObstacleShape, on, PurrNavMeshAgent, PurrNavMeshObstacle, Simulated, simulate, Vec3, view, type PurrNavMeshObstacleOptions,
} from "@purrnet/cheetah";

export class Floor extends Simulated {
    @on(Events.Spawned) lay() { Navigation.setGround(this, Navigation.NavMesh.fromMesh(new Geometry.Mesh())); }
    @simulate narrow() { Navigation.setGround(this, new Navigation.NavMesh(), -1); } // expect: PTS0002 includes: The radius of those who walk the ground can't be below 0, and this is -1
}

export class Door extends Simulated {
    shape: PurrNavMeshObstacleOptions = { radius: 1 }; // expect: PTS0001 includes: shape can't keep an obstacle's settings. Write them where you call Navigation.setObstacle
    obstacle: PurrNavMeshObstacle | null = null; // expect: PTS0001 includes: obstacle can't keep an obstacle
    speed = Vec3.zero;

    @simulate block(obstacle: PurrNavMeshObstacle) {
        obstacle.velocity = this.speed; // expect: PTS0010 PTS0002 // expect: PTS0002 includes: PurrNavMeshObstacle.velocity is read-only. The match works out how fast it moves from where its entity goes. Remove this line
        obstacle.carve = true; // expect: PTS0010 PTS0002 // expect: PTS0002 includes: PurrNavMeshObstacle has no field carve. It has
        obstacle.shape = NavMeshObstacleShape.Sphere; // expect: PTS0010 PTS0002 // expect: PTS0002 includes: NavMeshObstacleShape has no Sphere. Use Box or Capsule
        obstacle.shape = "box"; // expect: PTS0010 PTS0001 // expect: PTS0001 includes: Expected one of NavMeshObstacleShape's names (Box or Capsule)
        obstacle.radius = 0; // expect: PTS0002 includes: PurrNavMeshObstacle.radius is 0, so it's in nobody's way. Give it one above 0, or turn it off with enabled
        obstacle.height = this.speed.y > 1 ? 2 : -1; // expect: PTS0002 includes: PurrNavMeshObstacle.height is -1
        obstacle.size = Vec3.zero; // expect: PTS0002 includes: Give it one above 0 each way, or turn it off with enabled
        obstacle.size = new Vec3(2, 0, 2); // expect: PTS0002 includes: Give it one above 0 each way
        obstacle.size.x = 2; // expect: PTS0010 PTS0002
        obstacle.cut(); // expect: PTS0010 PTS0002 // expect: PTS0002 includes: PurrNavMeshObstacle has no method cut. Set its fields: enabled, shape, center, size, radius, height, carving, carveOnlyStationary, carvingMoveThreshold, carvingTimeToStationary
        obstacle.carving = this.speed.y; // expect: PTS0010 PTS0001
    }

    @simulate twice(a: PurrNavMeshObstacle, b: PurrNavMeshObstacle) {} // expect: PTS0008 includes: takes PurrNavMeshObstacle twice

    @simulate all(obstacles: PurrNavMeshObstacle[]) {} // expect: PTS0004 includes: @simulate can't take obstacles

    @simulate gives() {
        const shape: PurrNavMeshObstacleOptions = { radius: 1 };
        Navigation.setObstacle(this, { ...shape, height: 2 }); // expect: PTS0002 includes: Write the obstacle's settings here, like { size: new Vec3(2, 2, 0.3), carving: true }, or in a const
        Navigation.setObstacle(this, 2); // expect: PTS0010 PTS0001 // expect: PTS0001 includes: Expected an obstacle's settings, got
        Navigation.setObstacle(this, { size: Vec3.one, radius: 1 }); // expect: PTS0002 includes: This obstacle is given its size twice. Give it size for a box, or radius and height for a round one
        Navigation.setObstacle(this, { velocity: Vec3.one }); // expect: PTS0010 PTS0002 // expect: PTS0002 includes: velocity is read-only. The match works out how fast it moves
        Navigation.setObstacle(this, { width: 1 }); // expect: PTS0010 PTS0002 // expect: PTS0002 includes: PurrNavMeshObstacle has no option width. It has enabled, shape
        Navigation.setObstacle(this, { radius: 0 }); // expect: PTS0002 includes: PurrNavMeshObstacle.radius is 0
        Navigation.setObstacle(this); // expect: PTS0010 PTS0002
        CrateEntity.spawn({ obstacle: { velocity: Vec3.one } }); // expect: PTS0010 PTS0002 // expect: PTS0002 includes: velocity is read-only
        CrateEntity.spawn({ obstacle: { size: Vec3.one, height: 2 } }); // expect: PTS0002 includes: This obstacle is given its size twice
        CrateEntity.spawn({ obstacle: { size: new Vec3(1, 1, 0) } }); // expect: PTS0002 includes: Give it one above 0 each way
        GuardEntity.spawn({ obstacle: { enabled: true } }); // expect: PTS0004 includes: GuardEntity's agent and obstacle are both on as it's spawned, and obstacle carves, so it would cut away the ground it stands on
        GuardEntity.spawn({ obstacle: { enabled: true }, agent: { enabled: false } });
        GuardEntity.spawn({ obstacle: { enabled: true, carving: false } });
        Shield.spawn({ obstacle: { carving: true } }); // expect: PTS0004 includes: Shield's agent and obstacle are both on as it's spawned, and obstacle carves
        for (const one of CrateEntity.findAll()) one.obstacle.velocity = Vec3.zero; // expect: PTS0010 PTS0002 // expect: PTS0002 includes: velocity is read-only
        Flat.spawn({});
        Twice.spawn({});
        Moved.spawn({});
        Wide.spawn({});
    }

    @view show(obstacle: PurrNavMeshObstacle) {
        obstacle.enabled = false; // expect: PTS0009 includes: enabled is read-only here
    }
}

export class Crate extends Simulated {}
export const CrateEntity = defineEntity({ crate: Crate, obstacle: new PurrNavMeshObstacle({ radius: 0.5 }) });
export const GuardEntity = defineEntity({ crate: Crate, agent: new PurrNavMeshAgent(), obstacle: new PurrNavMeshObstacle({ carving: true, enabled: false }) });
export const Shield = defineEntity({ crate: Crate, agent: new PurrNavMeshAgent(), obstacle: new PurrNavMeshObstacle() });
export const Itself = defineEntity({
    crate: Crate, agent: new PurrNavMeshAgent(),
    obstacle: new PurrNavMeshObstacle({ carving: true }), // expect: PTS0004 includes: Itself's agent and obstacle are both on as it's spawned, and obstacle carves, so it would cut away the ground it stands on. Give obstacle enabled: false, and turn it on where you turn agent off
});
export const Two = defineEntity({
    crate: Crate, obstacle: new PurrNavMeshObstacle(),
    second: new PurrNavMeshObstacle(), // expect: PTS0008 includes: can only have one PurrNavMeshObstacle
});
export const Flat = defineEntity({ crate: Crate, obstacle: new PurrNavMeshObstacle({ size: new Vec3(1, 1, 0) }) }); // expect: PTS0002 includes: Give it one above 0 each way
export const Twice = defineEntity({ crate: Crate, obstacle: new PurrNavMeshObstacle({ size: Vec3.one, radius: 1 }) }); // expect: PTS0002 includes: This obstacle is given its size twice
export const Moved = defineEntity({ crate: Crate, obstacle: new PurrNavMeshObstacle({ velocity: Vec3.one }) }); // expect: PTS0010 PTS0002 // expect: PTS0002 includes: velocity is read-only
export const Wide = defineEntity({ crate: Crate, obstacle: new PurrNavMeshObstacle({ width: 2 }) }); // expect: PTS0010 PTS0002 // expect: PTS0002 includes: PurrNavMeshObstacle has no option width
