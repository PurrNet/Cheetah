// Agents and questions in a match whose code lays no ground: each would find nothing
import { defineEntity, Navigation, PurrNavMeshAgent, Simulated, simulate, Vec3 } from "@purrnet/cheetah";

export class Dog extends Simulated {
    near = Vec3.zero;
    @simulate look() {
        this.near = Navigation.nearest(this.position).point; // expect: PTS0004 includes: Navigation.nearest finds nothing: the match has no ground to walk
    }
}
export const DogEntity = defineEntity({
    dog: Dog,
    agent: new PurrNavMeshAgent(), // expect: PTS0004 includes: DogEntity's PurrNavMeshAgent goes nowhere: the match has no ground to walk
});
