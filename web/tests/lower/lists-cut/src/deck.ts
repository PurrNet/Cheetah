// What `splice` takes out of a list, kept in a variable: one item, some of them, and all from a place on.
import { Events, on, Simulated, type i32 } from "@purrnet/cheetah";

type Card = { suit: i32; worth: i32 };

export class Deck extends Simulated {
    cards: Card[] = [];
    hand: Card[] = [];
    kept: Map<string, Card[]> = new Map();
    marks: i32[] = [4, 5, 6, 7];
    drawn: i32 = 0;
    said = "";

    roll(sides: i32): i32 { return this.drawn++ % sides; }

    @on(Events.Started) static start(): void { Deck.spawn({}); }

    @on(Events.Spawned) deal() {
        for (let i = 0; i < 6; i++) this.cards.push({ suit: i % 2, worth: i });
        const [card] = this.cards.splice(this.roll(this.cards.length), 1);
        if (card) this.hand.push(card);
        const more = this.cards.splice(
            -3,
            2,
        );
        this.hand.push(...more);
        this.kept.set("a", [{ suit: 3, worth: 1 }]);
        const [mine] = this.kept.get("a")!.splice(0, 1);
        if (mine) this.hand.push(mine);
        const last = this.marks.splice(this.marks.length - 1, 1)[0]!;
        const some = this.marks.splice(1, this.roll(4), 8, 9);
        const rest = this.marks.splice(2);
        this.said = `${last} ${some.join()} ${rest.join()}`;
    }
}
