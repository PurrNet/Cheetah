/**
 * Three.js's MathUtils, as far as it only works a number out: `THREE.MathUtils.clamp(x, 0, 1)`, `MathUtils.lerp(a, b, t)` and
 * `clamp(x, 0, 1)` of three/src/math/MathUtils.js. The match has each by three's own formula, in 32 bits as all its numbers.
 */
import ts from "@typescript/typescript6";

/** One of them: what it takes (`least` of them at the least), what it gives in the page, and its body in Purr. */
export interface ThreeMath {
    readonly name: string;
    readonly takes: readonly string[];
    readonly least?: number;
    readonly gives: (...of: number[]) => number;
    readonly purr: readonly string[];
    /** Whole numbers give a whole one. */
    readonly keeps?: true;
}

const modulo = (n: number, m: number) => (n % m + m) % m, lerp = (x: number, y: number, t: number) => (1 - t) * x + t * y;
const step = (x: number, min: number, max: number, of: (x: number) => number) => x <= min ? 0 : x >= max ? 1 : of((x - min) / (max - min));
const STEP = ["if (x <= min) return 0.0;", "if (x >= max) return 1.0;", "float t = (x - min) / (max - min);"];

export const THREE_MATHS: ReadonlyMap<string, ThreeMath> = new Map(([
    ["clamp", { takes: ["value", "min", "max"], gives: (x, min, max) => Math.max(min!, Math.min(max!, x!)), purr: ["return Math.Max(min, Math.Min(max, value));"], keeps: true }],
    ["euclideanModulo", { takes: ["n", "m"], gives: (n, m) => modulo(n!, m!), purr: ["return (n % m + m) % m;"], keeps: true }],
    ["mapLinear", { takes: ["x", "a1", "a2", "b1", "b2"], gives: (x, a1, a2, b1, b2) => b1! + (x! - a1!) * (b2! - b1!) / (a2! - a1!),
        purr: ["return b1 + (x - a1) * (b2 - b1) / (a2 - a1);"] }],
    ["inverseLerp", { takes: ["x", "y", "value"], gives: (x, y, value) => x !== y ? (value! - x!) / (y! - x!) : 0, purr: ["return x != y ? (value - x) / (y - x) : 0.0;"] }],
    ["lerp", { takes: ["x", "y", "t"], gives: (x, y, t) => lerp(x!, y!, t!), purr: ["return (1.0 - t) * x + t * y;"] }],
    ["damp", { takes: ["x", "y", "lambda", "dt"], gives: (x, y, lambda, dt) => lerp(x!, y!, 1 - Math.exp(-lambda! * dt!)),
        purr: ["float t = 1.0 - Math.Exp(-lambda * dt);", "return (1.0 - t) * x + t * y;"] }],
    ["pingpong", { takes: ["x", "length"], least: 1, gives: (x, length = 1) => length - Math.abs(modulo(x!, length * 2) - length),
        purr: ["float twice = length * 2.0;", "return length - Math.Abs((x % twice + twice) % twice - length);"] }],
    ["smoothstep", { takes: ["x", "min", "max"], gives: (x, min, max) => step(x!, min!, max!, t => t * t * (3 - 2 * t)), purr: [...STEP, "return t * t * (3.0 - 2.0 * t);"] }],
    ["smootherstep", { takes: ["x", "min", "max"], gives: (x, min, max) => step(x!, min!, max!, t => t * t * t * (t * (t * 6 - 15) + 10)),
        purr: [...STEP, "return t * t * t * (t * (t * 6.0 - 15.0) + 10.0);"] }],
    ["degToRad", { takes: ["degrees"], gives: degrees => degrees! * (Math.PI / 180), purr: ["return degrees * 0.017453292519943295;"] }],
    ["radToDeg", { takes: ["radians"], gives: radians => radians! * (180 / Math.PI), purr: ["return radians * 57.29577951308232;"] }],
] as readonly (readonly [string, Omit<ThreeMath, "name">])[]).map(([name, of]) => [name, { ...of, name }]));

/** Its two numbers: `THREE.MathUtils.DEG2RAD`. */
export const THREE_NUMBERS: ReadonlyMap<string, number> = new Map([["DEG2RAD", Math.PI / 180], ["RAD2DEG", 180 / Math.PI]]);

/** What the match calls one, and that of whole numbers. */
export const threePurr = (name: string, whole: boolean): string => `purrThree${name.charAt(0).toUpperCase()}${name.slice(1)}${whole ? "Whole" : ""}`;

export const THREE_SUPPORT: Readonly<Record<string, readonly string[]>> = Object.fromEntries([...THREE_MATHS].flatMap(([name, of]) =>
    (of.keeps ? [false, true] : [false]).map(whole => {
        const type = whole ? "int" : "float";
        return [threePurr(name, whole), [`${type} ${threePurr(name, whole)}(${of.takes.map(t => `${type} ${t}`).join(", ")})`, "{", ...of.purr.map(line => "    " + line), "}"]];
    })));

const FILE = /[\\/]three[\\/](?:.*[\\/])?MathUtils\.(?:d\.ts|ts|js)$/;

/** The name MathUtils has for what `e` names, by whatever name it's called here: "clamp". Null for anything else, and for what the match can't have. */
export function threeMath(checker: ts.TypeChecker, e: ts.Expression): string | null {
    const known = (symbol: ts.Symbol | undefined): string | null => {
        const of = symbol?.declarations?.[0];
        return symbol && of && FILE.test(of.getSourceFile().fileName) && (THREE_MATHS.has(symbol.name) || THREE_NUMBERS.has(symbol.name)) ? symbol.name : null;
    };
    for (let name = nameOf(e), steps = 0; name && steps < 8; steps++) { // (`const a = b, b = a`)
        let symbol = checker.getSymbolAtLocation(name);
        if (symbol && symbol.flags & ts.SymbolFlags.Alias) symbol = checker.getAliasedSymbol(symbol);
        const its = known(symbol), of = symbol?.declarations?.[0];
        if (its || !of) return its;
        if (ts.isBindingElement(of)) { // const { clamp } = THREE.MathUtils;
            const from = constant(of.parent.parent), key = of.propertyName ?? of.name;
            return from && !of.initializer && ts.isIdentifier(key) ? known(checker.getTypeAtLocation(from).getProperty(key.text)) : null;
        }
        const from = constant(of); // const lerp = THREE.MathUtils.lerp;
        name = from && nameOf(from);
    }
    return null;
}

const nameOf = (e: ts.Expression): ts.Identifier | null => ts.isIdentifier(e) ? e : ts.isPropertyAccessExpression(e) && ts.isIdentifier(e.name) ? e.name : null;
const constant = (d: ts.Node): ts.Expression | null => ts.isVariableDeclaration(d) && ts.getCombinedNodeFlags(d) & ts.NodeFlags.Const && d.initializer || null;

/** Whether `n`, a name, is there for one of them alone: `THREE` of `THREE.MathUtils.clamp`. */
export function namesThreeMath(checker: ts.TypeChecker, n: ts.Identifier): boolean {
    let at: ts.Expression = n;
    for (let steps = 0; steps < 3; steps++) {
        if (threeMath(checker, at)) return true;
        if (!ts.isPropertyAccessExpression(at.parent) || at.parent.expression !== at) return false;
        at = at.parent;
    }
    return false;
}

/** Whether `e` calls one of them: it gives the same for the same each time, and does nothing else. */
export function callsThreeMath(checker: ts.TypeChecker, e: ts.CallExpression): boolean {
    return THREE_MATHS.has(threeMath(checker, e.expression) ?? "");
}
