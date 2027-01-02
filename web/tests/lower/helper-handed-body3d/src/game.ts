// A helper that is handed the object's own controller and body, in 3D, moves and sets those (helper-handed-body is 2D's).
import { defineEntity, Events, on, Physics3D, simulate, Simulated, Vec3 } from "@purrnet/cheetah";

export class Walker extends Simulated {
    @simulate walk(legs: Physics3D.CharacterController, body: Physics3D.Body) {
        this.step(legs, body, new Vec3(1, 0, 0));
    }

    private step(legs: Physics3D.CharacterController, body: Physics3D.Body, by: Vec3) {
        legs.move(by);
        if (!legs.isGrounded) body.velocity = body.velocity.add(new Vec3(0, -1, 0));
        legs.radius = 2;
    }

    @on(Events.Started) static begin() {
        WalkerEntity.spawn();
    }
}

export const WalkerEntity = defineEntity({ walker: Walker, legs: new Physics3D.CharacterController({}) });
