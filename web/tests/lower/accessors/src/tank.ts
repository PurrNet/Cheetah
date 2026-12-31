// Getters, setters and # names, which the match has as methods and as fields of its own.
import { Events, on, Simulated, simulate, View, view, type f32, type i32 } from "@purrnet/cheetah";
import { Button, Gun, Lever, type Switch } from "./gun.js";

export abstract class Unit extends Simulated {
    #hp: i32 = 10;
    static #made: i32 = 0;
    get hp(): i32 { return this.#hp; }
    set hp(to: i32) { this.#hp = Math.max(0, to); }
    get dead(): boolean { return this.#hp === 0; }
    abstract get label(): string;
    static get made(): i32 { return Unit.#made; }
    @on(Events.Started) static begin() { Tank.spawn(); }
    @on(Events.Spawned) counted() { Unit.#made++; }
    #heal(by: i32): void { this.hp += by; }
    rest() { this.#heal(2); }
}

export class Tank extends Unit {
    #hp: f32 = 1; // (Not the one above)
    gun = new Gun();
    lever: Switch = new Lever();
    foe: Tank | null = null;
    asked: i32 = 0;
    bar: HTMLElement | null = null;

    get label(): string { return "tank"; }
    get target(): Tank | null { return this.foe; }
    set target(to: Tank | null) { this.foe = to; }
    get next(): Tank | null { this.asked++; return this.foe; }
    override get hp(): i32 { return super.hp + 1; }
    override set hp(to: i32) { super.hp = to; this.#hp = 0.5; }
    set width(to: f32) { if (this.bar) this.bar.style.width = `${to}px`; }

    @simulate drive() {
        this.hp -= 1; this.hp++; this.hp ||= 5;
        if (this.target && !this.target.dead) this.target.hp -= this.gun.left;
        this.next!.hp += 2; this.target ??= this.next;
        this.gun.left--; this.gun.left = this.gun.empty ? 3 : this.gun.left;
        this.lever.on = !this.lever.on; if (this.lever.on) this.lever = new Button();
        const { hp, dead, target } = this; if (dead && target) target.hp = hp;
        View(() => { this.width = this.hp * 2 + this.#hp; });
        if (Unit.made > 3 && this.label === "tank") this.asked += this.target?.hp ?? 0;
    }

    @view draw() { const { hp } = this; this.width = hp; if (this.#hp > 0) this.width = this.#hp; }
}
