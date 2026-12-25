// Who joins: one word opens the door. On the host's page, and in Node beside the dedicated server.
import { AuthenticationResult, MatchAuthenticator } from "@purrnet/cheetah";

interface Ticket { word: string; name: string; numbers: number[] }

/** What this page says to be let in, and what it was asked as the host. */
export const door = { word: "open", name: "host", asked: [] as string[] };

export class DoorAuth extends MatchAuthenticator<Ticket> {
    async getClientPayload(): Promise<Ticket> {
        await new Promise(done => setTimeout(done, 50)); // As a store takes a moment to make one
        if (door.word === "none") throw new Error("The store isn't running: start it, then join.");
        return { word: door.word, name: door.name, numbers: [1, 2, 3] };
    }

    async validateClientPayload(ticket: Ticket): Promise<AuthenticationResult> {
        door.asked.push(ticket.word);
        if (import.meta.env.SSR) console.log(`asked about ${ticket.word}`); // A print of the game's isn't an answer
        await new Promise(done => setTimeout(done, 50));
        if (ticket.word === "crash") throw new Error("the store is down");
        return ticket.word === "open" && ticket.numbers.length === 3
            ? AuthenticationResult.accept(ticket.name) : AuthenticationResult.deny(`Not with “${ticket.word}”.`);
    }
}
