// Tests for @purrnet/ts-plugin: spins up a real TypeScript LanguageService
// wrapped by the plugin factory and verifies clean files, refused files, non-simulated files, and cache invalidation.
//
//   node web/tests/ts_plugin.mjs

import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import { join, resolve } from "node:path";
import { fileURLToPath } from "node:url";
import ts from "@typescript/typescript6";
import { createPluginService } from "./ts_service.mjs";

const web = resolve(fileURLToPath(new URL("..", import.meta.url)));
const norm = (p) => resolve(p).replace(/\\/g, "/");

let passed = 0;

// Test 1: Clean simulated file -> 0 Purr diagnostics
{
    const dir = join(web, "tests", "lower", "character3d");
    const file = norm(join(dir, "src", "player.ts"));
    const { service } = createPluginService(dir);

    const diagnostics = service.getSemanticDiagnostics(file);
    const purr = diagnostics.filter((d) => d.source === "purr");
    assert.equal(purr.length, 0, `expected 0 Purr diagnostics in clean file, got:\n${purr.map((d) => d.messageText).join("\n")}`);
    console.log("ok: clean simulated file (character3d/src/player.ts) produces 0 Purr diagnostics");
    passed++;
}

// Test 2: Refused simulated file -> exact PTSxxxx codes, valid spans, right lines, no PTS0010
{
    const dir = join(web, "tests", "lower", "refused");
    const file = norm(join(dir, "src", "refused.ts"));
    const { service, bumpVersion } = createPluginService(dir);

    const diagnostics = service.getSemanticDiagnostics(file);
    const purr = diagnostics.filter((d) => d.source === "purr");
    const sourceFile = service.getProgram().getSourceFile(file);
    assert.ok(sourceFile, "expected sourceFile in program");

    // Parse all expected non-PTS0010 codes from `// expect: ...` comments in refused.ts
    const expected = [];
    readFileSync(file, "utf8").split(/\r?\n/).forEach((lineText, idx) => {
        const match = /\/\/ expect: ((?:PTS\d{4} ?)+)/.exec(lineText);
        if (!match) return;
        for (const code of match[1].trim().split(" ")) {
            if (code === "PTS0010") continue;
            expected.push({ line: idx + 1, code });
        }
    });

    assert.ok(expected.length > 0, "expected refusal comments in refused.ts");

    // Verify no PTS0010 diagnostic is duplicated by the plugin
    const pts0010 = purr.filter((d) => d.code === 90010 || String(d.messageText).includes("[PTS0010]"));
    assert.equal(pts0010.length, 0, `expected no duplicate PTS0010 diagnostics, got ${pts0010.length}`);

    // Verify every Purr diagnostic has category Error, source "purr", [PTSxxxx] prefix, matching numeric code, and valid span
    const actual = [];
    for (const d of purr) {
        assert.equal(d.category, ts.DiagnosticCategory.Error, "expected DiagnosticCategory.Error");
        assert.equal(d.source, "purr", "expected source 'purr'");
        assert.equal(d.file, sourceFile, "expected diagnostic file to match sourceFile");
        assert.equal(typeof d.start, "number", "expected numeric start");
        assert.equal(typeof d.length, "number", "expected numeric length");
        assert.ok(d.start >= 0 && d.start < sourceFile.text.length, `start ${d.start} out of bounds`);
        assert.ok(d.length >= 1 && d.start + d.length <= sourceFile.text.length, `length ${d.length} out of bounds at ${d.start}`);

        const msg = ts.flattenDiagnosticMessageText(d.messageText, "\n");
        const codeMatch = /^\[(PTS\d{4})\] /.exec(msg);
        assert.ok(codeMatch, `expected [PTSxxxx] prefix in message: ${msg}`);
        const codeStr = codeMatch[1];
        assert.equal(d.code, 90000 + Number(codeStr.slice(3)), `numeric code mismatch for ${codeStr}`);

        const { line } = sourceFile.getLineAndCharacterOfPosition(d.start);
        actual.push({ line: line + 1, code: codeStr });
    }

    const format = (entry) => `${entry.line}:${entry.code}`;
    const expectedList = expected.map(format);
    const actualList = actual.map(format);
    const missing = expectedList.filter((e) => !actualList.includes(e));
    const extra = actualList.filter((a) => !expectedList.includes(a));
    assert.deepEqual(missing, [], `missing Purr diagnostics: ${missing.join(", ")}`);
    assert.deepEqual(extra, [], `unexpected Purr diagnostics: ${extra.join(", ")}`);
    assert.equal(actualList.length, expectedList.length, "diagnostic count mismatch");

    // Verify Windows backslash path query also matches the same diagnostics
    const altPathDiagnostics = service.getSemanticDiagnostics(join(dir, "src", "refused.ts"));
    assert.equal(altPathDiagnostics.filter((d) => d.source === "purr").length, purr.length);

    // Verify cache invalidation on script version change still yields the same diagnostics
    bumpVersion(file);
    const afterInvalidate = service.getSemanticDiagnostics(file).filter((d) => d.source === "purr");
    assert.equal(afterInvalidate.length, purr.length);

    console.log(`ok: refused simulated file (refused/src/refused.ts) produced all ${purr.length} expected PTSxxxx diagnostics with valid spans and 0 duplicate PTS0010`);
    passed++;
}

