import { Events, on, Simulated, type i32 } from "@purrnet/cheetah";
import { Car } from "./car.js";

export class Driver extends Simulated {
    car: Car;

    @on(Events.Started) static begin() {
        const driver = new Driver(), car = new Car(undefined);
        car.sit(driver);
    }
}

export class Seat extends Simulated {
    taken: Driver;
    worth: i32 = 1;

    constructor(public of: Car) {
        super();
        if (this.of !== undefined) this.worth = 2;
    }
}
