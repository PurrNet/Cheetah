import assert from "node:assert/strict";
import { existsSync, readFileSync, readdirSync, writeFileSync } from "node:fs";
import { join } from "node:path";
import { addPurrNetModules, say } from "../batch.mjs";

// Keep UPM's package resolution and Cheetah's compiler fetch in the trial.
// No embedded PurrNet copy, edited Git packages or pre-populated toolchain.
export function installPackages(editor, copy, work, options) {
    const read = path => JSON.parse(readFileSync(path, "utf8"));
    const cheetah = options["cheetah-tag"];
    const pins = {
        "dev.purrnet.purrnet": "https://github.com/PurrNet/PurrNet.git?path=/Assets/PurrNet#" + options["purrnet-tag"],
        ...(cheetah && { "dev.purrnet.cheetah": "https://github.com/PurrNet/Cheetah-Unity.git#" + cheetah }),
    };
    addPurrNetModules(editor, copy);
    const file = join(copy, "Packages/manifest.json");
    const manifest = read(file);
    Object.assign(manifest.dependencies, pins);
    writeFileSync(file, JSON.stringify(manifest, null, 2) + "\n");
    const env = { UPM_CACHE_ROOT: join(work, "upm"), PURR_TOOLCHAINS: join(work, "toolchains"), PURR_RELEASES: "" };
    return { env, check() {
        const locked = read(join(copy, "Packages/packages-lock.json")).dependencies;
        const cache = join(copy, "Library/PackageCache");
        for (const [id, url] of Object.entries(pins)) {
            assert.equal(locked[id].source, "git");
            assert.equal(locked[id].version, url);
            assert.match(locked[id].hash, /^[a-f0-9]{40}$/);
            const matches = readdirSync(cache).filter(dir => dir.startsWith(id + "@"));
            assert.equal(matches.length, 1, "Expected one installed " + id);
            const at = join(cache, matches[0]);
            const pkg = read(join(at, "package.json"));
            assert.equal(pkg.name, id);
            assert.equal("v" + pkg.version, url.split("#")[1]);
            if (id === "dev.purrnet.cheetah") {
                const archive = read(join(at, "Release~/purr.json")).archives.find(a => a.host === "windows-x64");
                const folder = pkg.version + "-" + archive.sha256.slice(0, 12);
                assert.ok(existsSync(join(env.PURR_TOOLCHAINS, folder, "bin/purr.exe")), "Missing released toolchain");
            }
            say(id + " " + pkg.version + " at " + locked[id].hash);
        }
    } };
}
