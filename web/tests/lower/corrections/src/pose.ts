import { position, Quat, rotation, Simulated, Vec3 } from "@purrnet/cheetah";

export class Tracker extends Simulated {
    @position tip = Vec3.zero;
    @rotation turn = Quat.identity;
    @rotation static heading = 0;
    distance = 0;
}
