// A dedicated server that asks the program beside it who its players are (platform/src/authenticator.c): a player who
// is let in, one denied with the program's words, a proof in parts, a program that ends and is started again, the file
// beside the server that names the program, and what a server says with none.
//
//   node server_auth.mjs <the server> <the client>
import { spawn, spawnSync } from 'node:child_process';
import { once } from 'node:events';
import { copyFileSync, existsSync, mkdirSync, mkdtempSync, rmSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { basename, dirname, extname, join } from 'node:path';

import { freePort } from '../../tools/test_program.mjs';

const [serverPath, clientPath] = process.argv.slice(2);
const env = { ...process.env, PURR_HIDDEN: '1' };
const folder = mkdtempSync(join(tmpdir(), 'purr server auth ')); // With spaces, as a path can have
const script = join(folder, 'auth.mjs');
writeFileSync(script, `
import { createInterface } from 'node:readline';
const say = (verb, id, text) => console.log('purr-auth ' + verb + ' ' + id + ' ' + Buffer.from(text).toString('base64'));
console.log('checking with', process.argv[2] ?? 'nothing');
console.log('purr-auth ready');
for await (const line of createInterface({ input: process.stdin })) {
    const [verb, id, proof] = line.split(' ');
    if (verb !== 'check') continue;
    const text = Buffer.from(proof, 'base64').toString();
    if (text === 'crash') process.exit(3);
    if (text === 'odd') console.log('purr-auth accept ' + id + ' ?');
    else if (text.startsWith('ok')) say('accept', id, 'player ' + text.length);
    else say('deny', id, 'Buy the game first \\u2014 ' + text);
}
console.error('its input ended');
`);

async function serve(path, args, play) {
  const at = await freePort();
  const server = spawn(path, ['--udp-only', '--port', String(at), '--frames', '120000', ...args],
    { windowsHide: true, stdio: ['ignore', 'pipe', 'pipe'], env });
  const run = { output: '' };
  server.stderr.setEncoding('utf8').on('data', chunk => { run.output += chunk; });
  const ended = once(server, 'close');
  const limit = setTimeout(() => server.kill(), 60000);
  try {
    await new Promise((resolve, reject) => {
      server.on('error', reject);
      server.on('exit', code => reject(new Error(`server ended before listening (${code}): ${run.output}`)));
      server.stderr.on('data', () => { if (run.output.includes('dedicated server listening')) resolve(); });
    });
    await play(proof => join_(at, proof), run);
  } finally {
    clearTimeout(limit);
    server.kill();
    await ended;
  }
}

async function join_(at, proof) {
  const client = spawn(clientPath, [`127.0.0.1:${at}`, proof], { windowsHide: true, stdio: ['ignore', 'pipe', 'pipe'], env });
  let said = '';
  client.stderr.setEncoding('utf8').on('data', chunk => { said += chunk; });
  const [code] = await once(client, 'close');
  return { code, said };
}

function check(ok, what, ...seen) {
  if (!ok) throw new Error(`${what}\n${seen.map(x => typeof x === 'string' ? x : JSON.stringify(x)).join('\n')}`);
}

try {
  await serve(serverPath, ['--authenticator', `"${process.execPath}" "${script}" "two words"`], async (play, run) => {
    const good = await play('ok');
    check(good.code === 0, 'a good proof lets the player in', good, run.output);
    const long = await play('ok' + 'x'.repeat(4000));
    check(long.code === 0, 'a long proof goes in parts', long.said, run.output);
    const bad = await play('no money');
    check(bad.code === 3 && bad.said.includes('Buy the game first — no money'), 'a denied player reads why', bad, run.output);
    const odd = await play('odd');
    check(odd.code === 3 && run.output.includes("invalid answer"), 'an answer that is none denies', odd, run.output);
    const crash = await play('crash');
    check(crash.code === 3 && crash.said.includes("can't check players right now"), 'a program that ended lets no one in', crash, run.output);
    check(run.output.includes('It restarts in 0.5 seconds'), 'the server says so', run.output);
    await new Promise(resolve => setTimeout(resolve, 1500));
    const back = await play('ok');
    check(back.code === 0, 'and it is started again', back, run.output);
    check(run.output.split('checking with two words').length === 3, 'what it prints is the server\'s output', run.output);
    check(!/^purr-auth/m.test(run.output), 'and what it says to the server isn\'t', run.output);
  });
  // Named by the file beside the server, from the file's folder
  const name = basename(serverPath, extname(serverPath));
  const beside = join(folder, `my game${extname(serverPath)}`); // Its own name, not the one it was built with
  copyFileSync(serverPath, beside);
  const pack = join(dirname(serverPath), `${name}.pack`);
  if (existsSync(pack)) copyFileSync(pack, join(folder, `${name}.pack`));
  mkdirSync(join(folder, 'auth'));
  copyFileSync(script, join(folder, 'auth', 'index.mjs'));
  writeFileSync(join(folder, 'my game.authenticator'), `${process.execPath}\nauth/index.mjs\r\nbeside it\n`);
  await serve(beside, [], async (play, run) => {
    const good = await play('ok');
    check(good.code === 0 && run.output.includes('checking with beside it'), 'the file beside the server names it', good, run.output);
  });
  const say = (path, ...args) => spawnSync(path, ['--udp-only', '--frames', '2', ...args], { windowsHide: true, encoding: 'utf8', env });
  const none = say(serverPath);
  check(none.status === 2 && none.stderr.includes('choose who can join'), 'a server with none says so', none);
  const both = say(serverPath, '--anonymous', '--authenticator', 'x');
  check(both.status === 2 && both.stderr.includes('use either --authenticator'), 'not both', both);
  const missing = say(serverPath, '--port', String(await freePort()), '--authenticator', 'no-such-program-here');
  check(missing.status === 1 && missing.stderr.includes("can't start the authenticator"), 'a program that is not there', missing);
  console.log('server_auth: ok');
} finally {
  rmSync(folder, { recursive: true, force: true, maxRetries: 10, retryDelay: 200 });
}
