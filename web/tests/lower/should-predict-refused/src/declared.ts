// What a @shouldPredict method is: on a simulated class, asked at once for one player, and true or false.
import {
    after, command, Events, Input, local, MatchEvent, noPlayer, on, shouldPredict, simulate, Simulated, view, worker,
    type f32, type i32, type PlayerID, type Sender,
} from "@purrnet/cheetah";

class Move extends Input { x: f32 = 0; }

class Told extends MatchEvent {
    @shouldPredict asked(player: PlayerID): boolean { return true; } // expect: PTS0008 includes: Event Told can only have fields.
}

class Plain {
    target: PlayerID = noPlayer;
    @shouldPredict asked(player: PlayerID): boolean { return this.target === player; } // expect: PTS0004 includes: Plain doesn't extend Simulated, so @shouldPredict does nothing here. Move asked to a class that does.
}

abstract class Prop extends Simulated {
    @shouldPredict abstract mine(player: PlayerID): boolean; // expect: PTS0004 includes: Remove the decorator from abstract mine. Mark the methods that implement it in subclasses.
}

export class Crate extends Prop {
    target: PlayerID = noPlayer;
    mine(player: PlayerID): boolean { return this.target === player; }

    @shouldPredict counted(player: PlayerID): i32 { return 1; } // expect: PTS0004 includes: A @shouldPredict method must return a boolean. Give true where the player's machine predicts it: counted(player: PlayerID): boolean
    @shouldPredict nothing(player: PlayerID) { } // expect: PTS0004 includes: must return a boolean
    @shouldPredict maybe(player: PlayerID): boolean | null { return null; } // expect: PTS0004 includes: must return a boolean
    @shouldPredict later(player: PlayerID): Promise<boolean> { return Promise.resolve(true); } // expect: PTS0004 includes: must return a boolean
    @shouldPredict async waited(player: PlayerID): Promise<boolean> { return true; } // expect: PTS0004 includes: A @shouldPredict method can't be async: it's asked at once. Remove async from waited.
    @shouldPredict *given(player: PlayerID): Generator<boolean> { yield true; } // expect: PTS0004 includes: A @shouldPredict method can't be a generator: it's asked at once. Remove the * from given.

    @shouldPredict nobody(): boolean { return true; } // expect: PTS0004 includes: nobody doesn't take the player whose machine asks. Write nobody(player: PlayerID).
    @shouldPredict two(player: PlayerID, other: PlayerID): boolean { return player === other; } // expect: PTS0004 includes: two takes two players. Keep one: the player whose machine asks.
    @shouldPredict far(player: PlayerID, range: f32): boolean { return this.position.x < range; } // expect: PTS0004 includes: @shouldPredict can't take range: a number. Take the player, player: PlayerID, and read the rest from the match.
    @shouldPredict none(player: PlayerID | null): boolean { return player === null; } // expect: PTS0004 includes: Write player: PlayerID, as there is always a player who asks.
    @shouldPredict left(player?: PlayerID): boolean { return true; } // expect: PTS0002 includes: Remove the ? from player.
    @shouldPredict sent(player: Sender): boolean { return true; } // expect: PTS0004 includes: Only a @command has a Sender. Use PlayerID for player: the player whose machine asks.
    @shouldPredict moved(player: PlayerID, move: Move): boolean { return move.x > 0; } // expect: PTS0004 includes: Only @simulate can read owner input
    @shouldPredict named(purrWho: PlayerID): boolean { return true; } // expect: PTS0006 includes: Rename purrWho.
    @shouldPredict static any(player: PlayerID): boolean { return true; } // expect: PTS0004 includes: Static any needs a component to select entities. Add a parameter like state: Crate.

    @shouldPredict get getter(): boolean { return true; } // expect: PTS0002 includes: A getter can't have @shouldPredict. Use a method.
    @simulate @shouldPredict ticked(player: PlayerID): boolean { return true; } // expect: PTS0004 includes: ticked has two roles. Keep either @simulate or @shouldPredict.
    @shouldPredict @view drawn(player: PlayerID): boolean { return true; } // expect: PTS0004 includes: Keep either @shouldPredict or @view.
    @shouldPredict @local here(player: PlayerID): boolean { return true; } // expect: PTS0004 includes: Keep either @shouldPredict or @local.
    @shouldPredict @command asks(player: PlayerID): boolean { return true; } // expect: PTS0004 includes: Keep either @shouldPredict or @command.
    @shouldPredict @worker worked(player: PlayerID): boolean { return true; } // expect: PTS0004 includes: Keep either @shouldPredict or @worker.
    @shouldPredict @on(Events.Spawned) heard(player: PlayerID): boolean { return true; } // expect: PTS0004 PTS0010
    @simulate tick() { }
    @after(() => Crate.prototype.tick) @shouldPredict ordered(player: PlayerID): boolean { return true; } // expect: PTS0004 includes: @after only works on @simulate methods

    @on(Events.PlayerJoined) static join(e: Events.PlayerJoined) { Crate.spawn({ target: e.player }); }
}

export class Heavy extends Crate {
    @simulate mine(player: PlayerID): boolean { return true; } // expect: PTS0004 includes: Remove the decorator from mine. It overrides
}
