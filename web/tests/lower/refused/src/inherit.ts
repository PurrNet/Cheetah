// What the lowering refuses of classes under classes, each at its line with its code.
import { command, Input, MatchEvent, on, simulate, Simulated, view, type Devices, type i32, type Sender } from "@purrnet/cheetah";

export class Bump extends MatchEvent {
    size: i32 = 1;
}

export class BigBump extends Bump {} // expect: PTS0008

export class Keys extends Input {
    jump = false;
    sample(d: Devices) {
        this.jump = d.keyboard.space.down;
        this.jump = Pack.hasLeader(); // expect: PTS0002
        for (const wolf of Wolf.findAll()) this.jump = true; // expect: PTS0002
    }
}

export class MoreKeys extends Keys {} // expect: PTS0008

export abstract class Beast extends Simulated {
    hp: i32 = 5;
    bites: i32 = 0;
    static count: i32 = 0;

    @simulate prowl() {
        this.bites += this.bite();
        if (this instanceof Wolf) this.hp += 1; // expect: PTS0002
    }

    abstract bite(): i32;

    @view abstract shown(): void; // expect: PTS0004

    roar(): i32 { return 1; }

    /** Calls what Wolf overrides: refused, a command is one for every class. */
    @command call(sender?: Sender) { // expect: PTS0004
        if (sender === this.owner) this.hp += this.roar();
    }

    @on(Bump) bumped(b: Bump) { this.hp -= b.size; }

    static make() { Beast.count += 1; }
}

export class Wolf extends Beast {
    hp: i32 = 7; // expect: PTS0008
    howls: i32 = 0;

    bite(): i32 { return 2; }
    shown() {}
    override roar(): i32 { return 3; }
    howl() { this.howls += 1; this.hp += 1; }
    @simulate override bumped(b: Bump) { this.hp -= b.size * 2; } // expect: PTS0004
    static make() { Wolf.count += 2; } // expect: PTS0008
}

export class Pack extends Simulated {
    static hasLeader(): boolean {
        for (const wolf of Wolf.findAll()) if (wolf.howls > 0) return true;
        return false;
    }
    leader: Wolf | null = null;
    other: Pack | null = null;
    total: i32 = 0;

    @simulate count() {
        Beast.spawn({}); // expect: PTS0002
        for (const wolf of Wolf.findAll()) {
            this.total += wolf.hp; // expect: PTS0002
            this.total += wolf.howls;
        }
        if (this.other instanceof Wolf) this.total += 1; // expect: PTS0002
        // A call's entity handed twice: stored first, in a name the message picks (never the expression's own)
        if (this.leader !== null) this.lead()!.howl(); // expect: PTS0002
    }

    lead(): Wolf | null { return this.leader; }
}

/** Nothing under it gives fade a body, and its command calls it. */
export abstract class Ghost extends Simulated {
    abstract fade(): void;
    @command go(_sender?: Sender) {
        this.fade(); // expect: PTS0002
    }
}
