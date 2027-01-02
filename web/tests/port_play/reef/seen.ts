// Beside the ported game's own page: what web/tests/port_play.mjs asks it
import { Eel } from "./eel";
import { Fish } from "./fish";
import { page } from "./main";
import { Crate, Recorder } from "./recorder";
import type { Reef } from "./reef";

/** What each frame showed: this player's fish, and the age and the place of each eel and each crate. */
const frames: { mine: number; eels: number[][]; crates: number[][] }[] = [];
const sim = () => (page.scene.getScene("reef") as Reef).sim;
page.events.on("poststep", () => {
    const mine = sim()?.entities(Fish).find((fish) => fish.isOwner);
    if (!mine || sim()!.entities(Crate).length < 2) return;
    frames.push({
        mine: mine.position.x,
        eels: sim()!.entities(Eel).map(({ age, position }) => [age, position.x]),
        crates: sim()!.entities(Crate).map((crate) => [crate.isFar ? 1 : 0, crate.age, crate.position.x, crate.position.y]),
    });
});

const points = (all: readonly { x: number; y: number }[]) => all.map(({ x, y }) => [x, y]);
Object.assign(window, {
    ticks: () => Recorder.keys.length,
    room: () => sim()?.status.room,
    crates: () => Crate.far.length,
    seen: () => ({
        keys: [...Recorder.keys], scores: [...Recorder.scores], taken: [...Recorder.taken], turns: [...Recorder.turns],
        places: [Recorder.fish, Recorder.pearls, Recorder.eels, Recorder.crab].map(points), crates: [Crate.near, Crate.far].map(points),
    }),
    frames: () => frames,
    score: () => (page.scene.getScene("reef").children.list.find((one) => one.type === "Text") as Phaser.GameObjects.Text).text,
});
