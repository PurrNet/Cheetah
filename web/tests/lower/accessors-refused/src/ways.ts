// What can't be read as a method or a field of a getter, a setter or a # name: each says so at its line
import { Input, local, onChanged, Simulated, simulate, View, view, type f32, type i32 } from "@purrnet/cheetah";

export class Unit extends Simulated {
    n: i32 = 0; k: i32 = 0; el: HTMLElement | null = null; #id: i32 = 3;
    get hp(): i32 { return this.n; }
    set hp(to: i32) { this.n = to; }
    set only(to: i32) { this.n = to; }
    get just(): i32 { return this.n; }
    get grown(): i32 { this.n++; return this.n; }
    get box(): HTMLElement | null { return this.el; }
    get typeless() { return this.n as any; } // expect: PTS0001 includes: Add a return type: get typeless(): f32
    @local get marked(): boolean { return true; } // expect: PTS0002 includes: A getter can't have @local. Use a method.
    @view set shown(to: boolean) { this.el = null; } // expect: PTS0002 includes: A setter can't have @view. Use a method.

    @simulate types() { this.k = this.typeless; }
    @simulate given() { this.k = this.hp = 3; } // expect: PTS0002 includes: hp has a setter. Set it on a line of its own.
    @simulate asked() { if ((this.hp += 2) > 3) this.k = 1; } // expect: PTS0002 includes: hp has a setter. Set it on a line of its own.
    @simulate stepped() { this.k = this.hp++; } // expect: PTS0002 includes: hp has a setter. Set it on a line of its own.
    @simulate maybe() { this.k = this.hp ||= 3; } // expect: PTS0002 includes: hp has a setter. Set it on a line of its own.
    @simulate reads() { this.k = this.only; } // expect: PTS0002 includes: only can only be set. Add get only().
    @simulate adds() { this.only += 1; } // expect: PTS0002 includes: only can only be set. Add get only().
    @simulate apart() { const { only } = this; this.k = only; } // expect: PTS0002 includes: only can only be set. Add get only().
    @simulate sets() { this.just = 3; } // expect: PTS0010 includes: TypeScript says: Cannot assign to 'just' because it is a read-only property.
    @simulate pages() { this.k = this.box ? 1 : 2; } // expect: PTS0007 includes: Simulated code can't read box: it uses HTMLElement (ways.ts:11), which belongs to the page. Read it on the page and send it in the player's Input or a @command.
    @simulate has() { if (#id in this) this.k = 1; } // expect: PTS0002 includes: The match can't ask for #id. Use instanceof.
    @simulate views() { View(() => { this.el!.textContent = `${this.grown}`; this.hp = 3; }); } // expect: PTS0007 includes: View(() => ...) can't read grown: it changes n (ways.ts:10), which only the match can. Read it before View().
    @onChanged("hp") heard() { this.k = 1; } // expect: PTS0004 includes: @onChanged can't watch hp, it has a getter. Watch a field the getter reads.
    @view draw() {
        this.hp = 3; // expect: PTS0007 includes: draw, which runs on the page, can't set hp: it changes n (ways.ts:7), which only the match can. Set it in a @simulate, @on or @command method.
        this.el!.textContent = `${this.grown}`; // expect: PTS0007 includes: draw, which runs on the page, can't read grown: it changes n (ways.ts:10), which only the match can. Read it in a @simulate, @on or @command method.
    }
}

export class Crew extends Simulated {
    n: i32 = 0;
    get hp(): i32 { return this.n; }
    set hp(to: i32) { this.n = to; }
    get just(): i32 { return this.n; }
}
export class Boss extends Crew {
    get hp(): i32 { return 1; } // (Which hides the setter: nothing wrong until a line sets one)
    set just(to: i32) { this.n = to; }
}
export class Hides extends Simulated {
    unit: Crew | null = null; boss: Boss | null = null; k: i32 = 0;
    @simulate sets() { if (this.unit) this.unit.hp = 3; } // expect: PTS0002 includes: Boss has get hp but not set hp. Add it there.
    @simulate adds() { if (this.unit) this.unit.hp += 3; } // expect: PTS0002 includes: Boss has get hp but not set hp. Add it there.
    @simulate apart() { if (this.unit) [this.unit.hp, this.k] = [1, 2]; } // expect: PTS0002 includes: Boss has get hp but not set hp. Add it there.
    @simulate reads() { if (this.unit) this.k = this.unit.just; } // expect: PTS0002 includes: Boss has set just but not get just. Add it there.
    @simulate boss1() { if (this.boss) this.k = this.boss.just; } // expect: PTS0002 includes: just can only be set. Add get just().
    @simulate boss2() { if (this.boss) this.k = this.boss.hp; }
}

export abstract class Base extends Simulated { abstract hp: i32; abstract get mp(): i32; }
export class Under extends Base {
    get hp(): i32 { return 1; } // expect: PTS0002 includes: hp is a field in Base. Write abstract get hp() there.
    mp: i32 = 3; // expect: PTS0002 includes: mp is a getter in Base. Write get mp() here too.
}

interface Switch { on: boolean; tick(): void }
class Lever implements Switch { n: i32 = 0; get on(): boolean { return this.n > 0; } set on(to: boolean) { this.n = to ? 1 : 0; } tick(): void { this.n++; } }
class Button implements Switch { on: boolean = false; tick(): void { this.on = true; } }
class Slot { n: i32 = 0; get counted(): i32 { this.n++; return this.n; } }
export class Panel extends Simulated {
    one: Switch = new Lever(); slot = new Slot(); k: i32 = 0;
    @simulate go() { this.one.on = true; this.one = new Button(); } // expect: PTS0002 includes: on has a setter in Lever, and none in Button. Write it in each.
    @simulate counts() { this.k = this.slot.counted; } // expect: PTS0002 includes: Slot.counted is a getter that changes the Slot. Make it a method.
}

export class Keys extends Input { x: f32 = 0; get twice(): f32 { return this.x * 2; } sample() { this.x = 1; } } // expect: PTS0002 includes: An input can only have sample(devices: Devices). Remove twice.

/** The page's own class does all of it. */
export class Hud {
    #n = 0;
    set only(to: number) { this.#n = to; }
    set all(to: number) { this.#n = to; }
    get all(): number { return this.#n; }
    is(o: object): boolean { return #n in o; }
    go(unit: Unit): number {
        const a = this.all = 3;
        this.all ??= 4;
        unit.hp = 4; // expect: PTS0007 includes: The page can't set hp: it changes n (ways.ts:7), which only the match can. Set it in a @simulate, @on or @command method.
        return a + unit.grown + this.all++; // expect: PTS0007 includes: The page can't read grown: it changes n (ways.ts:10), which only the match can. Read it in a @simulate, @on or @command method.
    }
}
