// `purr runtime` (compiler/cli/runtimes.c): a runtime's Linux build from a mirror's folder, so nothing here takes the
// network: unpacked with its program where each engine's build looks for it, kept for the next ask, and refused where it
// isn't what the list says.
//
//   node runtimes_test.mjs <purr>
import assert from "node:assert/strict";
import { spawnSync } from "node:child_process";
import { createHash } from "node:crypto";
import { existsSync, mkdirSync, mkdtempSync, readFileSync, readdirSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { dirname, join, resolve } from "node:path";
import { pathToFileURL } from "node:url";
import { crc32, gzipSync } from "node:zlib";

const purr = resolve(process.argv[2]);
const work = mkdtempSync(join(tmpdir(), "purr runtimes "));
const mirror = join(work, "mirror"), kept = join(work, "packages");
const env = { ...process.env, PURR_HIDDEN: "1", PURR_PACKAGES: kept, PURR_RUNTIMES: pathToFileURL(mirror).href };
const ask = (...args) => spawnSync(purr, ["runtime", ...args], { encoding: "utf8", env, windowsHide: true, timeout: 120000 });

// A tar of plain files (ustar)
function tar(files) {
    const parts = [];
    for (const [name, text] of Object.entries(files)) {
        const data = Buffer.from(text), head = Buffer.alloc(512);
        head.write(name, 0);
        head.write("0000755\0" + "0000000\0" + "0000000\0" + data.length.toString(8).padStart(11, "0") + "\0" + "00000000000\0" + "        0", 100);
        head.write("ustar\0" + "00", 257);
        head.write(head.reduce((sum, byte) => sum + byte, 0).toString(8).padStart(6, "0") + "\0 ", 148);
        parts.push(head, data, Buffer.alloc((512 - data.length % 512) % 512));
    }
    return gzipSync(Buffer.concat([...parts, Buffer.alloc(1024)]));
}

// A zip of one stored file
function zip(name, text) {
    const data = Buffer.from(text), bytes = Buffer.from(name);
    const local = Buffer.alloc(30), central = Buffer.alloc(46), end = Buffer.alloc(22);
    const sizes = (at, where) => { at.writeUInt32LE(crc32(data), where); at.writeUInt32LE(data.length, where + 4); at.writeUInt32LE(data.length, where + 8); at.writeUInt16LE(bytes.length, where + 12); };
    local.writeUInt32LE(0x04034b50, 0);
    local.writeUInt16LE(20, 4);
    sizes(local, 14);
    central.writeUInt32LE(0x02014b50, 0);
    central.writeUInt16LE(20, 4);
    central.writeUInt16LE(20, 6);
    sizes(central, 16);
    end.writeUInt32LE(0x06054b50, 0);
    end.writeUInt16LE(1, 8);
    end.writeUInt16LE(1, 10);
    end.writeUInt32LE(46 + bytes.length, 12);
    end.writeUInt32LE(30 + bytes.length + data.length, 16);
    return Buffer.concat([local, bytes, data, central, bytes, end]);
}

const archives = {
    "dotnet-runtime-6.0.21-linux-x64.tar.gz": [tar({ "./dotnet": "a .NET", "./host/fxr/6.0.21/libhostfxr.so": "its host" }), "sha512"],
    "node-v24.22.1-linux-x64.tar.gz": [tar({ "node-v24.22.1-linux-x64/bin/node": "a Node", "node-v24.22.1-linux-x64/bin/npm": "npm", "node-v24.22.1-linux-x64/LICENSE": "its licence" }), "sha256"],
    "Godot_v4.7.2-stable_linux.x86_64.zip": [zip("Godot_v4.7.2-stable_linux.x86_64", "a Godot"), "sha512"],
    "node-v1.0.0-linux-x64.tar.gz": [tar({ "node-v1.0.0-linux-x64/README": "no Node" }), "sha256"],
};

try {
    mkdirSync(mirror);
    const sums = Object.entries(archives).map(([name, [data, kind]]) => {
        writeFileSync(join(mirror, name), data);
        return `${createHash(kind).update(data).digest("hex")}  ${name}\n`;
    });
    writeFileSync(join(mirror, "SUMS"), sums.join(""));

    for (const [name, version, program, text, beside] of [["dotnet", "6.0.21", "dotnet", "a .NET", "host/fxr/6.0.21/libhostfxr.so"],
        ["node", "24.22.1", "node", "a Node", "LICENSE"], ["godot", "4.7.2-stable", "godot", "a Godot", "godot"]]) {
        const first = ask(name, version);
        assert.equal(first.status, 0, first.stderr);
        const folder = first.stdout.trim();
        assert.equal(folder.split("\n").length, 1, "it says the folder alone");
        assert.equal(readFileSync(join(folder, program), "utf8"), text);
        assert.ok(existsSync(join(folder, beside)), `${beside} is there`);
    }
    assert.ok(!existsSync(join(ask("node", "24.22.1").stdout.trim(), "bin")), "Node's program alone, without npm");
    assert.deepEqual(readdirSync(join(kept, ".downloads")), [], "nothing half fetched is left");

    // Kept: asked again with no mirror there
    rmSync(join(mirror, "SUMS"));
    assert.equal(ask("godot", "4.7.2-stable").status, 0);
    const none = ask("godot", "4.8-stable");
    assert.equal(none.status, 1);
    assert.match(none.stderr, /couldn't read .*SUMS, which lists the Linux builds of Godot 4\.8-stable/);
    assert.match(none.stderr, /PURR_RUNTIMES/);

    writeFileSync(join(mirror, "SUMS"), sums.join(""));
    const unlisted = ask("node", "24.0.0");
    assert.equal(unlisted.status, 1);
    assert.match(unlisted.stderr, /has no node-v24\.0\.0-linux-x64\.tar\.gz/);
    const empty = ask("node", "1.0.0");
    assert.equal(empty.status, 1);
    assert.equal(empty.stdout, "");
    // Every length's end: what's padded differently is hashed as Node's own hashes it
    for (const size of [0, 111, 112, 127, 128, 65535, 65536, 65537, 65536 + 112]) {
        const data = Buffer.alloc(size, 7), file = "dotnet-runtime-1.0.0-linux-x64.tar.gz";
        writeFileSync(join(mirror, file), data);
        writeFileSync(join(mirror, "SUMS"), `${createHash("sha512").update(data).digest("hex")}  ${file}\n`);
        const ran = ask("dotnet", "1.0.0");
        assert.equal(ran.status, 1);
        assert.doesNotMatch(ran.stderr, /is damaged/, `SHA-512 of ${size} bytes`);
    }
    writeFileSync(join(mirror, "dotnet-runtime-1.0.0-linux-x64.tar.gz"), "not it");
    const damaged = ask("dotnet", "1.0.0");
    assert.equal(damaged.status, 1);
    assert.match(damaged.stderr, /is damaged/);

    for (const args of [[], ["node"], ["ruby", "3.0"], ["node", "../24"], ["node", "24", "25"]]) {
        const wrong = ask(...args);
        assert.equal(wrong.status, 2, args.join(" "));
        assert.match(wrong.stderr, /runtime needs dotnet, godot or node/);
    }
    console.log("purr_cli_runtimes: passed");
} finally {
    rmSync(work, { recursive: true, force: true, maxRetries: 10, retryDelay: 100 });
}
