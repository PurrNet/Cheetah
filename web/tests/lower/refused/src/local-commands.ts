import { command, dev, local, secret, Simulated, withOwnership, type Sender } from "@purrnet/cheetah";

export class CameraTools {
    @dev @command @local @withOwnership owned() {} // expect: PTS0004
    @dev @command @local sender(_sender: Sender) {} // expect: PTS0004
    @command @local noDev() {} // expect: PTS0004
    @dev @command @local @secret hushed() {} // expect: PTS0004
}

export class OverlayTools extends Simulated {
    count = 0;
    @dev @command @local tryChange() { this.count++; } // expect: PTS0009
}
