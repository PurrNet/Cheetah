import { Simulated, simulate, View, view, type i32 } from "@purrnet/cheetah";
import { Busy, Deep, Empty, Hud, Mind, Odd, Of, type Shape } from "./kinds.js";

export class Fox extends Simulated {
    mind = new Mind();
    other = new Mind();
    minds: Mind[] = [];
    named = new Map<string, Mind>();
    deep = new Deep();
    shape: Shape | null = null;
    of = new Of<i32>();
    empty = new Empty();
    odd = new Odd();
    hud = new Hud();
    busy = new Busy(4);
    made = new Busy(0);
    started = Fox.first();
    static first(): Mind { return new Mind(); }

    @simulate tick() {
        this.busy = new Busy(4);
        new Busy(4); // expect: PTS0002 includes: This line has no effect
        this.mind.twice();
        this.mind.say();
    }
    @simulate share() {
        this.mind = this.other; // expect: PTS0002
    }
    @simulate alias() {
        const mind = this.mind;
        mind.go(1);
    }
    @simulate copy() {
        this.change(this.mind);
        Fox.first().go(1); // expect: PTS0002
    }
    change(mind: Mind): void {
        mind.go(1); // expect: PTS0002 includes: mind is a copy the match made of a Mind, so what this changes would be lost. Change the Mind where the match keeps it, by a method of its own: this.list[at].change(1).
    }
    @simulate inList() {
        this.changeAt(this.minds, 0);
    }
    changeAt(all: Mind[], at: i32): void {
        all[at]!.state = 2; // expect: PTS0002 includes: all[at] is a copy the match made of a Mind, so what this changes would be lost. Change the Mind where the match keeps it, by a method of its own: this.list[at].change(1).
        const mind = all[at]!; // expect: PTS0002 includes: all[at] is a copy the match made of a Mind, so what this changes would be lost.
        mind.go(1);
    }
    @simulate held() {
        const mind = this.named.get("a")!;
        mind.go(2);
    }
    @simulate order() {
        if (this.mind.is(1) && this.minds[0]!.go(1)) this.busy = new Busy(1); // expect: PTS0002
    }
    @simulate loop() {
        for (const mind of this.minds) {
            if (mind.go(1)) this.minds.pop();
            mind.go(2); // expect: PTS0002
        }
    }
    @simulate lose() {
        this.minds[1]!.jump(this); // expect: PTS0002
    }
    @simulate wait() {
        this.mind.later(); // expect: PTS0002
    }
    @simulate method() {
        const is = this.mind.is; // expect: PTS0002
    }
    @simulate shows() {
        View(() => console.log(this.mind.go(1))); // expect: PTS0007
    }
    @view draw() {
        this.mind.go(3); // expect: PTS0007
        document.title = String(this.mind.since()); // expect: PTS0007
    }
}

export function page(fox: Fox): void {
    fox.mind.go(4); // expect: PTS0007
    new Mind().since(); // expect: PTS0007
}
