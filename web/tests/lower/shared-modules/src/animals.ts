import { Events, on, simulate, Simulated, Vec3, type i32 } from "@purrnet/cheetah";
import { Cooldown, Leash } from "./modules";

export class Dog extends Simulated {
    bark = new Cooldown();
    tricks: Cooldown[] = [];
    leash = new Leash();
    pulled: i32 = 0;
    barks: i32 = 0;

    @on(Events.Started) static started(): void {
        Dog.spawn({ position: Vec3.zero });
        Cat.spawn({ position: Vec3.zero });
    }

    @simulate step(): void {
        this.bark.tick();
        if (this.bark.use()) this.barks++;
        for (const trick of this.tricks) {
            trick.tick();
            if (trick.use()) this.barks++;
        }
        this.leash.tick(this);
    }
}

export class Cat extends Simulated {
    nap = new Cooldown();
    leash = new Leash();

    @simulate step(): void {
        this.nap.tick();
        if (this.nap.use()) this.leash.tick(this);
    }
}
