// Beside the ported game's own page: what web/tests/port_play.mjs asks it
import { Recorder } from "./recorder";

Object.assign(window, {
    ticks: () => Recorder.keys.length,
    seen: () => ({
        early: Recorder.early, keys: [...Recorder.keys], scores: [...Recorder.scores], taken: [...Recorder.taken],
        places: [Recorder.cars, Recorder.coins, Recorder.ghosts].map((all) => all.map(({ x, y, z }) => [x, y, z])),
    }),
});
