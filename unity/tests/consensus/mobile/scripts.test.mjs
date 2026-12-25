import assert from "node:assert/strict";
import { existsSync, mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { join } from "node:path";
import test from "node:test";
import { check, prepare, read, roles } from "./scripts.mjs";

const key = "pk_pub_" + "a".repeat(64), build = "b".repeat(64);
const pair = {
    creator: { target: "ios", build, links: "UDP,UDP" },
    guest: { target: "android", build, links: "UDP,WebSocket" },
};

function scratch(t) {
    const root = mkdtempSync(join(tmpdir(), "consensus-devices-"));
    t.after(() => rmSync(root, { force: true, recursive: true }));
    return root;
}

test("only matching mobile simulations and disposable public keys can produce device scripts", t => {
    const root = scratch(t);
    for (const bad of [{ target: "windows" }, { build: "d".repeat(64) }, { links: "UDP" }, { links: "UDP,WebRTC" }])
        assert.throws(() => prepare(root, { ...pair, guest: { ...pair.guest, ...bad } }, { key }));
    for (const bad of [{}, { key, region: "https://example.invalid" }, { key: "pcp_" + "d".repeat(64) }])
        assert.throws(() => prepare(root, pair, bad));
    const { folder, room } = prepare(root, pair, { key, externalDrop: true });
    assert.ok(!readFileSync(join(folder, "expected.json"), "utf8").includes(key));
    for (const role of roles) {
        const script = read(join(folder, role, "mobile.json"));
        assert.equal(script.key, key);
        assert.equal(script.role, role);
        assert.equal(script.room, room);
        assert.equal(script.externalDrop, role === "guest");
        assert.ok(script.expires * 1000 > Date.now());
    }
    assert.notEqual(prepare(root, pair, { key }).room, room);
});

test("both receipts must prove the correct links, interruption, two ordered recoveries and finish", t => {
    const { folder, room } = prepare(scratch(t), pair, { key, externalDrop: true });
    for (const role of roles) {
        const root = join(folder, role, room);
        mkdirSync(root);
        writeFileSync(join(root, "platform"), role === "creator" ? "IPhonePlayer" : "Android");
        writeFileSync(join(root, "link-1"), "UDP");
        writeFileSync(join(root, "link-2"), role === "creator" ? "UDP" : "WebSocket");
        writeFileSync(join(root, "disconnected"), "");
        writeFileSync(join(root, role + ".txt"), role === "creator" ? "1 232 1800 262 493 523" : "228 232 1800 557 880 910");
    }
    const root = join(folder, "guest", room);
    assert.throws(() => check(folder));
    writeFileSync(join(root, "interrupt"), "");
    assert.equal(check(folder).observed.guest.returned, 880);
    for (const [file, value] of [["link-2", "UDP"], ["platform", "WindowsPlayer"], ["abort", ""],
        ["guest.txt", "228 232 1799 557 880 910"], ["guest.txt", "228 232 1800 450 880 910"],
        ["guest.txt", "228 232 1800 557 590 620"]]) {
        const path = join(root, file);
        const original = existsSync(path) ? readFileSync(path) : null;
        writeFileSync(path, value);
        assert.throws(() => check(folder));
        if (original) writeFileSync(path, original);
        else rmSync(path);
    }
});