// Test 3: Non-simulated file -> skipped cleanly with 0 overhead
{
    const dir = join(web, "tests", "lower", "character3d");
    const plainFile = norm(join(dir, "src", "plain.ts"));
    const extras = new Map([
        [plainFile, "export const count = 42;\nconsole.log(count);\n"],
    ]);
    const { service, getProjectLookups, getProgramReads, resetCounters } = createPluginService(dir, extras);

    // Warm up base TS program
    service.getProgram();
    resetCounters();

    const diagnostics = service.getSemanticDiagnostics(plainFile);
    const purr = diagnostics.filter((d) => d.source === "purr");
    assert.equal(purr.length, 0, "expected 0 Purr diagnostics on non-simulated file");
    assert.equal(getProjectLookups(), 0, "expected non-simulated file to skip project lookup and lowering completely");
    assert.equal(getProgramReads(), 0, "expected non-simulated file to bail before calling getProgram()");

    // Verify unrelated LanguageService methods are forwarded through the proxy
    const syntactic = service.getSyntacticDiagnostics(plainFile);
    assert.equal(syntactic.length, 0);

    console.log("ok: non-simulated file skipped cleanly with 0 lowering overhead");
    passed++;
}

// Test 4: A class under a simulated class of another file, in a file that names none of the framework's classes
{
    const dir = join(web, "tests", "lower", "refused");
    const file = norm(join(dir, "src", "inherit_files.ts"));
    const { service } = createPluginService(dir);
    const purr = service.getSemanticDiagnostics(file).filter((d) => d.source === "purr");
    const sourceFile = service.getProgram().getSourceFile(file);
    const lines = purr.map((d) => `${sourceFile.getLineAndCharacterOfPosition(d.start).line + 1}:${d.code}`);
    assert.deepEqual(lines, ["8:90002"], `expected inherit_files.ts's PTS0002 at line 8, got: ${lines.join(", ")}`);
    console.log("ok: a class under another file's simulated class (refused/src/inherit_files.ts) gets its diagnostic");
    passed++;
}

// Test 5: A helper method, with no mark: nothing where it's valid, called or not, and an error where the match meets the page
{
    const linesOf = (fixture) => {
        const dir = join(web, "tests", "lower", fixture);
        const file = norm(join(dir, "src", "game.ts"));
        const { service } = createPluginService(dir);
        const purr = service.getSemanticDiagnostics(file).filter((d) => d.source === "purr");
        const sourceFile = service.getProgram().getSourceFile(file);
        const expected = readFileSync(file, "utf8").split("\n").flatMap((line, at) => {
            const code = /\/\/ expect: PTS(\d{4})/.exec(line)?.[1];
            return code ? [`${at + 1}:9${code}`] : [];
        });
        return [purr.map((d) => `${sourceFile.getLineAndCharacterOfPosition(d.start).line + 1}:${d.code}`).sort(), expected.sort()];
    };
    for (const fixture of ["helpers", "unmarked"]) assert.deepEqual(linesOf(fixture)[0], [], `${fixture}/src/game.ts has no error`);
    const [got, expected] = linesOf("helpers-refused");
    assert.ok(expected.length > 0);
    assert.deepEqual(got, expected);
    console.log("ok: a helper method is an error in the editor only where the match meets the page");
    passed++;
}

// Test 6: The editor writes the type that an `any` is told to be, and brings i32 in where the file has none
{
    const dir = join(web, "tests", "lower", "any-refused");
    const { service } = createPluginService(dir);
    const fixed = (name, line) => {
        const file = norm(join(dir, "src", name)), text = readFileSync(file, "utf8"), start = text.indexOf(line) + line.indexOf("any");
        const said = service.getSemanticDiagnostics(file).filter((d) => d.source === "purr" && d.start === start);
        assert.equal(said.length, 1, `${line} has one error`);
        assert.ok(service.getSupportedCodeFixes(file).includes(String(said[0].code)), "the editor knows that its code has fixes");
        const fixes = service.getCodeFixesAtPosition(file, start, start + said[0].length, [said[0].code], {}, {}).filter((f) => f.fixName === "purrType");
        assert.ok(fixes.length < 2);
        return fixes.map((f) => {
            const changes = [...f.changes[0].textChanges].sort((a, b) => b.span.start - a.span.start);
            const after = changes.reduce((t, c) => t.slice(0, c.span.start) + c.newText + t.slice(c.span.start + c.span.length), text);
            return [f.description, after.split(/\r?\n/).filter((l, i) => l !== text.split(/\r?\n/)[i]).map((l) => l.replace(/ *\/\/.*/, "").trim())];
        });
    };
    assert.deepEqual(fixed("game.ts", "length: any;"), [["Write i32", ["length: i32;"]]]);
    assert.deepEqual(fixed("game.ts", "names: Array<any>"), [["Write string", ['names: Array<string> = ["a"];']]]);
    assert.deepEqual(fixed("game.ts", "mixed: any"), [], "what gets values of several types has no fix");
    assert.deepEqual(fixed("counter.ts", "n: any"), [["Write i32", ['import { Simulated, type i32 } from "@purrnet/cheetah";', "n: i32 = 0;"]]]);
    console.log("ok: the editor writes the type that an any is told to be");
    passed++;
}

console.log(`passed (${passed} tests)`);
