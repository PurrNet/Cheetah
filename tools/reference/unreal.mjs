// The Unreal plugin's public API for tools/reference.mjs, from its headers: each class, struct, enum, delegate, macro and
// function with a `/** */` comment, which is what the editor shows as its tooltip. No C++ compiler reads them, as that
// needs an Unreal Engine: they're split where braces, brackets and semicolons say a declaration ends.

import { readFileSync, readdirSync } from 'node:fs';
import { join } from 'node:path';

const flat = text => text.replace(/\s+/g, ' ').trim();
export const said = comment => {
    const lines = comment.replace(/^\/\*\*<?|\*\/$/g, '').split('\n').map(l => l.replace(/^\s*\* ?/, '').trimEnd());
    let text = '', code = false;
    for (const line of lines) {
        if (/^@(param|return)/.test(line.trim())) break;
        // Set in by two spaces more: code
        if (/^ {2,}\S/.test(line) && text !== '') { text = code ? text.replace(/\n```\n$/, '\n') + line.slice(2) + '\n```\n' : `${text}\n\n\`\`\`cpp\n${line.slice(2)}\n\`\`\`\n`; code = true; continue; }
        text += line.trim() === '' ? '\n\n' : (text === '' || text.endsWith('\n') ? '' : ' ') + line.trim();
        code = false;
    }
    return text.replace(/\n{3,}/g, '\n\n').trim();
};

// The pieces of a scope's text: { comment, macro, head, body }, the body being what its braces hold
function* pieces(text) {
    let i = 0, comment = '', macro = '';
    const skip = open => { // From a bracket to after the one that closes it
        const close = { '(': ')', '{': '}', '[': ']' }[text[open]];
        let depth = 0;
        for (let k = open; k < text.length; k++) {
            if (text.startsWith('/*', k)) { k = text.indexOf('*/', k) + 1; continue; }
            if (text.startsWith('//', k)) { k = text.indexOf('\n', k); if (k < 0) break; continue; }
            if (text[k] === '"' || (text[k] === "'" && !/[0-9a-fA-F]/.test(text[k - 1]))) { const q = text[k]; for (k++; text[k] !== q; k++) if (text[k] === '\\') k++; continue; }
            if (text[k] === text[open]) depth++;
            else if (text[k] === close && --depth === 0) return k + 1;
        }
        throw new Error(`no ${close} for: ${text.slice(open, open + 80)}`);
    };
    while (i < text.length) {
        if (/\s/.test(text[i])) { i++; continue; }
        if (text.startsWith('/**', i)) { const end = text.indexOf('*/', i) + 2; comment = text.slice(i, end); macro = ''; i = end; continue; }
        if (text.startsWith('/*', i)) { i = text.indexOf('*/', i) + 2; continue; }
        if (text.startsWith('//', i)) { i = text.indexOf('\n', i); if (i < 0) return; continue; }
        if (text[i] === '#') {
            let end = i;
            do end = text.indexOf('\n', end + 1); while (end > 0 && text[end - 1] === '\\');
            const line = text.slice(i, end < 0 ? text.length : end);
            if (/^#define/.test(line)) { yield { comment, macro: '', head: line, define: true }; comment = ''; }
            i += line.length;
            continue;
        }
        const access = /^(public|protected|private)\s*:/.exec(text.slice(i, i + 20));
        if (access) { yield { access: access[1] }; i += access[0].length; comment = macro = ''; continue; }
        const mark = /^(U[A-Z]+|GENERATED_BODY|GENERATED_\w+|DECLARE_\w+|UE_\w+)\s*\(/.exec(text.slice(i, i + 80));
        if (mark) {
            const end = skip(i + mark[0].length - 1), whole = text.slice(i, end);
            if (mark[1].startsWith('DECLARE')) { yield { comment, macro: '', head: whole, delegate: true }; comment = ''; }
            else if (/^U(CLASS|STRUCT|ENUM|PROPERTY|FUNCTION|INTERFACE|META)/.test(mark[1])) macro = whole;
            i = end;
            continue;
        }
        if (text[i] === ';') { i++; continue; }
        // A declaration: to its semicolon, or over its body
        let k = i, body = null;
        for (; k < text.length; k++) {
            if (text.startsWith('//', k)) { k = text.indexOf('\n', k); if (k < 0) k = text.length; continue; }
            if (text.startsWith('/*', k)) { k = text.indexOf('*/', k) + 1; continue; }
            if (text[k] === '(' || text[k] === '[') { k = skip(k) - 1; continue; }
            if (text[k] === ';') break;
            if (text[k] === '{') {
                const end = skip(k), before = text.slice(i, k);
                if (/=\s*$|\w\s*$/.test(before) && !/\b(class|struct|enum|union|namespace)\b[^=;()]*$/.test(before) && !/\)\s*(const|override|final|noexcept)?\s*$/.test(before)) { k = end - 1; continue; } // A value
                body = text.slice(k + 1, end - 1);
                break;
            }
        }
        const head = text.slice(i, k).replace(/\/\*[^]*?\*\/|\/\/[^\n]*/g, '');
        yield { comment, macro, head: flat(head), body };
        comment = macro = '';
        i = body === null ? k + 1 : skip(k);
    }
}

const editorOnly = text => {
    // What's between `#if WITH_EDITOR...` and its #endif is the editor's; of the rest, the first of an #if and its #else
    const out = [], kept = [];
    for (const line of text.split('\n')) {
        if (/^\s*#\s*if/.test(line)) kept.push(!/WITH_EDITOR|!UE_BUILD/.test(line));
        else if (/^\s*#\s*(else|elif)/.test(line)) kept.push((kept.pop(), false));
        else if (/^\s*#\s*endif/.test(line)) kept.pop();
        else if (kept.every(Boolean)) out.push(line);
    }
    return out.join('\n');
};

export function readUnreal(root, folder) {
    const types = [], left = [];
    const scope = (text, inside, file, open) => {
        const members = [];
        for (const p of pieces(text)) {
            if (p.access) { open = p.access !== 'private'; continue; }
            const summary = p.comment ? said(p.comment) : '';
            if (p.define) {
                const m = /^#define\s+(\w+)(\([^)]*\))?/.exec(p.head);
                if (summary) types.push({ name: m[1], kind: 'macro', file, summary, signatures: [m[1] + (m[2] ?? '')], members: [] });
                continue;
            }
            if (p.delegate) {
                const [name, ...of] = p.head.slice(p.head.indexOf('(') + 1, -1).split(',').map(flat), given = [];
                for (let k = 0; k < of.length; k += 2) given.push(/_DYNAMIC_/.test(p.head) ? `${of[k]} ${of[k + 1]}` : of[k--] && of[++k]);
                if (summary && open) types.push({ name, kind: 'delegate', file, summary, signatures: [`${name}(${given.filter(Boolean).join(', ')})`], members: [] });
                continue;
            }
            if (!open || p.head === '') continue;
            const type = /^(?:template\s*<.*?>\s*)?(class|struct|enum class|enum|namespace)\s+(?:alignas\([^)]*\)\s*)?(?:\w+_API\s+)?([\w:]+)?\s*(?:final\s*)?(?::\s*(?!:)(.*))?$/.exec(p.head);
            if (type && p.body !== null) {
                const [, kind, name, bases] = type;
                if (kind === 'namespace') {
                    const held = scope(p.body, inside ? `${inside}::${name}` : name, file, true);
                    if (held.length || summary) types.push({ name: inside ? `${inside}::${name}` : name, kind, file, summary, members: held });
                    continue;
                }
                const full = inside ? `${inside}::${name}` : name;
                if (kind.startsWith('enum')) {
                    const values = [];
                    let above = '';
                    for (const v of p.body.matchAll(/\/\*\*[^]*?\*\/|\/\/[^\n]*|\b([A-Za-z_]\w*)\s*(?:=[^,}/]*)?(?:UMETA\s*\((?:[^()"]|"[^"]*")*\))?\s*(?:,|$|(?=\/\/|\s*$))/g)) {
                        if (v[0].startsWith('/**')) above = said(v[0]);
                        else if (v[1]) { if (!/Hidden/.test(v[0]) && !/_MAX$/.test(v[1])) values.push({ name: v[1], kind: 'value', static: false, signature: v[1], summary: above }); above = ''; }
                    }
                    types.push({ name: full, kind: 'enum', file, summary, members: values, ...!summary && { unsaid: true } });
                    if (!summary) left.push(full);
                    continue;
                }
                const at = types.length, held = scope(p.body, full, file, kind === 'struct');
                types.splice(at, 0, { name: full, kind, base: bases ? flat(bases).replace(/\b(public|protected|virtual)\s+/g, '').split(',')[0] : undefined, file, summary, members: held, ...!summary && { unsaid: true } });
                if (!summary) left.push(full);
                continue;
            }
            if (/^(class|struct|enum|friend|using|typedef|template\s*<>|extern)\b/.test(p.head) || /\boperator\b|~|= delete/.test(p.head)) continue;
            const head = p.head.replace(/^template\s*<[^>]*>\s*/, '').replace(/\b(virtual|static|inline|FORCEINLINE|constexpr|explicit|mutable|\w+_API)\s+/g, '').replace(/\s*\b(override|final)\b/g, '').replace(/\s*=\s*0$/, '');
            const call = /^(.*?)(\w+)\s*\((.*)\)\s*(const)?\s*(?::.*)?$/.exec(head.replace(/\)\s*:\s*\w+\(.*$/, ')')), field = /^(.*?[\s*&>])(\w+)\s*(?:\[[^\]]*\])?\s*(?::\s*\d+)?\s*(?:=.*|\{.*)?$/.exec(head);
            const hiddenNode = /BlueprintInternalUseOnly/.test(p.macro);
            if (hiddenNode) continue;
            const unsaid = !summary && { unsaid: true };
            if (call && !/=/.test(call[1])) members.push({ name: call[2], kind: inside?.endsWith('::' + call[2]) || inside === call[2] ? 'constructor' : 'method', static: /\bstatic\b/.test(p.head) && !!inside, signature: flat(head.replace(/\)\s*:\s*\w+\(.*$/, ')')), summary, blueprint: /Blueprint(Callable|Pure|ImplementableEvent|NativeEvent)/.test(p.macro), ...unsaid });
            else if (field) members.push({ name: field[2], kind: /BlueprintAssignable/.test(p.macro) ? 'event' : 'property', static: /\bstatic\b/.test(p.head), signature: flat(field[1] + field[2]), summary, blueprint: /Blueprint(Read|Assignable)/.test(p.macro), ...unsaid });
            else if (summary) throw new Error(`${file}: can't read \`${p.head}\``);
        }
        return members;
    };
    for (const name of readdirSync(join(root, folder)).filter(f => f.endsWith('.h')).sort()) {
        const free = scope(editorOnly(readFileSync(join(root, folder, name), 'utf8').replace(/\r\n/g, '\n')), '', name, true);
        for (const f of free) types.push({ name: f.name, kind: 'function', file: name, summary: f.summary, signatures: [f.signature], members: [], ...!f.summary && { unsaid: true } });
    }
    return { types, left };
}
