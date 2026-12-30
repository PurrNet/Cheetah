// What's said of an obstacle's hole, of ones that cut none in a game that never turns carving on
import { defineEntity, Events, Geometry, Navigation, on, PurrNavMeshObstacle, Simulated } from "@purrnet/cheetah";

const SOON = { carvingTimeToStationary: 0 };

export class Floor extends Simulated {
    @on(Events.Spawned) lay() {
        Navigation.setGround(this, Navigation.NavMesh.fromMesh(new Geometry.Mesh()));
        Crate.spawn({ obstacle: { carvingTimeToStationary: 0 } }); // expect: PTS0004 includes: carvingTimeToStationary does nothing here: it's of the hole an obstacle cuts, and this one cuts none. Add carving: true, or remove carvingTimeToStationary
        Navigation.setObstacle(this, { carvingMoveThreshold: 1 }); // expect: PTS0004 includes: carvingMoveThreshold does nothing here
        Navigation.setObstacle(this, { ...SOON, carving: true });
        Off.spawn({ obstacle: { carvingTimeToStationary: 2 } });
    }
}

export class Thing extends Simulated {}
export const Crate = defineEntity({ thing: Thing, obstacle: new PurrNavMeshObstacle() });
export const Waits = defineEntity({ thing: Thing, obstacle: new PurrNavMeshObstacle({ carveOnlyStationary: false }) }); // expect: PTS0004 includes: carveOnlyStationary does nothing here
/** It says it cuts none: what's said is for when it's changed to. */
export const Off = defineEntity({ thing: Thing, obstacle: new PurrNavMeshObstacle({ carving: false, carveOnlyStationary: false }) });
