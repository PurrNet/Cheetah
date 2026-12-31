import { Input, Match, simulate, Simulated, View, type Devices, type f32, type i32 } from "@purrnet/cheetah";

type Stat = { hp: i32; name: string };

export class Aim extends Input {
    fire = false;

    sample(devices: Devices) {
        const down = () => devices.mouse.left.pressed; // expect: PTS0002 includes: An input can't have functions like down. Write its lines in sample.
        this.fire = down();
    }
}

export class Hero extends Simulated {
    n: f32 = 0;
    list: i32[] = [];
    stat: Stat = { hp: 1, name: "" };

    @simulate shape() {
        const later = async (x: number) => { await Match.nextTick(); }; // expect: PTS0002 includes: later can't wait here. Make it an async method.
        later(1);
        const same = <T>(x: T) => x; // expect: PTS0002 includes: same can't have type parameters here. Make it a method.
        this.n = same(1);
        let changed = (x: number) => x; // expect: PTS0002 includes: changed may be another function later. Use const changed.
        this.n = changed(1);
        const beside = (x: number) => x, g = 3; // expect: PTS0002 includes: Declare beside on a line of its own. Other variables go on the next.
        this.n = beside(g);
        const all = (...x: number[]) => x.length; // expect: PTS0002 includes: all can't take ...x. Give it a list.
        this.n = all(1, 2);
        const typed: (x: number) => number = x => x + 1; // expect: PTS0002 includes: Give x a type, like x: f32.
        this.n = typed(1);
        const own = function (this: Hero) { return this.n; }; // expect: PTS0002 includes: this isn't the object in own. Write const own = (...) => { ... }.
        this.n = own.call(this);
        const made = (x: number) => ({ hp: x, name: "" }); // expect: PTS0002 includes: Give made a return type, like (): f32 => ...
        this.n = made(1).hp;
        const at = (i: number) => this.list[i]; // expect: PTS0002 includes: at may give undefined. Say so in its type, like (): number | undefined => ...
        if (at(3) === undefined) this.n = 1;
    }

    @simulate around() {
        let sum = 0;
        const add = (n: number) => { sum += n; }; // expect: PTS0002 includes: add sets sum, a variable outside it. Return the new value: sum = add(...).
        add(1);
        const some: i32[] = [];
        const put = (n: i32) => { some.push(n); }; // expect: PTS0002 includes: put changes some, a variable outside it. Make some a field.
        put(1);
        const { stat } = this;
        const hit = () => { stat.hp -= 1; }; // expect: PTS0002 includes: hit changes stat, a variable outside it. Change this.stat itself.
        hit();
        const nested = (x: number) => {
            let k = x;
            const up = () => { k += 1; }; // expect: PTS0002 includes: up sets k, a variable outside it. Return the new value: k = up(...).
            up();
            return k;
        };
        this.n = nested(1);
    }

    @simulate used() {
        const big = (n: i32) => n > 1;
        const some = this.list.filter(big).length; // expect: PTS0002 // expect: PTS0002 includes: big can't be given to another function. Write x => big(x).
        const one = () => 1;
        const other = one; // expect: PTS0002 includes: one can only be called here. Make it a method.
        const page = (x: number) => { View(() => console.log(x)); }; // expect: PTS0002 includes: A View can't be in page. Make page a method.
        page(1);
        const twice = (x: number) => x * 2;
        View(() => console.log(twice(1))); // expect: PTS0002 includes: A View can't call twice. Make it a method.
        let w = this.n;
        const wide = (n: number) => n * w;
        this.n = wide(w = 5); // expect: PTS0002 includes: wide reads w, which this line sets first. Set it on a line before.
        const high = this.n;
        const over = (n: number) => n > high;
        if (this.n > 1) {
            const high = 3;
            if (over(high)) this.n = 0; // expect: PTS0002 includes: over reads high, and another high is here. Rename one.
        }
        const pick = { hp: 1, name: "" }; // expect: PTS0001
        const read = () => pick.hp;
        this.n = read();
    }
}
