import { once } from "node:events";
import { createRequire } from "node:module";
import { resolve } from "node:path";

// Neither the live tag nor the per-recipient timing byte belongs to
// the canonical decision hashed and replayed by the verifier.
export function liveRow(data) {
    const header = data[0] === 0x82 ? 1 : data[0] === 0x8a ? 2 : 0;
    return header && data.length > header && data.length <= header + 1189 ? data.subarray(header) : null;
}

// Local test only. Copy the closed decisions on the creator's link while
// forwarding the original messages in both directions. No extra player,
// reports, keys, or admission data go into the replay candidate.
export async function observe(site, port, limit) {
    const { WebSocket, WebSocketServer } = createRequire(resolve(site, "package.json"))("ws");
    const server = new WebSocketServer({ host: "127.0.0.1", port: 0, maxPayload: 65536 });
    const rows = [], sockets = new Set();
    server.on("connection", player => {
        player.pause();
        const relay = new WebSocket("ws://127.0.0.1:" + port + "/", { perMessageDeflate: false });
        for (const [source, target] of [[player, relay], [relay, player]]) {
            sockets.add(source);
            source.on("message", (data, binary) => {
                if (source === relay && binary && rows.length < limit) {
                    const row = liveRow(data);
                    if (row) rows.push(row);
                }
                if (target.readyState === WebSocket.OPEN) target.send(data, { binary });
            });
            source.on("error", () => source.terminate());
            source.on("close", () => { sockets.delete(source); target.close(); });
        }
        relay.once("open", () => player.resume());
    });
    await once(server, "listening");
    return {
        port: server.address().port, rows,
        stop() {
            server.close();
            for (const socket of sockets) socket.terminate();
        },
    };
}
