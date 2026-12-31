// Agents, obstacles, links and questions in a match whose code lays no ground: each would find nothing, lead nowhere, or be in nobody's way
import { defineEntity, Navigation, PurrNavMeshAgent, PurrNavMeshLink, PurrNavMeshObstacle, Simulated, simulate, Vec3 } from "@purrnet/cheetah";

export class Dog extends Simulated {
    near = Vec3.zero;
    @simulate look() {
        this.near = Navigation.nearest(this.position).point; // expect: PTS0004 includes: Navigation.nearest finds nothing: the match has no ground to walk
        Navigation.setObstacle(this, { radius: 1 }); // expect: PTS0004 includes: Navigation.setObstacle puts it in nobody's way: the match has no ground to walk
        Navigation.setLinks(this, [{ endPoint: Vec3.up }]); // expect: PTS0004 includes: Navigation.setLinks leads nowhere: the match has no ground to walk
    }
}
export const DogEntity = defineEntity({
    dog: Dog,
    agent: new PurrNavMeshAgent(), // expect: PTS0004 includes: DogEntity's PurrNavMeshAgent goes nowhere: the match has no ground to walk
});
export const Crate = defineEntity({
    dog: Dog,
    obstacle: new PurrNavMeshObstacle({ carving: true }), // expect: PTS0004 includes: Crate's PurrNavMeshObstacle is in nobody's way: the match has no ground to walk
});
export const Ladder = defineEntity({
    dog: Dog,
    link: new PurrNavMeshLink({ endPoint: Vec3.up }), // expect: PTS0004 includes: Ladder's PurrNavMeshLink leads nowhere: the match has no ground to walk
});
