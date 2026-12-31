// The same, where the file has another name for the decorators
import { simulate as tick } from "@purrnet/cheetah";
import * as Cheetah from "@purrnet/cheetah";

export class Bell {
    rings = 0;
    @tick ring() { this.rings += 1; } // expect: PTS0004
    @Cheetah.on(Cheetah.Events.Spawned) made() { this.rings += 1; } // expect: PTS0004
}
