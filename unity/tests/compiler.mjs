// The editor's own C# compiler, and what the editor compiled a project's assemblies with, for the checks that compile
// one again by themselves (modules.mjs, install.mjs).

import { existsSync, readdirSync, readFileSync } from "node:fs";
import { basename, join } from "node:path";
import { editorData } from "./batch.mjs";

// { dotnet, csc }: a .NET SDK of the editor's own has both from Unity 6000.5 on, and a folder each before it
export function csharpCompiler(editor) {
    const data = editorData(editor);
    const host = process.platform === "win32" ? "dotnet.exe" : "dotnet";
    const sdks = join(data, "DotNetSdk", "sdk");
    const csc = (existsSync(sdks) ? readdirSync(sdks) : []).map((version) => join(sdks, version, "Roslyn", "bincore", "csc.dll")).find((file) => existsSync(file));
    const found = csc ? { dotnet: join(data, "DotNetSdk", host), csc } : { dotnet: join(data, "NetCoreRuntime", host), csc: join(data, "DotNetSdkRoslyn", "csc.dll") };
    for (const file of Object.values(found)) if (!existsSync(file)) throw new Error(`the editor has no C# compiler at ${file}`);
    return found;
}

// Unity 7 compiles with MSBuild, which keeps no compiler command (Library/Bee has none): it keeps what each assembly is
// made of, one file for each configuration. Those files' names, with the assemblies of each; none on Unity 6.
export function msbuildRecords(project) {
    const folder = join(project, "Library", "MSBuild", "ProjectData");
    if (!existsSync(folder)) return [];
    return readdirSync(folder).filter((entry) => entry.endsWith(".json")).map((entry) => ({
        name: entry.slice(0, -".json".length),
        assemblies: JSON.parse(readFileSync(join(folder, entry), "utf8").replace(/^\uFEFF/, "")).projects ?? [],
    }));
}

// The compiler's options (a line each, for an .rsp file) for one of those assemblies, written to `out` without its
// extension. `reference` gives the path of each assembly it references.
export function msbuildCommand(project, assembly, out, reference = (path) => path) {
    const own = join(project, "Library", "MSBuild", "ResponseFiles", `${assembly.name}.rsp`); // Its csc.rsp's options
    const additional = join(project, "Library", "MSBuild", "ProjectPath.UnityAdditionalFile.txt");
    // Unity takes an assembly it built before for another project from its cache, and then the file named here was never
    // written: the one the editor loads is there either way
    const built = (path) => existsSync(path) ? path : join(project, "Library", "ScriptAssemblies", basename(path.replaceAll("\\", "/")));
    return [
        "-target:library", "-optimize+", "-deterministic", "-debug:portable", `-langversion:${assembly.langVersion}`, `-unsafe${assembly.allowUnsafeBlocks ? "+" : "-"}`,
        "-nowarn:CS0169,CS0649,CS0282,CS1701,CS1702", // As Unity has them on every version
        `-out:"${out}.dll"`, `-refout:"${out}.ref.dll"`,
        ...(existsSync(additional) ? [`-additionalfile:"${additional}"`] : []),
        ...assembly.defines.map((define) => `-define:${define}`),
        ...assembly.referencePaths.map((path) => `-r:"${reference(built(path))}"`),
        ...assembly.analyzerPaths.map((path) => `-analyzer:"${path}"`),
        ...(existsSync(own) ? readFileSync(own, "utf8").replace(/^\uFEFF/, "").split(/\r?\n/).filter(Boolean) : []),
        ...assembly.sourceFiles.map((path) => `"${path}"`),
    ].join("\n");
}
