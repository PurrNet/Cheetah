// Runs an Android program on a device or emulator through adb, the way CTest
// runs Android builds' tests: node run_android.mjs <program> [arguments...]
// The program goes to a folder of its own under /data/local/tmp, runs there,
// and goes again; the exit code is the program's.
// --fixture <filename> before the program, once or more, carries each such
// file from the host working directory and back, for tests that share them
// between processes.
//
// adb is the SDK's (ANDROID_HOME, ANDROID_SDK_ROOT, or where Android Studio
// puts it), or else PATH's. With several devices, ANDROID_SERIAL picks one.

import { spawnSync } from 'node:child_process';
import { existsSync } from 'node:fs';
import { homedir, platform } from 'node:os';
import { basename, join } from 'node:path';

const argv = process.argv.slice(2);
const fixtures = [];
while (argv[0] === '--fixture') {
    argv.shift();
    const fixture = argv.shift();
    if (!fixture || /[/\\]/.test(fixture) || fixture === '.' || fixture === '..') {
        console.error('run_android: --fixture needs a filename in the working directory');
        process.exit(2);
    }
    fixtures.push(fixture);
}
const [program, ...args] = argv;

function findAdb() {
    const exe = platform() === 'win32' ? 'adb.exe' : 'adb';
    const sdks = [process.env.ANDROID_HOME, process.env.ANDROID_SDK_ROOT];
    if (platform() === 'win32') sdks.push(process.env.LOCALAPPDATA && join(process.env.LOCALAPPDATA, 'Android', 'Sdk'));
    else if (platform() === 'darwin') sdks.push(join(homedir(), 'Library', 'Android', 'sdk'));
    else sdks.push(join(homedir(), 'Android', 'Sdk'));
    for (const sdk of sdks) {
        if (sdk && existsSync(join(sdk, 'platform-tools', exe))) return join(sdk, 'platform-tools', exe);
    }
    return 'adb';
}

const adb = findAdb();
function run(adbArgs, inherit) {
    const result = spawnSync(adb, adbArgs,
        { stdio: inherit ? 'inherit' : 'pipe', encoding: 'utf8' });
    if (result.error) {
        console.error(`run_android: can't run adb (${adb}): ${result.error.message}`);
    }
    return result;
}

const quote = s => `'${String(s).replaceAll("'", `'\\''`)}'`;

// Each run has a folder of its own, so tests running at once never write over
// each other's programs.
const folder = `/data/local/tmp/purr/${process.pid}-${Date.now()}`;
const name = basename(program);
const mkdir = run(['shell', `mkdir -p ${folder}`]);
if (mkdir.status !== 0) {
    console.error(`run_android: no device to run on: ${(mkdir.stderr || '').trim()}`);
    process.exit(1);
}
// Purr's settings (PURR_RTC_LOCAL and the like) go along, as tests set them.
const settings = Object.entries(process.env).filter(([key]) => /^PURR_[A-Z0-9_]+$/.test(key))
    .map(([key, value]) => `${key}=${quote(value)} `).join('');
const command = `cd ${folder} && chmod 755 ./${quote(name)} && ${settings}./${[quote(name), ...args.map(quote)].join(' ')}`;
function execute() {
    const push = run(['push', program, `${folder}/${name}`]);
    if (push.status !== 0) {
        console.error(`run_android: can't copy ${program} to the device: ${(push.stderr || '').trim()}`);
        return 1;
    }
    for (const fixture of fixtures) {
        if (!existsSync(fixture)) continue;
        const input = run(['push', fixture, `${folder}/${fixture}`]);
        if (input.status !== 0) {
            console.error(`run_android: can't copy fixture ${fixture} to the device: ${(input.stderr || '').trim()}`);
            return 1;
        }
    }
    const result = run(['shell', command], true);
    if (result.status !== 0) return result.status ?? 1;
    for (const fixture of fixtures) {
        const output = run(['pull', `${folder}/${fixture}`, fixture]);
        if (output.status !== 0) {
            console.error(`run_android: can't copy fixture ${fixture} from the device: ${(output.stderr || '').trim()}`);
            return 1;
        }
    }
    return 0;
}
let code;
try {
    code = execute();
} finally {
    run(['shell', `rm -rf ${folder}`]);
}
process.exit(code);
