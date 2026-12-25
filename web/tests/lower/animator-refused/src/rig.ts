import { AnimatorController, defineEntity, PurrAnimator, Simulated } from "@purrnet/cheetah";

// The file has one animation, "Raise": a state it has none for is said, not kept as a second of nothing
export const Rig = AnimatorController.define({
    clips: "../../../animator/src/reach.gltf",
    params: { lean: "float" },
    layers: [{
        name: "Base",
        initial: "Raise",
        states: {
            Raise: {},
            Raised: { loop: true }, // expect: PTS0098 includes: has no animation called "Raised". Name one with `clip` ("Raise"), or give it a `duration`
            Rest: { duration: 0.5 },
            Reach: { clip: "Rise" }, // expect: PTS0002 includes: clip "Rise" was not found
            Lean: {
                blend1D: {
                    parameter: "lean",
                    children: [
                        { threshold: 0, clip: "Raise" },
                        { threshold: 1 }, // expect: PTS0098 includes: blend1D child 1 of "Lean" plays nothing: it names no clip
                    ],
                },
            },
        },
    }],
});

export class Actor extends Simulated {}

export const ActorEntity = defineEntity({ actor: Actor, anim: new PurrAnimator({ controller: Rig }) });
