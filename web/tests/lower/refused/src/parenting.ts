import { defineEntity, Physics3D, simulate, Simulated, Vec3 } from "@purrnet/cheetah";

export const MovingBody = defineEntity({ body: new Physics3D.Body() });

export class BadParent extends Simulated {
    @simulate move() {
        this.setParent(null); // expect: PTS0011
        this.localPosition = Vec3.zero;
    }

    @simulate mixed() {
        BadParent.spawn({ parent: this, position: Vec3.zero, localRotation: this.localRotation }); // expect: PTS0002
    }

    @simulate body() {
        for (const other of MovingBody.findAll()) {
            this.setParent(other); // expect: PTS0012
        }
    }

    @simulate childBody() {
        for (const other of MovingBody.findAll()) {
            other.setParent(this); // expect: PTS0012
        }
    }
}
