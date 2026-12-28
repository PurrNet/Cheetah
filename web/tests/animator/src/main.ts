import { Scene } from "three";
import { GLTFLoader } from "three/addons/loaders/GLTFLoader.js";
import { Simulation } from "@purrnet/three";
import { PurrAnimator, PurrError } from "@purrnet/cheetah";
import { Actor, Asked, Dancer, dance, seen } from "./actor.js";
import { game } from "./game/game.js";
import source from "./reach.gltf?raw";

const report = (route: string, value: string) => fetch("/" + route, { method: "POST", body: value });
const near = (a: number, b: number) => Math.abs(a - b) < 0.0001;
const check = (what: string, ok: boolean, got?: unknown) => {
    if (!ok) throw new Error(`${what}: ${JSON.stringify(got)}`);
};

/** The match's animator, read by the page through a blend: the same members simulated code has. */
async function ask(sim: Simulation) {
    let blended = 0, before = -1, sent = false;
    for (let frame = 0; ; ++frame) {
        const asked = sim.entities(Asked)[0];
        check("the blend is over in time", frame < 1000, asked && [asked.dancer, before]);
        sim.frame();
        if (!asked || asked.dancer.ticks < 2) {
            await new Promise(resolve => setTimeout(resolve, 8));
            continue;
        }
        const { anim } = asked;
        check("a PurrAnimator, the same object", anim instanceof PurrAnimator && anim === asked.anim && anim === sim.entities(Asked)[0]!.anim);
        check("its parameters", near(anim.getFloat("lean"), 0.75) && anim.getInteger("count") === 3 && anim.getFloat(PurrAnimator.stringToHash("lean")) === anim.getFloat("lean")
            && anim.getFloat("nothing") === 0 && !anim.getBool("nothing"), [anim.getFloat("lean"), anim.getInteger("count")]);
        check("its layers", anim.layerCount === 2 && anim.parameterCount === 3 && anim.getLayerIndex("Arms") === 1 && anim.getLayerIndex("Legs") === -1
            && anim.getLayerWeight(0) === 1 && near(anim.getLayerWeight(1), 0.25) && anim.getLayerWeight(2) === 0, [anim.layerCount, anim.parameterCount, anim.getLayerWeight(1)]);
        check("its states", anim.hasState(0, "Walk") && anim.hasState(1, "Rest") && !anim.hasState(1, "Walk") && !anim.hasState(0, "Run"));
        check("its settings", anim.speed === 1 && !anim.applyRootMotion && anim.isInitialized && anim.controller === dance, [anim.speed, anim.applyRootMotion]);
        check("the other layer rests", anim.getCurrentStateInfo(1).isName("Rest") && !anim.isInTransition(1));
        const now = anim.getCurrentStateInfo(), next = anim.getNextStateInfo(), blend = anim.getTransitionInfo();
        if (anim.isInTransition()) {
            check("a blend's states", now.isName("Walk") && now.isName("Base.Walk") && now.loop && next.isName("Wave") && next.isTag("Greeting") && !next.loop
                && next.length === 2 && next.speed === 0.5, [now, next]);
            check("a blend's time goes on", blend.isUserName("Greet") && blend.normalizedTime >= before && blend.normalizedTime <= 1 && blend.duration === 0.5, [blend, before]);
            if (blend.normalizedTime > 0 && blend.normalizedTime < 1) blended++;
            before = blend.normalizedTime;
        } else {
            check("no blend", blend.normalizedTime === 0 && blend.duration === 0 && !blend.isUserName("Greet") && next.shortNameHash === 0 && !next.isName("Wave"), [blend, next]);
            if (!sent) asked.dancer.wave();
            sent = true;
            if (before >= 0) {
                check("after it", now.isName("Wave") && now.isTag("Greeting") && anim.getBool("armed"), now);
                check("a blend is seen between its ticks", blended > 3 && seen.blends >= blended && seen.frames > seen.blends, [blended, seen]);
                const no = (run: () => void) => { try { run(); return ""; } catch (error) { return error instanceof PurrError ? error.message : String(error); } };
                const set = no(() => { anim.speed = 2; }), call = no(() => anim.setBool("armed", false));
                check("a change is refused with where to make it", /PWB0015.*anim\.speed.*@simulate or @command/.test(set) && /PWB0015.*setBool/.test(call), [set, call]);
                return;
            }
        }
        await new Promise(resolve => setTimeout(resolve, 8));
    }
}

try {
    const { scene: rig } = await new GLTFLoader().parseAsync(source, "");
    const root = rig.getObjectByName("Root")!;
    const tip = rig.getObjectByName("Tip")!;
    const sim = await Simulation.load(game, { scene: new Scene(), start: true });
    sim.models(Actor, () => rig);
    let sampled = 0;
    for (let frame = 0; frame < 180; ++frame) {
        sim.frame();
        const t = (root.position.x - 2) / 4;
        if (t > 0) {
            // The child has a quarter-turn around Z over one second. Its position comes from rest.
            if (!near(tip.position.y, 3) || !near(tip.quaternion.z, Math.sin(Math.PI * t / 4))
                || !near(tip.quaternion.w, Math.cos(Math.PI * t / 4)) || !near(tip.scale.z, 1 + t)) {
                throw new Error(JSON.stringify({ t, pos: tip.position, rot: tip.quaternion, scale: tip.scale }));
            }
            if (t < 1) sampled++;
            if (near(t, 1)) break;
        }
        await new Promise(resolve => setTimeout(resolve, 16));
    }
    if (sampled < 3 || !near(root.position.x, 6)) throw new Error("Missing samples " + sampled + ", root x=" + root.position.x);
    await ask(sim);
    sim.close();
    await report("log", "passed: the animator asked, and " + sampled + " intermediate poses and final pose");
    await report("result", "0");
} catch (error) {
    await report("log", String(error instanceof Error ? error.stack : error));
    await report("result", "1");
}
