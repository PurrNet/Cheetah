// A test project's copy (batch.mjs's copyProject) as Unity 6000.5 and newer read it, whose compiler has C# 11. With
// `preview` in Assets/csc.rsp, which is every package's too, that compiler takes Unity's own test framework for C# 14
// and stops with CS0023. So the copy says 11, as the package writes it in a project of these editors.

import { readdirSync, readFileSync, writeFileSync } from "node:fs";
import { join } from "node:path";

export function isNewer(version) {
    const [major, minor] = version.split(".").map(Number);
    return major > 6000 || (major === 6000 && minor >= 5);
}

export function writeNewer(copy) {
    for (const name of readdirSync(join(copy, "Assets"), { recursive: true })) {
        if (!/(^|[\\/])csc\.rsp$/.test(name)) continue;
        const file = join(copy, "Assets", name), text = readFileSync(file, "utf8");
        writeFileSync(file, text.replace("-langversion:preview", "-langversion:11"));
    }
}
