#!/usr/bin/env node
// purr-server: build and run a native headless dedicated server for a PurrNet Web project.

import { buildDedicatedServer, spawnDedicatedServer } from "../dist/server.js";

const HELP = `purr-server: build and run a native dedicated server for a PurrNet Web game

Usage:
  purr-server build [options]
  purr-server run [options]

Build and run read title, pixels, tickRate, maxPlayers, timeout, maxRewind, prediction,
predictionRange, earlyInputs, hostMigration, propagateOwnership and authenticator from purr(...) in vite.config.
Explicit options override them.

Build options:
  --root <dir>          Project folder containing tsconfig.json (default: .)
  --out <dir>           Server output (default: dist/server, cleared by vite build)
                        Use --out server-build to keep it outside the web bundle.
  --purr <path>         Path to the purr executable (or set PURR_COMMAND)
  --title <name>        Override the game's title
  --tick-rate <n>       Match ticks per second
  --max-players <n>     Max players in a match (also caps connections on run)
  --authenticator <file> The module that checks who joins (default: the one purr({ authenticator }) names in vite.config)
  --release             Optimize and keep symbols (compatible with default vite build)
  --distribution        Optimize and strip symbols (default vite build mode)
  --linux               Build for Linux (x86-64, glibc 2.31 or newer), from any system

Run options (also accepts all build options):
  --port <n>            UDP port to listen on (default: 7777)
  --relay <url>         PurrLay balancer or WebSocket relay URL (sets PURR_RELAY)
                        When launching the native executable directly, set PURR_RELAY instead.
  --project-key <key>   PurrLay project key (sets PURR_PROJECT_KEY)
  --max-matches <n>     Maximum concurrent matches (1-4096)
  --udp-only            Listen on UDP only (no PurrLay / relay room)
  --frames <n>          Stop after n server loop updates, even when idle
                        Match ticks advance independently. Required with PURR_HIDDEN=1
  --record-matches <d>  Record each match into folder <d>
  --no-anonymous        Use the game's C admission hook instead of allowing anonymous joins.
                        With an authenticator, run uses it automatically. Otherwise run adds
                        --anonymous to the executable's arguments by default.

Examples:
  npx purr-server build
  npx purr-server build --release --linux
  npx purr-server run --port 7777
  npx purr-server run --release --project-key <key>
`;

function usageError(message) {
    process.stderr.write(`purr-server: ${message}\nRun \`purr-server --help\` for usage.\n`);
    process.exit(2);
}

function parsePositiveInt(flag, raw) {
    if (!raw || !/^\d+$/.test(raw)) usageError(`${flag} expects a positive whole number, got ${JSON.stringify(raw ?? "")}`);
    const value = Number(raw);
    if (!Number.isSafeInteger(value) || value < 1) usageError(`${flag} expects a positive whole number, got ${raw}`);
    return value;
}

