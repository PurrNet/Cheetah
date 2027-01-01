// The developer documentation, one source for every frontend (docs/README.md): each page of docs/pages is written
// once, its explanations shared and its examples a tab an engine, and this tool checks it, writes each engine's own
// pages where its package ships them (the registry's docsDir) and the site with an engine picker.
//
//   node tools/docs.mjs --check                      the pages' form, every engine's tab where it's built, links,
//                                                    and each engine's pages current with the source
//   node tools/docs.mjs --write                      each engine's pages (docsDir), written from the source
//   node tools/docs.mjs --site [<folder>]            the site, default build/docs/site
//   node tools/docs.mjs --snippets <engine> <folder> each checked example of that engine as files: a folder a project
//   node tools/docs.mjs --check-unity --purr-cs <purr-cs.dll> --purrc <purrc> [--dotnet <dotnet>]
//   node tools/docs.mjs --check-godot-csharp --purr-cs <purr-cs.dll> --purrc <purrc> [--dotnet <dotnet>]
//   node tools/docs.mjs --check-unreal --purr <purr> --purrc <purrc>
//   node tools/docs.mjs --check-web [--purr <purr>]  each engine's examples lowered (and compiled), with no problem
//   ...and to each of the last five, --pages <slug,...> for those pages' examples alone, --out <folder> for where
//   they are written
//
// Godot's examples are lowered in a Godot (godot/tests, MODE=docs): `--snippets godot <folder>` writes what it reads.

import { spawn, spawnSync } from 'node:child_process';
import { existsSync, mkdirSync, readdirSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { dirname, join, relative, resolve } from 'node:path';
import { fileURLToPath, pathToFileURL } from 'node:url';
import { highlight } from './docs_highlight.mjs';

const root = resolve(dirname(fileURLToPath(import.meta.url)), '..');
const docs = join(root, 'docs');
const registry = JSON.parse(readFileSync(join(root, 'frontends/registry.json'), 'utf8'));
const catalog = JSON.parse(readFileSync(join(root, 'frontends/catalog.json'), 'utf8'));
// The site's order: sections of pages, each a heading of the menu
const site = JSON.parse(readFileSync(join(docs, 'site.json'), 'utf8'));
const siteOrder = (site.sections ?? []).flatMap(s => s.pages);
const terms = JSON.parse(readFileSync(join(docs, 'terms.json'), 'utf8'));

// An engine is a frontend of the registry that ships pages (its docsDir): its fence language from its language. A
// frontend with no docsDir has no pages yet, so no page asks it for a tab and the site's picker doesn't offer it.
const FENCE = { 'C#': 'csharp', GDScript: 'gdscript', TypeScript: 'ts', 'C++': 'cpp' };
const SCRIPT_EXT = { csharp: '.cs', gdscript: '.gd', ts: '.ts', cpp: '.h' };
const isScript = (file, fence) => file.endsWith(SCRIPT_EXT[fence]) || (fence === 'cpp' && file.endsWith('.cpp'));
const engines = registry.frontends.filter(f => f.docsDir).map(f => ({ id: f.id, name: f.name, fence: FENCE[f.language], docsDir: f.docsDir, features: f.features }));
const engineIds = engines.map(e => e.id);
const featureIds = new Set(catalog.features.map(f => f.id));
// What a page's feature is in an engine: shown (done, partial) or a box saying it isn't there yet
const BUILT = new Set(['done', 'partial']);

const rel = p => relative(root, p).replace(/\\/g, '/');
const fail = (problems, file, line, what) => problems.push(`${rel(file)}${line ? `:${line}` : ''}: ${what}`);

// ---------------------------------------------------------------------------------------------------------------
// A page: its front matter, then blocks: prose lines, a code group (fences one after another, a tab each), an
// engine's own part (`:::godot` ... `:::`)

function parsePage(file, problems) {
    const text = readFileSync(file, 'utf8').replace(/\r\n/g, '\n');
    const lines = text.split('\n');
    const page = { file, slug: file.replace(/\\/g, '/').split('/').pop().replace(/\.md$/, ''), title: null, features: [], engines: null, blocks: [] };
    let i = 0;
    if (lines[0] !== '---') fail(problems, file, 1, 'start the page with front matter: `---`, `title: ...`, `features: [<catalog ids>]`, `---`');
    else {
        for (i = 1; i < lines.length && lines[i] !== '---'; i++) {
            const m = /^(\w+):\s*(.*)$/.exec(lines[i]);
            if (!m) { fail(problems, file, i + 1, `\`${lines[i]}\` isn't \`key: value\` (title, features)`); continue; }
            if (m[1] === 'title') page.title = m[2].trim();
            else if (m[1] === 'features') page.features = m[2].replace(/^\[|\]$/g, '').split(',').map(s => s.trim()).filter(Boolean);
            else if (m[1] === 'engines') {
                // A page about what only some engines have (a Unity tool, a Godot setting): only theirs ship it
                page.engines = m[2].replace(/^\[|\]$/g, '').split(',').map(s => s.trim()).filter(Boolean);
                for (const e of page.engines) if (!engineIds.includes(e)) fail(problems, file, i + 1, `\`${e}\` isn't an engine (${engineIds.join(', ')})`);
            }
            else fail(problems, file, i + 1, `\`${m[1]}\` isn't a front matter key; use title, features or engines`);
        }
        i++;
    }
    if (!page.title) fail(problems, file, 1, 'the front matter has no `title:`');
    for (const f of page.features)
        if (!featureIds.has(f)) fail(problems, file, 2, `\`${f}\` isn't a feature in frontends/catalog.json`);

    // Blocks, each with the engines it is for (null: every engine)
    let only = null, onlyLine = 0;
    let group = null; // the code group being read: fences with only blank lines between
    const close = () => { if (group) { page.blocks.push(group); group = null; } };
    for (; i < lines.length; i++) {
        const line = lines[i];
        const container = /^:::\s*(.*)$/.exec(line);
        if (container) {
            close();
            if (container[1].trim() === '') {
                if (!only) fail(problems, file, i + 1, 'this `:::` has nothing to close');
                only = null;
            } else {
                if (only) fail(problems, file, i + 1, `\`:::${container[1]}\` is inside the one opened at line ${onlyLine}; close that one first with \`:::\``);
                only = container[1].trim().split(/\s+/);
                onlyLine = i + 1;
                for (const e of only) if (!engineIds.includes(e)) fail(problems, file, i + 1, `\`${e}\` isn't an engine (${engineIds.join(', ')})`);
                    else if (page.engines && !page.engines.includes(e)) fail(problems, file, i + 1, `\`${e}\` isn't one of this page's engines (${page.engines.join(', ')})`);
            }
            continue;
        }
        const fence = /^```(.*)$/.exec(line);
        if (fence) {
            const info = fence[1].trim().split(/\s+/).filter(Boolean);
            const start = i;
            const body = [];
            for (i++; i < lines.length && lines[i] !== '```'; i++) body.push(lines[i]);
            if (i >= lines.length) fail(problems, file, start + 1, 'a code block with no closing ```');
            const code = { line: start + 1, lang: info[0] ?? '', engine: null, fragment: false, support: false, project: 'page', file: null, allow: [], body, only };
            for (const word of info.slice(1)) {
                if (engineIds.includes(word)) code.engine = word;
                else if (word === 'fragment') code.fragment = true;
                else if (word.startsWith('allow=')) code.allow = word.slice(6).split(',').filter(Boolean);
                else if (word === 'support') code.support = true;
                else if (word.startsWith('project=')) code.project = word.slice(8);
                else if (word.startsWith('file=')) code.file = word.slice(5);
                else fail(problems, file, start + 1, `\`${word}\` isn't valid on a code block; use an engine, fragment, support, project=<name>, file=<name> or allow=<codes>`);
            }
            if (!code.engine) {
                // A block of no engine is shown as it is to everyone (a shell line, a table of Purr's): not a tab
                close();
                page.blocks.push({ kind: 'code', ...code });
                continue;
            }
            const want = engines.find(e => e.id === code.engine).fence;
            // A file that isn't a script (a Godot scene an example spawns) is written in its own language
            const script = !code.file || isScript(code.file, want);
            if (script && code.lang !== want) fail(problems, file, start + 1, `start a ${code.engine} example with \`\`\`${want} ${code.engine}, not \`\`\`${code.lang}`);
            if (only && !only.includes(code.engine)) fail(problems, file, start + 1, `a ${code.engine} example can't be inside \`:::${only.join(' ')}\``);
            if (page.engines && !page.engines.includes(code.engine)) fail(problems, file, start + 1, `a ${code.engine} example on a page of ${page.engines.join(', ')} only; add ${code.engine} to its \`engines:\` or take the example out`);
            // A walkthrough's C# file is saved whole by its reader: it writes the usings the tool would add
            // (its examples are compiled as shown, with nothing added: writeSnippets)
            if (wholeFile(page.slug, code) && !body.some(l => l.startsWith('using ')))
                fail(problems, file, start + 1, `${code.file} is saved as the page shows it: start it with the usings it needs`);
            // An Unreal header with includes of its own is saved whole too, and Unreal's build needs these two of one
            if (code.engine === 'unreal' && !code.fragment && code.file?.endsWith('.h') && body.some(l => l.startsWith('#include')) && body.some(l => /^(UCLASS|USTRUCT|UENUM|UINTERFACE)/.test(l))) {
                if (body[0] !== '#pragma once') fail(problems, file, start + 1, `${code.file} is saved as the page shows it: start it with \`#pragma once\``);
                const own = `#include "${code.file.slice(0, -2)}.generated.h"`;
                if (body.findLast(l => l.startsWith('#include')) !== own) fail(problems, file, start + 1, `${code.file} is saved as the page shows it: its last include is \`${own}\``);
            }
            if (code.support) { page.blocks.push({ kind: 'support', ...code }); continue; }
            if (!group) group = { kind: 'tabs', line: start + 1, only, tabs: [] };
            if (group.tabs.some(t => t.engine === code.engine)) fail(problems, file, start + 1, `the group at line ${group.line} already has a ${code.engine} tab; put text between two groups`);
            group.tabs.push(code);
            continue;
        }
        if (line.trim() === '' && group) continue; // blank lines between a group's fences
        close();
        page.blocks.push({ kind: 'text', line: i + 1, text: line, only });
    }
    close();
    if (only) fail(problems, file, onlyLine, `\`:::${only.join(' ')}\` is never closed with \`:::\``);
    return page;
}

