// With prediction: "delay" nothing is predicted, so no machine asks.
import { Events, noPlayer, on, shouldPredict, Simulated, type PlayerID } from "@purrnet/cheetah";

export class Enemy extends Simulated {
    target: PlayerID = noPlayer;
    @shouldPredict chasesMe(player: PlayerID): boolean { return this.target === player; } // expect: PTS0004 includes: Enemy.chasesMe is never asked: prediction: "delay" predicts nothing.
    @on(Events.PlayerJoined) static join(e: Events.PlayerJoined) { Enemy.spawn({ target: e.player }); }
}
