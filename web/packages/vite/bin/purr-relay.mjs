#!/usr/bin/env node
// purr-relay: Purr's own relay (relay/relay.mjs, copied into this package's relay/) on this machine, for matches on a
// LAN or offline. It only introduces players: their packets then go
// straight between their browsers over WebRTC. Pages load the game with `{ relay: "ws://<address>:<port>" }`.
//
//   npx purr-relay
//
// The port is 5280, or $PORT. Nothing but Node. With PURR_HIDDEN=1 (a test's run) it listens on loopback alone, so no
// system asks to let it through a firewall.

import { networkInterfaces } from "node:os";
import { createRelay } from "../relay/relay.mjs";

const DEFAULT_PORT = 5280;
const args = process.argv.slice(2);
if (args.some(arg => arg === "--help" || arg === "-h" || arg === "help")) {
    process.stdout.write(`Usage: purr-relay

Start a local relay on port ${DEFAULT_PORT}. Set PORT to choose another port (0 picks a free one).
Set PURR_HIDDEN=1 to listen only on 127.0.0.1. Press Ctrl+C to stop.
Give each page the printed URL in Simulation.load(game, { relay: url }).
For a dedicated server, use purr-server run --relay <url> or set PURR_RELAY
when starting the native executable directly.
`);
    process.exit(0);
}
if (args.length) {
    console.error(`purr-relay: unknown argument ${JSON.stringify(args[0])}. Set PORT to choose a port. Run purr-relay --help for usage.`);
    process.exit(2);
}
const port = process.env.PORT ? Number(process.env.PORT) : DEFAULT_PORT;
if (!Number.isInteger(port) || port < 0 || port > 65535) {
    console.error(`purr-relay: PORT is ${JSON.stringify(process.env.PORT)}, and needs to be a port number (0 to 65535), like PORT=${DEFAULT_PORT}`);
    process.exit(2);
}
const hidden = process.env.PURR_HIDDEN === "1";

/** This machine's addresses on its networks, the likeliest LAN first: private ranges, then any other. */
function lanAddresses() {
    const found = [];
    for (const [name, list] of Object.entries(networkInterfaces())) {
        for (const one of list ?? []) {
            if (one.family !== "IPv4" || one.internal || one.address.startsWith("169.254.")) continue;
            const [a, b] = one.address.split(".").map(Number);
            const lan = a === 192 && b === 168 ? 0 : a === 10 ? 1 : a === 172 && b >= 16 && b <= 31 ? 2 : 3;
            // A virtual machine's or a VPN's adapter is a LAN few players are on
            const virtual = /vethernet|virtual|vmware|vbox|docker|wsl|hyper-v|tailscale|zerotier|loopback/i.test(name) ? 4 : 0;
            found.push({ address: one.address, rank: lan + virtual });
        }
    }
    return found.sort((x, y) => x.rank - y.rank).map(f => f.address);
}

// Players on a LAN reach each other directly: no STUN server, so nothing waits on the internet
const relay = createRelay({ iceServers: [] });
relay.on("error", error => {
    if (error.code === "EADDRINUSE") {
        console.error(`purr-relay: port ${port} is in use on this machine, likely by a purr-relay already running: pages can use ` +
            `that one, or stop it and start this again. To run another beside it, give it another port: "PORT=${port + 1} npx purr-relay" (in PowerShell, "$env:PORT=${port + 1}; npx purr-relay")`);
    } else if (error.code === "EACCES") {
        console.error(`purr-relay: this machine doesn't let it listen on port ${port}. Set PORT to another, like PORT=${DEFAULT_PORT + 1}`);
    } else {
        console.error(`purr-relay: can't listen on port ${port}: ${error.message}`);
    }
    process.exit(1);
});
relay.listen(port, hidden ? "127.0.0.1" : undefined, () => {
    const listening = relay.address().port;
    const addresses = hidden ? ["127.0.0.1"] : lanAddresses();
    if (!addresses.length) {
        console.error("purr-relay: this machine isn't on a network, so only pages on this machine can use it, at " +
            `ws://127.0.0.1:${listening}. Connect it to the network the other players are on, then start purr-relay again.`);
        return;
    }
    const urls = addresses.map(address => `ws://${address}:${listening}`);
    console.log(urls[0]);
    console.log(`Load the game with { relay: "${urls[0]}", hosting: "player-hosted" } on each machine on this network; Ctrl+C stops the relay.` +
        (urls.length > 1 ? ` This machine is on other networks too: ${urls.slice(1).join(", ")}` : ""));
});
for (const signal of ["SIGINT", "SIGTERM"]) process.on(signal, () => process.exit(0));
