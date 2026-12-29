import { AnimatorController } from "@purrnet/cheetah";

export const Rig = AnimatorController.define({
    params: { speed: "float" },
    layers: [{ initial: "Idle", states: { Idle: { duration: 0.5, loop: true } }, transitions: [] }],
});
