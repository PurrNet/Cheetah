import { simulate, Simulated } from "@purrnet/cheetah";

enum Unsupported {
    Label = "red", // expect: PTS0001
    Fraction = 0.5, // expect: PTS0001
    TooLarge = 2147483648, // expect: PTS0001
    Random = Math.random(), // expect: PTS0001
}

enum Suit { Hearts, Spades }

export class BadValues extends Simulated {
    value: Unsupported = Unsupported.Label;
    caption = "";
    suit = Suit.Hearts;

    @simulate step() {
        this.caption = `Player ${this.owner}`; // expect: PTS0002
        this.caption = Suit[this.suit]; // expect: PTS0002 includes: The match has no names of Suit, only its values. Write a switch that gives each one's text, or read Suit[...] in View(() => ...) or @view.
    }

    @simulate search() {
        rows: for (let i = 0; i < 3; i++) for (let j = 0; j < 3; j++) if (i * j > 1) break rows; // expect: PTS0002 includes: Labels aren't supported. Put the loops in a method of their own and leave them with return.
    }
}
