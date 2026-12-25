#!/usr/bin/env node
// purr-consensus: a match's result from the command line, for a server in any language, and the replay files it needs.
import { existsSync, mkdirSync, writeFileSync } from "node:fs";
import { join } from "node:path";
import { ConsensusServer } from "../dist/index.js";

const usage = `purr-consensus: what a Consensus match came to, run again on this machine

  purr-consensus check <match> [--replays <folder>]
      Prints the checked match as JSON. Exit code 0 once it's checked, whatever came of it, and 3 while it can't be:
      it isn't there, or it's still being played.

  purr-consensus add <match> [--replays <folder>]
      Saves the replay file of a match's build in the folder, which makes that build one you accept. Do it for each
      build you release, from a match you played yourself.

A match is its ID, the name you made it with, or its room. The folder is replays when left out. PURRNET_SECRET_KEY is the project's secret key (sk_).`;

const args = process.argv.slice(2), at = args.indexOf("--replays");
const replays = at < 0 ? "replays" : args.splice(at, 2)[1];
const [command, which] = args;
const stop = (code, text) => {
    console.error(text);
    process.exit(code);
};

if (command === "help" || command === "--help") {
    console.log(usage);
    process.exit(0);
}
if (!["check", "add"].includes(command) || !which || args.length !== 2 || !replays) stop(2, usage);
if (!process.env.PURRNET_SECRET_KEY) stop(2, "Set PURRNET_SECRET_KEY to the project's secret key (sk_), from its API keys page on purrnet.dev.");

try {
    const site = process.env.PURRNET_SITE;
    const server = new ConsensusServer({ secretKey: process.env.PURRNET_SECRET_KEY, replays, ...(site && { site }) });
    const match = await server.match(which) ?? await server.named(which) ?? (await server.ofRoom(which))[0];
    if (!match) stop(3, `The project has no match ${which}.`);
    if (command === "add") {
        const file = join(replays, `${match.build}.prw`), bytes = await server.replayFile(match);
        if (existsSync(file)) stop(0, `${file} is there already.`);
        if (!bytes) stop(1, "purrnet.dev has no replay file of that match's build. Build the game again with its project linked, or make one with purr replay.");
        mkdirSync(replays, { recursive: true });
        writeFileSync(file, bytes);
        console.log(file);
    } else {
        if (match.status !== "ended") stop(3, `Match ${match.id} has nothing to check: it's ${match.status}.`);
        console.log(JSON.stringify(await server.check(match), null, 2));
    }
} catch (error) {
    stop(1, error.message);
}
