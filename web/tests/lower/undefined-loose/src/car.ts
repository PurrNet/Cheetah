// In a project that isn't strict no type says null or undefined: which of the two a reference is where it names nothing comes
// from every line that sets it.
import { command, Events, on, Simulated, simulate, type i32, type Sender } from "@purrnet/cheetah";
import { Driver, Seat } from "./driver.js";

export interface Holder { driver: Driver; }

export class Car extends Simulated implements Holder {
    driver: Driver;                                  // undefined until somebody sits
    last: Driver = undefined;
    seats: Seat[] = [];
    near?: Seat;
    trips: i32 = 0;

    constructor(public owner_: Driver) {
        super();
    }

    @on(Events.Spawned) made() {
        for (let i = 0; i < 4; i++) this.seats.push(new Seat(this));
    }

    sit(driver: Driver) {
        if (this.driver !== undefined) return;
        this.driver = driver;
        driver.car = this;
    }

    leave() {
        this.last = this.driver;
        this.driver = undefined;
    }

    free(): Seat {
        for (const seat of this.seats) if (seat.taken === undefined) return seat;
    }

    first(): Seat { return this.seats.find(s => s.taken !== undefined); }

    @simulate drive() {
        if (undefined === this.driver || typeof this.driver.car == "undefined") return;
        this.trips++;
        let best: Seat;
        for (const seat of this.seats) if (best === undefined || seat.worth > best.worth) best = seat;
        if (best !== undefined) this.near = best;
        if (this.near !== undefined && this.free() !== undefined) this.near.taken = this.driver;
        const one = this.first();
        if (one === undefined || this.owner_ === undefined) this.leave();
    }

    @command honk(by: Seat, sender?: Sender) { if (by === undefined) this.trips = 0; }
}
