// The Godot addon's GDScript API for tools/reference.mjs: each script with a `class_name` and a `##` comment, its members
// and its inner classes. Godot's own `--doctool` leaves out a script that doesn't load outside a whole project, so the
// lines are read here: a script's own declarations stand at its first column, an inner class's one tab in.

import { readFileSync, readdirSync } from 'node:fs';
import { join, relative } from 'node:path';

/** What `##` lines say, as Markdown: Godot's BBCode turned into backticks and code blocks. */
export function said(lines) {
    let text = '', code = null;
    for (const line of lines) {
        if (/^\s*\[(codeblock|codeblocks|gdscript)[^\]]*\]\s*$/.test(line)) { code ??= []; continue; }
        if (/^\s*\[\/(codeblock|codeblocks|gdscript)\]\s*$/.test(line)) { if (code) text += `\n\n\`\`\`gdscript\n${code.join('\n')}\n\`\`\`\n\n`; code = null; continue; }
        if (code) { code.push(line); continue; }
        // A line set in by two spaces more is code, as in `##   Session.open()`
        if (/^ {2,}\S/.test(line)) { text += text.endsWith('\n```\n') ? '' : '\n\n```gdscript\n'; text = text.replace(/\n```\n$/, '\n') + line.slice(2) + '\n```\n'; continue; }
        text += line.trim() === '' ? '\n\n' : (text === '' || text.endsWith('\n') ? '' : ' ') + line.trim();
    }
    return text.replace(/\[br\]/g, ' ').replace(/\[(?:method|member|signal|constant|enum|param|annotation|theme_item) ([^\]]+)\]/g, '`$1`')
        .replace(/\[code\]([^]*?)\[\/code\]/g, '`$1`').replace(/\[\/?(?:b|i|u|kbd)\]/g, '').replace(/\[([A-Z@]\w*(?:\.\w+)*)\]/g, '`$1`').replace(/\n{3,}/g, '\n\n').trim();
}

