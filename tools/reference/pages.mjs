// The docs' reference pages of one engine, as Markdown, from what a reader of tools/reference/ found: `pagesOf` gives
// { path: text } for its folder, and the lines of the docs' menu. What not every version has is in a `{% version %}`
// section, which the site shows to who reads that version's docs (docs/DOCS_VERSIONING.md in its repository).

import { ENGINES, PAGES } from './map.mjs';

const bare = name => name.replace(/<[^<>]*(?:<[^<>]*>[^<>]*)*>/g, '');
const during = (range, text) => range ? `{% version range="${range}" %}\n${text}\n{% endversion %}` : text;
// Rows in their order, those of a range in a section of their own: the site makes one table, or list, of such neighbours
const inPlace = (rows, head = []) => {
    const runs = [];
    for (const { range = null, row } of rows) {
        if (runs.at(-1)?.range !== range) runs.push({ range, rows: [...head] });
        runs.at(-1).rows.push(row);
    }
    return runs.map(r => during(r.range, r.rows.join('\n'))).join('\n\n');
};
const anchorOf = heading => heading.toLowerCase().replace(/[^a-z0-9\s-]/g, '').trim().replace(/\s+/g, '-');

export function pagesOf(engine, { types }, { guides, version }) {
    const { name: engineName, folder, fence, plumbing, own: notAGames } = ENGINES[engine];
    const key = type => { const n = bare(type.name); return engine === 'unreal' ? n.replace(/^(?:[UFAET](?=[A-Z][a-z]))/, '') : n; };

    // The page of each type, in the page's order
    const pages = PAGES.map(p => ({ ...p, found: [] }));
    for (const type of types) {
        const k = key(type);
        if (plumbing.some(p => p.test(k)) || (type.kind === 'namespace' && !type.summary && !type.members.length)) continue;
        const page = pages.find(p => p.packages ? p.packages.includes(type.package) : p.slug === 'more' || (type.package === undefined || type.package === '@purrnet/cheetah') && (p.kinds?.includes(type.kind) && !p.except.test(k) || p.types.some(t => t.test(k))));
        if (page.slug === 'more' && type.gone) continue; // No page for what's no longer there alone
        const rank = page.kinds?.includes(type.kind) && page.slug === 'attributes' ? -1 : page.packages ? page.packages.indexOf(type.package) : page.types.findIndex(t => t.test(k));
        page.found.push({ ...type, key: k, rank });
    }

    // A section a name: `Result<E>` and `Result<T, E>` are one, and `Chunks.Loading` is one of `Chunks`'s
    const where = new Map();
    for (const page of pages) {
        const sections = new Map();
        for (const type of page.found) {
            const id = `${page.packages ? type.package + ' ' : ''}${bare(type.name)}`;
            if (!sections.has(id)) sections.set(id, { heading: bare(type.name), rank: type.rank, package: type.package, types: [] });
            sections.get(id).types.push(type);
        }
        for (const s of sections.values()) s.range = s.types.every(t => t.range === s.types[0].range) ? s.types[0].range ?? null : null;
        page.sections = [...sections.values()].sort((a, b) => a.rank - b.rank || (a.heading.toLowerCase() < b.heading.toLowerCase() ? -1 : 1));
        const heads = new Set(page.sections.map(s => s.heading));
        const own = page.sections.filter(s => !(s.heading.includes('.') && heads.has(s.heading.slice(0, s.heading.lastIndexOf('.')))));
        const under = s => page.sections.filter(o => !own.includes(o) && o.heading.slice(0, o.heading.lastIndexOf('.')) === s.heading).flatMap(o => [{ ...o, level: 3 }, ...under(o)]);
        page.sections = own.flatMap(s => [{ ...s, level: page.packages ? 3 : 2 }, ...under(s)]);
        // The anchors the site gives its headings, a second of a name with -2
        const taken = new Map();
        const anchor = heading => { const a = anchorOf(heading), n = (taken.get(a) ?? 0) + 1; taken.set(a, n); return n === 1 ? a : `${a}-${n}`; };
        let of = null;
        for (const s of page.sections) {
            if (page.packages && s.package !== of) { of = s.package; s.opens = of; anchor(of); }
            s.anchor = anchor(s.heading);
            if (!where.has(s.heading) || (where.get(s.heading).gone && !s.types[0].gone)) where.set(s.heading, { page: page.slug, anchor: s.anchor, gone: s.types[0].gone });
        }
        // A page of nothing but what's newer than the oldest version says so once, at its top
        const since = page.sections.map(s => /^>=[\d.]+$/.exec(s.range ?? '')?.[0]);
        page.range = since.length && since.every(Boolean) ? since.sort((a, b) => page.sections.filter(s => s.range === b).length - page.sections.filter(s => s.range === a).length)[0] : null;
    }
    const written = pages.filter(p => p.sections.length);

    // Text. Inline code that names a type, or a member of one, leads to its section
    const linked = (code, from) => {
        const word = /^@?([A-Za-z_][\w.]*)(?:<[\w<>, .]*>)?(?:\(\))?$/.exec(code)?.[1];
        for (let n = word; n; n = n.includes('.') ? n.slice(0, n.lastIndexOf('.')) : '') {
            const to = where.get(n) ?? (engine === 'unreal' ? undefined : where.get(n.replace(/Attribute$/, '')));
            if (!to || (n !== word && /^[a-z]/.test(n))) continue;
            return to.page === from.page && to.anchor === from.anchor ? null : `${to.page === from.page ? '' : `${to.page}.md`}#${to.anchor}`;
        }
        return null;
    };
    const inline = (text, from, cell) => text.split(/(`[^`]+`)/).map((part, i) => {
        if (i % 2) {
            const code = cell ? part.replace(/\|/g, '\\|') : part, to = linked(part.slice(1, -1), from);
            return to ? `[${code}](${to})` : code;
        }
        const plain = part.replace(/([*[\]])/g, '\\$1').replace(/</g, '&lt;').replace(/(^|[\s(])_(?=\w)/g, '$1\\_');
        return cell ? plain.replace(/\|/g, '\\|') : plain;
    }).join('');
    const parts = text => text.replace(/\n[ \t]+\n/g, '\n\n').split(/(```\w*\n[^]*?\n```)/);
    const prose = (text, from) => parts(text).map((p, i) => i % 2 ? p : p.split(/\n{2,}/).map(q => q.trim()).filter(Boolean)
        .map(q => /^\* /.test(q) ? q.split('\n').map(l => `* ${inline(l.slice(2), from)}`).join('\n') : inline(q.replace(/\s*\n\s*/g, ' '), from)).join('\n\n')).map(p => p.trim()).filter(Boolean).join('\n\n');
    const cell = (text, from) => parts(text).map((p, i) => i % 2
        ? p.split('\n').slice(1, -1).filter(l => l.trim()).map(l => codeCell(l.trim())).join('<br>')
        : p.split(/\n{2,}|\n(?=\* )/).map(q => inline(q.replace(/^\* /, '').replace(/\s*\n\s*/g, ' ').trim(), from, true)).filter(Boolean).join('<br>')).filter(Boolean).join('<br>');
    const codeCell = code => code.includes('`') ? `\`\` ${code.replace(/\|/g, '\\|')} \`\`` : `\`${code.replace(/\|/g, '\\|')}\``;

    // Overloads. Those that say the same are one row, and of many that only take other types, one with those types named
    const args = s => (/\(([^]*)\)/.exec(s)?.[1] ?? '').split(/,(?![^<([{]*[>)\]}])/).map(a => a.trim());
    const nameOf = a => (fence === 'csharp' || fence === 'cpp' ? /(\w+)\s*(?:=.*)?$/ : /^(?:\.\.\.)?(\w+)/).exec(a)?.[1] ?? '';
    const typeOf = a => fence === 'csharp' || fence === 'cpp' ? a.replace(/\s*=.*$/, '').replace(/\s*\w+$/, '').replace(/^(?:ref|out|in|params|this|const)\s+/, '') : a.replace(/^[^:]*:\s*/, '');
    const signatures = list => {
        const kinds = new Map();
        for (const s of list) { const k = args(s).map(nameOf).join(); kinds.set(k, [...(kinds.get(k) ?? []), s]); }
        return [...kinds.values()].flatMap(same => {
            if (same.length < 4) return same.map(codeCell);
            const at = args(same[0]).findIndex((a, i) => new Set(same.map(s => typeOf(args(s)[i]))).size > 1);
            const others = at < 0 ? [] : [...new Set(same.slice(1).map(s => typeOf(args(s)[at])))].filter(t => t !== typeOf(args(same[0])[at]));
            return [codeCell(same[0]), `Also takes ${others.map(codeCell).join(', ')}`];
        }).join('<br>');
    };
    const KINDS = [['constructor', 'Constructor'], ['property', 'Property'], ['method', 'Method'], ['event', fence === 'gdscript' ? 'Signal' : 'Event'], ['constant', 'Constant'], ['value', 'Value']];
    const membersOf = type => type.members.filter(m => !m.unsaid && !/^(_Purr|K2_)/.test(m.name) && !notAGames?.test(m.summary) && !(type.key === 'PurrRunner' && m.kind === 'constant'));
    const line = (type, m) => (m.static && !m.signature.startsWith('static ') && !/^static class$|^namespace$/.test(type.kind) && !['value', 'constant'].includes(m.kind) ? 'static ' : '') + m.signature.replace(/ = preload\(.*$/, '');
    const tables = (type, members, from) => {
        const out = [];
        for (const [kind, title] of KINDS) {
            const mine = members.filter(m => m.kind === kind), rows = new Map(), bareOnes = [];
            for (const m of mine) {
                if (!m.summary) { if (!mine.some(o => o.name === m.name && o.summary)) bareOnes.push(m); continue; }
                const k = `${m.range ?? ''} ${m.name}\n${m.summary}`;
                rows.set(k, { range: m.range, summary: m.summary, lines: [...(rows.get(k)?.lines ?? []), line(type, m)] });
            }
            if (rows.size) out.push(inPlace([...rows.values()].map(r => ({ range: r.range, row: `| ${signatures([...new Set(r.lines)])} | ${cell(r.summary, from)} |` })), [`| ${title} | What it ${{ value: 'means', constant: 'means', property: 'is' }[kind] ?? 'does'} |`.replace(/^(\| (?:Event|Signal) \|).*/, '$1 When it happens |'), '|---|---|']));
            // Values that say what they are by their names alone: an enum's, or a struct's of nothing but such
            if (bareOnes.length && (kind === 'value' || (kind === 'property' && !rows.size && bareOnes.length > 3) || (kind === 'property' && bareOnes.length > 20)))
                out.push(bareOnes.some(m => m.range) ? inPlace(bareOnes.map(m => ({ range: m.range, row: `* \`${m.name}\`` }))) : `${rows.size ? 'And: ' : ''}${[...new Set(bareOnes.map(m => m.name))].map(n => `\`${n}\``).join(', ')}`);
        }
        return out;
    };

    // What the type is, in one line of code
    const declared = type => {
        const name = type.name;
        if (type.kind === 'attribute') {
            if (fence === 'gdscript') return `#@${type.usage ?? name}`;
            const made = type.members.filter(m => m.kind === 'constructor' && !m.gone && !/\(\)$/.test(m.signature)).map(m => `[${m.signature}]`);
            return made.length ? made : [`[${name}]`];
        }
        if (type.signatures?.length) return type.kind === 'decorator' ? `@${name.replace(/<.*/, '')}` : type.signatures.length === 1 ? type.signatures[0] : null;
        if (type.kind === 'delegate' && type.signature) return `delegate ${type.signature}`;
        return `${type.kind === 'type' ? 'type' : type.kind} ${name}${type.base ? (fence === 'gdscript' || fence === 'ts' ? ' extends ' : ' : ') + type.base : ''}`;
    };
    const section = (page, s) => {
        const from = { page: page.slug, anchor: s.anchor }, all = [`${'#'.repeat(s.level)} ${s.heading}`];
        for (const type of s.types) {
            const code = declared(type);
            const out = [];
            if (Array.isArray(code)) out.push(code.map(c => `\`${c}\``).join('<br>'));
            else if (code) out.push(code.length > 110 ? `\`\`\`${fence}\n${code}\n\`\`\`` : `\`${code}\``);
            else out.push(`\`\`\`${fence}\n${type.signatures.join('\n')}\n\`\`\``);
            if (type.summary) out.push(prose(type.summary, from));
            let members = membersOf(type).filter(m => !(type.kind === 'attribute' && m.kind === 'constructor' && (!m.summary || m.summary === type.summary)));
            // The members of a type above it, where it has every one of them (the simulated nodes, a collider and its options)
            const above = /^(class|interface)$/.test(type.kind) && page.sections.slice(0, page.sections.indexOf(page.sections.find(o => o.anchor === s.anchor))).flatMap(o => o.types.filter(t => !t.gone).map(t => ({ t, o })))
                .map(({ t, o }) => ({ o, lines: membersOf(t).filter(m => m.summary && !m.gone).map(m => line(t, m)) })).filter(a => a.lines.length > 4 && a.lines.every(l => members.some(m => !m.gone && line(type, m) === l)))
                .sort((a, b) => b.lines.length - a.lines.length)[0];
            if (above) members = members.filter(m => m.gone || !above.lines.includes(line(type, m)));
            const base = type.base && page.found.concat(...pages.map(p => p.found)).some(t => bare(t.name) === bare(type.base) && (t.base || membersOf(t).some(m => m.summary))) && where.get(bare(type.base));
            const has = [above && `[\`${above.o.heading}\`](#${above.o.anchor})`, !above && base && `[\`${bare(type.base)}\`](${base.page === page.slug ? '' : `${base.page}.md`}#${base.anchor})`].filter(Boolean)[0];
            const rows = tables(type, members, from);
            if (has) out.push(rows.length ? `It has everything ${has} has, and:` : `It has everything ${has} has.`);
            out.push(...rows);
            all.push(during(s.range ? null : type.range, out.join('\n\n')));
        }
        return `${s.opens ? `## ${s.opens}\n\n` : ''}${during(s.range === page.range ? null : s.range, all.join('\n\n'))}`;
    };

    const front = (about, range) => `---\ndescription: ${JSON.stringify(about)}\n${range ? `version: ${JSON.stringify(range)}\n` : ''}---\n\n`;
    const files = {};
    for (const page of written) {
        const more = page.guides.filter(g => (!g.startsWith('unreal/') || engine === 'unreal') && (!g.startsWith('three-js/') || engine === 'three-js') && guides.has(g))
            .map(g => `[${guides.get(g)}](${'../../'}${g})`);
        files[`${page.slug}.md`] = `${front(`API reference of Cheetah for ${engineName}. ${page.about}`, page.range)}# ${titleOf(page)}\n\n${more.length ? `To learn how to use this, read ${more.length > 1 ? `${more.slice(0, -1).join(', ')} or ${more.at(-1)}` : more[0]}.\n\n` : ''}${page.sections.map(s => section(page, s)).join('\n\n')}\n`;
    }
    function titleOf(page) { return page.slug !== 'attributes' ? page.title : { unreal: 'Macros', 'three-js': 'Decorators and helpers' }[engine] ?? page.title; }
    files['README.md'] = `${front(`Every public type of Cheetah for ${engineName}, and what each of its members does.`)}# API reference\n\nThese pages are made from the comments in the code of ${version ? `Cheetah ${version}` : 'Cheetah'}. Your editor shows the same text when you hover over a name.\n\n${written.map(p => {
        const names = p.sections.filter(s => s.level === 2 || p.packages);
        const says = s => {
            const about = (s.types.find(t => t.summary)?.summary ?? '').split(/\n{2,}|\n\* |```/)[0];
            return cell(/^(?:`[^`]*`|[^`])*?(?<!e\.g|i\.e)[.!?](?=\s|$)/.exec(about)?.[0] ?? about, { page: 'README' });
        };
        return `## [${titleOf(p)}](${p.slug}.md)\n\n${p.about}\n\n${inPlace(names.map(s => ({ range: s.range, row: `| [\`${s.heading}\`](${p.slug}.md#${s.anchor}) | ${says(s)} |` })), ['| Name | What it is |', '|---|---|'])}`;
    }).join('\n\n')}\n`;
    return {
        folder: `${folder}/api`, files,
        menu: [`  * [API reference](${folder}/api/README.md)`, ...written.map(p => `    * [${titleOf(p)}](${folder}/api/${p.slug}.md)`)],
        more: pages.at(-1).found.filter(t => !t.gone).map(t => t.name),
    };
}
