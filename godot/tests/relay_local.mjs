// A relay on this machine alone for net_host.gd's rooms case: node relay_local.mjs <relay.mjs> <port>
// Bound to 127.0.0.1, so no firewall asks; players on one machine need no STUN. It runs until it's stopped.
import { pathToFileURL } from 'node:url';

const [relayModule, port] = process.argv.slice(2);
const { createRelay } = await import(pathToFileURL(relayModule).href);
const relay = createRelay({ iceServers: [] });
relay.listen(Number(port), '127.0.0.1', () => console.log(`relay: listening on 127.0.0.1:${port}`));
