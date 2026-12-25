import {
    AnimatorController,
    defineEntity,
    Events,
    local,
    on,
    onChanged,
    position,
    PurrAnimator,
    simulate,
    Simulated,
    Vec3,
    verified,
    type f32,
    type i32,
} from "@purrnet/cheetah";

export const ForgeAnim = AnimatorController.define({
    params: {
        heat: { type: "float", default: 0 },
    },
    layers: [
        {
            name: "Base",
            initial: "Loco",
            states: {
                Loco: {
                    blend1D: {
                        parameter: "heat",
                        children: [
                            { threshold: 1.0, duration: 0.5, loop: true, speed: 1.2 },
                            { threshold: 0.0, duration: 1.0, loop: true },
                            { threshold: 0.5, duration: 0.75, loop: true },
                        ],
                    },
                },
            },
        },
    ],
});

export class Forge extends Simulated {
    static alloyBonus: i32 = 0;
    @position armTip = Vec3.zero;
    heat: f32 = 0;
    transitions: i32 = 0;
    @local lastDelta = 0;

    @on(Events.Started)
    static start() {
        ForgeEntity.spawn({ forge: { heat: 10 }, position: Vec3.zero });
    }

    @simulate
    step(anim: PurrAnimator) {
        this.heat += 5;
        if (this.heat > 50) {
            this.position = new Vec3(0, 0, 0);
            this.cool();
        }
        anim.setFloat("heat", this.heat / 50);
    }

    // A method another calls snaps as its caller could
    cool() {
        this.armTip = Vec3.zero;
        this.snap();
        this.heat = 0;
    }

    @onChanged("heat")
    onHeatChanged(oldHeat: f32, newHeat: f32) {
        if (newHeat > oldHeat) this.transitions += 1;
    }

    @onChanged("heat")
    onHeatLatest(newHeat: f32) {
        if (newHeat === 0) Forge.alloyBonus += 1;
    }

    @onChanged("heat")
    @local
    @verified
    onHeatLocal(oldHeat: f32, newHeat: f32) {
        this.lastDelta = newHeat - oldHeat;
    }

    @onChanged("alloyBonus")
    static onBonusChanged(newBonus: i32) {
        if (newBonus > 0) {
            for (const f of Forge.findAll()) {
                f.snap();
            }
        }
    }

    @onChanged("alloyBonus")
    @local
    static onBonusLocal() {
        // page hook
    }
}

export const ForgeEntity = defineEntity({
    forge: Forge,
    anim: new PurrAnimator({ controller: ForgeAnim }),
});
