// A tick method can't be both the first and the last of the match's
import { after, before, simulate, Simulated, Stages, type i32 } from "@purrnet/cheetah";

export class Between extends Simulated {
    turns: i32 = 0;

    @simulate @before(Stages.Tick) @after(Stages.Tick) both() { this.turns++; } // expect: PTS0051
}