// A heading's anchor, on the site and in a link, as GitHub makes it (where each engine's pages are read too): lower
// case, every mark but a dash and an underscore gone, each space a dash
const headingId = text => text.replace(/\{\{[\w-]+\}\}/g, '').trim().toLowerCase().replace(/[^\p{L}\p{N}_\- ]/gu, '').replace(/ /g, '-');

// The engines a page is for: those its front matter names, or every engine
const pageEngines = page => page.engines ?? engineIds;
// The engines a block of a page is read by
const blockEngines = (page, block) => (block.only ?? engineIds).filter(id => pageEngines(page).includes(id));

// What a page's features are in an engine: the first that isn't built, or null
function missing(page, engine) {
    for (const f of page.features) {
        const s = engine.features?.[f];
        if (!s || !BUILT.has(s.status)) return { feature: f, status: s?.status ?? 'todo', reason: s?.reason ?? '' };
    }
    return null;
}
function partial(page, engine) {
    return page.features.map(f => ({ f, s: engine.features?.[f] })).filter(x => x.s?.status === 'partial');
}

function checkPage(page, pages, problems) {
    // A heading an engine reads has something of that engine's under it
    for (const id of pageEngines(page)) {
        const engine = engines.find(e => e.id === id);
        if (missing(page, engine)) continue;
        let bare = null; // a heading with nothing under it so far
        const end = depth => {
            if (bare && depth <= bare.depth) fail(problems, page.file, bare.line, `${engine.name}'s readers find nothing under "${bare.text}"; write their part in \`:::${id}\`, or put the heading in a \`:::\` of the engines it is for`);
            bare = null;
        };
        for (const block of page.blocks) {
            if (block.kind === 'support' || !blockEngines(page, block).includes(id) || (block.kind === 'text' && block.text.trim() === '')) continue;
            const heading = block.kind === 'text' ? /^(#{1,4})\s+(.*)$/.exec(block.text) : null;
            if (heading) {
                end(heading[1].length);
                bare = { depth: heading[1].length, line: block.line, text: heading[2] };
            } else if (block.kind !== 'tabs' || block.tabs.some(t => t.engine === id)) bare = null;
        }
        end(0);
    }
    for (const block of page.blocks) {
        if (block.kind === 'tabs') {
            // Outside an engine's part, every engine the page's features are built in has its tab
            const wanted = blockEngines(page, block).filter(id => !missing(page, engines.find(e => e.id === id)));
            for (const id of wanted)
                if (!block.tabs.some(t => t.engine === id))
                    fail(problems, page.file, block.line, `the example has no ${id} tab, but ${id} has this page's features; add \`\`\`${engines.find(e => e.id === id).fence} ${id}, or put the group in \`:::${block.tabs.map(t => t.engine).join(' ')}\``);
        }
        if (block.kind === 'text') {
            for (const m of block.text.matchAll(/\{\{([\w-]+)\}\}/g)) {
                const term = terms[m[1]];
                if (!term) fail(problems, page.file, block.line, `\`{{${m[1]}}}\` isn't a term in docs/terms.json`);
                else for (const id of blockEngines(page, block))
                    if (term[id] === undefined && !missing(page, engines.find(e => e.id === id)))
                        fail(problems, page.file, block.line, `the term \`${m[1]}\` has no ${id} form in docs/terms.json`);
            }
            for (const m of block.text.matchAll(/\]\(([^)\s]+)\)/g)) {
                const target = m[1];
                if (/^[a-z]+:/.test(target) || target.startsWith('#')) continue;
                const page2 = target.split('#')[0];
                const to = pages.find(p => `${p.slug}.md` === page2);
                if (!/\.md$/.test(page2) || page2.includes('/')) fail(problems, page.file, block.line, `\`${target}\`: link to another page by its file name, like \`views.md\`, or use a full URL`);
                else if (to?.engines) {
                    // A page only some engines have is linked from text only those engines read
                    const readers = blockEngines(page, block).filter(id => !to.engines.includes(id));
                    if (readers.length) fail(problems, page.file, block.line, `\`${target}\` is ${to.engines.join(' and ')}'s alone, and ${readers.join(', ')} would read this link; put it in \`:::${blockEngines(page, block).filter(id => to.engines.includes(id)).join(' ') || to.engines.join(' ')}\``);
                }
                else if (!to) fail(problems, page.file, block.line, `\`${target}\` isn't a page in docs/pages`);
                // ...and the heading it names is one of that page's
                const anchor = target.split('#')[1];
                if (to && anchor && !to.blocks.some(b => b.kind === 'text' && /^#{1,4}\s/.test(b.text) && headingId(b.text.replace(/^#{1,4}\s+/, '')) === anchor))
                    fail(problems, page.file, block.line, `\`${target}\`: ${to.slug}.md has no heading \`#${anchor}\`; its headings are ${to.blocks.filter(b => b.kind === 'text' && /^#{1,4}\s/.test(b.text)).map(b => '#' + headingId(b.text.replace(/^#{1,4}\s+/, ''))).join(', ') || 'none'}`);
            }
        }
    }
}

// The versions a developer installs by. A page has no numbered tag of Unity's package, which would be older with each
// release; and the PurrNet that Consensus Sprint asks for is the one its page says.
function checkInstalls(problems) {
    const pkg = join(root, 'unity/dev.purrnet.cheetah');
    for (const file of [...readdirSync(join(docs, 'pages')).filter(f => f.endsWith('.md')).map(f => join(docs, 'pages', f)), join(pkg, 'README.md')])
        readFileSync(file, 'utf8').split(/\r?\n/).forEach((line, i, lines) => {
            // (An example tag may stand on the line after the address: "a release's tag, such\nas `v0.8.0`")
            const tag = /Cheetah-Unity\.git#(v\d[\w.-]*)/.exec(line) ?? (/Cheetah-Unity\.git#/.test(line + (lines[i - 1] ?? '')) ? /`(v\d[\w.-]*)`/.exec(line) : null);
            if (tag) fail(problems, file, i + 1, `the tag \`${tag[1]}\` is older with each release; leave it out, or write \`#vX.Y.Z\``);
        });
    const sample = join(pkg, 'Samples~/ConsensusSprint');
    const page = join(docs, 'pages/consensus.md'), menu = join(sample, 'SprintMenu.cs'), asmdef = join(sample, 'PurrNet.Cheetah.Samples.ConsensusSprint.asmdef');
    const wanted = /If you don't have Lion \*\*([^*]+)\*\* or newer/.exec(readFileSync(page, 'utf8'))?.[1];
    if (!wanted) { fail(problems, page, 0, "it doesn't say which PurrNet Consensus Sprint needs (\"If you don't have Lion **<version>** or newer\")"); return; }
    const said = /needs PurrNet (\S+) or newer/.exec(readFileSync(menu, 'utf8'))?.[1];
    if (said !== wanted) fail(problems, menu, 0, `the sample asks for PurrNet ${said}, and docs/pages/consensus.md for ${wanted}`);
    const defined = JSON.parse(readFileSync(asmdef, 'utf8')).versionDefines.find(d => d.define === 'SPRINT_HAS_CONSENSUS')?.expression;
    if (defined !== wanted) fail(problems, asmdef, 0, `SPRINT_HAS_CONSENSUS is defined from PurrNet ${defined}, and docs/pages/consensus.md asks for ${wanted}`);
}

// ---------------------------------------------------------------------------------------------------------------
// An engine's own Markdown: its tab of each group, its parts, its words

function termFor(name, engineId) {
    const t = terms[name];
    return t?.[engineId] ?? t?.default ?? `{{${name}}}`;
}

function engineMarkdown(page, engine) {
    // The header names no path: the page ships inside the package, where the repository isn't
    const out = [`<!-- Written by the framework's docs tool from its shared page ${page.slug}.md: edit that page and write it again, not this file. -->`, '', `# ${page.title}`, ''];
    const gap = missing(page, engine);
    if (gap) {
        out.push(`> **Not in ${engine.name} yet.**${gap.reason ? ' ' + gap.reason : ''}`, '');
    }
    for (const { f, s } of partial(page, engine))
        if (s.reason) out.push(`> **Partly built in ${engine.name}** (${catalog.features.find(c => c.id === f).title}): ${s.reason}`, '');
    let last = null;
    for (const block of page.blocks) {
        if (block.only && !block.only.includes(engine.id)) continue;
        if (block.kind === 'support') continue;
        if (block.kind === 'text') {
            out.push(block.text.replace(/\{\{([\w-]+)\}\}/g, (_, n) => termFor(n, engine.id)));
        } else if (block.kind === 'code') {
            out.push('```' + block.lang, ...block.body, '```');
        } else if (block.kind === 'tabs') {
            const tab = block.tabs.find(t => t.engine === engine.id);
            if (!tab) continue;
            out.push('```' + tab.lang, ...tab.body, '```');
        }
        last = block;
    }
    // A code block stands apart from the text around it, and lines of blank text around a skipped part fold into one
    const spaced = [];
    let inCode = false;
    for (const l of out) {
        const fence = l.startsWith('```');
        if (fence && !inCode && spaced.length && spaced[spaced.length - 1] !== '') spaced.push('');
        if (!fence && !inCode && spaced.length && spaced[spaced.length - 1] === '```' && l !== '') spaced.push('');
        spaced.push(l);
        if (fence) inCode = !inCode;
    }
    // ...outside code: inside a block, its lines stay as written
    const folded = [];
    let inBlock = false;
    for (const l of spaced) {
        if (l.startsWith('```')) inBlock = !inBlock;
        else if (!inBlock && l === '' && folded[folded.length - 1] === '') continue;
        folded.push(l);
    }
    while (folded[folded.length - 1] === '') folded.pop();
    return folded.join('\n') + '\n';
}

// ---------------------------------------------------------------------------------------------------------------
// The site: a page each, every engine's text in it, the picker showing one

const esc = s => s.replace(/&/g, '&amp;').replace(/</g, '&lt;').replace(/>/g, '&gt;').replace(/"/g, '&quot;');

function inline(text, engineId) {
    // A term stands in the text as a mark while the text around it is read (so `**{{term}}**` is bold), then is each
    // engine's form in its own span (the picker shows one)
    if (engineId) return inlineMd(text.replace(/\{\{([\w-]+)\}\}/g, (_, n) => termFor(n, engineId)));
    const marks = [];
    const marked = text.replace(/\{\{([\w-]+)\}\}/g, (_, n) => {
        marks.push(engineIds.map(id => `<span class="e-${id}">${inlineMd(termFor(n, id))}</span>`).join(''));
        return `\u0001${marks.length - 1}\u0001`;
    });
    return inlineMd(marked).replace(/\u0001(\d+)\u0001/g, (_, n) => marks[+n]);
}

function inlineMd(s) {
    const codes = [];
    s = s.replace(/`([^`]+)`/g, (_, c) => { codes.push(`<code>${esc(c)}</code>`); return `\u0000${codes.length - 1}\u0000`; });
    s = esc(s);
    s = s.replace(/\[([^\]]+)\]\(([^)\s]+)\)/g, (_, t, u) => `<a href="${u.replace(/^([\w-]+)\.md(#|$)/, '$1.html$2')}">${t}</a>`);
    s = s.replace(/\*\*([^*]+)\*\*/g, '<strong>$1</strong>');
    s = s.replace(/(^|[\s(])\*([^*\s][^*]*)\*/g, '$1<em>$2</em>');
    return s.replace(/\u0000(\d+)\u0000/g, (_, n) => codes[+n]);
}

// Markdown of lines (text blocks of one engine set) to HTML: headings, paragraphs, lists, tables, quotes
function blockHtml(lines, engineId) {
    const html = [];
    let i = 0;
    const isList = l => /^\s*(-|\d+\.)\s/.test(l);
    while (i < lines.length) {
        const l = lines[i];
        if (l.trim() === '') { i++; continue; }
        const h = /^(#{1,4})\s+(.*)$/.exec(l);
        if (h) {
            const id = headingId(h[2]);
            html.push(`<h${h[1].length} id="${id}"><a class="anchor" href="#${id}" aria-hidden="true">#</a>${inline(h[2], engineId)}</h${h[1].length}>`);
            i++;
            continue;
        }
        if (l.startsWith('|')) {
            const rows = [];
            while (i < lines.length && lines[i].startsWith('|')) rows.push(lines[i++]);
            const cells = r => r.replace(/^\||\|$/g, '').split(/(?<!\\)\|/).map(c => c.trim().replace(/\\\|/g, '|'));
            const head = cells(rows[0]);
            const body = rows.slice(2).map(cells);
            html.push('<div class="table"><table><thead><tr>' + head.map(c => `<th>${inline(c, engineId)}</th>`).join('') + '</tr></thead><tbody>' +
                body.map(r => '<tr>' + r.map(c => `<td>${inline(c, engineId)}</td>`).join('') + '</tr>').join('') + '</tbody></table></div>');
            continue;
        }
        if (l.startsWith('>')) {
            const q = [];
            while (i < lines.length && lines[i].startsWith('>')) q.push(lines[i++].replace(/^>\s?/, ''));
            html.push(`<blockquote>${blockHtml(q, engineId)}</blockquote>`);
            continue;
        }
        if (isList(l)) {
            const ordered = /^\s*\d+\./.test(l);
            const items = [];
            while (i < lines.length && (isList(lines[i]) || (/^\s+\S/.test(lines[i]) && items.length))) {
                if (isList(lines[i])) items.push(lines[i].replace(/^\s*(-|\d+\.)\s+/, ''));
                else items[items.length - 1] += ' ' + lines[i].trim();
                i++;
            }
            const tag = ordered ? 'ol' : 'ul';
            html.push(`<${tag}>` + items.map(t => `<li>${inline(t, engineId)}</li>`).join('') + `</${tag}>`);
            continue;
        }
        const p = [];
        while (i < lines.length && lines[i].trim() !== '' && !/^(#{1,4}\s|\||>)/.test(lines[i]) && !isList(lines[i])) p.push(lines[i++]);
        html.push(`<p>${inline(p.join(' '), engineId)}</p>`);
    }
    return html.join('\n');
}

const COPY_ICON = '<svg viewBox="0 0 16 16" aria-hidden="true"><path d="M5 5V3.5A1.5 1.5 0 0 1 6.5 2h6A1.5 1.5 0 0 1 14 3.5v6a1.5 1.5 0 0 1-1.5 1.5H11M3.5 5h6A1.5 1.5 0 0 1 11 6.5v6A1.5 1.5 0 0 1 9.5 14h-6A1.5 1.5 0 0 1 2 12.5v-6A1.5 1.5 0 0 1 3.5 5Z" fill="none" stroke="currentColor" stroke-width="1.3"/></svg>';
const copyButton = `<button type="button" class="copy" aria-label="Copy code">${COPY_ICON}<span>Copy</span></button>`;
const LANG_NAME = { csharp: 'C#', gdscript: 'GDScript', ts: 'TypeScript', cpp: 'C++', sh: 'Shell', bash: 'Shell', json: 'JSON' };

function pageHtml(page, pages) {
    const body = [];
    // The boxes an engine's view shows first: a page of other engines, a feature not built, one partly built
    for (const e of engines) {
        if (!pageEngines(page).includes(e.id)) {
            body.push(`<div class="e-${e.id} box gap"><strong>This page is ${esc(pageEngines(page).map(id => engines.find(x => x.id === id).name).join(' and '))}'s alone.</strong> ${esc(e.name)} has nothing it describes.</div>`);
            continue;
        }
        const gap = missing(page, e);
        if (gap) body.push(`<div class="e-${e.id} box gap"><strong>Not in ${esc(e.name)} yet.</strong> ${inline(gap.reason)}</div>`);
        for (const { f, s } of partial(page, e))
            if (s.reason) body.push(`<div class="e-${e.id} box part"><strong>Partly built in ${esc(e.name)}</strong> (${esc(catalog.features.find(c => c.id === f).title)}): ${inline(s.reason)}</div>`);
    }
    // Runs of text of one engine set are rendered together, so a list or a table isn't cut
    let run = [], runOnly = undefined;
    const flush = () => {
        if (!run.length) return;
        const html = blockHtml(run, runOnly && runOnly.length === 1 ? runOnly[0] : null);
        body.push(runOnly ? `<div class="${runOnly.map(id => `e-${id}`).join(' ')} only">${html}</div>` : html);
        run = [];
    };
    const pre = (code, cls = '') => `<pre class="code${cls}"><code>${highlight(code.body.join('\n'), code.lang)}</code></pre>`;
    for (const block of page.blocks) {
        if (block.kind === 'support') continue;
        if (block.kind === 'text') {
            const key = block.only ? block.only.join(' ') : '';
            if (run.length && key !== (runOnly ? runOnly.join(' ') : '')) flush();
            runOnly = block.only;
            run.push(block.text);
            continue;
        }
        flush();
        const cls = block.only ? ` ${block.only.map(id => `e-${id}`).join(' ')} only` : '';
        if (block.kind === 'code') {
            const label = block.file ?? LANG_NAME[block.lang] ?? block.lang;
            body.push(`<div class="codeblock${cls}"><div class="codebar"><span class="file">${esc(label || '')}</span>${copyButton}</div>${pre(block)}</div>`);
        } else {
            const tabs = engines.filter(e => block.tabs.some(t => t.engine === e.id));
            const files = block.tabs.map(t => `<span class="file e-${t.engine}">${esc(t.file ?? LANG_NAME[t.lang] ?? t.lang)}</span>`).join('');
            body.push(`<div class="codeblock tabs${cls}"><div class="codebar"><div class="tabbar" role="tablist">` +
                tabs.map(e => `<button type="button" class="tab e-tab-${e.id}" data-engine="${e.id}">${esc(e.name)}</button>`).join('') + `</div>${files}${copyButton}</div>` +
                block.tabs.map(t => pre(t, ` e-${t.engine}`)).join('') +
                engines.filter(e => !block.tabs.some(t => t.engine === e.id)).map(e => `<div class="code-none e-${e.id}">No ${esc(e.name)} form of this yet.</div>`).join('') +
                '</div>');
        }
    }
    flush();
    const at = pages.indexOf(page);
    // The menu: a section each, a page only some engines have shown to their readers alone
    const link = p => `<a href="${p.slug}.html"${p.engines ? ` class="${p.engines.map(id => `e-${id}`).join(' ')}"` : ''}${p === page ? ' aria-current="page"' : ''}>${esc(p.title)}</a>`;
    const nav = site.sections.map(s => `<div class="navlabel">${esc(s.title)}</div>` + s.pages.map(slug => pages.find(p => p.slug === slug)).filter(Boolean).map(link).join('')).join('');
    const picker = engines.map(e => `<button type="button" data-engine="${e.id}">${esc(e.name)}</button>`).join('');
    const step = (p, dir) => p ? `<a class="step ${dir}${p.engines ? ' ' + p.engines.map(id => `e-${id}`).join(' ') : ''}" href="${p.slug}.html"><span>${dir === 'prev' ? 'Previous' : 'Next'}</span>${esc(p.title)}</a>` : '<span></span>';
    return `<!doctype html>
<html lang="en" data-engine="${engines[0].id}">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>${esc(page.title)} · ${esc(site.title)}</title>
<link rel="preconnect" href="https://fonts.googleapis.com">
<link rel="preconnect" href="https://fonts.gstatic.com" crossorigin>
<link rel="stylesheet" href="https://fonts.googleapis.com/css2?family=Inter:wght@400;500;600;700&family=JetBrains+Mono:wght@400;500&display=swap">
<link rel="stylesheet" href="docs.css">
<script>
try { const e = new URLSearchParams(location.search).get('engine') || localStorage.getItem('purr-docs-engine'); if (e) document.documentElement.dataset.engine = e; } catch {}
try { const t = localStorage.getItem('purr-docs-theme'); if (t) document.documentElement.dataset.theme = t; } catch {}
</script>
</head>
<body>
<header>
<button type="button" class="menu" aria-label="Pages" aria-expanded="false"><svg viewBox="0 0 16 16" aria-hidden="true"><path d="M2 4h12M2 8h12M2 12h12" stroke="currentColor" stroke-width="1.5" stroke-linecap="round"/></svg></button>
<a class="home" href="index.html"><span class="mark" aria-hidden="true"></span>${esc(site.title)}<span class="chip">Docs</span></a>
<div class="picker" role="group" aria-label="Engine">${picker}</div>
<button type="button" class="theme" aria-label="Switch light and dark"><svg viewBox="0 0 16 16" aria-hidden="true"><path d="M13.5 9.6A5.8 5.8 0 0 1 6.4 2.5a5.8 5.8 0 1 0 7.1 7.1Z" fill="none" stroke="currentColor" stroke-width="1.4" stroke-linejoin="round"/></svg></button>
</header>
<div class="layout">
<nav class="pages">${nav}</nav>
<main><article><h1>${esc(page.title)}</h1>
${body.join('\n')}
</article>
<div class="steps">${step(pages[at - 1], 'prev')}${step(pages[at + 1], 'next')}</div>
</main>
<aside class="toc"><div class="navlabel">On this page</div><div class="toc-links"></div></aside>
</div>
<script src="docs.js"></script>
</body>
</html>
`;
}

const CSS = `:root {
  --bg: #ffffff; --bg-soft: #f7f7fa; --fg: #17171c; --muted: #5e5e6b; --faint: #8b8b98; --line: #e6e6ee;
  --accent: #6d4aff; --accent-soft: #f0ecff; --accent-fg: #5a36f0;
  --code-bg: #f8f8fb; --code-bar: #f0f0f5; --code-fg: #24242c; --inline-code: #f1f0f7;
  --gap-bg: #fff7e8; --gap-line: #f0b44c; --part-bg: #eef4ff; --part-line: #6f9cf5;
  --t-kw: #b0277a; --t-type: #0f7b8a; --t-fn: #5a36f0; --t-str: #2f7d32; --t-num: #b35c00; --t-lit: #b35c00;
  --t-com: #8b8b98; --t-attr: #a8530c; --t-pre: #8b8b98;
  --shadow: 0 1px 2px rgb(20 20 40 / .04), 0 4px 16px rgb(20 20 40 / .04);
  color-scheme: light;
}
@media (prefers-color-scheme: dark) { :root:not([data-theme="light"]) {
  --bg: #111116; --bg-soft: #17171d; --fg: #ececf2; --muted: #a3a3b2; --faint: #74747f; --line: #26262f;
  --accent: #a28bff; --accent-soft: #241f3d; --accent-fg: #b9a8ff;
  --code-bg: #16161c; --code-bar: #1c1c24; --code-fg: #e4e4ec; --inline-code: #222230;
  --gap-bg: #2b2414; --gap-line: #c99232; --part-bg: #172035; --part-line: #5a85d8;
  --t-kw: #ff7ab8; --t-type: #5fd4e0; --t-fn: #b9a8ff; --t-str: #9ad88a; --t-num: #ffb86b; --t-lit: #ffb86b;
  --t-com: #6f6f7d; --t-attr: #ffc27a; --t-pre: #6f6f7d;
  --shadow: none; color-scheme: dark;
} }
:root[data-theme="dark"] {
  --bg: #111116; --bg-soft: #17171d; --fg: #ececf2; --muted: #a3a3b2; --faint: #74747f; --line: #26262f;
  --accent: #a28bff; --accent-soft: #241f3d; --accent-fg: #b9a8ff;
  --code-bg: #16161c; --code-bar: #1c1c24; --code-fg: #e4e4ec; --inline-code: #222230;
  --gap-bg: #2b2414; --gap-line: #c99232; --part-bg: #172035; --part-line: #5a85d8;
  --t-kw: #ff7ab8; --t-type: #5fd4e0; --t-fn: #b9a8ff; --t-str: #9ad88a; --t-num: #ffb86b; --t-lit: #ffb86b;
  --t-com: #6f6f7d; --t-attr: #ffc27a; --t-pre: #6f6f7d;
  --shadow: none; color-scheme: dark;
}
* { box-sizing: border-box; }
html { scroll-padding-top: 80px; }
body { margin: 0; background: var(--bg); color: var(--fg); font: 16px/1.7 Inter, system-ui, -apple-system, "Segoe UI", sans-serif; -webkit-font-smoothing: antialiased; }
svg { width: 16px; height: 16px; display: block; }
a { color: var(--accent-fg); text-decoration-thickness: 1px; text-underline-offset: 3px; }

header { position: sticky; top: 0; z-index: 10; display: flex; align-items: center; gap: 16px; padding: 10px 24px; min-height: 60px;
  background: color-mix(in srgb, var(--bg) 85%, transparent); backdrop-filter: blur(12px); border-bottom: 1px solid var(--line); }
.home { display: flex; align-items: center; gap: 10px; font-weight: 650; font-size: 16px; color: var(--fg); text-decoration: none; white-space: nowrap; }
.mark { width: 22px; height: 22px; border-radius: 7px; background: linear-gradient(135deg, var(--accent), #ff7ab8); }
.chip { font-size: 12px; font-weight: 600; color: var(--accent-fg); background: var(--accent-soft); padding: 2px 8px; border-radius: 999px; }
.picker { margin-left: auto; display: flex; gap: 2px; padding: 3px; background: var(--bg-soft); border: 1px solid var(--line); border-radius: 10px; flex-wrap: wrap; }
.picker button { font: inherit; font-size: 13px; font-weight: 500; padding: 5px 12px; border: 0; border-radius: 7px; background: transparent; color: var(--muted); cursor: pointer; transition: background .15s, color .15s; }
.picker button:hover { color: var(--fg); }
.menu, .theme { flex: none; display: grid; place-items: center; width: 34px; height: 34px; border: 1px solid var(--line); border-radius: 8px; background: transparent; color: var(--muted); cursor: pointer; }
.menu:hover, .theme:hover { color: var(--fg); }
.menu { display: none; }

.layout { display: grid; grid-template-columns: 240px minmax(0, 1fr) 220px; gap: 48px; max-width: 1360px; margin: 0 auto; padding: 0 24px; }
.pages, .toc { position: sticky; top: 60px; align-self: start; max-height: calc(100vh - 60px); overflow-y: auto; padding: 32px 0; }
.navlabel { font-size: 12px; font-weight: 600; letter-spacing: .06em; text-transform: uppercase; color: var(--faint); margin: 0 0 10px 12px; }
.pages .navlabel:not(:first-child) { margin-top: 24px; }
.pages a { display: block; padding: 6px 12px; border-radius: 8px; color: var(--muted); text-decoration: none; font-size: 14.5px; line-height: 1.45; }
.pages a:hover { color: var(--fg); background: var(--bg-soft); }
.pages a[aria-current] { color: var(--accent-fg); background: var(--accent-soft); font-weight: 600; }
.toc .navlabel { margin-left: 0; }
.toc-links a { display: block; padding: 4px 0 4px 12px; border-left: 1px solid var(--line); color: var(--muted); text-decoration: none; font-size: 13.5px; line-height: 1.45; }
.toc-links a.sub { padding-left: 24px; }
.toc-links a:hover { color: var(--fg); }
.toc-links a.on { color: var(--accent-fg); border-left-color: var(--accent); }

main { min-width: 0; padding: 40px 0 80px; }
article { max-width: 780px; }
h1 { font-size: 38px; line-height: 1.15; letter-spacing: -.025em; font-weight: 700; margin: 0 0 24px; }
h2 { font-size: 25px; line-height: 1.3; letter-spacing: -.015em; font-weight: 650; margin: 48px 0 12px; padding-top: 24px; border-top: 1px solid var(--line); }
h3 { font-size: 19px; line-height: 1.4; font-weight: 600; margin: 32px 0 8px; }
h4 { font-size: 16px; font-weight: 600; margin: 24px 0 8px; }
:is(h2, h3, h4) { position: relative; }
.anchor { position: absolute; left: -22px; color: var(--faint); text-decoration: none; opacity: 0; font-weight: 400; transition: opacity .15s; }
:is(h2, h3, h4):hover .anchor { opacity: 1; }
p, ul, ol { margin: 0 0 16px; }
li { margin: 4px 0; }
li::marker { color: var(--faint); }
strong { font-weight: 600; }
:not(pre) > code { font: 0.875em/1.5 "JetBrains Mono", ui-monospace, Consolas, monospace; background: var(--inline-code); padding: 2px 6px; border-radius: 5px; }

.codeblock { margin: 20px 0 24px; border: 1px solid var(--line); border-radius: 12px; overflow: hidden; background: var(--code-bg); box-shadow: var(--shadow); }
.codebar { display: flex; align-items: center; gap: 12px; min-height: 42px; padding: 0 8px 0 14px; background: var(--code-bar); border-bottom: 1px solid var(--line); }
.tabbar { display: flex; gap: 2px; align-self: stretch; overflow-x: auto; }
.tab { font: inherit; font-size: 13px; font-weight: 500; padding: 0 12px; border: 0; border-bottom: 2px solid transparent; background: transparent; color: var(--muted); cursor: pointer; white-space: nowrap; }
.tab:hover { color: var(--fg); }
.codebar .file { margin-left: auto; font: 12px "JetBrains Mono", ui-monospace, monospace; color: var(--faint); white-space: nowrap; }
.codeblock:not(.tabs) .codebar .file { margin-left: 0; margin-right: auto; }
.copy { flex: none; display: flex; align-items: center; gap: 6px; font: inherit; font-size: 12px; padding: 5px 9px; border: 1px solid transparent; border-radius: 7px; background: transparent; color: var(--muted); cursor: pointer; }
.copy:hover { color: var(--fg); border-color: var(--line); background: var(--bg); }
.copy svg { width: 14px; height: 14px; }
.copy.done { color: var(--t-str); }
pre.code { margin: 0; padding: 16px 18px; overflow-x: auto; tab-size: 4; font: 13.5px/1.65 "JetBrains Mono", ui-monospace, Consolas, monospace; color: var(--code-fg); background: none; }
pre.code code { font: inherit; }
pre.code, code { font-variant-ligatures: none; font-feature-settings: "calt" 0, "liga" 0; }
.code-none { color: var(--muted); font-style: italic; padding: 16px 18px; font-size: 14px; }
.t-kw { color: var(--t-kw); } .t-type { color: var(--t-type); } .t-fn { color: var(--t-fn); } .t-str { color: var(--t-str); }
.t-num, .t-lit { color: var(--t-num); } .t-com { color: var(--t-com); font-style: italic; } .t-attr { color: var(--t-attr); } .t-pre { color: var(--t-pre); }

.table { overflow-x: auto; margin: 20px 0; border: 1px solid var(--line); border-radius: 10px; }
table { border-collapse: collapse; width: 100%; font-size: 14.5px; }
th, td { padding: 9px 14px; text-align: left; vertical-align: top; border-bottom: 1px solid var(--line); }
th { background: var(--bg-soft); font-weight: 600; font-size: 13px; color: var(--muted); }
tr:last-child td { border-bottom: 0; }
blockquote { margin: 20px 0; padding: 12px 18px; border-left: 3px solid var(--accent); background: var(--accent-soft); border-radius: 0 10px 10px 0; color: var(--fg); }
blockquote > :last-child { margin-bottom: 0; }
.box { padding: 12px 16px; border-radius: 10px; margin: 0 0 20px; border: 1px solid; font-size: 15px; }
.box.gap { background: var(--gap-bg); border-color: var(--gap-line); }
.box.part { background: var(--part-bg); border-color: var(--part-line); }
.only { position: relative; }

.steps { display: grid; grid-template-columns: 1fr 1fr; gap: 16px; max-width: 780px; margin-top: 56px; }
.step { display: flex; flex-direction: column; gap: 2px; padding: 14px 18px; border: 1px solid var(--line); border-radius: 12px; text-decoration: none; color: var(--fg); font-weight: 600; transition: border-color .15s; }
.step:hover { border-color: var(--accent); }
.step span { font-size: 12.5px; font-weight: 500; color: var(--faint); }
.step.next { text-align: right; grid-column: 2; }

@media (max-width: 1180px) { .layout { grid-template-columns: 220px minmax(0, 1fr); gap: 40px; } .toc { display: none; } }
@media (max-width: 820px) {
  header { padding: 10px 16px; gap: 10px; flex-wrap: wrap; }
  .menu { display: grid; }
  .picker { order: 5; margin-left: 0; width: 100%; }
  .theme { margin-left: auto; }
  .layout { display: block; padding: 0 16px; }
  .pages { display: none; position: static; max-height: none; padding: 16px 0; border-bottom: 1px solid var(--line); }
  body.nav-open .pages { display: block; }
  main { padding-top: 24px; }
  h1 { font-size: 30px; }
  .anchor { display: none; }
}
${engines.map(e => `html[data-engine="${e.id}"] .picker button[data-engine="${e.id}"] { color: var(--fg); background: var(--bg); box-shadow: 0 0 0 1px var(--line), var(--shadow); }
html[data-engine="${e.id}"] .tab.e-tab-${e.id} { color: var(--fg); border-bottom-color: var(--accent); }`).join('\n')}
${engines.map(e => `html[data-engine="${e.id}"] :is(${engines.filter(o => o.id !== e.id).map(o => `.e-${o.id}`).join(', ')}):not(.e-${e.id}) { display: none; }`).join('\n')}
`;

const JS = `(() => {
  const root = document.documentElement;
  const tocBox = document.querySelector('.toc-links');
  function buildToc() {
    if (!tocBox) return;
    const hs = [...document.querySelectorAll('article :is(h2, h3)')].filter(h => h.offsetParent !== null && h.id);
    tocBox.innerHTML = '';
    for (const h of hs) {
      const a = document.createElement('a');
      a.href = '#' + h.id;
      a.textContent = h.textContent.replace(/^#\\s*/, '').replace(/#$/, '');
      if (h.tagName === 'H3') a.className = 'sub';
      tocBox.append(a);
    }
    tocBox.parentElement.style.visibility = hs.length ? '' : 'hidden';
    spy();
  }
  function spy() {
    if (!tocBox) return;
    const links = [...tocBox.querySelectorAll('a')];
    let on = null;
    for (const a of links) { const h = document.getElementById(a.hash.slice(1)); if (h && h.getBoundingClientRect().top < 120) on = a; }
    for (const a of links) a.classList.toggle('on', a === (on || links[0]));
  }
  document.addEventListener('scroll', spy, { passive: true });
  document.addEventListener('click', ev => {
    const b = ev.target.closest('button[data-engine]');
    if (b) {
      const e = b.dataset.engine;
      const top = b.getBoundingClientRect().top;
      root.dataset.engine = e;
      try { localStorage.setItem('purr-docs-engine', e); } catch {}
      const u = new URL(location.href); u.searchParams.set('engine', e); history.replaceState(null, '', u);
      if (b.classList.contains('tab')) window.scrollBy(0, b.getBoundingClientRect().top - top);
      buildToc();
      return;
    }
    const c = ev.target.closest('.copy');
    if (c) {
      const pre = [...c.closest('.codeblock').querySelectorAll('pre')].find(p => p.offsetParent !== null);
      if (!pre) return;
      navigator.clipboard.writeText(pre.innerText).then(() => {
        const s = c.querySelector('span'); s.textContent = 'Copied'; c.classList.add('done');
        setTimeout(() => { s.textContent = 'Copy'; c.classList.remove('done'); }, 1500);
      }).catch(() => {});
      return;
    }
    if (ev.target.closest('.theme')) {
      const dark = root.dataset.theme ? root.dataset.theme === 'dark' : matchMedia('(prefers-color-scheme: dark)').matches;
      root.dataset.theme = dark ? 'light' : 'dark';
      try { localStorage.setItem('purr-docs-theme', root.dataset.theme); } catch {}
      return;
    }
    const m = ev.target.closest('.menu');
    if (m) { const open = document.body.classList.toggle('nav-open'); m.setAttribute('aria-expanded', open); }
  });
  buildToc();
})();
`;

// ---------------------------------------------------------------------------------------------------------------
// The examples as files: each engine's checked blocks of a page, a project each (`project=`, default the page)

const USINGS = ['using PurrNet.Cheetah;', 'using UnityEngine;', 'using static PurrNet.Cheetah.Match;'];
const GODOT_CS_USINGS = ['using Godot;', 'using PurrNet.Cheetah;', 'using static PurrNet.Cheetah.Match;'];
// What an Unreal header has above its first class, whose `.generated.h` is its own
const UNREAL_HEAD = ['#pragma once', '#include "CoreMinimal.h"', '#include "Simulated.h"'];
// The walkthroughs, whose C# files a reader saves whole: those get no usings added
const WHOLE_FILE_PAGES = ['getting-started', 'shooter'];
function wholeFile(slug, code) {
    return WHOLE_FILE_PAGES.includes(slug) && code.file && !code.fragment && code.lang === 'csharp';
}
const TSCONFIG = { compilerOptions: { target: 'ES2022', module: 'ESNext', moduleResolution: 'Bundler', lib: ['ES2022', 'DOM'], strict: true, noEmit: true, skipLibCheck: true, verbatimModuleSyntax: true }, include: ['src'] };

function projects(pages, engineId) {
    const all = new Map();
    for (const page of pages) {
        let n = 0;
        for (const block of page.blocks) {
            const codes = block.kind === 'tabs' ? block.tabs : block.kind === 'support' ? [block] : [];
            for (const code of codes) {
                if (code.engine !== engineId || code.fragment) continue;
                n++;
                const key = `${page.slug}--${code.project}`;
                if (!all.has(key)) all.set(key, { key, page, files: [] });
                all.get(key).files.push({ code, n });
            }
        }
    }
    return [...all.values()];
}

// Each project's files, and for each file where its lines are in the page
function writeSnippets(pages, engineId, out) {
    rmSync(out, { recursive: true, force: true });
    const written = [];
    for (const project of projects(pages, engineId)) {
        const dir = join(out, project.key);
        mkdirSync(dir, { recursive: true });
        const files = [];
        for (const { code, n } of project.files) {
            let name, head = [];
            if (engineId === 'unity') {
                name = code.file ?? `Example${String(n).padStart(2, '0')}.cs`;
                head = wholeFile(project.page.slug, code) ? [] : USINGS.filter(u => !code.body.includes(u));
            } else if (engineId === 'godot-csharp') {
                name = code.file ?? `Example${String(n).padStart(2, '0')}.cs`;
                head = wholeFile(project.page.slug, code) ? [] : GODOT_CS_USINGS.filter(u => !code.body.includes(u));
            } else if (engineId === 'unreal') {
                name = code.file ?? `Example${String(n).padStart(2, '0')}.h`;
                head = code.body.some(l => l.startsWith('#include')) ? [] : UNREAL_HEAD;
            } else if (engineId === 'web') {
                name = join('src', code.file ?? `example${String(n).padStart(2, '0')}.ts`);
            } else {
                name = code.file ?? `example${String(n).padStart(2, '0')}.gd`;
            }
            mkdirSync(dirname(join(dir, name)), { recursive: true });
            writeFileSync(join(dir, name), [...head, ...code.body].join('\n') + '\n');
            files.push({ name: name.replace(/\\/g, '/'), page: project.page.file, first: code.line + 1, offset: head.length, allow: code.allow });
        }
        if (engineId === 'web') writeFileSync(join(dir, 'tsconfig.json'), JSON.stringify(TSCONFIG, null, 2) + '\n');
        writeFileSync(join(dir, 'origins.json'), JSON.stringify(files.map(f => ({ ...f, page: rel(f.page) })), null, 2) + '\n');
        written.push({ dir, project, files });
    }
    return written;
}

// A program's end and what it printed, without waiting for it, so several run at once
const ran = (program, args) => new Promise(done => {
    const p = spawn(program, args, { windowsHide: true });
    let stdout = '', stderr = '';
    p.stdout.on('data', x => stdout += x);
    p.stderr.on('data', x => stderr += x);
    p.on('error', e => done({ status: -1, stdout, stderr: stderr + e.message }));
    p.on('close', status => done({ status, stdout, stderr }));
});

// Each C# project's examples: what purr-cs says of them, then the Purr they become compiled with the packages, as a
// game's build does. How many failed
async function checkCs(host, written, { purrCs, purrc, dotnet }) {
    let failed = 0, next = 0;
    const one = async ({ dir, project, files }) => {
        const lower = (...more) => ran(dotnet, [purrCs, ...(host === 'godot-csharp' ? ['--host', 'godot'] : []), dir, ...more]);
        if (lowerCs(await lower('--expect-errors'), project, files)) { failed++; return; }
        const purr = join(dir, 'game.purr'), map = join(dir, 'game.map'), facts = join(dir, 'game.identities.json'), classes = join(dir, 'classes.purr');
        await lower('-o', purr, '--line-map', map);
        const own = readFileSync(purr, 'utf8');
        // Each class is a prefab's, spawned in the main scene, as the engine's build writes it from the project (but a
        // component Unity's editor writes of a prefab's colliders, which only the project has)
        const { identities = [], tiles = [] } = existsSync(facts) ? JSON.parse(readFileSync(facts, 'utf8')) : {};
        const made = identities.filter(i => new RegExp(`^\\s*(\\[.*\\] )?component ${i.name.split('.').at(-1)}\\b`, 'm').test(own))
            .map(i => ({ prefab: `Class_${i.name.replaceAll('.', '_')}`, parts: [...new Set([i.name, ...i.requires.filter(r => !r.startsWith('Unity') || own.includes(`component ${r}`)), 'Transform'])].join('; ') }));
        // ...and what the project's TileSets say of a tile, and which of its Resources a path names
        const loaded = [...new Set([...own.matchAll(/\bGodotResources\.(\w+)\(/g)].map(m => m[1]))];
        writeFileSync(classes, tiles.map(t => `${t.type} ${t.name}(Tiles.Tile tile) { return default; }\n`).join('')
            + loaded.map(name => `namespace GodotResources { ${name} ${name}(string path) { return default; } }\n`).join('')
            + made.map(m => `prefab ${m.prefab} { ${m.parts}; }\n`).join('')
            + (/^\s*public struct \w+ : IScene\b|^\s*scene /m.test(own) ? '' : `scene Main { }\nevent(EarlySpawned) Setup(with Main)\n{\n${made.map(m => `    Spawn(${m.prefab});\n`).join('')}}\n`));
        const compiled = await ran(purrc, [purr, classes, '--packages', join(root, 'packages'), '-o', join(dir, 'c'), '--no-line', ...(/^\s*(\[.*\] )?dev /m.test(own) ? ['--dev'] : [])]);
        // An entity here has no owner and no other part a page's words give it, an event may be sent by a line of them,
        // and the code that changes scenes is written by the engine's build
        const lines = (compiled.stdout + compiled.stderr).split('\n');
        const wrong = lines.flatMap((l, i) => /: (error|warning)\b/.test(l) && !/never runs: no entity matches|this method never runs|nothing sends '|namespace 'Godot' has no 'Levels'|unknown name 'UnityEngine'/.test(l)
            ? [l, ...lines.slice(i + 1, i + 5).filter(x => /^ /.test(x))] : []);
        if (!wrong.length) { console.log(`ok     ${project.key}`); return; }
        failed++;
        const from = new Map(readFileSync(map, 'utf8').split('\n').map(l => l.split('\t')).filter(w => w.length === 4).map(([line, file, at]) => [line, placeOf(files, file, +at)]));
        console.log(`FAILED ${project.key}\n${wrong.map(l => '  ' + l.replace(/^.*?game\.purr:(\d+)/, (m, line) => `${from.get(line) ?? '?'}: game.purr:${line}`)).join('\n')}`);
    };
    await Promise.all(Array.from({ length: 6 }, async () => { while (next < written.length) await one(written[next++]); }));
    return failed;
}

// A line of a written file, said at its page's line
// A C# project's examples lowered by purr-cs: true when it failed. Each problem purr-cs reports and didn't expect fails
// it, but a hint its block shows on purpose (`allow=PCS0920`), which must be said there
function lowerCs(run, project, files) {
    const output = run.stdout + run.stderr;
    const unexpected = [...output.matchAll(/reported and not expected: (.*?\.cs):(\d+):(\w+)/g)].map(m => ({ file: files.find(f => m[1].replace(/\\/g, '/').endsWith(f.name)), line: +m[2], code: m[3] }));
    const wanted = unexpected.filter(u => !u.file?.allow.includes(u.code));
    const heard = new Set(unexpected.filter(u => u.file).map(u => `${u.file.name}:${u.code}`));
    const unheard = files.flatMap(f => f.allow.filter(c => !heard.has(`${f.name}:${c}`)).map(c => `${rel(f.page)}:${f.first - 1}: allow=${c}, but purr-cs doesn't say ${c} of this block any more; take it out`));
    const ok = (run.status === 0 || (unexpected.length && !wanted.length && !/: error /.test(output))) && !unheard.length;
    if (ok) return false;
    // What it said, but of the hints shown on purpose
    const allowed = l => files.some(f => l.replace(/\\/g, '/').includes(f.name) && f.allow.some(c => l.includes(c)));
    const said = output.split('\n').filter(l => l.trim() && !allowed(l))
        .map(l => l.replace(/^(.*?\.cs)\((\d+),\d+\)|^(.*?\.cs):(\d+)/, (m, a, b, c, d) => placeOf(files, a ?? c, +(b ?? d)) ?? m));
    console.log(`FAILED ${project.key}\n${[...said, ...unheard].map(l => '  ' + l).join('\n')}`);
    return true;
}

// Simulated C++ lowered by `purr unreal`, as Play does, and the Purr it becomes compiled: what was wrong, or null
function checkUnreal(purr, purrc, source, into, library) {
    const env = { ...process.env, PURR_HIDDEN: '1', NO_COLOR: '1' };
    const lowered = spawnSync(purr, ['unreal', source, '-o', into, '--title', 'Example', '--library', library, '--max-rewind', '0.5'], { encoding: 'utf8', env, windowsHide: true });
    if (lowered.status !== 0 || /: (error|warning)\b/.test(lowered.stdout + lowered.stderr)) return lowered.stdout + lowered.stderr || `purr unreal ended with ${lowered.status}`;
    // The editor writes a class's prefab, with what its constructor sets: here what its fields start at
    const classes = readFileSync(join(into, 'game.fields'), 'utf8').split('\n').map(l => l.split('\t')).filter(w => w[0] === 'class');
    writeFileSync(join(into, 'classes.purr'), classes.map(([, name, parts]) => `prefab Class_${name} { ${parts.trim().split(' ').join('; ')}; Transform; }\n`).join(''));
    mkdirSync(join(into, 'c'), { recursive: true });
    // How far each Input Action's value goes, which the editor writes by the project's assets. A data asset's line has a fourth word
    const actions = readFileSync(join(into, 'game.fields'), 'utf8').split('\n').map((line) => line.split('\t')).filter((words) => words[0] === 'action' || (words[0] === 'asset' && words.length === 3)).map((words) => words.at(-1));
    writeFileSync(join(into, 'actions.purr'), actions.length ? `namespace UnrealActionLimits\n{\n${actions.map((field) => `    const float ${field} = 1.0;\n`).join('')}}\n` : '');
    // ...and the areas code names, by the ground of the project's levels
    const asks = existsSync(join(into, 'game.asks')) ? readFileSync(join(into, 'game.asks'), 'utf8').split('\n').map(l => l.split('\t')) : [];
    const areas = [...new Set(asks.filter(w => w[0] === 'navarea').map(w => w[2]))];
    writeFileSync(join(into, 'areas.purr'), areas.map((area, i) => `const int UnrealNavArea_${area} = ${2 << i};\n`).join(''));
    const compiled = spawnSync(purrc, [join(into, 'game.purr'), join(into, 'classes.purr'), join(into, 'actions.purr'), join(into, 'areas.purr'), '--packages', join(root, 'packages'), '-o', join(into, 'c')], { encoding: 'utf8', env, windowsHide: true });
    // Nothing puts its Actors in a level here, and an event may be sent by a line of the page's words, which purrc says
    const wrong = (compiled.stdout + compiled.stderr).split('\n').filter(l => /(error|warning): /.test(l) && !/this method never runs|nothing sends '/.test(l));
    return compiled.status !== 0 || wrong.length ? compiled.stdout + compiled.stderr : null;
}

function placeOf(files, name, line) {
    const f = files.find(x => name.replace(/\\/g, '/').endsWith(x.name));
    if (!f) return null;
    return `${rel(f.page)}:${f.first + line - 1 - f.offset}`;
}

// ---------------------------------------------------------------------------------------------------------------

function loadPages(problems) {
    const order = siteOrder;
    if (!site.sections?.length) problems.push('docs/site.json: give it `sections`, each `{ "title": ..., "pages": [<slugs>] }`, the menu\'s order');
    for (const slug of order) if (order.indexOf(slug) !== order.lastIndexOf(slug)) problems.push(`docs/site.json: \`${slug}\` is in it more than once`);
    const files = existsSync(join(docs, 'pages')) ? readdirSync(join(docs, 'pages')).filter(f => f.endsWith('.md')).sort() : [];
    for (const f of files) if (!order.includes(f.replace(/\.md$/, ''))) problems.push(`docs/pages/${f}: add it to a section of docs/site.json`);
    for (const slug of order) if (!files.includes(`${slug}.md`)) problems.push(`docs/site.json: \`${slug}\` has no page docs/pages/${slug}.md`);
    const pages = order.filter((s, i) => files.includes(`${s}.md`) && order.indexOf(s) === i).map(s => parsePage(join(docs, 'pages', `${s}.md`), problems));
    for (const p of pages) checkPage(p, pages, problems);
    return pages;
}

// Each engine's pages, and the files in its docsDir that no page writes: one this tool wrote of a page since taken
// away (--write deletes it), or one written by hand, which a page of docs/pages takes the place of
const HEADER = "<!-- Written by the framework's docs tool";
function engineFiles(pages) {
    const files = [], strays = [];
    for (const e of engines) {
        const mine = pages.filter(p => pageEngines(p).includes(e.id));
        for (const p of mine) files.push({ path: join(root, e.docsDir, `${p.slug}.md`), text: engineMarkdown(p, e) });
        const dir = join(root, e.docsDir);
        for (const f of existsSync(dir) ? readdirSync(dir).filter(f => f.endsWith('.md')) : []) {
            if (mine.some(p => `${p.slug}.md` === f)) continue;
            const written = readFileSync(join(dir, f), 'utf8').startsWith(HEADER);
            strays.push({ path: join(dir, f), written, engine: e });
        }
    }
    return { files, strays };
}

const args = process.argv.slice(2);
const opt = name => (args.includes(name) ? args[args.indexOf(name) + 1] : undefined);
const problems = [];
const pages = loadPages(problems);
// The examples of some pages only, and where they are written (a check of one page while others are being written)
const only = opt('--pages')?.split(',').map(s => s.trim()).filter(Boolean);
for (const slug of only ?? []) if (!pages.some(p => p.slug === slug)) { console.error(`--pages: \`${slug}\` isn't a page of docs/site.json`); process.exit(2); }
const examplePages = only ? pages.filter(p => only.includes(p.slug)) : pages;
const outOf = fallback => resolve(opt('--out') ?? fallback);

if (args.includes('--check') || args.includes('--write')) {
    checkInstalls(problems);
    if (problems.length) {
        for (const p of problems) console.error(p);
        console.error(`${problems.length} problem(s) in docs/`);
        process.exit(1);
    }
    let stale = 0;
    const { files, strays } = engineFiles(pages);
    for (const s of strays) {
        if (!s.written) { console.error(`${rel(s.path)}: written by hand; move it to a page of docs/pages (docs/README.md), then \`node tools/docs.mjs --write\``); stale++; }
        else if (args.includes('--write')) rmSync(s.path);
        else { console.error(`${rel(s.path)}: its page isn't in docs/pages${pages.some(p => `${p.slug}.md` === s.path.split(/[\\/]/).pop()) ? ` for ${s.engine.id}` : ''} any more; run \`node tools/docs.mjs --write\`, which deletes it`); stale++; }
    }
    for (const f of files) {
        const has = existsSync(f.path) ? readFileSync(f.path, 'utf8').replace(/\r\n/g, '\n') : null;
        if (has === f.text) continue;
        if (args.includes('--write')) { mkdirSync(dirname(f.path), { recursive: true }); writeFileSync(f.path, f.text); }
        else { console.error(`${rel(f.path)}: out of date; run \`node tools/docs.mjs --write\``); stale++; }
    }
    if (stale) process.exit(1);
    console.log(`docs: ${pages.length} page(s), ${engines.filter(e => e.docsDir).length} engine(s) written from them`);
} else if (args.includes('--site')) {
    if (problems.length) { for (const p of problems) console.error(p); process.exit(1); }
    const i = args.indexOf('--site');
    const out = resolve(args[i + 1] && !args[i + 1].startsWith('--') ? args[i + 1] : join(root, 'build/docs/site'));
    mkdirSync(out, { recursive: true });
    for (const p of pages) writeFileSync(join(out, `${p.slug}.html`), pageHtml(p, pages));
    writeFileSync(join(out, 'index.html'), pageHtml(pages[0], pages));
    writeFileSync(join(out, 'docs.css'), CSS);
    writeFileSync(join(out, 'docs.js'), JS);
    console.log(`docs: the site is ${rel(out) || out}/index.html`);
} else if (args.includes('--snippets')) {
    const engineId = opt('--snippets');
    const out = args[args.indexOf('--snippets') + 2];
    if (!engineIds.includes(engineId) || !out) { console.error(`--snippets <${engineIds.join('|')}> <folder>`); process.exit(2); }
    const written = writeSnippets(examplePages, engineId, resolve(out));
    console.log(`docs: ${written.length} ${engineId} project(s) of examples in ${out}`);
} else if (args.includes('--check-unity')) {
    const purrCs = opt('--purr-cs'), purrc = opt('--purrc'), dotnet = opt('--dotnet') ?? 'dotnet';
    if (!purrCs || !purrc) { console.error('--check-unity --purr-cs <purr-cs.dll> --purrc <purrc> [--dotnet <dotnet>]'); process.exit(2); }
    const out = outOf(join(root, 'build/docs/examples/unity'));
    process.exit(await checkCs('unity', writeSnippets(examplePages, 'unity', out), { purrCs, purrc, dotnet }) ? 1 : 0);
} else if (args.includes('--check-godot-csharp')) {
    const purrCs = opt('--purr-cs'), purrc = opt('--purrc'), dotnet = opt('--dotnet') ?? 'dotnet';
    if (!purrCs || !purrc) { console.error('--check-godot-csharp --purr-cs <purr-cs.dll> --purrc <purrc> [--dotnet <dotnet>]'); process.exit(2); }
    const out = outOf(join(root, 'build/docs/examples/godot-csharp'));
    process.exit(await checkCs('godot-csharp', writeSnippets(examplePages, 'godot-csharp', out), { purrCs, purrc, dotnet }) ? 1 : 0);
} else if (args.includes('--check-unreal')) {
    const purr = opt('--purr'), purrc = opt('--purrc');
    if (!purr || !purrc) { console.error('--check-unreal --purr <purr> --purrc <purrc>'); process.exit(2); }
    const out = outOf(join(root, 'build/docs/examples/unreal')), library = join(root, 'unreal/Purr/Source/Purr/Simulated');
    let failed = 0;
    for (const { dir, project, files } of writeSnippets(examplePages, 'unreal', out)) {
        const into = join(dir, 'out');
        const said = checkUnreal(purr, purrc, dir, into, library);
        if (!said) { console.log(`ok     ${project.key}`); continue; }
        failed++;
        const at = l => l.replace(/^(?:.*?[/\\])?(\w+\.(?:h|cpp))[:(](\d+)/, (m, a, b) => placeOf(files, a, +b) ?? m);
        console.log(`FAILED ${project.key}\n${said.split('\n').filter(l => l.trim()).map(l => '  ' + at(l)).join('\n')}`);
    }
    process.exit(failed ? 1 : 0);
} else if (args.includes('--check-web')) {
    const lowerJs = join(root, 'web/packages/vite/dist/lower/index.js');
    if (!existsSync(lowerJs)) { console.log('SKIPPED: web/packages aren\'t built (npm ci and npm run build in web/)'); process.exit(0); }
    const { Frontend, writeAssets } = await import(pathToFileURL(lowerJs).href);
    const purr = opt('--purr');
    // Under web/, so the examples' imports find web/node_modules' @purrnet packages
    // writeSnippets clears its output, so concurrent presets must each own their examples; and not in web/tests/.out, which
    // the web's own suite clears whole as it starts
    const out = outOf(join(root, 'web/tests/.docs', `${process.pid}`));
    // The examples import @purrnet/cheetah, found as Node finds a package: from a folder with web/'s node_modules
    // above it. Elsewhere TypeScript would know none of its classes, and nothing would be lowered or said.
    let up = out, found = false;
    for (; !found && dirname(up) !== up; up = dirname(up)) found = existsSync(join(up, 'node_modules/@purrnet/cheetah'));
    if (!found) { console.error(`--out ${rel(out) || out}: @purrnet/cheetah isn't reachable from there; write the examples under web/ (web/tests/.docs/<name>)`); process.exit(2); }
    let failed = 0;
    for (const { dir, project, files } of writeSnippets(examplePages, 'web', out)) {
        const lowered = new Frontend(dir).lower({ title: project.key });
        const said = lowered.problems.map(p => `${placeOf(files, rel(p.file), p.line) ?? rel(p.file)}: ${p.code} ${p.message}`);
        if (lowered.problems.length) { failed++; console.log(`FAILED ${project.key}\n${said.map(l => '  ' + l).join('\n')}`); continue; }
        if (purr) {
            writeFileSync(join(dir, 'game.purr'), lowered.purr);
            writeAssets(dir, lowered); // Its animators, which purr bakes
            const built = spawnSync(purr, ['web', dir, '-o', join(dir, 'out')], { encoding: 'utf8' });
            const output = built.stdout + built.stderr;
            if (built.status !== 0 || /: (error|warning)\b/.test(output)) { failed++; console.log(`FAILED ${project.key}: purr web\n${output}`); continue; }
        }
        console.log(`ok     ${project.key}`);
    }
    if (!failed && !opt('--out')) rmSync(out, { recursive: true, force: true });
    process.exit(failed ? 1 : 0);
} else {
    console.error('node tools/docs.mjs --check | --write | --site [<folder>] | --snippets <engine> <folder> | --check-unity ... | --check-unreal ... | --check-web [--purr <purr>]');
    process.exit(2);
}
