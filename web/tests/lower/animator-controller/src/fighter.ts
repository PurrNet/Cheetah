import {
    AnimatorController, defineEntity, Events, f32, i32, MatchEvent, on, PurrAnimator, simulate, Simulated,
} from "@purrnet/cheetah";

export class StrikeHit extends MatchEvent {
    damage: f32 = 0;
    slot: i32 = 0;
}

export const FighterRig = AnimatorController.define({
    params: {
        speed: "float",
        strike: "trigger",
    },
    layers: [{
        name: "Base",
        initial: "Idle",
        states: {
            Idle:   { duration: 1.0, loop: true },
            Run:    { duration: 0.8, loop: true },
            Strike: { duration: 0.4, events: [{ time: 0.2, event: StrikeHit, float: 25.0, int: 1 }] },
        },
        transitions: [
            { from: "Idle",   to: "Run",    when: [["speed", ">", 0.1]], duration: 0.05 },
            { from: "Run",    to: "Idle",   when: [["speed", "<=", 0.1]], duration: 0.05 },
            { from: "*",      to: "Strike", when: ["strike"], duration: 0.02 },
            { from: "Strike", to: "Idle",   exitTime: 1.0, duration: 0.05 },
        ],
    }],
});

export class Fighter extends Simulated {
    hits: i32 = 0;
    layers: i32 = 0;

    @on(Events.Started)
    static boot() {
        FighterEntity.spawn({ fighter: {} });
    }

    @on(StrikeHit)
    onStrike(e: StrikeHit) {
        this.hits += e.slot;
    }

    @simulate
    drive(anim: PurrAnimator) {
        this.layers = anim.layerCount;
        if (anim.getCurrentStateInfo(0).isName("Idle")) {
            anim.setTrigger("strike");
        }
    }
}

export const FighterEntity = defineEntity({
    fighter: Fighter,
    anim: new PurrAnimator({ controller: FighterRig }),
});
