import { simulate, Simulated, type i32 } from "@purrnet/cheetah";

// One object in two places: TypeScript has the same one in both, and the match keeps one in each. Refused where code
// changes one of them, with how to copy each. What each comes to beside TypeScript itself, and what isn't refused, is
// tests/same_answers/cases/typescript/sharing.txt.

type Slot = { id: i32; count: i32 };
type Bag = { n: i32; items: i32[] };
class Card { cost: i32 = 1; raise(): void { this.cost += 1; } }

export class Shelf extends Simulated {
    slots: Slot[] = [];
    low: Slot[] = [];
    bag: Bag = { n: 0, items: [] };
    bags: Bag[] = [];
    cards: Map<i32, Card> = new Map<i32, Card>();
    hand: Map<i32, Card> = new Map<i32, Card>();

    few(): Slot[] { return this.slots.filter(s => s.count < 2); }
    keep(all: Slot[]) { this.low = [...all]; }

    @simulate changes() {
        this.slots[0]!.count += 1;
        this.bag.items.push(1);
        this.cards.get(1)!.raise();
    }

    @simulate stored() {
        this.low = [...this.slots]; // expect: PTS0002 includes: Copy each one: this.slots.map(c => ({ ...c }))
        this.low = this.slots.filter(s => s.count < 2); // expect: PTS0002 includes: this.low gets a copy of each Slot in this.slots here
        this.low = this.few(); // expect: PTS0002 includes: make Slot a Simulated class
        this.keep(this.slots); // expect: PTS0002 includes: this.slots
        this.bags.push({ ...this.bag }); // expect: PTS0002 includes: { n: this.bag.n, items: [...this.bag.items] }
        this.hand = new Map(this.cards); // expect: PTS0002 includes: for (const [key, c] of this.cards) this.hand.set(key, new Card(...));
    }

    // Not refused: each copied, back in its own place, taken out of the old one
    @simulate taken() {
        this.low = this.slots.map(s => ({ ...s }));
        this.slots = this.slots.filter(s => s.count > 0);
        this.bags.push({ n: this.bag.n, items: [...this.bag.items] });
        this.low = [...this.slots];
        this.slots = [];
    }
}
