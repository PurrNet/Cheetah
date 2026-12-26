<!-- Written by the framework's docs tool from its shared page match-result.md: edit that page and write it again, not this file. -->

# Finishing a match and its result

A match says what it came to in its **result**: who won, the scores, the laps. Simulated code fills it in as the match
goes on and then finishes the match. Once it's over every machine can still read the result, so a winner screen shows
the same thing everywhere.

Mark one static with `@matchResult`. It's a type of your own, with whatever your game needs.

```ts
import { Match, MatchEvent, matchResult, noPlayer, on, Simulated, type i32, type PlayerID } from "@purrnet/cheetah";

export type RaceResult = { winner: PlayerID; laps: Map<PlayerID, i32> };

export class LapDone extends MatchEvent { }                  // your finish line sends it to the racer

export class Racer extends Simulated {
    @matchResult static result: RaceResult = { winner: noPlayer, laps: new Map() };

    lap: i32 = 0;

    @on(LapDone) countLap() {
        this.lap++;
        Racer.result.laps.set(this.owner, this.lap);         // the standings, as the match goes on
        if (this.lap < 3 || Racer.result.winner !== noPlayer) return;
        Racer.result.winner = this.owner;
        Match.finish();                                      // this tick is the match's last
    }
}
```

- **It's the match's own state.** It's predicted, corrected and the same on every machine, like any simulated field.
- **Set it in any tick.** What it holds as the last tick ends is the final result.
- **A match that never finishes** keeps the standings it had: the host left, or the room closed.
- **A game has one result.** Put everything in it that means something once the match is over: players, numbers, text,
  enums, and lists and maps of them. An object of the match is gone by then, so storing one is refused. Store its player.
- **Store facts, not rewards.** Who placed where is the match's to say. How many coins that gives is your backend's.

## The winner screen

Code outside the simulation reads the result during the match and after it, until this machine's next match starts.

```ts
import { noPlayer } from "@purrnet/cheetah";
import { Racer } from "./racer.js";

// Call it each frame, after sim.frame()
export function showWinner(line: HTMLElement) {
    const winner = Racer.result.winner;
    line.hidden = winner === noPlayer;
    line.textContent = `Player ${winner} wins`;
}
```

During the match a machine reads what it predicts, so a very close finish can show one winner for a moment and then the other.
Once the match is over the result doesn't change.

## The last tick

Finishing marks the current tick as the match's last. The rest of the tick still runs: later code can still count a
score or change the winner, and finishing again in that tick does nothing more. If a correction undoes a predicted finish,
the match goes on.

- **The match ends for everyone**, the host too, with the disconnect reason `Ended`.
- **Every player gets the last tick first.** With players on other machines, the host waits until each has it, a second
  at the most. A player who lost the connection before that keeps the result as they last had it.
- **For a rematch in the same session**, don't finish. Set a flag that the round is over, stop taking gameplay input and
  keep the match running while the players look at the result. Finish when you're ready to close the session.
- **Before you grant competitive rewards**, check the result yourself. A player who hosts runs the match on their own
  machine. A Consensus match can be [checked on your own server](ranked-matches.md).
- A game split across [shards](settings.md) can't finish a match this way.
