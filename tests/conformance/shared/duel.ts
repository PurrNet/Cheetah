import { simulate, Simulated, type i32 } from "@purrnet/cheetah";

export class Duel extends Simulated {
    stats: Combat.Stats = new Combat.Stats();
    stance: Combat.Stance = Combat.Stance.Guard;
    turn: i32 = 0;
    mark: Combat.Rules.Mark = new Combat.Rules.Mark();
    reach: i32 = 0;
    latest: i32 = 0;

    @simulate
    Tick() {
        this.turn += 1;
        this.stance = Combat.Stance.Strike;
        if (this.turn % 4 === 0) this.stance = Combat.Stance.Guard;
        this.stats = Combat.advance(this.stats, this.stance, this.turn);
        this.latest = this.stats.hits.length * 100 + this.stats.hits[this.stats.hits.length - 1]!;
        if (this.turn === 1) this.mark = Combat.Rules.start();
        this.mark = Combat.Rules.place(this.mark, { x: this.turn, y: 1 }, this.turn);
        this.reach = this.mark.cell.x + this.mark.cell.y * 10 + Math.trunc(this.mark.weights.w * 4);
        if (this.mark.zone === Combat.Rules.Zone.Near) this.reach += 10000;
    }
}
