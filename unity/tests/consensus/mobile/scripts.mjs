import assert from "node:assert/strict";
import { randomBytes } from "node:crypto";
import { existsSync, mkdirSync, mkdtempSync, readFileSync, writeFileSync } from "node:fs";
import { join } from "node:path";

export const roles = ["creator", "guest"];
export const read = path => JSON.parse(readFileSync(path, "utf8"));
const platforms = { android: "Android", ios: "IPhonePlayer", windows: "WindowsPlayer" };

// Keep the receipts comparable without copying the project key off a device.
export function prepare(root, pair, { key, region = "france", externalDrop = false } = {}) {
    const rehearsal = key === undefined;
    if (!rehearsal) assert.ok(/^pk_pub_[0-9a-f]{64}$/.test(key), "Supply a public test project key.");
    assert.ok(["france", "brazil", "south-africa", "nj-us", "japan", "australia", "china", "ca-us"].includes(region));
    const room = "mobile-" + randomBytes(12).toString("hex");
    const expires = Math.floor(Date.now() / 1000) + 900;
    const expected = { room, build: pair.creator.build, region, externalDrop };
    assert.match(expected.build, /^[a-f0-9]{64}$/);
    for (const role of roles) {
        const { target, build, links } = pair[role];
        assert.equal(build, expected.build, "Both devices need the same simulation.");
        assert.ok(rehearsal ? target === "windows" && !externalDrop : target === "ios" || target === "android");
        assert.match(links, /^(UDP|WebSocket),(UDP|WebSocket)$/);
        const [initial, rejoin] = links.split(",");
        expected[role] = { platform: platforms[target], initial, rejoin };
    }
    mkdirSync(root, { recursive: true });
    const folder = mkdtempSync(join(root, "pair-"));
    writeFileSync(join(folder, "expected.json"), JSON.stringify(expected) + "\n");
    for (const role of roles) {
        const { initial, rejoin } = expected[role];
        const script = { room, role, region, key, initial, rejoin, externalDrop: role === "guest" && externalDrop, expires };
        mkdirSync(join(folder, role));
        writeFileSync(join(folder, role, "mobile.json"), JSON.stringify(script) + "\n", { mode: 0o600 });
    }
    return { folder, room };
}

export function check(folder) {
    const expected = read(join(folder, "expected.json"));
    assert.match(expected.room, /^mobile-[a-f0-9]{24}$/);
    const observed = {};
    for (const role of roles) {
        const root = join(folder, role, expected.room);
        const text = name => readFileSync(join(root, name), "utf8");
        assert.ok(!existsSync(join(root, "abort")), role + " aborted");
        assert.equal(text("platform"), expected[role].platform);
        assert.equal(text("link-1"), expected[role].initial);
        assert.equal(text("link-2"), expected[role].rejoin);
        assert.equal(existsSync(join(root, "interrupt")), role === "guest" && expected.externalDrop);
        assert.ok(existsSync(join(root, "disconnected")));
        const ticks = text(role + ".txt").split(" ").map(Number);
        assert.ok(ticks.length === 6 && ticks.every(Number.isSafeInteger));
        const [admitted, shared, final, departed, returned, resumed] = ticks;
        assert.ok(admitted >= (role === "creator" ? 1 : 150) && shared >= Math.max(100, admitted));
        assert.ok(departed >= shared && returned >= departed + 128 && resumed >= returned + 30);
        assert.ok(resumed < final && final === 1800);
        observed[role] = { admitted, shared, departed, returned, resumed, final };
    }
    const { creator, guest } = observed;
    assert.ok(creator.admitted < guest.admitted && guest.shared <= creator.departed && creator.resumed <= guest.departed,
        "Expected a late guest, then the creator's recovery followed by the guest's recovery.");
    return { ...expected, observed };
}
