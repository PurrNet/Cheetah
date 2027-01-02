// A simulated object changed by its key in a Map, `this.byId.get(3)!.hp -= 1`, in every way that one in a field is
import { Events, noPlayer, on, simulate, Simulated, Vec3, type i32, type PlayerID } from "@purrnet/cheetah";

export class Unit extends Simulated {
    bag: i32[] = [];
    constructor(public hp: i32 = 1) { super(); }
    hit(by: i32): void { this.hp -= by; }
}

export class Squad extends Simulated {
    byId = new Map<i32, Unit>();
    who: PlayerID = noPlayer;
    asked: i32 = 0;

    next(): i32 { return ++this.asked; }

    @on(Events.Started) static open() { new Squad(); }

    @simulate go() {
        const named = new Map<string, Unit>();
        named.set("a", new Unit(1));
        named.get("a")!.hp += 5;
        named.get("a")!.hp = this.next();
        named.get("a")!.hp++;
        (named.get("a")!).hit(2);
        named.get("a")!.bag.push(3);
        named.get("a")!.bag[0] = 4;
        named.get("a")!.position = Vec3.one;
        named.get("a")!.giveOwnership(this.who);
        named.get("a")!.setParent(this);
        this.byId.set(3, named.get("a")!);
        this.byId.get(this.next())!.hp -= this.next();
        this.byId.get(3)!.destroy();
    }
}
