// A real TypeScript language service with @purrnet/ts-plugin and saved declaration updates.
import { statSync } from "node:fs";
import { join, resolve } from "node:path";
import ts from "@typescript/typescript6";
import init from "../packages/ts-plugin/dist/index.js";

const norm = (p) => resolve(p).replace(/\\/g, "/");

export function createPluginService(projectDir, extraFiles = new Map()) {
    const configPath = norm(join(projectDir, "tsconfig.json"));
    const read = ts.readConfigFile(configPath, ts.sys.readFile);
    if (read.error) {
        throw new Error(ts.flattenDiagnosticMessageText(read.error.messageText, "\n"));
    }
    const parsed = ts.parseJsonConfigFileContent(read.config, ts.sys, norm(projectDir), undefined, configPath);

    const extras = new Map();
    for (const [k, v] of extraFiles) extras.set(norm(k), v);

    const allFiles = [...parsed.fileNames.map(norm), ...extras.keys()];
    const versions = new Map();
    for (const f of allFiles) versions.set(f, 1);

    let projectLookups = 0;
    let programReads = 0;

    const host = {
        getScriptFileNames: () => allFiles,
        getScriptVersion: (fileName) => fileName.endsWith("/purr.generated.d.ts")
            ? String(statSync(fileName, { bigint: true, throwIfNoEntry: false })?.mtimeNs)
            : String(versions.get(norm(fileName)) ?? 1),
        getScriptSnapshot: (fileName) => {
            const key = norm(fileName);
            if (extras.has(key)) return ts.ScriptSnapshot.fromString(extras.get(key));
            const text = ts.sys.readFile(fileName);
            return text !== undefined ? ts.ScriptSnapshot.fromString(text) : undefined;
        },
        getCurrentDirectory: () => norm(projectDir),
        getCompilationSettings: () => parsed.options,
        getDefaultLibFileName: (options) => ts.getDefaultLibFilePath(options),
        fileExists: (f) => extras.has(norm(f)) || ts.sys.fileExists(f),
        readFile: (f) => extras.has(norm(f)) ? extras.get(norm(f)) : ts.sys.readFile(f),
        readDirectory: ts.sys.readDirectory,
        directoryExists: ts.sys.directoryExists,
        getDirectories: ts.sys.getDirectories,
    };

    const baseService = ts.createLanguageService(host, ts.createDocumentRegistry());
    const origGetProgram = baseService.getProgram.bind(baseService);
    baseService.getProgram = () => {
        programReads++;
        return origGetProgram();
    };
    const pluginModule = init({ typescript: ts });
    const service = pluginModule.create({
        languageService: baseService,
        languageServiceHost: host,
        project: {
            getProjectName: () => {
                projectLookups++;
                return configPath;
            },
            getCurrentDirectory: () => {
                projectLookups++;
                return norm(projectDir);
            },
        },
        serverHost: ts.sys,
        config: {},
    });

    return {
        service,
        getProjectLookups: () => projectLookups,
        getProgramReads: () => programReads,
        resetCounters: () => {
            projectLookups = 0;
            programReads = 0;
        },
        bumpVersion: (fileName) => {
            const key = norm(fileName);
            versions.set(key, (versions.get(key) ?? 1) + 1);
        },
    };
}
