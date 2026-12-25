import { local, position, rotation, Simulated, Vec3 } from "@purrnet/cheetah";

export class BadPose extends Simulated {
    @rotation tip = Vec3.zero; // expect: PTS0004
    @position enabled = true; // expect: PTS0004
    @position @local here = 0; // expect: PTS0004
    @position @rotation heading = 0; // expect: PTS0004
}
