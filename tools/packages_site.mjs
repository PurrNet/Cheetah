// A purrnet.dev for the tests of the PurrNet Packages windows, on 127.0.0.1: an engine's packages beside another
// engine's, a hidden one and one with a bad folder, and zips good and bad. Godot's (godot/tests/packages.mjs) and
// Unreal's (unreal/tests/run.mjs) are held to the same `expected`: the list, and `steps`, each a thing done and what is
// there then. `asked` has every request's path and key, `keyChecks` what they say of the account's key.
// `builds.asked` has the builds registered for Consensus, with who asked (the account's key or a project's publisher
// token), and `builds.stored()` the files their matches are watched with, as packaging sends them. The rooms sign in with
// `account`: the window's `pk_good+1` has no account key's shape, and purr register sends nothing that hasn't.

import { consensusBuilds } from "../platform/tests/consensus_replays.mjs";
import { makeZip } from "./fetch_conformance.mjs";
import { serve } from "./test_program.mjs";

// Where an engine's package has its files in the zip, the file that says its version, and the names of its folders
const layouts = {
    unreal: { top: "", folder: (name) => name, manifest: (folder) => `${folder}.uplugin`, says: (name, version) => JSON.stringify({ FileVersion: 3, VersionName: version }) },
    godot: { top: "addons/", folder: (name) => name.toLowerCase(), manifest: () => "plugin.cfg",
        says: (name, version) => `[plugin]\n\nname="${name}"\ndescription=""\nauthor="PurrNet"\nversion="${version}"\nscript="plugin.gd"\n` },
};
const DAMAGED = "a byte of this isn't what its checksum says";
const one = "one " + "again ".repeat(2000);

