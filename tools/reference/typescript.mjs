// The web packages' API for tools/reference.mjs, read by TypeScript's own compiler: what each package's index exports, with
// its TSDoc. Needs `npm ci` in web/ (the packages find each other, and the compiler, in its node_modules).

import { createRequire } from 'node:module';
import { join, relative } from 'node:path';

/** The exported types and functions of `packages`: `{ package, entry }`, the entry a source file of it. */
export function readTypeScript(root, packages) {
    const web = join(root, 'web');
    const ts = createRequire(join(web, 'packages/vite/'))('@typescript/typescript6');
    const program = ts.createProgram(packages.map(p => join(web, 'packages', p.entry)), {
        target: ts.ScriptTarget.ESNext, module: ts.ModuleKind.NodeNext, moduleResolution: ts.ModuleResolutionKind.NodeNext,
        strict: true, noEmit: true, skipLibCheck: true, jsx: ts.JsxEmit.ReactJSX, stripInternal: true,
    });
    const checker = program.getTypeChecker();
    const flags = ts.TypeFormatFlags.NoTruncation | ts.TypeFormatFlags.WriteArrowStyleSignature | ts.TypeFormatFlags.UseAliasDefinedOutsideCurrentScope;
    const types = [], left = [], seen = new Set();

    const declared = symbol => symbol.flags & ts.SymbolFlags.Alias ? checker.getAliasedSymbol(symbol) : symbol;
    const internal = symbol => symbol.getJsDocTags(checker).some(t => t.name === 'internal' || t.name === 'deprecated') || /^\s*@internal\b/.test(words(symbol));
    // A comment as it's written: TypeScript itself takes an `@` in the middle of a line for a tag, and ends the text there
    const text = node => {
        const doc = ts.getJSDocCommentsAndTags(ts.isVariableDeclaration(node) ? node.parent.parent : node).filter(ts.isJSDoc).at(-1);
        if (!doc) return '';
        const lines = doc.getText().replace(/^\/\*\*|\*\/$/g, '').split('\n').map(l => l.replace(/^\s*\* ?/, '').trimEnd());
        const kept = [];
        for (let on = true, i = 0; i < lines.length; i++) {
            const tag = /^\s*@(example|remarks|param|returns?|throws|see|default|template|typeParam)\b\s*(.*)$/.exec(lines[i]);
            if (tag) on = tag[1] === 'example' || tag[1] === 'remarks';
            if (on) kept.push(tag ? `\n${tag[2]}` : lines[i]);
        }
        return fenced(kept.join('\n')).replace(/\{@link(?:code)?\s+([^}|\s]+)[^}]*\}/g, '`$1`').trim();
    };
    // An example is indented, after an empty line, as Markdown has it
    const fenced = text => text.replace(/(?<=\n[ \t]*\n) {2,}\S.*(?:\n(?:[ \t]*\n)* {2,}\S.*)*/g, code => {
        const lines = code.split('\n'), indent = Math.min(...lines.filter(l => l.trim()).map(l => /^ */.exec(l)[0].length));
        return `\`\`\`ts\n${lines.map(l => l.slice(indent)).join('\n')}\n\`\`\``;
    });
    const words = symbol => (symbol.declarations ?? []).map(text).find(Boolean) ?? '';
    const at = symbol => relative(web, symbol.declarations[0].getSourceFile().fileName).replace(/\\/g, '/');
    const hidden = declaration => ts.getCombinedModifierFlags(declaration) & (ts.ModifierFlags.Private | ts.ModifierFlags.Protected)
        || (declaration.name && ts.isPrivateIdentifier(declaration.name));

    // As the source has it, with its parameters' names and defaults, and no body
    const written = (node, name) => {
        const of = n => n.getText().replace(/\s+/g, ' ');
        // `_from` is `from`, as its comment calls it: the _ says to TypeScript that a body leaves it unused
        const parameters = node.parameters.filter(p => of(p.name) !== 'this').map(p => {
            const kind = p.type ? `: ${of(p.type)}` : p.initializer ? '' : `: ${checker.typeToString(checker.getTypeAtLocation(p), p, flags)}`;
            return `${p.dotDotDotToken ? '...' : ''}${of(p.name).replace(/^_(?=\w)/, '')}${p.questionToken ? '?' : ''}${kind}${p.initializer ? ` = ${of(p.initializer)}` : ''}`;
        }).join(', ');
        const signature = checker.getSignatureFromDeclaration(node);
        const returns = ts.isConstructorDeclaration(node) ? '' : `: ${node.type ? of(node.type) : checker.typeToString(checker.getReturnTypeOfSignature(signature), node, flags)}`;
        return `${name}${node.typeParameters ? `<${node.typeParameters.map(of).join(', ')}>` : ''}(${parameters})${returns}`;
    };
    // Every overload that's told of; the one with the body isn't callable where there are others
    const callable = nodes => { const open = nodes.filter(n => !n.body); return open.length && nodes.length > 1 ? open : nodes; };

    const members = (symbols, isStatic) => symbols.flatMap(symbol => {
        const nodes = (symbol.declarations ?? []).filter(d => !hidden(d));
        if (!nodes.length || symbol.name.startsWith('_') || symbol.name === 'prototype' || internal(symbol)) return [];
        const own = nodes[0].getSourceFile().fileName;
        if (own.includes('node_modules') && !own.includes('packages')) return [];
        const base = { name: symbol.name, static: isStatic, summary: words(symbol), file: at(symbol) };
        const calls = nodes.filter(n => ts.isMethodDeclaration(n) || ts.isMethodSignature(n) || ts.isFunctionDeclaration(n));
        if (calls.length) return callable(calls).map(n => ({ ...base, kind: 'method', signature: written(n, symbol.name) }));
        if (ts.isEnumMember(nodes[0])) return [{ ...base, kind: 'value', signature: symbol.name }];
        if (symbol.flags & (ts.SymbolFlags.Class | ts.SymbolFlags.Interface | ts.SymbolFlags.TypeAlias | ts.SymbolFlags.Enum | ts.SymbolFlags.Module)) return [];
        const written_ = nodes[0].type ? nodes[0].type.getText().replace(/\s+/g, ' ') : checker.typeToString(checker.getTypeOfSymbolAtLocation(symbol, nodes[0]), nodes[0], flags);
        const optional = symbol.flags & ts.SymbolFlags.Optional ? '?' : '';
        return [{ ...base, kind: 'property', signature: `${symbol.name}${optional}: ${written_}` }];
    });

    const type = (symbol, name, from) => {
        if (internal(symbol)) return;
        const summary = words(symbol), nodes = symbol.declarations ?? [];
        const own = `packages/${from.split('/')[1]}/src/`;
        if (!at(symbol).startsWith(own) || seen.has(symbol)) return; // What a package hands on from another is on the other's page
        seen.add(symbol);
        const f = symbol.flags, is = flag => (f & flag) !== 0;
        if (!summary) left.push(name);
        const made = { name, package: from, file: at(symbol), summary, members: [], ...!summary && { unsaid: true } };
        const of = node => node.getText().replace(/\s+/g, ' ');
        const node = nodes.find(n => ts.isClassDeclaration(n) || ts.isInterfaceDeclaration(n)) ?? nodes[0];
        const generic = node.typeParameters ? `<${node.typeParameters.map(p => p.name.getText()).join(', ')}>` : '';
        made.name = name + generic;
        made.kind = is(ts.SymbolFlags.Class) ? 'class' : is(ts.SymbolFlags.Interface) ? 'interface' : is(ts.SymbolFlags.Enum) ? 'enum'
            : is(ts.SymbolFlags.TypeAlias) && !is(ts.SymbolFlags.Variable) ? 'type' : is(ts.SymbolFlags.Function) ? 'function' : is(ts.SymbolFlags.Module) ? 'namespace' : 'constant';
        const up = node.heritageClauses?.find(h => h.token === ts.SyntaxKind.ExtendsKeyword)?.types[0];
        if (up) made.base = of(up);
        if (is(ts.SymbolFlags.Class)) {
            const built = callable(node.members.filter(m => ts.isConstructorDeclaration(m) && !hidden(m)));
            for (const c of built) {
                const said = text(c);
                if (said) made.members.push({ name: 'new', kind: 'constructor', static: false, signature: written(c, `new ${name}`), summary: said, file: at(symbol) });
            }
            made.members.push(...members([...symbol.exports.values()], true));
        }
        if (is(ts.SymbolFlags.Class) || is(ts.SymbolFlags.Interface)) made.members.push(...members([...(symbol.members?.values() ?? [])].filter(m => m.name !== '__constructor' && m.name !== '__index'), false));
        else if (is(ts.SymbolFlags.Enum)) made.members = members([...symbol.exports.values()], false);
        else if (made.kind === 'function') made.signatures = callable(nodes.filter(n => ts.isFunctionDeclaration(n))).map(n => written(n, name));
        else if (made.kind === 'type') {
            if (ts.isTypeLiteralNode(node.type)) made.members = members([...checker.getTypeAtLocation(node).getProperties()], false);
            // With a comment on a line, as it's written: in one line the rest would be part of the comment
            else made.signatures = [`type ${made.name} =${/\/\/ /.test(node.type.getText()) ? `\n${node.type.getText().split('\n').map(l => `    ${l.trim()}`).join('\n')}` : ` ${of(node.type)}`}`];
        }
        if (made.kind === 'constant') {
            const shown = checker.getTypeOfSymbolAtLocation(symbol, node), calls = shown.getCallSignatures();
            if (calls.length) { made.kind = 'function'; made.signatures = calls.map(c => name + checker.signatureToString(c, node, flags & ~ts.TypeFormatFlags.WriteArrowStyleSignature)); }
            else made.members = members(shown.getProperties(), false);
        }
        if (is(ts.SymbolFlags.Module)) made.members.push(...members([...symbol.exports.values()], true));
        if (made.signatures?.some(s => s.includes('DecoratorContext'))) made.kind = 'decorator';
        types.push(made);
        // What a namespace, or a class with one beside it, holds: Physics3D.Body
        if (is(ts.SymbolFlags.Module)) for (const inner of symbol.exports.values()) {
            const to = declared(inner);
            if (to.flags & (ts.SymbolFlags.Class | ts.SymbolFlags.Interface | ts.SymbolFlags.TypeAlias | ts.SymbolFlags.Enum | ts.SymbolFlags.Module)) type(to, `${name}.${inner.name}`, from);
        }
    };
    for (const p of packages) {
        const source = program.getSourceFile(join(web, 'packages', p.entry).replace(/\\/g, '/'));
        for (const symbol of checker.getExportsOfModule(checker.getSymbolAtLocation(source))) type(declared(symbol), symbol.name, p.package);
    }
    return { types, left };
}
