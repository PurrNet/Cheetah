// What a page's TypeScript sees of the module purr web writes and the packages: run.mjs checks this file with tsc
// (it's never run). A line marked @ts-expect-error is one TypeScript must refuse.
import { BoxGeometry, Color, InstancedMesh, Mesh, MeshBasicMaterial, Scene } from "three";
import { Session, Simulation, type Entity, type Status } from "@purrnet/three";
import { Vector3 } from "three";
import type { Mesh as BabylonMesh, Scene as BabylonScene, TransformNode } from "@babylonjs/core";
import { Simulation as BabylonSimulation } from "@purrnet/babylon";
import { Model3D, type Scene3DSource, type View3D } from "@pixi/3d";
import { Simulation as Pixi3DSimulation } from "@purrnet/pixi3d";
import { Container } from "pixi.js";
import { Bump, game, Mark, Runner, Tally, type Team } from "./.out/game/game.js";

export async function page(): Promise<void> {
    const scene = new Scene();
    const sim = await Simulation.load(game, { scene });
    Session.open();
    Session.open({ code: "K7QF2M" });
    // @ts-expect-error a code is text
    Session.open({ code: 7777 });
    const sessionRoom: string = Session.room;
    sim.models(Runner, (entity: Entity) => (entity.isOwner ? new Mesh() : new Mesh()));
    const crowd: InstancedMesh = sim.instances(Runner, new BoxGeometry(), new MeshBasicMaterial());
    crowd.setColorAt(0, new Color("red"));
    // @ts-expect-error every instance has the one material, which it needs
    sim.instances(Runner, new BoxGeometry());
    // @ts-expect-error a mesh's parts are passed, not the mesh
    sim.instances(Runner, new Mesh(), new MeshBasicMaterial());
    // @ts-expect-error a singleton has no place
    sim.instances(Tally, new BoxGeometry(), new MeshBasicMaterial());
    sim.frame();
    const stop: () => void = sim.onInput(({ tick, input }) => {
        const taken: boolean = sim.addUnverifiedInput({ player: Session.players[0]!, tick, input });
        // @ts-expect-error: whose it is has to be said
        if (!taken) sim.addUnverifiedInput({ tick, input });
    });
    stop();
    const status: Status = sim.status;
    const room: string = status.room;
    const team: Team = "Red";
    const speed: Runner["speed"] = 4;
    const joined: Tally["joined"] = 1;
    void [room, sessionRoom, team, speed, joined];

    // Reading the match, and sending commands
    const canvas = document.createElement("canvas");
    await Simulation.load(game, { scene, canvas });
    const runner: Entity | undefined = sim.entities(Runner)[0];
    const runners = sim.findAll(Runner);
    const written: number = runners.copyTo(new Float32Array(3 * runners.count), "aim");
    runners.read(rows => { const speed: number = rows.field("speed")(0); void speed; });
    // @ts-expect-error Runner has no such field
    runners.copyTo(new Float32Array(written), "absent");
    if (runner) {
        const value: Runner | undefined = sim.get(runner, Runner);
        const title: string | undefined = value?.title;
        const rival: Entity | null | undefined = value?.rival;
        const distance: bigint | undefined = value?.distance;
        const speedNow: number | undefined = sim.get(runner, Runner, "speed");
        const rivalNow: Entity | null | undefined = sim.get(runner, Runner, "rival");
        // @ts-expect-error Runner has no such field
        sim.get(runner, Runner, "absent");
        // @ts-expect-error speed is a number
        const speedText: string | undefined = sim.get(runner, Runner, "speed");
        sim.send(Mark, { at: new Vector3(1, 2, 3) }, runner); // A THREE.Vector3 is a Vec3; note has a default
        sim.send(Mark, { at: { x: 0, y: 0, z: 0 }, note: "hi" }, runner);
        void [title, rival, distance, speedNow, rivalNow, speedText];
        // @ts-expect-error at has no default
        sim.send(Mark, {}, runner);
        // @ts-expect-error note is a string
        sim.send(Mark, { at: { x: 0, y: 0, z: 0 }, note: 5 }, runner);
        // @ts-expect-error get takes a component
        sim.get(runner, Tally);
    }
    sim.send(Bump);
    sim.send(Bump, { by: 2 });
    const bumps: number | undefined = sim.single(Tally)?.bumps;
    void bumps;
    // @ts-expect-error single takes a singleton
    sim.single(Runner);
    // @ts-expect-error entities takes a component
    sim.entities(Mark);

    // @ts-expect-error scene is required
    await Simulation.load(game, {});
    // @ts-expect-error host option was removed in favor of Session.open()
    await Simulation.load(game, { scene, host: true });
    // @ts-expect-error a team is one of the enum's names
    const wrong: Team = "Green";
    // @ts-expect-error fields are read-only
    ({} as Runner).speed = 5;
    void wrong;
}

/** With Babylon.js, a kind drawn by one mesh takes the mesh. */
export async function babylon(scene: BabylonScene, mesh: BabylonMesh, node: TransformNode): Promise<void> {
    const sim = await BabylonSimulation.load(game, { scene });
    const crowd: BabylonMesh = sim.instances(Runner, mesh);
    crowd.thinInstanceSetAttributeAt("color", 0, [1, 0, 0, 1]);
    // @ts-expect-error a node with nothing of its own to draw
    sim.instances(Runner, node);
    // @ts-expect-error the one mesh, not a function that makes it
    sim.instances(Runner, () => mesh);
    // @ts-expect-error a singleton has no place
    sim.instances(Tally, mesh);
}

/** With PixiJS 3D, a match is shown in a view, and its models are 3D nodes. */
export async function pixi3d(view: View3D, knight: Scene3DSource): Promise<void> {
    const sim = await Pixi3DSimulation.load(game, { view });
    sim.models(Runner, () => new Model3D(knight));
    // @ts-expect-error a 2D container has no place in the view
    sim.models(Runner, () => new Container());
    // @ts-expect-error the view shows it, not a scene
    await Pixi3DSimulation.load(game, { scene: view });
}