function parseArgs(argv) {
    if (argv.length === 0 || argv[0] === "-h" || argv[0] === "--help" || argv[0] === "help") {
        process.stdout.write(HELP);
        process.exit(0);
    }
    const command = argv[0];
    if (command !== "build" && command !== "run") {
        usageError(`unknown command ${JSON.stringify(command)}; expected "build" or "run"`);
    }
    const opts = {
        command,
        root: ".",
        outDir: "dist/server",
    };
    const needValue = (flag, i) => {
        if (i + 1 >= argv.length) usageError(`${flag} requires a value`);
        return argv[i + 1];
    };
    for (let i = 1; i < argv.length; i++) {
        const arg = argv[i];
        if (arg === "-h" || arg === "--help") {
            process.stdout.write(HELP);
            process.exit(0);
        } else if (arg === "--root") {
            opts.root = needValue(arg, i++);
        } else if (arg === "--out") {
            opts.outDir = needValue(arg, i++);
        } else if (arg === "--purr") {
            opts.purr = needValue(arg, i++);
        } else if (arg === "--title") {
            opts.title = needValue(arg, i++);
        } else if (arg === "--tick-rate") {
            opts.tickRate = parsePositiveInt(arg, needValue(arg, i++));
        } else if (arg === "--max-players") {
            opts.maxPlayers = parsePositiveInt(arg, needValue(arg, i++));
        } else if (arg === "--authenticator") {
            opts.authenticator = needValue(arg, i++);
        } else if (arg === "--release") {
            opts.mode = "release";
        } else if (arg === "--distribution") {
            opts.mode = "distribution";
        } else if (arg === "--linux") {
            if (command === "run" && process.platform !== "linux") {
                usageError("this machine can't run a Linux server. Use `purr-server build --linux`, then copy the output folder to a Linux machine and start it there");
            }
            opts.system = "linux";
        } else if (command === "run" && arg === "--port") {
            opts.port = parsePositiveInt(arg, needValue(arg, i++));
        } else if (command === "run" && arg === "--relay") {
            opts.relay = needValue(arg, i++);
        } else if (command === "run" && arg === "--project-key") {
            opts.projectKey = needValue(arg, i++);
        } else if (command === "run" && arg === "--max-matches") {
            opts.maxMatches = parsePositiveInt(arg, needValue(arg, i++));
        } else if (command === "run" && arg === "--udp-only") {
            opts.udpOnly = true;
        } else if (command === "run" && arg === "--frames") {
            opts.frames = parsePositiveInt(arg, needValue(arg, i++));
        } else if (command === "run" && arg === "--record-matches") {
            opts.recordMatches = needValue(arg, i++);
        } else if (command === "run" && arg === "--anonymous") {
            usageError("--anonymous is for the built executable. Omit it from purr-server run. The launcher uses your authenticator when configured and allows anonymous joins otherwise.");
        } else if (command === "run" && arg === "--no-anonymous") {
            opts.anonymous = false;
        } else {
            usageError(`unknown option ${JSON.stringify(arg)} for "${command}"`);
        }
    }
    return opts;
}

async function main() {
    const opts = parseArgs(process.argv.slice(2));
    const buildOptions = {
        root: opts.root,
        outDir: opts.outDir,
        ...(opts.purr !== undefined ? { purr: opts.purr } : {}),
        ...(opts.title !== undefined ? { title: opts.title } : {}),
        ...(opts.tickRate !== undefined ? { tickRate: opts.tickRate } : {}),
        ...(opts.maxPlayers !== undefined ? { maxPlayers: opts.maxPlayers } : {}),
        ...(opts.mode !== undefined ? { mode: opts.mode } : {}),
        ...(opts.system !== undefined ? { system: opts.system } : {}),
        ...(opts.authenticator !== undefined ? { authenticator: opts.authenticator } : {}),
    };

    const built = await buildDedicatedServer(buildOptions);
    if (opts.command === "build") {
        process.stdout.write(`Built ${built.executable}\n`);
        if (opts.system === "linux" && process.platform === "win32") {
            process.stdout.write("On the Linux machine, run chmod +x on it first\n");
        }
        return;
    }

    const child = spawnDedicatedServer({
        executable: built.executable,
        ...(opts.port !== undefined ? { port: opts.port } : {}),
        ...(opts.relay !== undefined ? { relay: opts.relay } : {}),
        ...(opts.projectKey !== undefined ? { projectKey: opts.projectKey } : {}),
        ...(opts.maxPlayers !== undefined ? { maxPlayers: opts.maxPlayers } : {}),
        ...(opts.maxMatches !== undefined ? { maxMatches: opts.maxMatches } : {}),
        ...(opts.udpOnly ? { udpOnly: true } : {}),
        ...(opts.frames !== undefined ? { frames: opts.frames } : {}),
        ...(opts.recordMatches !== undefined ? { recordMatches: opts.recordMatches } : {}),
        ...(opts.anonymous === false ? { anonymous: false } : {}),
    });

    child.stdout?.pipe(process.stdout);
    child.stderr?.pipe(process.stderr);

    const forward = signal => {
        if (!child.killed) child.kill(signal);
    };
    process.on("SIGINT", () => forward("SIGINT"));
    process.on("SIGTERM", () => forward("SIGTERM"));

    const code = await new Promise((resolveExit, rejectExit) => {
        child.on("error", rejectExit);
        child.on("close", (status, signal) => {
            if (status !== null) resolveExit(status);
            else resolveExit(signal === "SIGINT" || signal === "SIGTERM" ? 0 : 1);
        });
    });
    process.exit(code);
}

main().catch(err => {
    process.stderr.write(`${err instanceof Error ? err.message : String(err)}\n`);
    process.exit(1);
});
