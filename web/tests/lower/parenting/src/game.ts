import { type Entity, defineEntity, Events, on, Quat, simulate, Simulated, Vec3 } from "@purrnet/cheetah";

export class Rig extends Simulated {
    @on(Events.Started) static start() {
        Driver.spawn();
        const parent = Rig.spawn({ position: new Vec3(5, 0, 0) });
        const part = Part.spawn({ parent, localPosition: Vec3.up, localRotation: Quat.identity, localScale: Vec3.one });
        Seat.spawn({ parent: part, position: Vec3.right });
        Rig.spawn({ parent, localScale: Vec3.one });
        Seat.spawn({ parent, localPosition: Vec3.right, localRotation: Quat.identity, localScale: Vec3.one });
    }
}

export class Part extends Simulated {
    @simulate move() {
        const above: Entity | null = this.parent;
        if (above === null) {
            for (const rig of Rig.findAll()) {
                if (this.parent === rig) continue;
                this.setParent(rig, false);
                this.localPosition = rig.localPosition;
                this.localRotation = rig.localRotation;
                this.localScale = rig.localScale;
            }
        }
        if (this.parent !== null) {
            this.position = this.position.add(Vec3.up);
            this.rotation = this.rotation.mul(Quat.identity);
            this.setParent(null);
        }
    }
}

export class Cushion extends Simulated {}
export const Seat = defineEntity({ cushion: Cushion });

export class Driver extends Simulated {
    @simulate drive() {
        for (const seat of Seat.findAll()) {
            if (seat.parent === this) seat.setParent(null, false);
            else seat.setParent(this, true);
            this.localPosition = seat.position;
            this.localRotation = seat.rotation;
        }
        for (const part of Part.findAll()) {
            part.setParent(this, false);
            part.localPosition = this.localPosition;
            part.localRotation = this.localRotation;
            part.localScale = this.localScale;
            part.position = this.position;
            part.rotation = this.rotation;
        }
    }
}
