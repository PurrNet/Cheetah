// PurrLay itself on this machine, for a machine that has its repository (purrnet-website): its own handler for a
// Consensus room and a relay built from it, everything on 127.0.0.1. It answers as consensus_local.mjs does.

import { once } from 'node:events';
import { createServer } from 'node:http';
import { resolve } from 'node:path';
import { pathToFileURL } from 'node:url';

import { combinedRelay } from '../../unity/tests/consensus/combined-relay.mjs';

export async function createPurrlay(site, project) {
    const { handleConsensus } = await import(pathToFileURL(resolve(site, 'src/lib/server/relay-balancer/consensus.ts')));
    const relay = await combinedRelay({ site, seats: 1024, rooms: 16, mib: 512 });
    const server = { apiEndpoint: relay.control, host: '127.0.0.1', region: 'france', consensusPort: relay.webSocketsPort,
        consensusProtocol: 3, draining: false };
    const rooms = new Set();
    const balancer = createServer(async (request, response) => {
        if (request.url === '/servers') {
            return response.end(JSON.stringify({ servers: [{ region: 'france', host: '127.0.0.1', webSocketsPort: relay.webSocketsPort,
                apiEndpoint: `http://${request.headers.host}/at/france` }] }));
        }
        if (request.url === '/at/france/ping') return void response.end('{}');
        const reply = await handleConsensus(new Request('http://127.0.0.1' + request.url, { headers: request.headers }), {
            relaySecret: relay.secret, timeoutMs: 3000,
            resolveTenant: async r => r.headers.get('project_key') === project ? { tenant: 'trial' } : { status: 401, error: 'Unknown project.' },
            admit: async () => ({ usage: { currentPlayers: 0 } }),
            registeredBuild: async () => ({ maxPlayers: 64, maxTicks: 216000 }),
            pickServer: async () => server,
            roomServer: async name => rooms.has(name) ? server : null,
            countTenant: async () => {},
        });
        if (request.url === '/consensus/allocate' && reply.status === 200) rooms.add('p:trial:' + request.headers.name);
        response.writeHead(reply.status, Object.fromEntries(reply.headers)).end(Buffer.from(await reply.arrayBuffer()));
    });
    balancer.listen(0, '127.0.0.1');
    await once(balancer, 'listening');
    return {
        url: 'http://127.0.0.1:' + balancer.address().port,
        close: async () => {
            balancer.close();
            balancer.closeAllConnections();
            await relay.close();
        },
    };
}
