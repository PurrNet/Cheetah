// Classes under classes in the page test (web/tests/typescript.mjs): which body runs is
// picked by the entity's class, and the page reads a Dog as a Dog wherever it asks for Pets.
import { command, Events, local, on, simulate, Simulated, view, View, viewCall, type i32, type Sender } from "@purrnet/cheetah";
import type { Object3D } from "three";

/** What this machine heard and showed of the pets, which the page checks (main.ts). */
export const petSeen = {
    /** Pet's @on(Events.Shown) @local, and Dog's override of it. */
    petShown: 0,
    dogShown: 0,
    /** Pet's @view, run for each pet's object. */
    viewed: new Set<Pet>(),
    /** A View of Pet's hurt, run for a Cat and through Dog's super.hurt. */
    hurts: [] as { pet: Pet; left: number }[],
    /** Pet's @viewCall yelp, and Dog's override of it: which body played for which pet. */
    yelps: [] as { pet: Pet; left: number; as: string }[],
};

export abstract class Pet extends Simulated {
    hp: i32 = 100;
    ticks: i32 = 0;
    /** Which body ran its tick: a Cat's 1, a Dog's 2, a Puppy's 23 (a Dog's through super, then its own). */
    ran: i32 = 0;
    friend: Pet | null = null;
    /** Its friend's barks, where its friend is a Dog. */
    sawDog: i32 = -1;
    static made: i32 = 0;

    /** One system for the Cats and one for the Dogs, each calling its own kind; a Puppy's own override. */
    @simulate live() {
        this.ticks += 1;
        this.ran = this.kind();
        const friend = this.friend;
        if (friend instanceof Dog) this.sawDog = friend.barks;
        if (friend !== null && this.ticks === 5) friend.hurt(10); // Pet's hurt for a Cat, Dog's for a Dog
    }

    abstract kind(): i32;

    hurt(by: i32) {
        this.hp -= by;
        const left = this.hp;
        View(() => { petSeen.hurts.push({ pet: this, left }); });
        this.yelp(left);
    }

    /** A View with a name: played on the pet's own object, a Dog's by Dog's override. */
    @viewCall yelp(left: i32) {
        petSeen.yelps.push({ pet: this, left, as: "pet" });
    }

    /** A command of the class above, sent for any pet. */
    @command pat(sender?: Sender) {
        if (sender !== this.owner) this.hp += 1;
    }

    @on(Events.Shown) @local petShown() { petSeen.petShown += 1; }

    @view looked(model: Object3D) {
        petSeen.viewed.add(this);
        model.userData.ran = this.ran;
    }

    @on(Events.Started) static start() {
        const cat = Cat.spawn({});
        const dog = Dog.spawn({ friend: cat });
        Puppy.spawn({ friend: dog, hp: 50 });
        Pet.made = 3;
    }
}

export class Cat extends Pet {
    kind(): i32 { return 1; }
}

export class Dog extends Pet {
    barks: i32 = 0;

    kind(): i32 { return 2; }

    override hurt(by: i32) {
        super.hurt(by * 2);
        this.barks += 1;
    }

    /** Heard for Dogs and Puppies in place of Pet's. */
    override petShown() { petSeen.dogShown += 1; }

    override yelp(left: i32) {
        petSeen.yelps.push({ pet: this, left, as: "dog" });
    }
}

export class Puppy extends Dog {
    override live() {
        super.live();
        this.ran = this.ran * 10 + 3;
    }
}
