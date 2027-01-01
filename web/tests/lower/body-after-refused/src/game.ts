import { Simulated, command, on, simulate, Events, type i32 } from "@purrnet/cheetah";

interface Cursors { left: { isDown: boolean } }

// A method whose parameter is refused is read all the same, for what else has to change in it. Nothing is said of the parameter's uses.
export class Car extends Simulated {
    speed = 0;
    n: i32 = 0;
    el: HTMLElement | null = null;
    @simulate update(keys: Record<string, boolean>, cursors: Cursors) { // expect: PTS0001 PTS0004 // expect: PTS0004 includes: @simulate can't take cursors
        if (keys["KeyW"]) {
            this.speed += 1;
            this.el!.textContent = "on"; // expect: PTS0002 includes: update can't use el
        } else this.el = null; // expect: PTS0002 includes: update can't use el
        if (cursors.left.isDown) this.n = 1.5; // expect: PTS0005 includes: 1.5 may be a fraction
        this.el = document.body; // expect: PTS0002 includes: update can't use el
        const held = keys["KeyS"];
        if (held) this.speed = 3;
        this.push(keys);
        this.move(this.speed);
    }
    push(keys: Record<string, boolean>) { // expect: PTS0001 includes: Record<string, boolean> isn't supported in simulated code. Use Map<K, V>.
        this.el = null; // expect: PTS0003 includes: push uses el, which belongs to the page
        if (keys["KeyS"]) this.speed -= 1;
    }
    move(by: number) { this.speed += by; }
    // (One that's a number is known, and so is what comes of it)
    @simulate tick(dt: number) { // expect: PTS0004 includes: @simulate can't take dt: a number.
        this.speed += dt;
        this.n = 0.5; // expect: PTS0005 includes: 0.5 may be a fraction
    }
    @on(Events.Spawned) began(what: Cursors) { // expect: PTS0004 PTS0010 // expect: PTS0004 includes: @on can't take what
        this.n = 2.5; // expect: PTS0005 includes: 2.5 may be a fraction
    }
}

// Each line of a branch and of a loop is said, and so is what's under an `if` whose own line is refused
export class Van extends Simulated {
    n: i32 = 0;
    xs: i32[] = [];
    el: HTMLElement | null = null;
    @simulate update() {
        if (this.n > 1) {
            this.n = 1.5; // expect: PTS0005 includes: 1.5 may be a fraction
            this.el = null; // expect: PTS0002 includes: update can't use el
        }
        for (const x of this.xs) {
            this.n = 2.5; // expect: PTS0005 includes: 2.5 may be a fraction
            this.n = x + 0.5; // expect: PTS0005 includes: x + 0.5 may be a fraction
        }
        if (this.el) { // expect: PTS0002 includes: update can't use el
            this.n = 3.5; // expect: PTS0005 includes: 3.5 may be a fraction
        }
        while (this.el) this.n = 4.5; // expect: PTS0002 PTS0005 // expect: PTS0005 includes: 4.5 may be a fraction
        for (const c of this.el!.children) { // expect: PTS0002 includes: update can't use el
            c.remove();
            this.n = 5.5; // expect: PTS0005 includes: 5.5 may be a fraction
        }
        switch (this.el) { // expect: PTS0002 includes: update can't use el
            case null: this.n = 6.5; break; // expect: PTS0005 includes: 6.5 may be a fraction
        }
    }
}

export class Gate extends Simulated {
    n: i32 = 0;
    el: HTMLElement | null = null;
    @simulate open(cars: Car[]) { // expect: PTS0004 includes: @simulate can't take cars: a list of Cars. Loop over Car.findAll() instead.
        for (const car of cars) this.n += car.n;
        for (const child of this.el!.children) if (child.id) this.n++; // expect: PTS0002 includes: open can't use el
    }
}
