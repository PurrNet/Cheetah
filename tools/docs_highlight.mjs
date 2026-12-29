// Syntax highlighting for the docs site (tools/docs.mjs --site), done when the site is built: each example is HTML
// with a span a token (`<span class="t-kw">`), so the page needs no script to colour it. One scanner for every
// language, told apart by their comments, strings and words.

const esc = s => s.replace(/&/g, '&amp;').replace(/</g, '&lt;').replace(/>/g, '&gt;').replace(/"/g, '&quot;');

const words = s => new Set(s.trim().split(/\s+/));

const LANGS = {
    csharp: {
        line: '//', block: true, hash: false,
        strings: [/@"(?:[^"]|"")*"/y, /\$@?"(?:[^"\\\n]|\\.)*"/y, /"(?:[^"\\\n]|\\.)*"/y, /'(?:[^'\\\n]|\\.)+'/y],
        keywords: words(`abstract as base break case catch checked class const continue default delegate do else enum event
            explicit extern finally fixed for foreach goto if implicit in interface internal is lock namespace new
            operator out override params private protected public readonly ref return sealed sizeof stackalloc static
            struct switch this throw try typeof unchecked unsafe using virtual volatile while async await var partial
            get set init when where yield record required with not and or global nameof value`),
        literals: words('true false null'),
        types: words('bool byte sbyte char decimal double float int uint long ulong short ushort object string void dynamic nint nuint'),
        preproc: /#\s*(?:if|else|elif|endif|define|undef|region|endregion|pragma|nullable)\b[^\n]*/y,
    },
    gdscript: {
        line: '#', block: false, hash: true,
        strings: [/"""[\s\S]*?"""/y, /[&^]?"(?:[^"\\\n]|\\.)*"/y, /[&^]?'(?:[^'\\\n]|\\.)*'/y],
        keywords: words(`if elif else for while match break continue pass return class class_name extends is in as self signal
            func static const enum var await preload yield assert breakpoint super not and or when`),
        literals: words('true false null PI TAU INF NAN'),
        types: words('bool int float void String StringName NodePath Array Dictionary Variant Callable Signal'),
        annotation: /@[A-Za-z_]\w*/y,
        mark: /#@[a-z_]\w*/y,   // Cheetah's attributes, comments to Godot: `#@on(damaged) @local   # a comment`
        node: /\$(?:"[^"\n]*"|[A-Za-z_][\w/]*)|%[A-Za-z_]\w*/y,
    },
    ts: {
        line: '//', block: true, hash: false,
        strings: [/`(?:[^`\\]|\\[\s\S])*`/y, /"(?:[^"\\\n]|\\.)*"/y, /'(?:[^'\\\n]|\\.)*'/y],
        keywords: words(`abstract as async await break case catch class const continue debugger declare default delete do else
            enum export extends finally for from function get if implements import in instanceof interface keyof let
            namespace new of private protected public readonly return satisfies set static super switch this throw try
            type typeof var while yield`),
        literals: words('true false null undefined NaN Infinity'),
        types: words('number string boolean void never unknown any object bigint symbol'),
        annotation: /@[A-Za-z_]\w*/y,
    },
    cpp: {
        line: '//', block: true, hash: false,
        strings: [/R"\((?:[\s\S]*?)\)"/y, /"(?:[^"\\\n]|\\.)*"/y, /'(?:[^'\\\n]|\\.)+'/y],
        keywords: words(`alignas alignof auto break case catch class const constexpr consteval const_cast continue decltype default
            delete do dynamic_cast else enum explicit export extern final for friend goto if inline mutable namespace new
            noexcept operator override private protected public reinterpret_cast return sizeof static static_assert
            static_cast struct switch template this throw try typedef typename union using virtual volatile while`),
        literals: words('true false nullptr'),
        types: words('bool char char8_t char16_t char32_t double float int long short signed unsigned void wchar_t int8 int16 int32 int64 uint8 uint16 uint32 uint64 size_t'),
        preproc: /#\s*[a-z]+\b[^\n]*/y,
    },
};
LANGS.cs = LANGS.csharp;
LANGS.typescript = LANGS.ts;
LANGS.js = LANGS.ts;
LANGS.gd = LANGS.gdscript;
LANGS['c++'] = LANGS.cpp;

const NUMBER = /(?:0[xX][\da-fA-F_]+|0[bB][01_]+|\d[\d_]*(?:\.\d[\d_]*)?(?:[eE][+-]?\d+)?)[fFdDmMuUlLn]*\b/y;
const IDENT = /[A-Za-z_]\w*/y;

function at(re, src, i) {
    re.lastIndex = i;
    const m = re.exec(src);
    return m ? m[0] : null;
}

// The code as HTML with a span a token; a language it doesn't know is only escaped
export function highlight(src, lang) {
    const L = LANGS[(lang || '').toLowerCase()];
    if (!L) return esc(src);
    let out = '';
    let plain = '';
    const flush = () => { if (plain) { out += esc(plain); plain = ''; } };
    const tok = (cls, text) => { flush(); out += `<span class="t-${cls}">${esc(text)}</span>`; };
    let prevWord = '';
    for (let i = 0; i < src.length;) {
        const c = src[i];
        const rest2 = src.slice(i, i + 2);
        let m;
        if (L.mark && c === '#' && (m = at(L.mark, src, i))) { tok('attr', m); i += m.length; continue; }
        if (rest2 === L.line || (L.hash && c === '#')) {
            const end = src.indexOf('\n', i);
            m = end < 0 ? src.slice(i) : src.slice(i, end);
            tok('com', m); i += m.length; continue;
        }
        if (L.block && rest2 === '/*') {
            const end = src.indexOf('*/', i + 2);
            m = end < 0 ? src.slice(i) : src.slice(i, end + 2);
            tok('com', m); i += m.length; continue;
        }
        if (L.preproc && c === '#' && (m = at(L.preproc, src, i))) { tok('pre', m); i += m.length; continue; }
        if (L.annotation && c === '@' && (m = at(L.annotation, src, i))) { tok('attr', m); i += m.length; continue; }
        if (L.node && (c === '$' || c === '%') && (m = at(L.node, src, i))) { tok('str', m); i += m.length; continue; }
        let s = null;
        for (const re of L.strings) if ((s = at(re, src, i))) break;
        if (s) { tok('str', s); i += s.length; continue; }
        if (/\d/.test(c) && !/\w/.test(src[i - 1] ?? '') && (m = at(NUMBER, src, i))) { tok('num', m); i += m.length; continue; }
        if (/[A-Za-z_]/.test(c) && (m = at(IDENT, src, i))) {
            const after = src.slice(i + m.length).match(/^\s*(.)/)?.[1];
            let cls = null;
            if (L.keywords.has(m)) cls = 'kw';
            else if (L.literals.has(m)) cls = 'lit';
            else if (L.types.has(m)) cls = 'type';
            else if (['class', 'struct', 'interface', 'enum', 'record', 'extends', 'class_name', 'new', 'implements', 'type'].includes(prevWord) || /^[A-Z]/.test(m) && /[a-z]/.test(m)) cls = 'type';
            else if (after === '(') cls = 'fn';
            if (cls) tok(cls, m); else plain += m;
            prevWord = m;
            i += m.length;
            continue;
        }
        if (!/\s/.test(c)) prevWord = c === '.' ? prevWord : '';
        plain += c;
        i++;
    }
    flush();
    return out;
}
