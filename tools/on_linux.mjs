// Runs a Linux program, for tests of what purr builds for Linux: on Linux itself, and elsewhere in a container of the
// oldest system a Linux game runs on, where Docker runs Linux ones. The container has the
// program's folder and the ones named, no network and no window.

import { spawn, spawnSync } from "node:child_process";
import { mkdtempSync, rmSync } from "node:fs";
import { tmpdir } from "node:os";
import { dirname, join, relative, resolve } from "node:path";
import { fileURLToPath } from "node:url";

export const OLDEST_LINUX = "debian:11"; // glibc 2.31

const docker = (args, options = {}) => spawnSync("docker", args, { encoding: "utf8", windowsHide: true, maxBuffer: 64 * 1024 * 1024, ...options });

// Why no Linux program can be run here, or null where one can
export function noLinux() {
    if (process.platform === "linux") return null;
    const asked = docker(["version", "--format", "{{.Server.Os}}"], { timeout: 30000 });
    if (asked.error || asked.status !== 0) return "this isn't Linux, and no Docker answers";
    return asked.stdout.trim() === "linux" ? null : "this isn't Linux, and Docker runs Windows' containers";
}

// An image with a display of no screen (Xvfb) and Mesa's OpenGL, for a program that draws: made once from `base`, and
// the only thing here that takes the network
function withDisplay(base) {
    const name = `purr-test-display:${base.replace(/[^a-z0-9.]/g, "-")}`;
    if (docker(["image", "inspect", name]).status === 0) return name;
    const made = docker(["build", "-q", "-t", name, "-"], { timeout: 900000, input:
        `FROM ${base}\nRUN apt-get update && apt-get install -y --no-install-recommends xvfb xauth libgl1 libgl1-mesa-dri libxcursor1 libxrandr2 libxinerama1 libxi6 && rm -rf /var/lib/apt/lists/*\n` });
    if (made.status !== 0) throw new Error(`can't make the test's Linux image with a display from ${base}:\n${made.stderr ?? made.error}`);
    return name;
}

/**
 * Runs `program` with `args`. `folders` are made there at /0, /1...: give a path in one as { in: 0, path: "a/b" }.
 * `display` gives it a screen nobody sees, for a program that doesn't run without one.
 * Windows keeps no mark of which file is a program, so it's made one as a copy of the whole folder in the container.
 */
export function runOnLinux(program, args = [], { folders = [], seconds = 60, env = {}, image = OLDEST_LINUX, display = false } = {}) {
    const at = (arg) => (typeof arg !== "object" ? String(arg)
        : process.platform === "linux" ? resolve(folders[arg.in], arg.path) : `/${arg.in}/${arg.path}`);
    const words = args.map(at);
    const all = { PURR_HIDDEN: "1", PURR_EXTERNAL_DIRS: "", ...env };
    if (process.platform === "linux") {
        spawnSync("chmod", ["+x", program]);
        const [first, ...rest] = [...(display ? ["xvfb-run", "-a"] : []), program, ...words];
        return spawnSync(first, rest, { encoding: "utf8", timeout: seconds * 1000, env: { ...process.env, ...all }, maxBuffer: 64 * 1024 * 1024 });
    }
    const folder = dirname(resolve(program));
    const name = relative(folder, resolve(program));
    return docker(["run", "--rm", "--init", "--network", "none", "-v", `${folder}:/from:ro`,
        ...folders.flatMap((path, i) => ["-v", `${resolve(path)}:/${i}`]),
        ...Object.entries(all).flatMap(([key, value]) => ["-e", `${key}=${value}`]), display ? withDisplay(image) : image,
        "sh", "-c", 'cp -r /from /program && cd /program && chmod +x "$1" && limit=$2 && program=$1 && shift 2 && exec timeout "$limit" ' + (display ? "xvfb-run -a " : "") + '"./$program" "$@"',
        "sh", name, String(seconds), ...words], { timeout: (seconds + 120) * 1000 });
}

// As a server's folder comes to a Linux machine from a Windows one: no file in it is a program until its user makes the
// server one (chmod +x), which is all they're asked to do
const ARRIVES = 'cp -r "$1" "$2" && cd "$2" && find . -type f -exec chmod a-x {} + && chmod +x "./$3"';
const HIDDEN = { PURR_HIDDEN: "1", PURR_EXTERNAL_DIRS: "" };

