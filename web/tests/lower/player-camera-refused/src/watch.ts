// PlayerCamera.of where the match's inputs aren't: a method a @simulate method calls, an input's sample, an async
// handler; and a member a PlayerCamera hasn't.
import { Events, Input, Match, noPlayer, on, PlayerCamera, simulate, Simulated, Vec3, type Devices, type PlayerID } from "@purrnet/cheetah";

export class Controls extends Input {
    eye = Vec3.zero;

    sample(_devices: Devices) {
        this.eye = PlayerCamera.of(1 as PlayerID).position; // expect: PTS0002
    }
}

export class Watcher extends Simulated {
    watching: PlayerID = noPlayer;
    eye = Vec3.zero;

    eyeOf(player: PlayerID): Vec3 {
        return PlayerCamera.of(player).position; // expect: PTS0002
    }

    @simulate look() {
        this.eye = this.eyeOf(this.watching);
        this.eye = (PlayerCamera.of(this.watching) as any).rotation; // expect: PTS0002
    }

    @on(Events.PlayerJoined) static async join(joined: Events.PlayerJoined) {
        await Match.nextTick();
        Watcher.spawn({ watching: joined.player, eye: PlayerCamera.of(joined.player).position }); // expect: PTS0002
    }
}
