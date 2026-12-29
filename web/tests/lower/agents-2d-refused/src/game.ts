// Ground and agents are 3D: neither goes with a 2D body
import { defineEntity, Events, Geometry, Navigation, on, Physics2D, PurrNavMeshAgent, Simulated } from "@purrnet/cheetah";

export class Raft extends Simulated {
    @on(Events.Spawned) lay() {
        Navigation.setGround(this, Navigation.NavMesh.fromMesh(new Geometry.Mesh())); // expect: PTS0004 includes: Raft has a Physics2D.Body, and ground is in 3D
    }
}
export const RaftEntity = defineEntity({ raft: Raft, body: new Physics2D.Body() });

export class Dog extends Simulated {}
export const DogEntity = defineEntity({
    dog: Dog, body: new Physics2D.Body({ type: "kinematic" }),
    agent: new PurrNavMeshAgent(), // expect: PTS0004 includes: A PurrNavMeshAgent walks ground in 3D, and DogEntity's body is a Physics2D.Body
});