/**
 * Starts the dedicated server `program`, with what's beside it, on Linux, joined from here at 127.0.0.1:`port`. Its
 * process here is returned, and `stop()` ends the server.
 */
export function serveOnLinux(program, port, args = [], { image = OLDEST_LINUX } = {}) {
    const folder = dirname(resolve(program)), name = relative(folder, resolve(program));
    const all = ["--port", String(port), ...args], script = `${ARRIVES} && shift 2 && server=$1 && shift && exec "./$server" "$@"`;
    const options = { stdio: ["ignore", "pipe", "pipe"], windowsHide: true, env: { ...process.env, ...HIDDEN } };
    if (process.platform === "linux") {
        const work = mkdtempSync(join(tmpdir(), "purr-server-"));
        const child = spawn("bash", ["-c", script, "bash", folder, join(work, "program"), name, ...all], options);
        child.on("close", () => rmSync(work, { recursive: true, force: true }));
        return Object.assign(child, { stop: () => child.kill() });
    }
    // Not as a hidden run: such a server listens on the loopback address alone, which is the container's own here
    const container = `purr-server-${port}`;
    const child = spawn("docker", ["run", "--rm", "--init", "--name", container, "-p", `127.0.0.1:${port}:${port}/udp`, "-v", `${folder}:/from:ro`,
        image, "bash", "-c", script, "bash", "/from", "/program", name, ...all], options);
    return Object.assign(child, { stop: () => docker(["rm", "-f", container], { timeout: 30000 }) });
}

/**
 * Starts the dedicated server `program` for a moment on Linux, then asks the check beside it (`<server>.authenticator`)
 * whether `proof` may join, as the server does: { server: what the server said, answer: the line it was given }.
 */
export function askOnLinux(program, proof, { image = OLDEST_LINUX } = {}) {
    const folder = dirname(resolve(program)), name = relative(folder, resolve(program));
    // The server is what makes the check's program one, so it's run first
    const script = `${ARRIVES} && timeout 30 "./$3" --udp-only --port 27847 --frames 180 >/dev/null; echo "ended with $?" >&2
        mapfile -t check < "$3.authenticator" && { echo "check 1 $4"; sleep 5; } | "\${check[@]}"`;
    const options = { encoding: "utf8", windowsHide: true, timeout: 180000, env: { ...process.env, ...HIDDEN } };
    const words = (from, to) => ["-c", script, "bash", from, to, name, Buffer.from(proof).toString("base64")];
    let ran;
    if (process.platform === "linux") {
        const work = mkdtempSync(join(tmpdir(), "purr-server-"));
        ran = spawnSync("bash", words(folder, join(work, "program")), options);
        rmSync(work, { recursive: true, force: true });
    } else {
        ran = docker(["run", "--rm", "--init", "--network", "none", "-v", `${folder}:/from:ro`,
            ...Object.entries(HIDDEN).flatMap(([key, value]) => ["-e", `${key}=${value}`]), image, "bash", ...words("/from", "/program")], options);
    }
    const line = /^purr-auth (accept|deny) 1 (\S*)$/m.exec(ran.stdout ?? "");
    return { server: `${ran.stderr}${ran.error ?? ""}`, answer: line ? `${line[1]} ${Buffer.from(line[2], "base64")}` : `none: ${ran.stdout}` };
}

// For a test that isn't a script of Node's:
//   node tools/on_linux.mjs --why                               why no Linux program runs here, and then ends with 1
//   node tools/on_linux.mjs --serve <server> <port> [<its other arguments>]
//   node tools/on_linux.mjs --end <port>                        ends that server, where its process here was ended alone
if (process.argv[1] && resolve(process.argv[1]) === fileURLToPath(import.meta.url)) {
    const [asked, ...rest] = process.argv.slice(2);
    if (asked === "--why") {
        const why = noLinux();
        if (why) console.log(why);
        process.exitCode = why ? 1 : 0;
    } else if (asked === "--serve") {
        const child = serveOnLinux(rest[0], Number(rest[1]), rest.slice(2));
        child.stdout.pipe(process.stdout);
        child.stderr.pipe(process.stderr);
        child.on("close", (code) => process.exit(code ?? 1));
    } else if (asked === "--end" && process.platform !== "linux") docker(["rm", "-f", `purr-server-${rest[0]}`], { timeout: 30000 });
}
