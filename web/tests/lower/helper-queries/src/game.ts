import { defineEntity, Events, on, simulate, Simulated, type i32 } from "@purrnet/cheetah";

export class Gem extends Simulated {
    worth: i32 = 1;
}

export const Prize = defineEntity({ gem: Gem });

export class Score extends Simulated {
    points: i32 = 0;

    @on(Events.Started) static start() {
        Score.spawn();
        Gem.spawn();
        Prize.spawn({});
    }

    @simulate tally() { this.points = this.total(); }

    total(): i32 {
        let sum: i32 = Score.basePoints();
        for (const prize of Prize.findAll()) sum += 1;
        return sum;
    }

    static basePoints(): i32 {
        let sum: i32 = 0;
        for (const gem of Gem.findAll()) sum += gem.worth;
        return sum;
    }
}
