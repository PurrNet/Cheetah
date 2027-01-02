// Which C# games keep the values they had: those with `[assembly: Settings(shards = true)]`, by that setting alone. What an object
// of theirs is on two servers has no answer yet, so to them `--say-copies` says nothing (Lowerer.Sharing.cs, HasObjects).
//
//   node compiler/tests/csharp_shards.mjs <dotnet> <purr-cs.dll> <work>
//
// Each of these folders of tests is lowered as it is and with the setting, whatever its classes look like.
import { spawn } from "node:child_process";
import fs from "node:fs";
import path from "node:path";
import { fileURLToPath } from "node:url";

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), "../csharp/tests");
const [dotnet, lowering, work] = process.argv.slice(2);
const FOLDERS = ["identity-objects", "identity-objects-heard", "identity-override-objects", "identity-player-objects", "static-classes", "data-picked", "sharded-lists"];

const lowered = (folder, out, ...more) => new Promise((resolve) => {
    const child = spawn(dotnet, [lowering, folder, "-o", out, ...more], { windowsHide: true, stdio: ["ignore", "pipe", "pipe"] });
    let said = "";
    child.stdout.on("data", (text) => said += text);
    child.stderr.on("data", (text) => said += text);
    child.on("error", (error) => resolve({ said: String(error), purr: null }));
    child.on("close", () => resolve({ said: said.replaceAll(out, "<out>"), purr: fs.existsSync(out) ? fs.readFileSync(out, "utf8") : null }));
});

// The folder's game with the setting, or without it
function game(name, shards) {
    const to = path.join(work, name + (shards ? "-shards" : ""));
    fs.rmSync(to, { recursive: true, force: true });
    fs.cpSync(path.join(root, name), to, { recursive: true });
    let has = false;
    for (const file of fs.readdirSync(to, { recursive: true }).filter((f) => f.endsWith(".cs")).map((f) => path.join(to, f))) {
        const text = fs.readFileSync(file, "utf8");
        if (!/\[assembly: Settings\(/.test(text)) continue;
        has = true;
        const without = text.replace(/shards = \w+, /, "");
        fs.writeFileSync(file, shards ? without.replace("[assembly: Settings(", "[assembly: Settings(shards = true, ") : without);
    }
    if (shards && !has) fs.writeFileSync(path.join(to, "ShardsOn.cs"), "[assembly: PurrNet.Cheetah.Settings(shards = true)]\n");
    return to;
}

const wrong = [];
await Promise.all(FOLDERS.map(async (name) => {
    for (const shards of [false, true]) {
        const folder = game(name, shards);
        const before = await lowered(folder, folder + ".before.purr"), after = await lowered(folder, folder + ".after.purr", "--say-copies");
        const where = name + (shards ? " with shards" : "");
        if (before.purr === null || after.purr === null) wrong.push(`${where} isn't lowered:\n${before.said}${after.said}`);
        else if (shards && (before.purr !== after.purr || before.said !== after.said)) wrong.push(`${where} isn't as it was`);
        else if (!shards && !/\n\/\/ plain values: .*\n$/.test(after.purr)) wrong.push(`${where} has no objects`);
    }
}));
for (const line of wrong) console.error(line);
console.log(`${FOLDERS.length} games, each with shards and without: ${wrong.length} wrong`);
process.exit(wrong.length ? 1 : 0);
