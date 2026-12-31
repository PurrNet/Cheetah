// What TypeScript says of the project's files, kept from one lowering to the next. A save changes one file, and TypeScript's own builder knows
// which others can read otherwise for it: those that name something whose declaration isn't what it was. Only they are checked again.

import ts from "@typescript/typescript6";

/** TypeScript's errors of each file, of one program after another. */
export class Errors {
    private last: ts.SemanticDiagnosticsBuilderProgram | undefined;

    /** Those of `file` in `program`. A host of `createIncrementalCompilerHost` read its files, and one that didn't change is the last program's own. */
    in(program: ts.Program): (file: ts.SourceFile) => readonly ts.Diagnostic[] {
        const had = new Set(this.last?.getSourceFiles()), has = new Set(program.getSourceFiles());
        // (The builder asks what a file declares for all now, but not what it did before)
        if ([...had].some(f => !has.has(f) && isForAll(f)) || [...has].some(f => !had.has(f) && isForAll(f))) this.last = undefined;
        const now = this.last = ts.createSemanticDiagnosticsBuilderProgram(program, { createHash: text => ts.sys.createHash!(text) }, this.last);
        now.getSemanticDiagnosticsOfNextAffectedFile(undefined, () => true); // (Forgets those of each file that can read otherwise, and checks none)
        return file => [...program.getSyntacticDiagnostics(file), ...now.getSemanticDiagnostics(file)];
    }
}

/** Whether files that don't import `file` read what it declares: a script's variables, `declare global { }`, `declare module "./unit.js" { }`. */
function isForAll(file: ts.SourceFile): boolean {
    return !ts.isExternalModule(file) || file.statements.some(s => ts.isModuleDeclaration(s) && (ts.isStringLiteral(s.name) || !!(s.flags & ts.NodeFlags.GlobalAugmentation)));
}
