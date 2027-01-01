// Lines the lowering reads as others: what it says and what the page's bundle cuts are of the file as it's written.
import { command, Events, Input, on, simulate, Simulated, View, view, type Devices, type f32, type i32, type Sender } from "@purrnet/cheetah";

interface Item { id: i32; weight: f32 }
interface Gun extends Item { shots: i32 }
type Aimed = Gun & { spread: f32; tag?: string };

export class Keys extends Input {
    move: f32 = 0;
    fire = false;
    sample(d: Devices) { this.fire = d.keyboard.space.pressed; }
}

export class Squad extends Simulated {
    guns: Gun[] = [];
    aimed: Aimed = { id: 1, weight: 2, shots: 6, spread: 0.5 };
    heavy: Item = { id: 0, weight: 0 };
    total: f32 = 0;

    @on(Events.Started) static open() { Squad.spawn({}); }

    @on(Events.Spawned) begin() {
        const { shots, spread, tag = "none" } = this.aimed; this.total = shots * spread + tag.length;
        this.guns.push({ ...this.aimed, shots: 1 });
        this.heavy = { ...this.aimed };
    }

    @simulate aim({ move, fire }: Keys) {
        this.guns
            .forEach((gun, i) => {
                if (!fire) return;
                gun.weight += move * i;
            });
        const [first, last] = [this.guns[0]!.weight, this.guns[this.guns.length - 1]!.weight];
        [this.heavy.weight, this.total] = [this.total, first + last];
        ({ most: this.total, weight: this.heavy.weight } = { most: Math.max(first, last), weight: this.total });
        View(() => { [this.total].forEach(total => console.log(total)); });
    }

    @command drop({ id, weight }: Item, by: i32, sender?: Sender) { if (id === by) this.total -= weight; }

    @view show() {
        const { total } = this;
        this.guns.forEach(({ id }) => console.log(id, total));
    }

    heaviest(): f32 { return Math.max(0, ...this.guns.map(({ weight }) => weight)); }
}