// `text` up to the `:` that opens a body, with the comment and the default setter off it
const until = (text, stop) => {
    let depth = 0, quote = '';
    for (let i = 0; i < text.length; i++) {
        const c = text[i];
        if (quote) { if (c === '\\') i++; else if (c === quote) quote = ''; }
        else if (c === '"' || c === "'") quote = c;
        else if ('([{'.includes(c)) depth++;
        else if (')]}'.includes(c)) depth--;
        else if (c === '#' || (depth === 0 && stop(text, i))) return text.slice(0, i).trim();
    }
    return text.trim();
};
const opens = (text, i) => text[i] === ':' && /^:\s*(#.*)?$/.test(text.slice(i));

function readClass(lines, from, tabs, made, all) {
    const left = '\t'.repeat(tabs), inner = {};
    // `const Hit = _Hit`: the name to use for an inner class, which Godot won't have called like a game's own class
    const shown = tabs ? {} : Object.fromEntries(lines.map(l => /^const (\w+) = (_\w+)/.exec(l)).filter(Boolean).map(m => [m[2], m[1]]));
    const over = {};
    let doc = [];
    for (let i = from; i < lines.length; i++) {
        const line = lines[i];
        if (line.trim() === '') { doc = []; continue; }
        if (!line.startsWith(left)) return i;
        let own = line.slice(tabs);
        if (/^\s/.test(own) || /^[)\]}]/.test(own)) continue;    // A body's
        if (own.startsWith('##')) { doc.push(own.replace(/^## ?/, '')); continue; }
        if (own.startsWith('#')) continue;
        if (/^@export_(group|subgroup|category)\b/.test(own)) continue;
        while (/^@\w+(\([^)]*\))?\s*$/.test(own.trim()) && i + 1 < lines.length) own = `${own.trim()} ${lines[++i].slice(tabs)}`; // `@export` on a line of its own
        // A declaration over several lines
        for (let n = own.replace(/"(?:[^"\\]|\\.)*"|#.*$/g, ''); (n.match(/[([{]/g) ?? []).length > (n.match(/[)\]}]/g) ?? []).length && i + 1 < lines.length && !/^enum\b/.test(own);)
            { own += ' ' + lines[++i].trim(); n = own.replace(/"(?:[^"\\]|\\.)*"/g, ''); }
        const after = /\s##\s?(.*)$/.exec(own);
        const summary = said(doc.length ? doc : after ? [after[1]] : []);
        const deprecated = doc.some(d => /^@(deprecated|experimental)/.test(d));
        doc = [];
        own = own.replace(/^(@\w+(\([^)]*\))?\s+)+/, '');
        const m = /^(static\s+)?(func|var|const|signal|enum|class|class_name|extends)\b\s*([A-Za-z_]\w*)?/.exec(own);
        if (!m || deprecated) continue;
        const name = m[3] ?? '', add = (kind, signature, text = summary) => made.members.push({ name, kind, static: !!m[1], signature: signature.replace(/\s+/g, ' ').replace(/\s*:=\s*/, ' = '), summary: text });
        if (m[2] === 'extends') { made.base ??= own.slice(8).replace(/#.*/, '').trim(); continue; }
        if (m[2] === 'class_name' || (!name && m[2] !== 'enum')) continue;
        if (m[2] === 'class') {
            const next = { name: shown[name] ?? name, kind: 'class', base: /\bextends\s+([\w.]+)/.exec(own)?.[1], summary, members: [] };
            i = readClass(lines, i + 1, tabs + 1, next, all) - 1;
            inner[name] = next;
            next.summary ||= over[name] ?? '';
            continue;
        }
        if (m[2] === 'const' && shown[/=\s*(\w+)/.exec(own)?.[1]] === name) { over['_' + name] = over[/=\s*(\w+)/.exec(own)[1]] = summary; continue; }
        if (name.startsWith('_')) continue;
        if (m[2] === 'func') add('method', until(own.replace(/^static\s+/, '').slice(5), opens).replace(/\b_(\w+)(?=\s*(:|,|\)|=))/g, '$1'));
        else if (m[2] === 'signal') add('event', until(own.slice(7), () => false) + (own.includes('(') ? '' : '()'));
        else if (m[2] === 'var') add('property', until(own.replace(/^static\s+/, '').slice(4), opens));
        else if (m[2] === 'const') { if (!/preload\(/.test(own)) add('constant', until(own.slice(6), () => false)); }
        else {
            // Its values, each with a comment above it or after it, up to the bracket that closes it
            const values = { name, kind: 'enum', summary, members: [] };
            let above = [], rest = own.slice(own.indexOf('{') + 1);
            for (;; rest = lines[++i].trim()) {
                const note = /##\s?(.*)$/.exec(rest)?.[1], code = rest.replace(/#.*$/, ''), found = code.replace(/\}.*/, '').split(',').map(v => /^\s*([A-Z]\w*)/.exec(v)?.[1]).filter(Boolean);
                if (!found.length && note !== undefined) above.push(note);
                for (const value of found) values.members.push({ name: value, kind: 'value', static: false, signature: value, summary: said(above.length ? above : note !== undefined ? [note] : []) });
                if (found.length) above = [];
                if (code.includes('}') || i + 1 >= lines.length) break;
            }
            if (!name) { made.members.push(...values.members.map(v => ({ ...v, kind: 'constant' }))); continue; }
            made.inner.push(values);
        }
    }
    if (tabs) return lines.length;
    // A class that keeps its _ is shown where a method gives one, as Session.join_async does a _Result
    const given = c => [made, ...made.inner].some(t => t.members.some(m => new RegExp(`-> .*\\b${c.name}\\b`).test(m.signature)));
    made.inner.push(...Object.values(inner).filter(c => !c.name.startsWith('_')));
    made.inner.push(...Object.values(inner).filter(c => c.name.startsWith('_') && given(c)));
    for (const m of [made, ...made.inner].flatMap(t => t.members)) m.signature = m.signature.replace(/\b_[A-Z]\w*/g, n => shown[n] ?? n);
    return lines.length;
}

export function readGDScript(root, folder) {
    const types = [], left = [];
    for (const file of readdirSync(join(root, folder)).filter(f => f.endsWith('.gd')).sort()) {
        const lines = readFileSync(join(root, folder, file), 'utf8').replace(/\r\n/g, '\n').split('\n');
        const at = lines.findIndex(l => l.startsWith('class_name '));
        if (at < 0) continue;
        // The class's own comment: the first `##` lines of the script, over or under its class_name and extends
        const start = lines.findIndex(l => l.startsWith('##'));
        let end = start;
        while (start >= 0 && lines[end]?.startsWith('##')) end++;
        const heads = start >= 0 && lines.slice(0, start).concat(lines.slice(end, end + 3)).every(l => /^(#|class_name|extends|@|\s*$)/.test(l) || lines.indexOf(l) >= end);
        const made = { name: lines[at].slice(11).trim().split(/[\s,]/)[0], kind: 'class', summary: heads ? said(lines.slice(start, end).map(l => l.replace(/^## ?/, ''))) : '', members: [], inner: [] };
        readClass(heads ? lines.map((l, i) => i >= start && i < end ? '#' : l) : lines, 0, 0, made);
        const path = relative(root, join(root, folder, file)).replace(/\\/g, '/');
        if (!made.summary) left.push(made.name);
        for (const type of [made, ...made.inner.map(c => ({ ...c, name: `${made.name}.${c.name}`, summary: c.summary }))])
            types.push({ name: type.name, kind: type.kind, base: type.base, file: path, summary: type.summary, members: type.members, ...(!made.summary || (!type.summary && type.kind !== 'enum')) && { unsaid: true } });
    }
    return { types, left };
}

/** The `#@` attributes of a simulated script, from the table the addon checks them against. */
export function readGDScriptAttributes(root, file) {
    const text = readFileSync(join(root, file), 'utf8'), known = /^const KNOWN := \{\r?\n([^]*?)^\}/m.exec(text)?.[1];
    const types = [...(known ?? '').matchAll(/^\t"(\w+)": \[(\w+), "([^"]*)", "([^"]+)"\]/gm)].map(([, name, on, takes, does]) => ({
        name, kind: 'attribute', file, usage: takes ? `${name}(${takes})` : name, members: [],
        summary: `${does[0].toUpperCase()}${does.slice(1)}. Write it on the line above ${on === 'FUNC' ? 'a function' : 'a field'}.`,
    }));
    if (!types.length) throw Error(`${file} has no KNOWN table of attributes any more: tools/reference/gdscript.mjs reads it`);
    return types;
}
