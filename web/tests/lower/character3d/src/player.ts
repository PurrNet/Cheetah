import {
    defineEntity, Events, Match, on, Physics3D, simulate, Simulated, Vec3,
    type f32, type i32,
} from "@purrnet/cheetah";

export class HeroState extends Simulated {
    speed: f32 = 5;
    grounded = false;
    flags: i32 = 0;

    @simulate
    step(controller: Physics3D.CharacterController) {
        const dt = Match.deltaTime;
        this.flags = controller.move(new Vec3(this.speed * dt, -9.81 * dt, 0));
        this.grounded = controller.isGrounded;
        if (controller.velocity.y < -1) {
            controller.simpleMove(new Vec3(0, 0, this.speed));
        }
        controller.slopeLimit = 50;
        controller.radius = 0.45;
    }

    @on(Events.Started)
    static setup() {
        Hero.spawn({ position: new Vec3(0, 2, 0) });
    }

    @on(Events.PlayerJoined)
    static grow() {
        for (const hero of Hero.findAll()) {
            if (hero.controller.isGrounded) hero.controller.height = 1.9;
        }
    }
}

export const Hero = defineEntity({
    state: HeroState,
    controller: new Physics3D.CharacterController({
        radius: 0.4,
        height: 1.8,
        slopeLimit: 45,
        stepOffset: 0.35,
    }),
});
