import { Events, on, simulate, Simulated, type i32 } from "@purrnet/cheetah";

/** One, that counts who came and who left. */
export class Book extends Simulated {
    joined: i32 = 0;
    left: i32 = 0;
    ticks: i32 = 0;

    @on(Events.Started) static start() { Book.spawn({}); }

    @on(Events.PlayerJoined) static came() {
        for (const book of Book.findAll()) book.joined += 1;
    }

    @on(Events.PlayerLeft) static went() {
        for (const book of Book.findAll()) book.left += 1;
    }

    @simulate step() { this.ticks += 1; }
}
