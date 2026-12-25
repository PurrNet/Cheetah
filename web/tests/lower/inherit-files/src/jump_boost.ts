import { Match, Vec3, type i32 } from "@purrnet/cheetah";
import { Pickup } from "./pickup.js";

export class JumpBoost extends Pickup {
    duration = 5;
    uses: i32 = 0;

    points(): i32 { return 1; }

    /** Changes its own and the Pickup's components: handed the entity twice where it's called. */
    lift() {
        this.uses += 1;
        this.position = this.position.add(Vec3.up);
    }

    override spin() {
        super.spin();
        this.position = this.position.add(Vec3.up.scale(Math.sin(Match.time * 3) * 0.01));
    }
}
