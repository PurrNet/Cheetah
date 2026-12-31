// Classes of one family whose own `kind` is one of the constructor's: the match says which class each is by another name
import { Events, on, simulate, Simulated, type i32 } from "@purrnet/cheetah";

enum Kind { Attack, Skill }

abstract class Card {
    constructor(public kind: Kind, public cost: i32) {}
    abstract worth(): i32;
}

class Strike extends Card {
    constructor() { super(Kind.Attack, 1); }
    worth(): i32 { return 6; }
}

class Defend extends Card {
    constructor() { super(Kind.Skill, 2); }
    worth(): i32 { return 5; }
}

export class Hero extends Simulated {
    hand: Card[] = [];
    hits: i32 = 0;

    @on(Events.Started)
    static begin(): void {
        const hero = Hero.spawn({});
        hero.hand.push(new Strike());
        hero.hand.push(new Defend());
    }

    @simulate
    play(): void {
        this.hits = 0;
        for (const card of this.hand) if (card.kind === Kind.Attack) this.hits += card.worth() * card.cost;
    }
}
