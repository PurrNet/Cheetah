// Ground, agents, obstacles and links are 3D: none goes with a 2D body
import { defineEntity, Events, Geometry, Navigation, on, Physics2D, PurrNavMeshAgent, PurrNavMeshLink, PurrNavMeshObstacle, Simulated, Vec3 } from "@purrnet/cheetah";

export class Raft extends Simulated {
    @on(Events.Spawned) lay() {
        Navigation.setGround(this, Navigation.NavMesh.fromMesh(new Geometry.Mesh())); // expect: PTS0004 includes: Raft has a Physics2D.Body, and ground is in 3D
        Navigation.setObstacle(this, { size: Vec3.one }); // expect: PTS0004 includes: Raft has a Physics2D.Body, and an obstacle is in the way on ground in 3D
        Navigation.setLinks(this, [{ endPoint: Vec3.up }]); // expect: PTS0004 includes: Raft has a Physics2D.Body, and a link leads over ground in 3D
    }
}
export const RaftEntity = defineEntity({ raft: Raft, body: new Physics2D.Body() });

export class Dog extends Simulated {}
export const DogEntity = defineEntity({
    dog: Dog, body: new Physics2D.Body({ type: "kinematic" }),
    agent: new PurrNavMeshAgent(), // expect: PTS0004 includes: A PurrNavMeshAgent walks ground in 3D, and DogEntity's body is a Physics2D.Body
});
export const Crate = defineEntity({
    dog: Dog, box: new Physics2D.BoxCollider(),
    obstacle: new PurrNavMeshObstacle(), // expect: PTS0004 includes: A PurrNavMeshObstacle is in the way on ground in 3D, and Crate is in 2D
});
export const Ladder = defineEntity({
    dog: Dog, box: new Physics2D.BoxCollider(),
    link: new PurrNavMeshLink({ endPoint: Vec3.up }), // expect: PTS0004 includes: A PurrNavMeshLink leads over ground in 3D, and Ladder is in 2D
});
