import { type i32 } from "@purrnet/cheetah";
import { Pickup } from "./pickup.js";

export class Coin extends Pickup {
    bonusPoints: i32 = 5;

    points(): i32 { return this.bonusPoints; }
}
