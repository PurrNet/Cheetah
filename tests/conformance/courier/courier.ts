import { simulate, Simulated, type i32 } from "@purrnet/cheetah";

export class Courier extends Simulated {
    age: i32 = 0;
    distance: i32 = 0;
    speed: i32 = 0;
    cargo: i32 = 0;
    score: i32 = 0;
    lap: i32 = 0;
    boost: i32 = 0;
    spent: i32 = 0;
    digest: i32 = 0;

    @simulate
    Tick() {
        if (this.age >= 1200) return;
        this.age += 1;
        const goal: i32 = 80 + (this.lap % 3) * 20;
        if (this.cargo === 0) this.speed += 1;
        else this.speed -= 1;
        if (this.speed > 4) this.speed = 4;
        if (this.speed < -4) this.speed = -4;
        if (this.age >= 240 && this.boost === 1 && this.cargo === 0 && this.spent === 0) {
            this.speed = 12;
            this.spent = 1;
        }
        this.distance += this.speed;
        if (this.distance >= goal) {
            this.distance = goal;
            this.speed = 0;
            this.cargo = 1 + this.lap % 3;
        }
        if (this.distance <= 0 && this.cargo > 0) {
            this.distance = 0;
            this.speed = 0;
            this.score += this.cargo;
            this.cargo = 0;
            this.lap += 1;
        }
        this.digest = this.digest * 31 + this.distance + this.cargo * 128 + this.score * 512;
    }
}
