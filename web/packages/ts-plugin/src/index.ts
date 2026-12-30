// TypeScript language-service plugin for PurrNet Cheetah simulated TypeScript.
// Wraps getSemanticDiagnostics to surface the lowering's PTSxxxx diagnostics live in editors.

import { existsSync } from "node:fs";
import { basename, dirname, join, resolve } from "node:path";
import type ts from "@typescript/typescript6";
import { Frontend, holdsPacket, holdsSimulated, SIMULATED_TEXT, type Lowered, type Problem } from "@purrnet/vite/lower";

const NODE_MODULES_RE = /[\\/]node_modules[\\/]/;
const DECLARATION_FILE_RE = /\.d\.[cm]?ts$/i;
const TSCONFIG_RE = /(?:^|[\\/])tsconfig[^\\/]*\.json$/i;
const TOKEN_RE = /^(@?[A-Za-z_$][A-Za-z0-9_$]*|"(?:\\.|[^"\\])*"|'(?:\\.|[^'\\])*'|\d[\d_.]*|[^\s;,)}\]]+)/;
const IS_WINDOWS = process.platform === "win32";

interface CachedProject {
    frontend: Frontend;
    lowered: Lowered | null;
    versionStamp: string;
}

function normalizePath(filePath: string): string {
    const normalized = resolve(filePath).replace(/\\/g, "/");
    return IS_WINDOWS ? normalized.toLowerCase() : normalized;
}

function isSkippableFile(fileName: string): boolean {
    return NODE_MODULES_RE.test(fileName) || DECLARATION_FILE_RE.test(fileName);
}

function findProjectRoot(info: ts.server.PluginCreateInfo, fileName: string): string | null {
    const projectName = info.project?.getProjectName?.();
    if (projectName && TSCONFIG_RE.test(projectName)) {
        const dir = dirname(resolve(projectName));
        if (existsSync(join(dir, "tsconfig.json"))) return dir;
    }

    const projDir = info.project?.getCurrentDirectory?.();
    if (projDir && existsSync(join(projDir, "tsconfig.json"))) return resolve(projDir);

    const hostDir = info.languageServiceHost.getCurrentDirectory?.();
    if (hostDir && existsSync(join(hostDir, "tsconfig.json"))) return resolve(hostDir);

    let dir = dirname(resolve(fileName));
    for (;;) {
        if (existsSync(join(dir, "tsconfig.json"))) return dir;
        const parent = dirname(dir);
        if (parent === dir) return null;
        dir = parent;
    }
}

function computeVersionStamp(host: ts.LanguageServiceHost, currentFile: string): string {
    const files = host.getScriptFileNames();
    const seen = new Set<string>();
    const entries: string[] = [];

    for (const file of files) {
        // Shared signatures can change without a single .ts file being saved.
        if (isSkippableFile(file) && !/[\\/]purr\.generated\.d\.ts$/i.test(file)) continue;
        seen.add(file);
        entries.push(`${file}\0${host.getScriptVersion(file)}`);
    }

    if (!seen.has(currentFile)) {
        entries.push(`${currentFile}\0${host.getScriptVersion(currentFile)}`);
    }

    entries.sort();
    return entries.join("\n");
}

function diagnosticCode(code: string): number {
    const match = /^PTS(\d+)$/.exec(code);
    return match ? 90000 + Number(match[1]) : 90000;
}

function computeSpan(sourceFile: ts.SourceFile, line: number, column: number): { start: number; length: number } {
    const text = sourceFile.text;
    if (text.length === 0) return { start: 0, length: 0 };

    const lineStarts = sourceFile.getLineStarts();
    const lineIndex = Math.max(0, Math.min(line - 1, lineStarts.length - 1));
    const lineStart = lineStarts[lineIndex]!;
    const nextLineStart = lineIndex + 1 < lineStarts.length ? lineStarts[lineIndex + 1]! : text.length;

    let lineEnd = nextLineStart;
    while (lineEnd > lineStart && (text[lineEnd - 1] === "\n" || text[lineEnd - 1] === "\r")) {
        lineEnd--;
    }

    const maxCol = Math.max(0, lineEnd - lineStart);
    const colIndex = Math.max(0, Math.min(column - 1, maxCol));
    const pos = sourceFile.getPositionOfLineAndCharacter(lineIndex, colIndex);
    const start = pos < text.length ? pos : text.length - 1;

    const slice = text.slice(start, lineEnd);
    const tokenMatch = TOKEN_RE.exec(slice);
    const rawLength = tokenMatch ? tokenMatch[0].length : Math.max(1, lineEnd - start);
    const length = Math.max(1, Math.min(rawLength, text.length - start));
    return { start, length };
}

