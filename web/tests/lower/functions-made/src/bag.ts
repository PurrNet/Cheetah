// Small functions a method makes and calls: read as methods of the class, given what they read of the variables around them
import { Events, on, simulate, Simulated, view, View, type f32, type i32 } from "@purrnet/cheetah";

type Slot = { id: i32; count: i32 };

export class Bag extends Simulated {
    @on(Events.Started) static start() { Bag.spawn({}); }

    slots: Slot[] = [{ id: 1, count: 2 }];
    grid: i32[] = [0, 1, 2, 3];
    width: i32 = 2;
    speed: f32 = 1.5;
    text = "";

    /** The page may call it, and has the function where it is. */
    free(at: i32): boolean {
        const isIn = (n: i32) => n >= 0 && n < this.grid.length;
        return isIn(at) && this.grid[at] === 0;
    }

    get share(): f32 {
        const by = (n: f32) => this.speed / n;
        return by(2);
    }

    static most(a: i32, b: i32): i32 {
        function pick(x: i32, y: i32) { return x > y ? x : y; }
        return pick(a, b);
    }

    @simulate step() {
        const width = this.width, size = 3, name = "n";
        const at = (x: number, y: number) => this.grid[y * width + x]!; // Whole, by what each call gives
        const inside = (x: number, y: number) => x >= 0 && y >= 0 && x < size && y < size;
        let sum = 0;
        for (let y = 0; y < 2; y++) {
            const row = () => y * width;
            if (inside(1, y)) sum += at(1, y) + row();
        }
        const add = ({ id, count }: Slot, more = 1): void => {
            // On several lines, with no semicolons
            if (id === 1) return
            this.text += `${name}${count + more}`
        };
        add(this.slots[0]!);
        add(this.slots[0]!, sum);
        const twice = (n: number) => n * 2, again = (n: number): number => n > 9 ? n : again(twice(n) + 1);
        this.speed = again(this.speed);
        const me = this, low = (n: i32, i: i32) => n < me.width + i;
        const count = (n: i32) => { me.speed += n; };
        this.grid = this.grid.filter(low); // Given by their names, as people write them
        this.grid.forEach(count);
        if (this.free(Bag.most(0, 1))) this.slots[0]!.count += 1;
        View(() => {
            const shown = (n: number) => n * 2;
            console.log(shown(2), this.free(0));
        });
    }

    @view shown() {
        const twice = (n: number) => n * 2;
        console.log(twice(this.speed), this.share);
    }
}