function made(engine) {
    const layout = layouts[engine];
    const purr = layout.folder("Purr"), extra = layout.folder("Extra"), other = layout.folder("Other"), manifest = layout.manifest(purr);
    // The file that says the version is first in each, as in a release's zip
    const zip = (name, version, files, more = {}) => {
        const folder = layout.folder(name), all = version ? { [`${layout.top}${folder}/${layout.manifest(folder)}`]: layout.says(name, version) } : {};
        for (const [path, text] of Object.entries(files)) all[`${layout.top}${folder}/${path}`] = text;
        for (const [path, text] of Object.entries(more)) all[layout.top + path] = text;
        return makeZip(all);
    };
    const zips = {
        "v-030": zip("Purr", "0.3.0", { "Source/a.cpp": one, "Source/held.txt": "held", "Source/old/old.cpp": "old", "Source/old/.hidden": "old", "Source/turned": "a file", "Source/folded/x.txt": "in a folder", "Source/none.txt": "old" }),
        "v-040": zip("Purr", "0.4.0", { "Source/a.cpp": "two", "Source/held.txt": "new", "Source/new.cpp": "new", "Source/turned/x.txt": "in a folder", "Source/folded": "a file", "Source/none.txt": "" }),
        "v-evil": zip("Purr", "9.9.9", { "Source/a.cpp": "evil", "../evil.txt": "x" }),
        "v-other": zip("Purr", "9.9.8", { "Source/a.cpp": "evil" }, { [`${other}/x.cpp`]: "x" }),
        "v-bare": zip("Purr", "", { "Source/a.cpp": "evil" }),
        "v-damaged": zip("Purr", "9.9.4", { "Source/a.cpp": "evil", "Source/damaged.txt": { data: DAMAGED, method: "store" } }),
        "v-long": zip("Purr", "9.9.3", { "Source/a.cpp": "long", [`Source/${"n".repeat(300)}.cpp`]: "no disk takes this name" }),
        "v-e1": zip("Extra", "1.0.0", { "Source/e.cpp": "e" }),
    };
    zips["v-damaged"][zips["v-damaged"].indexOf(DAMAGED)] ^= 1;

    const version = (id, number, channel = "release") => ({ id, version: number, channel, release_notes: "### Features\n* it works" });
    const versions = [version("v-030", "0.3.0"), version("v-junk", "soon"), version("v-040", "0.4.0"), version("v-050", "0.5.0-beta.1", "dev"), version("v-evil", "9.9.9", "dev"),
        version("v-other", "9.9.8", "dev"), version("v-401", "9.9.7", "dev"), version("v-403", "9.9.6", "dev"), version("v-bare", "9.9.5", "dev"), version("v-damaged", "9.9.4", "dev"),
        version("v-long", "9.9.3", "dev"), version("v-moved", "9.9.2", "dev")];
    const listed = (id, folder, name, category, its, more) => ({ id, engine, upm_package_name: folder, display_name: name, slug: folder.toLowerCase(), category, versions: its,
        description: `${name}.`, display_order: 0, is_hidden: false, has_access: true, dependency_ids: null, ...more });
    const packages = [
        listed("p-extra", extra, "Extra", "Tools", [version("v-e1", "1.0.0")], { dependency_ids: ["p-purr"] }),
        listed("p-purr", purr, "PurrNet Cheetah", "Core", versions),
        listed("p-unity", "dev.purrnet.purrnet", "PurrNet", "Core", [], { engine: "unity" }),
        listed("p-old", "Old", "No engine said", "Core", [], { engine: undefined }),
        listed("p-hidden", "Hidden", "Hidden", "Core", [], { is_hidden: true }),
        listed("p-bad", "../Bad", "Bad", "Core", []),
    ];

    // Each: what is written or deleted by hand first, then what the window does (install, remove or, with clean, what an
    // editor does as it opens), the words its answer has (none: it went), the version there then, and files (null: none)
    const at = (path) => `${purr}/${path}`;
    const four = { [at("Source/a.cpp")]: "two", [at("Source/new.cpp")]: "new", [at("Source/turned/x.txt")]: "in a folder", [at("Source/folded")]: "a file", [at("Source/none.txt")]: "" };
    const kept = { has: "0.4.0", files: four };
    const git = (where) => [
        { what: `a package that Git keeps (${where}) isn't written over`, write: { [at(where)]: "gitdir: elsewhere", [at("Source/mine.cpp")]: "mine" }, install: "0.3.0", says: [`/${purr}`, "Git", "git pull"],
            has: "0.4.0", files: { ...four, [at("Source/mine.cpp")]: "mine", [at(where)]: "gitdir: elsewhere" } },
        { what: `nor removed (${where})`, remove: true, says: [`/${purr}`, "Git"], has: "0.4.0", files: { ...four, [at("Source/mine.cpp")]: "mine", [at(where)]: "gitdir: elsewhere" } },
        { what: `the test's ${where} is taken away`, delete: [at(".git"), at("Source/mine.cpp")], ...kept },
    ];
    const steps = [
        { what: "0.3.0 installs, its compressed files whole", install: "0.3.0", has: "0.3.0", files: { [at("Source/a.cpp")]: one, [at("Source/old/old.cpp")]: "old", [at("Source/turned")]: "a file", [at("Source/folded/x.txt")]: "in a folder" } },
        { what: "0.4.0 goes over it, and what only 0.3.0 had is gone, with what was built of it", write: { [at("Binaries/built.dll")]: "built" }, install: "0.4.0", has: "0.4.0",
            files: { ...four, [at("Source/old")]: null, [at("Source/folded.purrnet-old")]: null, [at("Source/turned.purrnet-old")]: null, [at("Binaries")]: null, [at(".purrnet-new")]: null } },
        { what: "a zip with a file outside its folder is refused", install: "9.9.9", says: ["../evil.txt", "Nothing was installed"], has: "0.4.0", files: { ...four, "evil.txt": null } },
        { what: "a zip with another package's file is refused", install: "9.9.8", says: [`${other}/x.cpp`, "Nothing was installed"], has: "0.4.0", files: { ...four, [other]: null } },
        { what: "a zip that isn't the package is refused", install: "9.9.5", says: [`no ${layout.top}${purr}/${manifest}`, "Nothing was installed"], ...kept },
        { what: "a zip with a damaged file is refused", install: "9.9.4", says: ["Source/damaged.txt", "is damaged", "Nothing was installed"], has: "0.4.0", files: { ...four, [at("Source/damaged.txt")]: null } },
        { what: "where the new files can't be written, nothing of the old version has changed", write: { [at(".purrnet-new")]: "a file where they go first" }, install: "0.3.0", says: ["Couldn't write", "the disk has room"], ...kept },
        { what: "the test's file is taken away", delete: [at(".purrnet-new")], ...kept },
        { what: "an install that stops half way isn't taken for whole", install: "9.9.3", says: ["Couldn't write", "install again"], has: "0.4.0", files: { [at("Source/new.cpp")]: "new", [at(".purrnet-new")]: null } },
        { what: "...and installing again finishes it", install: "0.4.0", ...kept },
        ...git(".git"), ...git(".git/HEAD"),
        { what: "what an install set aside, or left where it was killed, is gone as the editor opens", clean: true, write: { [at("Source/held.dll.purrnet-old")]: "x", "Gone/Binaries/held.dll.purrnet-old": "x", [at(".purrnet-new/0")]: "x", "Half/.purrnet-new/0": "x" },
            has: "0.4.0", files: { ...four, [at("Source/held.dll.purrnet-old")]: null, Gone: null, Half: null, [at(".purrnet-new")]: null } },
        { what: "Remove takes the package's folder away, hidden files too", write: { [at("Source/.hidden")]: "x" }, remove: true, has: "", files: { [purr]: null } },
    ];
    return { zips, packages, expected: { folders: [purr, extra], versions: ["9.9.9", "9.9.8", "9.9.7", "9.9.6", "9.9.5", "9.9.4", "9.9.3", "9.9.2", "0.5.0-beta.1", "0.4.0", "0.3.0"], steps } };
}