function toDiagnostic(
    sourceFile: ts.SourceFile,
    problem: Problem,
    category: ts.DiagnosticCategory,
): ts.Diagnostic {
    const { start, length } = computeSpan(sourceFile, problem.line, problem.column);
    return {
        file: sourceFile,
        start,
        length,
        messageText: `[${problem.code}] ${problem.message}`,
        category,
        code: diagnosticCode(problem.code),
        source: "purr",
    };
}

function init(modules: { typescript: typeof ts }): ts.server.PluginModule {
    const tsModule = modules.typescript;

    return {
        create(info: ts.server.PluginCreateInfo): ts.LanguageService {
            const cache = new Map<string, CachedProject>();

            const proxy: ts.LanguageService = Object.create(null);
            for (const key in info.languageService) {
                const k = key as keyof ts.LanguageService;
                const value = info.languageService[k];
                if (typeof value === "function") {
                    (proxy as unknown as Record<string, unknown>)[k] = (...args: unknown[]) =>
                        (value as (...a: unknown[]) => unknown).apply(info.languageService, args);
                } else {
                    (proxy as unknown as Record<string, unknown>)[k] = value;
                }
            }

            proxy.getSemanticDiagnostics = (fileName: string): ts.Diagnostic[] => {
                const prior = info.languageService.getSemanticDiagnostics(fileName);
                if (isSkippableFile(fileName)) return prior;

                // A file that names none of the framework's words, and has no class that extends another, has none
                const snapshot = info.languageServiceHost.getScriptSnapshot(fileName);
                const text = snapshot?.getText(0, snapshot.getLength());
                if (text !== undefined && !SIMULATED_TEXT.test(text) && !/\bextends\b/.test(text)) return prior;

                const program = info.languageService.getProgram();
                const sourceFile = program?.getSourceFile(fileName);
                if (!program || !sourceFile || sourceFile.isDeclarationFile) return prior;
                // One whose class extends a simulated class of another file (class Coin extends Pickup) has one too
                const checker = program.getTypeChecker();
                if (!holdsSimulated(checker, sourceFile) && !holdsPacket(checker, sourceFile)) return prior;

                try {
                    const root = findProjectRoot(info, fileName);
                    if (!root) return prior;

                    const rootKey = normalizePath(root);
                    const versionStamp = computeVersionStamp(info.languageServiceHost, fileName);

                    let entry = cache.get(rootKey);
                    if (!entry) {
                        entry = { frontend: new Frontend(root), lowered: null, versionStamp: "" };
                        cache.set(rootKey, entry);
                    }

                    if (!entry.lowered || entry.versionStamp !== versionStamp) {
                        entry.lowered = entry.frontend.lower({ title: basename(root) || "game" });
                        entry.versionStamp = versionStamp;
                    }

                    const targetFile = normalizePath(fileName);
                    const purrDiagnostics: ts.Diagnostic[] = [];
                    for (const problem of entry.lowered.problems) {
                        // TypeScript already reports its own syntactic/semantic diagnostics.
                        if (problem.code === "PTS0010") continue;
                        if (normalizePath(problem.file) !== targetFile) continue;
                        purrDiagnostics.push(toDiagnostic(sourceFile, problem, tsModule.DiagnosticCategory.Error));
                    }

                    if (purrDiagnostics.length === 0) return prior;
                    return [...prior, ...purrDiagnostics];
                } catch {
                    return prior;
                }
            };

            return proxy;
        },
    };
}

export default init;
export { init };
