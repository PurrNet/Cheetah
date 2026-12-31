import * as P from "@purrnet/cheetah";

const tick = P.simulate;

export class Fan {
    @(P.simulate) spin(): void { } // expect: PTS0004 includes: @simulate does nothing here
    @(P.on)(P.Events.Started) start(): void { } // expect: PTS0004 includes: @on does nothing here
    @tick turn(): void { } // expect: PTS0004 includes: @simulate does nothing here
}