export const publisher = "pcp_" + "b2".repeat(32), account = "pk_" + "c3".repeat(32);
const KEY = "Bearer pk_good+1"; // The window's, with a sign that a link has to spell

export async function startPackagesSite(engine, registered = []) {
    const { zips, packages, expected } = made(engine);
    const asked = [];
    // Another host, which a request is sent on to
    const elsewhere = await serve((request, response) => {
        asked.push({ path: "elsewhere", key: request.headers.authorization ?? "" });
        response.writeHead(200, { "content-type": "application/json" }).end(JSON.stringify({ url: `${builds.at}/files/v-040.zip` }));
    });
    const builds = await consensusBuilds({ tokens: { [account]: "account", [publisher]: "publisher" }, registered, other(request, body, say, response) {
        const url = new URL(request.url, "http://127.0.0.1"), key = request.headers.authorization ?? "";
        const id = url.searchParams.get("versionId");
        asked.push({ path: url.pathname, key, id });
        if (url.pathname === "/api/me") return key === KEY ? say(200, { username: "Tester" }) : say(401, { error: "Invalid API key" });
        if (url.pathname === "/api/packages") return url.searchParams.get("engine") === engine ? say(200, { packages }) : say(400, { error: "Invalid engine" });
        if (/^\/api\/packages\/p-\w+\/download$/.test(url.pathname)) {
            if (id === "v-401" || id === "v-403") return say(+id.slice(2), { error: "Refused" });
            if (id === "v-moved") return response.writeHead(302, { location: `${elsewhere.url}/download` }).end();
            return zips[id] ? say(200, { url: `${builds.at}/files/${id}.zip` }) : say(404, { error: "Version not found" });
        }
        const zip = zips[url.pathname.match(/^\/files\/([\w-]+)\.zip$/)?.[1]];
        return zip ? response.writeHead(200).end(zip) : say(404, { error: "Not found" });
    } });
    // A window that installed signed in and out, and v-moved signed in: [whether it's so, what]
    const keyChecks = () => {
        const withKey = (path) => asked.some((a) => a.path === path && a.key === KEY), files = asked.filter((a) => a.path.startsWith("/files/"));
        return [
            [withKey("/api/packages") && withKey("/api/packages/p-purr/download"), "purrnet.dev is asked with the account's key"],
            [files.length > 0 && !files.some((a) => a.key), "a zip's own host never gets the key"],
            [asked.some((a) => a.id === "v-moved" && a.key === KEY) && !asked.some((a) => a.path === "elsewhere" && a.key), "nor another host purrnet.dev sends the window on to"],
        ];
    };
    return { api: builds.api, asked, builds, expected, keyChecks, close: () => Promise.all([builds.close(), elsewhere.close()]) };
}
