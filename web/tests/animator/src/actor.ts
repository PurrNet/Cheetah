import { AnimatorController, command, defineEntity, Events, on, PurrAnimator, type Sender, simulate, Simulated, view } from "@purrnet/cheetah";

const rig = AnimatorController.define({
    clips: "./reach.gltf",
    layers: [{ name: "Base", initial: "Reach", states: { Reach: { clip: "Raise" } } }],
});

export class Actor extends Simulated {
    visible = true;

    @on(Events.Started)
    static boot() {
        Model.spawn({ actor: {} });
        Asked.spawn({ dancer: {} });
    }
}

/** An animator the page asks (main.ts): a blend a parameter starts, on two layers of its own. */
export const dance = AnimatorController.define({
    params: { lean: "float", armed: "bool", count: "int" },
    layers: [
        {
            name: "Base", initial: "Walk",
            states: { Walk: { duration: 1, loop: true }, Wave: { duration: 2, tag: "Greeting", speed: 0.5 } },
            transitions: [{ from: "Walk", to: "Wave", when: ["armed"], duration: 0.5, name: "Greet" }],
        },
        { name: "Arms", weight: 0.25, states: { Rest: {} } },
    ],
});

/** What a static @view was handed, frame by frame. */
export const seen = { frames: 0, blends: 0 };

export class Dancer extends Simulated {
    ticks = 0;
    armed = false;

    @command
    wave(_sender?: Sender) { this.armed = true; }

    @simulate
    play(anim: PurrAnimator) {
        this.ticks++;
        anim.setFloat("lean", 0.75);
        anim.setInteger("count", 3);
        anim.setBool("armed", this.armed);
    }

    @view
    static watch(dancer: Dancer, anim: PurrAnimator) {
        seen.frames++;
        if (dancer.alive && anim.isInTransition()) seen.blends++;
    }
}

export const Asked = defineEntity({ dancer: Dancer, anim: new PurrAnimator({ controller: dance, speed: 1 }) });

const Model = defineEntity({ actor: Actor, anim: new PurrAnimator({ controller: rig }) });
