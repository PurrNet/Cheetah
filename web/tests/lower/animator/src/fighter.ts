import {
    after, before, command, defineEntity, Events, Match, on, PurrAnimator, simulate, Simulated, Stages, Vec3,
    type f32, type Sender,
} from "@purrnet/cheetah";

export class FighterState extends Simulated {
    punch = false;
    velocity: f32 = 0;
    attacking = false;

    @simulate
    drive(anim: PurrAnimator) {
        if (this.punch) {
            anim.setTrigger("Punch");
            this.punch = false;
        }
        anim.setFloat("Speed", this.velocity);
        anim.setBool("Blocking", false);
        anim.setInteger("Combo", 2);
    }

    @simulate
    watch(anim: PurrAnimator) {
        const s = anim.getCurrentStateInfo(0);
        this.attacking = s.isName("Jab") && s.normalizedTime > 0.3;
        if (anim.isInTransition(0)) {
            const tr = anim.getTransitionInfo(0);
            if (tr.isUserName("Dodge") || tr.duration > 0.5) {
                this.attacking = false;
            }
        }
    }

    // Sets it, ordered after a setter: still before the step
    @simulate @after(() => FighterState.prototype.drive)
    lean(anim: PurrAnimator) { anim.setFloat("Speed", this.velocity * 0.5); }

    // Reads it, ordered before a reader: still after the step
    @simulate @before(() => FighterState.prototype.watch)
    glance(anim: PurrAnimator) { this.attacking = anim.isInTransition(0); }

    // Sets it after a reader, which is after the step: left there
    @simulate @after(() => FighterState.prototype.watch)
    late(anim: PurrAnimator) { anim.setBool("Blocking", this.attacking); }

    // Reads it before a setter, which is before the step: left there
    @simulate @before(() => FighterState.prototype.drive)
    peek(anim: PurrAnimator) { this.velocity = anim.getFloat("Speed"); }

    // Says its side of the step by its name
    @simulate @after(Stages.Animation) settle() { this.attacking = false; }
    @simulate @before(Stages.Animation) prepare() { this.punch = true; }

    // Sets it with the match's time, which orders it after the match's clock: still before the step
    @simulate
    sway(anim: PurrAnimator) { anim.setFloat("Speed", this.velocity + Match.deltaTime); }

    @command slow(value: number, _sender: Sender) { Match.timeScale = value; }

    @on(Events.Started)
    static setup() {
        Fighter.spawn({ position: new Vec3(0, 0, 0), anim: { speed: 1.25 } });
    }

    @on(Events.PlayerJoined)
    static hasten() {
        for (const f of Fighter.findAll()) f.anim.speed = 1.25;
    }
}

export const Fighter = defineEntity({
    state: FighterState,
    anim: new PurrAnimator({ speed: 1, applyRootMotion: false }),
});
