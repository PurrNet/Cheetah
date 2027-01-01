#!/usr/bin/env node
// purr-port: a page's classes made simulated, each change shown before anything is written. `purr port src/player.ts` runs this one,
// the project's own, so what it says is what the project's build says.

import { main } from "../dist/port/cli.js";

process.exitCode = main(process.argv.slice(2));
