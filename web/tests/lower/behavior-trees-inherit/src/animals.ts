import { BehaviorStatus, BehaviorTree, Events, Simulated, on, simulate, type i32 } from "@purrnet/cheetah";

/** A tree of a class others are under: each step runs as the class of the entity has it, and so does what a step calls. */
export abstract class Animal extends Simulated {
    marches: i32 = 0;
    did: i32 = 0;
    rested: i32 = 0;
    called: i32 = 0;

    static readonly brain = BehaviorTree.sequence<Animal>(a => a.march(), a => a.rest(), a => a.call());

    @on(Events.Started)
    static start(): void {
        Dog.spawn({});
        Cat.spawn({});
        Kitten.spawn({});
        Hen.spawn({});
    }

    @simulate
    think(): void {
        Animal.brain.run(this);
    }

    march(): BehaviorStatus {
        this.marches += 1;
        this.act();
        return BehaviorStatus.Success;
    }

    act(): void {
        this.did = 1;
    }

    rest(): BehaviorStatus {
        this.rested = 1;
        return BehaviorStatus.Success;
    }

    abstract call(): BehaviorStatus;
}

export class Dog extends Animal {
    override call(): BehaviorStatus {
        this.called = 1;
        return BehaviorStatus.Success;
    }
}

export class Cat extends Animal {
    purrs: i32 = 0;

    /** Its own tree, of a step the class above has. */
    static readonly prowl = BehaviorTree.selector<Cat>(c => c.march());

    @simulate
    stalk(): void {
        Cat.prowl.run(this);
    }

    override act(): void {
        this.did = 2;
    }

    override call(): BehaviorStatus {
        this.called = 2;
        this.purrs += 1;
        return BehaviorStatus.Success;
    }
}

export class Kitten extends Cat {
    override rest(): BehaviorStatus {
        super.rest();
        this.rested += 2;
        return BehaviorStatus.Success;
    }
}

export class Hen extends Animal {
    override rest(): BehaviorStatus {
        this.rested = 4;
        return BehaviorStatus.Failure;
    }

    override call(): BehaviorStatus {
        this.called = 4;
        return BehaviorStatus.Success;
    }
}
