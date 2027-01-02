// A class that extends Phaser's own object, parted: `class Player extends Phaser.GameObjects.Image` keeps its name and is the match's,
// with its picture in a field, `sprite`, and a function beside it that makes that picture, which the page hands to `sim.models`. What
// each line is then is split-lines.ts's. This is done before all else: the rest of the port reads what is written here.
//
// A class that can't be parted for certain stays as it is, whole, with the line that says why.

import ts from "@typescript/typescript6";
import { ownMembers } from "../lower/taken.js";
import type { Calls } from "./calls.js";
import { a, TICKS, type Line, type Made } from "./classes.js";
import { bare, Draws, isBlended, tweensOf, TWEENS } from "./draws.js";
import type { Edits } from "./edits.js";
import { Constants } from "./constants.js";
import { Pictures } from "./pictures.js";
import { Bodies } from "./split-bodies.js";
import { between, isOther, isPure, Lines, type Gone, type Into, type Plan } from "./split-lines.js";
import type { Note } from "./ticks.js";
import { engineBase, engineClass, isSupers } from "./units.js";

/** What a scene makes each of Phaser's objects with. */
const MAKERS: Readonly<Record<string, string>> = { Sprite: "sprite", Image: "image", Graphics: "graphics", Zone: "zone", Container: "container", Text: "text", BitmapText: "bitmapText", Rectangle: "rectangle", Arc: "arc", Ellipse: "ellipse", Star: "star",
    Triangle: "triangle", Polygon: "polygon", Line: "line", TileSprite: "tileSprite" };
/** What a scene's `add` makes that is no picture. */
const NO_PICTURE = /^(?:group|tween|tweenchain|timeline|existing|follower)$/;
/** What drives an Arcade sprite by its body, of the sprite's own methods. */
const DRIVES: readonly string[] = ["Velocity", "Acceleration", "Gravity", "Drag", "Bounce", "Friction"].flatMap(name => [`set${name}`, `set${name}X`, `set${name}Y`]);
/** ...and of the body itself. */
const DRIVEN = /^(?:(?:set)?(?:Velocity|Acceleration|Angular(?:Velocity|Acceleration|Drag)|Bounce|Drag|Damping|Friction|Gravity|MaxVelocity|MaxSpeed|MaxAngular|Mass|Pushable|CollideWorldBounds)[XY]?|stop|reset|speed)$/i;

export interface SplitChange {
    readonly file: ts.SourceFile;
    readonly at: number;
    readonly what: string;
    readonly why: string;
}

/** What is left, and where the line that it's about ends. */
export interface SplitNote extends Note {
    readonly to: number;
    /** The function that it's in, where the line is right as long as it only draws: a picture's size is fine in a View. */
    readonly drawn?: ts.Node;
}

export interface Split {
    readonly changes: readonly SplitChange[];
    /** What is left to do by hand, in the porter's words: where one is, the front end says nothing more. */
    readonly left: readonly SplitNote[];
    /** Lines of which another's note says all: a constructor's call of a method in which something is left. */
    readonly covered: readonly SplitNote[];
    /** Fields of which all is said, by their names and their class. */
    readonly hidden: readonly { readonly name: string; readonly one: Made }[];
    /** Why one stays whole, by its first class. */
    readonly whole: ReadonlyMap<Made, Whole>;
    readonly done: readonly Line[];
    /** The name of the field that has the sprite, by the first class of its line. */
    readonly sprites: ReadonlyMap<Made, string>;
    /** What is written in files that weren't chosen, and why. */
    readonly why: ReadonlyMap<ts.SourceFile, string>;
}

/** Why a line of classes stays whole, the class that it's for, and where that is. */
export interface Whole {
    readonly one: Made;
    readonly at: ts.Node;
    readonly why: string;
}

/** A class that `split` makes ready: what its constructor does, and what goes to its sprite's function. */
interface Parts {
    readonly plan: Plan;
    readonly one: Made;
    readonly maker: ts.ConstructorDeclaration | undefined;
    /** The constructor, and the methods that only it calls. */
    readonly init: ReadonlySet<ts.Node>;
    /** The lines that go to the sprite's function, in their order. */
    readonly moved: string[];
    /** ...and those that wait until there is a body. */
    readonly started: string[];
    /** What a line of the constructor asks of the body beside its look: `setVelocityX(5)` of `this.setTint(red).setVelocityX(5)`. */
    readonly waits: Map<ts.Node, readonly ts.CallExpression[]>;
    /** What a field keeps of what the constructor is handed: its name, its type and what it's given. */
    readonly keeps: Map<string, { readonly name: string; readonly type: string; readonly by: string; readonly isOptional: boolean }>;
    readonly into: Into;
    /** The method that does what waited for the body. */
    readonly begin: Into;
}

interface With {
    /** The project's folder. */
    readonly root: string;
    readonly checker: ts.TypeChecker;
    readonly calls: Calls;
    readonly editsOf: (file: ts.SourceFile) => Edits;
    /** The other classes of the match, whose lines name what is split. */
    readonly others: readonly Made[];
    readonly isWhole: (file: ts.SourceFile) => boolean;
    /** Those that have nothing but what they are: one is split where the scene pairs it with one that is. */
    readonly beside: readonly Line[];
}

const lower = (name: string) => name[0]!.toLowerCase() + name.slice(1);

export function split(lines: readonly Line[], given: With): Split {
    return new Splitter(given).split(lines);
}

class Splitter {
    private readonly plans = new Map<ts.Node, Plan>();
    private readonly gone = new Map<ts.Symbol, Gone>();
    /** ...and by their plan. */
    private readonly goneOf = new Map<Plan, ts.Symbol[]>();
    private readonly changes: SplitChange[] = [];
    private readonly left: SplitNote[] = [];
    private readonly whole = new Map<Made, Whole>();
    private readonly why = new Map<ts.SourceFile, string>();
    /** The members that the sprite's function, or another class, names: they can't be private. */
    private readonly open = new Map<ts.Declaration, { isSet: boolean }>();
    private readonly lines: Lines;
    private readonly draws: Draws;
    private readonly bodies: Bodies;
    private readonly checker: ts.TypeChecker;

    constructor(private readonly given: With) {
        this.checker = given.checker;
        this.lines = new Lines(given.checker, this.plans, this.gone, given.editsOf, s => this.isDropped(s), (at, message, isDrawn) => this.say(at, message, isDrawn), () => this.bodies);
        this.draws = new Draws(given.checker);
        const constants = new Constants(given.checker, given.calls), others = new Set<ts.Node>(given.others.map(one => one.node));
        this.bodies = new Bodies({ checker: given.checker, calls: given.calls, constants, editsOf: given.editsOf, pictures: new Pictures(given.checker, given.calls, constants, given.root), initOf: one => this.initOf(one), isFree: (one, n, whole) => this.isFree(this.partsOf(this.plans.get(one.node)!, one), n, whole),
            isConstant: e => isConstant(given.checker, e), isMatchs: cls => others.has(cls), text: (n, into) => this.lines.text(n, into), say: (at, message) => this.say(at, message) });
    }

    split(lines: readonly Line[]): Split {
        const beside = new Map(this.given.beside.flatMap(line => line.all.map(one => [one.node as ts.Node, line] as const))), done: Line[] = [];
        // (What the scene pairs with one that is split is split with it, and so on)
        for (let next = lines; next.length;) {
            const now = this.fit(next);
            done.push(...now);
            next = [...new Set(now.flatMap(line => this.plans.get(line.top.node)!.body ? [...this.bodies.beside(line)].flatMap(m => beside.get(m) ?? []) : []))].filter(line => this.bodies.has(line));
            for (const line of next) for (const one of line.all) beside.delete(one.node);
        }
        this.showing(done);
        for (const line of done) this.types(this.plans.get(line.top.node)!);
        for (const line of done) for (const one of line.all) this.write(this.plans.get(one.node)!, one);
        for (const one of this.given.others) for (const m of one.node.members) this.lines.visit(m);
        for (const line of done) for (const one of line.all) this.fields(this.plans.get(one.node)!, one);
        this.functions(done);
        this.bodies.strangers();
        this.bodies.scenes();
        for (const [made, { isSet }] of this.open) this.show(made, isSet);
        const covered = [...this.parts.values()].flatMap(({ init }) => [...init]).filter(m => ts.isMethodDeclaration(m) && this.left.some(n => n.file === m.getSourceFile() && n.at >= m.getStart() && n.to <= m.end))
            .flatMap(m => this.given.calls.of(m as ts.MethodDeclaration)).map(call => ({ file: call.getSourceFile(), at: call.getStart(), to: call.end, message: "" }));
        return { changes: this.changes, left: this.left, covered, hidden: this.hidden, whole: this.whole, done, sprites: new Map(done.map(line => [line.top, this.plans.get(line.top.node)!.sprite])), why: this.why };
    }

    /** Those of `lines` that can be parted, each with its plan. */
    private fit(lines: readonly Line[]): readonly Line[] {
        const fits = new Set(lines.filter(line => {
            const plan = this.plan(line);
            if (plan) for (const one of line.all) this.plans.set(one.node, plan);
            return !!plan;
        }));
        for (let some = true; some;) {
            some = false;
            this.gone.clear();
            this.goneOf.clear();
            for (const plan of new Set(this.plans.values())) for (const one of plan.line.all) this.goes(plan, one);
            for (const line of fits) {
                const whole = this.plans.get(line.top.node)!.body && this.bodies.unfit(line);
                if (!whole) continue;
                this.whole.set(line.top, whole);
                fits.delete(line);
                this.bodies.forget(line);
                for (const one of line.all) this.plans.delete(one.node);
                some = true;
            }
        }
        return [...fits];
    }

    /** Which of them a line of the match's hides or shows, but for what their constructors do: the match has that in a field then. And whose turn one reads for itself. */
    private showing(done: readonly Line[]): void {
        const ours = new Map([...done.flatMap(line => line.all), ...this.given.others].map(one => [one.node as ts.Node, one]));
        for (const at of ["setVisible", "visible", "disableBody", "enableBody"].flatMap(name => this.given.calls.named(name))) {
            const on = at.parent, one = ts.isPropertyAccessExpression(on) && on.name === at ? ours.get(ts.findAncestor(on, ts.isClassDeclaration)!) : undefined, plan = one && this.lines.asked(on as ts.PropertyAccessExpression);
            if (plan && !ts.findAncestor(on, n => this.initOf(one).has(n)) && (!/Body$/.test(at.text) || ts.isCallExpression(on.parent) && on.parent.arguments[at.text === "disableBody" ? 1 : 4]?.kind === ts.SyntaxKind.TrueKeyword)) plan.needs.add("visible");
        }
        for (const at of ["rotation", "angle"].flatMap(name => this.given.calls.named(name))) {
            const on = at.parent, plan = ts.isPropertyAccessExpression(on) && on.name === at && ours.has(ts.findAncestor(on, ts.isClassDeclaration)!) ? this.lines.asked(on) : undefined;
            if (plan && this.lines.isHalf(on as ts.PropertyAccessExpression)) plan.needs.add("half");
        }
    }

    /** The functions of these classes' files that a class of the match calls, `randomDirection()`: they run in the match too. */
    private functions(done: readonly Line[]): void {
        const ours = new Set<ts.Node>([...done.flatMap(line => line.all), ...this.given.others].map(one => one.node));
        const left = new Set([...new Set(done.flatMap(line => line.all.map(one => one.file)))].flatMap(file => file.statements.flatMap((s): ts.SignatureDeclaration[] => ts.isFunctionDeclaration(s) ? [s]
            : ts.isVariableStatement(s) ? s.declarationList.declarations.flatMap(d => d.initializer && (ts.isArrowFunction(d.initializer) || ts.isFunctionExpression(d.initializer)) ? [d.initializer] : []) : [])));
        for (let some = true; some;) {
            some = false;
            for (const f of left) {
                if (!this.given.calls.of(f).some(call => ts.findAncestor(call, n => ours.has(n)))) continue;
                left.delete(f);
                ours.add(f);
                some = true;
                this.lines.chances(f);
            }
        }
    }

    private own(n: ts.Node): Edits {
        return this.given.editsOf(n.getSourceFile());
    }

    private say(at: ts.Node, message: string, isDrawn = false): void {
        this.left.push({ file: at.getSourceFile(), at: at.getStart(), to: at.end, message, ...isDrawn ? { drawn: ts.findAncestor(at, ts.isClassElement) ?? at } : {} });
    }

    /** How `line` is parted. Null where it stays whole. */
    private plan(line: Line): Plan | null {
        const { top } = line, full = engineBase(this.checker, top.node) ?? "", kind = full.split(".").at(-1)!;
        const maker = /^Phaser\.(?:GameObjects|Physics\.Arcade)\.\w+$/.test(full) && /[\\/]phaser[\\/]/i.test(engineClass(this.checker, top.node)?.getSourceFile().fileName ?? "") ? MAKERS[kind] : undefined;
        if (!maker || top.node.typeParameters || !line.all.every(one => this.given.isWhole(one.file))) return null;
        const driven = line.all.flatMap(one => this.driverOf(one) ?? [])[0], body = driven ?? (this.bodies.has(line) ? this.bodies.plan(line) : null);
        if (body && "why" in body) {
            this.whole.set(line.top, body);
            return null;
        }
        if (line.all.some(one => one.node.members.some(m => ts.isConstructorDeclaration(m) && m.body && !superOf(m)))) {
            this.bodies.forget(line);
            return null;
        }
        // (An engine's own member of that name is none any more)
        const taken = new Set([...line.all.flatMap(one => ownMembers(one.node).map(m => m.name.text))]), free = (name: string) => {
            let is = name;
            for (let n = 2; taken.has(is); n++) is = `${name}${n}`;
            taken.add(is);
            return is;
        };
        const type = () => `${this.phasers(top.file, "GameObjects")}.${kind}`;
        return { line, maker, body, get type() { return type(); }, sprite: free("sprite"), turn: free("turn"), turnTo: free("turnTo"), active: free("active"), visible: free("visible"), show: free("show"), needs: new Set() };
    }

    /** What `file` calls `name` of Phaser's: `Phaser.Scene`, or `Scene` where it imports them one by one. */
    private phasers(file: ts.SourceFile, name: string): string {
        const from = file.statements.find((s): s is ts.ImportDeclaration => ts.isImportDeclaration(s) && ts.isStringLiteral(s.moduleSpecifier) && s.moduleSpecifier.text === "phaser" && !!s.importClause), names = from?.importClause?.namedBindings;
        if (!names || !ts.isNamedImports(names) || from.importClause!.name) return `Phaser.${name}`;
        const has = names.elements.find(e => (e.propertyName ?? e.name).text === name);
        if (has) return has.name.text;
        const asked = this.asks.get(file) ?? this.asks.set(file, new Set()).get(file)!, last = names.elements.at(-1);
        if (!last) return `Phaser.${name}`;
        if (!asked.has(name)) this.given.editsOf(file).put(last.end, last.end, `, ${name}`);
        asked.add(name);
        return name;
    }

    private readonly asks = new Map<ts.SourceFile, Set<string>>();

    /** The line of another class, or of the page, that drives the body of `one`: `this.coin.body.setVelocity(30, -50)`. */
    private driverOf(one: Made): Whole | null {
        if (!this.driven) {
            this.driven = new Map();
            for (const at of this.given.calls.named("body")) {
                const body = at.parent, by = body.parent;
                if (!ts.isPropertyAccessExpression(body) || body.name !== at || body.expression.kind === ts.SyntaxKind.ThisKeyword) continue;
                let asked: ts.Node = by;
                while (ts.isParenthesizedExpression(asked) || ts.isNonNullExpression(asked) || ts.isAsExpression(asked)) asked = asked.parent;
                const of = ts.isPropertyAccessExpression(asked) && DRIVEN.test(asked.name.text) ? this.checker.getNonNullableType(this.checker.getTypeAtLocation(body.expression)).getSymbol()?.valueDeclaration : undefined;
                if (of && !this.driven.has(of)) this.driven.set(of, body);
            }
            for (const at of DRIVES.flatMap(name => this.given.calls.named(name))) { // this.player.setVelocityX(-160)
                const on = at.parent, of = ts.isPropertyAccessExpression(on) && on.name === at && bare(on.expression).kind !== ts.SyntaxKind.ThisKeyword && !ts.isCallExpression(bare(on.expression)) ? this.checker.getNonNullableType(this.checker.getTypeAtLocation(on.expression)).getSymbol()?.valueDeclaration : undefined;
                if (of && !this.driven.has(of)) this.driven.set(of, on);
            }
        }
        const at = this.driven.get(one.node);
        return at ? { one, at, why: `Only ${one.name}'s own code moves its body in the match, so ${one.name} stays whole. Do this in a method of ${one.name}.` } : null;
    }

    private driven: Map<ts.Node, ts.Node> | undefined;

    /** The constructor of `one`, and each method that nothing but those calls. */
    private initOf(one: Made): ReadonlySet<ts.Node> {
        const had = this.inits.get(one);
        if (had) return had;
        const maker = makerOf(one.node), all = new Set<ts.Node>(maker ? [maker] : []);
        this.inits.set(one, all);
        const methods = one.node.members.filter((m): m is ts.MethodDeclaration => ts.isMethodDeclaration(m) && !!m.body && !TICKS.includes(m.name.getText()) && !(ts.getCombinedModifierFlags(m) & ts.ModifierFlags.Static));
        for (let some = true; some;) {
            some = false;
            for (const m of methods) {
                const by = this.given.calls.of(m);
                if (all.has(m) || !by.length || this.given.calls.handed(m).length || !by.every(call => !isSupers(call) && ts.isExpressionStatement(call.parent) && all.has(ts.findAncestor(call, ts.isFunctionLike)!))) continue;
                all.add(m);
                some = true;
            }
        }
        return all;
    }

    private readonly inits = new Map<Made, ReadonlySet<ts.Node>>();

    /** What `one`'s constructor is handed and its fields hold that go: the scene, and a frame that nobody gives. */
    private goes(plan: Plan, one: Made): void {
        const go = (symbol: ts.Symbol | undefined, isScene: boolean) => {
            if (!symbol) return;
            if (!this.gone.has(symbol)) (this.goneOf.get(plan) ?? this.goneOf.set(plan, []).get(plan)!).push(symbol);
            this.gone.set(symbol, { plan, isScene });
        };
        const maker = makerOf(one.node);
        for (const p of maker?.parameters ?? []) {
            if (!ts.isIdentifier(p.name)) continue;
            const type = this.checker.getNonNullableType(this.checker.getTypeAtLocation(p));
            if (this.isScene(type)) go(this.checker.getSymbolAtLocation(p.name), true);
            else for (const m of this.handed(type)) if (this.isScene(this.checker.getNonNullableType(this.checker.getTypeOfSymbolAtLocation(m, p)))) go(m, true);
        }
        // (`frame?: string | number`, which most games have and none gives: the match holds no field of two types)
        for (const p of maker?.parameters ?? []) {
            const type = this.checker.getNonNullableType(this.checker.getTypeAtLocation(p)), isTwo = (of: ts.Type) => /^(?:string \| number|number \| string)$/.test(this.checker.typeToString(this.checker.getNonNullableType(of)));
            for (const s of isTwo(type) && ts.isIdentifier(p.name) ? [this.checker.getSymbolAtLocation(p.name)!] : this.handed(type).filter(m => isTwo(this.checker.getTypeOfSymbolAtLocation(m, p)))) if (!this.isGiven(plan, maker!, s)) go(s, false);
        }
        for (const m of one.node.members) {
            if (ts.isPropertyDeclaration(m) && !m.initializer && this.isScene(this.checker.getNonNullableType(this.checker.getTypeAtLocation(m)))) go(this.checker.getSymbolAtLocation(m.name), true);
        }
    }

    /** What `type`, an object of the project's own, has in it. */
    private handed(type: ts.Type): readonly ts.Symbol[] {
        return type.getProperties().filter(p => p.declarations?.some(d => ts.isPropertySignature(d) && !d.getSourceFile().isDeclarationFile));
    }

    /** Whether something that makes one of `plan`'s gives it `symbol`, one of what `maker` is handed. */
    private isGiven(plan: Plan, maker: ts.ConstructorDeclaration, symbol: ts.Symbol): boolean {
        const at = maker.parameters.findIndex(p => this.checker.getSymbolAtLocation(p.name) === symbol), makers = plan.line.all.flatMap(one => [...this.given.calls.made(one.node)]);
        if (at >= 0) return makers.some(n => (n.arguments?.length ?? 0) > at);
        return makers.some(n => (n.arguments ?? []).some(arg => ts.isObjectLiteralExpression(bare(arg)) ? (bare(arg) as ts.ObjectLiteralExpression).properties.some(p => !p.name || p.name.getText() === symbol.name) : false));
    }

    private isScene(type: ts.Type): boolean {
        for (let all: readonly ts.Type[] = [type], n = 0; all.length && n < 9; n++) {
            if (all.some(t => t.getSymbol()?.name === "Scene" && t.getSymbol()!.declarations?.some(d => d.getSourceFile().isDeclarationFile && /[\\/]phaser[\\/]/i.test(d.getSourceFile().fileName)))) return true;
            all = all.flatMap(t => t.isClassOrInterface() ? this.checker.getBaseTypes(t) : []);
        }
        return false;
    }

    /** The project's types of what the constructors of `plan` are handed, without what goes. */
    private types(plan: Plan): void {
        for (const symbol of this.goneOf.get(plan) ?? []) for (const d of symbol.declarations ?? []) {
            if (!ts.isPropertySignature(d) || !this.given.isWhole(d.getSourceFile())) continue;
            const own = this.own(d), owner = d.parent, name = ts.isInterfaceDeclaration(owner) ? owner.name.text : ts.isTypeAliasDeclaration(owner.parent) ? owner.parent.name.text : null;
            own.cut(d);
            if (name) this.why.set(d.getSourceFile(), `${plan.line.top.name} is made with its ${name}`);
        }
        // (Phaser's own word for where a Graphics is: `options?: Phaser.Types.GameObjects.Graphics.Options`)
        for (const one of plan.line.all) for (const p of makerOf(one.node)?.parameters ?? []) for (const m of this.handed(this.checker.getNonNullableType(this.checker.getTypeAtLocation(p)))) {
            const d = m.declarations?.find(ts.isPropertySignature), is = d?.type && ts.isTypeReferenceNode(d.type) ? d.type.typeName.getText() : "";
            if (d?.type && /(?:^|\.)Graphics\.Options$/.test(is) && this.given.isWhole(d.getSourceFile())) this.own(d).put(d.type.getStart(), d.type.end, "{ x: number; y: number }");
        }
    }

    private partsOf(plan: Plan, one: Made): Parts {
        const self = this.local(one, lower(one.name));
        return { plan, one, maker: makerOf(one.node), init: this.initOf(one), moved: [], started: [], waits: new Map(), keeps: new Map(), into: { self, sprite: self === "sprite" ? "picture" : "sprite", scene: self === "scene" ? "page" : "scene", kept: new Map() },
            begin: { self: "this", sprite: `this.${plan.sprite}!`, scene: `this.${plan.sprite}!.scene`, kept: new Map(), isMatchs: true } };
    }

    private write(plan: Plan, one: Made): void {
        const own = this.own(one.node), parts = this.partsOf(plan, one);
        if (one === plan.line.top) {
            const heritage = one.node.heritageClauses!.find(c => c.token === ts.SyntaxKind.ExtendsKeyword)!.types[0]!;
            own.put(heritage.getStart(), heritage.end, own.use("Simulated"));
        }
        this.parts.set(one, parts);
        if (plan.body) for (const f of parts.init) for (const s of (f as ts.MethodDeclaration).body!.statements) parts.waits.set(s, this.bodies.starts(one, s));
        const empty = this.emptied(parts), made = one === plan.line.top ? this.handedOn(parts) : null;
        if (plan.body) for (const m of one.node.members) if (ts.isMethodDeclaration(m)) this.bodies.parameter(one, m, m.name.getText() === "preUpdate");
        for (const m of one.node.members) if (ts.isMethodDeclaration(m) && m.body && !empty.has(m) && !plan.body?.handed.has(m.name.getText())) this.hands(parts, m, empty);
        for (const m of one.node.members) {
            // (What it has of the engine's no class above it has any more)
            const over = one === plan.line.top && ts.canHaveModifiers(m) ? ts.getModifiers(m)?.find(w => w.kind === ts.SyntaxKind.OverrideKeyword) : undefined;
            if (over && !empty.has(m) && !this.isHolder(m)) own.put(over.getStart(), over.end + /^\s*/.exec(own.text.slice(over.end))![0].length, "");
            if (empty.has(m) || this.isHolder(m)) own.cut(m);
            else if (ts.isConstructorDeclaration(m) && m.body) this.construct(parts, m, empty, made);
            else if (ts.isMethodDeclaration(m) && m.body && m.name.getText() === "preUpdate") this.preUpdate(plan, m);
            else if (ts.isMethodDeclaration(m) && m.body && parts.init.has(m)) this.body(parts, m.body, empty);
            else this.lines.visit(m);
        }
        this.handles(one);
        this.tween(one, one.node);
        if (plan.body) this.embody(parts);
        this.pictured(parts, made);
    }

    /** The entity of `parts`' class with its body, and the method that does to the body what the constructor did, which can't ask for it. */
    private embody(parts: Parts): void {
        const { one, plan, maker, started } = parts, own = this.own(one.node), end = own.semicolon ? ";" : "", nl = own.newline;
        const made = this.bodies.isMade(one) ? this.bodies.entity(one, e => this.later(parts, e)) : null, lines = [...(made?.sets ?? []).map(s => `${s}${end}`), ...started];
        if (lines.length && maker) {
            const indent = own.indentOf(maker.getStart()), unit = indent || "    ", given = [...started.length ? [`body: ${own.use("Physics2D")}.Body`] : [], ...made?.collider ? [made.collider] : []];
            const rows = [`@${own.use("on")}(${own.use("Events")}.Spawned) ${this.fresh(plan, one === plan.line.top ? "start" : `start${one.name}`)}(${given.join(", ")}) {`, ...lines.map(l => unit + l.replaceAll("\n", `\n${unit}`)), "}"];
            own.put(maker.end, maker.end, `${nl}${rows.map(row => `${nl}${indent}${row}`).join("")}`);
        }
        if (made) own.put(one.node.end, one.node.end, [nl, this.bodies.says(one), `${this.isShared(one) ? "export " : ""}const ${made.name} = ${own.use("defineEntity")}({`, ...made.rows.map(row => `${own.unit}${row}`), `})${end}`].join(nl));
    }

    /** `n`, of the constructor, as a line that runs once there is a body has it. */
    private later(parts: Parts, n: ts.Node): string {
        this.keepsOf(parts, n, parts.begin);
        const own = this.own(n), indent = own.indentOf(n.getStart());
        return this.lines.text(n, parts.begin).replaceAll(`\n${indent}`, "\n");
    }

    /** Puts what `s` asks of the body beside its look with what waits for one. */
    private wait(parts: Parts, s: ts.Statement): void {
        for (const call of parts.waits.get(s) ?? []) {
            call.arguments.forEach(x => this.keepsOf(parts, x, parts.begin));
            parts.started.push(...(this.bodies.does(call, (bare(call.expression) as ts.PropertyAccessExpression).name.text, parts.begin) ?? []).map(l => `${l}${this.own(s).semicolon ? ";" : ""}`));
        }
    }

    /** Whether what is written beside `one` is for other files too, as it is. */
    private isShared(one: Made): boolean {
        return ts.getModifiers(one.node)?.some(m => m.kind === ts.SyntaxKind.ExportKeyword) || one.file.statements.some(ts.isExportAssignment) || /\bexport\s*\{[^}]*\}/.test(this.own(one.node).text);
    }

    private readonly parts = new Map<Made, Parts>();

    /**
     * A method that draws for the sprite's function and for the match's lines too, `redrawLifebar()`: the page calls it as it is, and
     * a View of the match's hands it what it reads of its object, which would be the frame's in there, between two ticks:
     * `redrawLifebar(health = this.health)`.
     */
    private hands(parts: Parts, m: ts.MethodDeclaration, empty: ReadonlySet<ts.Node>): void {
        const calls = this.given.calls.of(m), isMoved = (call: ts.CallExpression) => {
            const s = ts.findAncestor(call, ts.isExpressionStatement), f = ts.findAncestor(call, ts.isFunctionLike);
            return !!s && !!f && parts.init.has(f) && this.leaves(parts, s, empty);
        }, moved = calls.filter(isMoved), others = calls.filter(call => !moved.includes(call) && ts.isPropertyAccessExpression(call.expression) && call.expression.expression.kind === ts.SyntaxKind.ThisKeyword);
        if (!moved.length || !others.length || m.parameters.some(p => p.dotDotDotToken)) return;
        const { plan } = parts, own = this.own(m), given = new Map<string, string>(), names = new Set([...m.parameters.map(p => p.name.getText()), ...this.checker.getSymbolsInScope(m.body!, ts.SymbolFlags.Value).filter(s => s.declarations?.some(d => d.getSourceFile() === m.getSourceFile())).map(s => s.name)]);
        const local = (n: ts.Node): void => { if (ts.isVariableDeclaration(n) || ts.isParameter(n)) names.add(n.name.getText()); ts.forEachChild(n, local); };
        local(m.body!);
        const param = (field: string) => {
            if (given.has(field)) return given.get(field)!;
            let is = field;
            for (let n = 2; names.has(is); n++) is = `${field}${n}`;
            names.add(is);
            given.set(field, is);
            return is;
        };
        const look = (n: ts.Node): void => {
            if (ts.isPropertyAccessExpression(n) && n.expression.kind === ts.SyntaxKind.ThisKeyword) {
                const { text } = n.name;
                if (!this.lines.isEngines(n)) {
                    if (!this.gone.has(this.checker.getSymbolAtLocation(n.name)!) && isBlended(this.checker, this.checker.getTypeAtLocation(n))) this.lines.handing.set(n, param(text));
                } else if (text === "x" || text === "y") this.lines.handing.set(n, `${param("position")}.${text}`);
                else if (!plan.body && (text === "scale" || text === "scaleX" || text === "scaleY")) this.lines.handing.set(n, `${param("localScale")}.${text === "scaleY" ? "y" : "x"}`);
                else if (text === "rotation" || text === "angle") {
                    plan.needs.add("turn");
                    this.lines.handing.set(n, text === "angle" ? `(${param(plan.turn)} * 180 / Math.PI)` : param(plan.turn));
                }
                return;
            }
            ts.forEachChild(n, look);
        };
        look(m.body!);
        if (!given.size) return;
        const from = m.parameters.end, fields = [...given];
        own.put(from, from, `${m.parameters.length ? ", " : ""}${fields.map(([field, is]) => `${is} = this.${field}`).join(", ")}`);
        for (const call of others) this.own(call).put(call.end - 1, call.end - 1, `${call.arguments.length ? ", " : ""}${"undefined, ".repeat(Math.max(0, m.parameters.length - call.arguments.length))}${fields.map(([field]) => `this.${field}`).join(", ")}`);
    }

    /** `body: Phaser.Physics.Arcade.Body;` and `private currentScene: Phaser.Scene;`, which nothing has any more. */
    private isHolder(m: ts.ClassElement): boolean {
        if (!ts.isPropertyDeclaration(m) || m.initializer) return false;
        const symbol = this.checker.getSymbolAtLocation(m.name);
        return m.name.getText() === "body" || !!symbol && this.gone.has(symbol);
    }

    /** A name for a parameter of the sprite's function that the file hasn't. */
    private local(one: Made, name: string): string {
        return this.checker.getSymbolsInScope(one.node, ts.SymbolFlags.Value).some(s => s.name === name && s.declarations?.some(d => d.getSourceFile() === one.file)) || /^(?:default|new|class|function|package|switch|case)$/.test(name) ? `its${one.name}` : name;
    }

    /** What the constructor hands the engine's: each what the sprite is made with, a field where the constructor is told it. */
    private handedOn(parts: Parts): string[] {
        const { maker, plan, one } = parts, call = maker && superOf(maker);
        if (!call) {
            // (Made as Phaser makes one: `new Coin(scene, x, y, "coin")`)
            const has = /^(?:sprite|image)$/.test(plan.maker);
            if (has) parts.keeps.set("texture", { name: this.fresh(plan, "texture"), type: "string", by: "texture", isOptional: false });
            return has ? [`${parts.into.self}.${parts.keeps.get("texture")!.name}`] : [];
        }
        const names = this.checker.getResolvedSignature(call)?.parameters.map(p => p.name) ?? [], from = plan.maker === "graphics" ? 2 : 3, all: string[] = [];
        for (const [i, arg] of call.arguments.entries()) {
            if (i < from) continue;
            const symbol = this.checker.getSymbolAtLocation(ts.isPropertyAccessExpression(arg) ? arg.name : arg);
            if (symbol && this.gone.has(symbol)) break;
            if (isConstant(this.checker, arg)) all.push(arg.getText());
            else if (ts.isObjectLiteralExpression(bare(arg)) && this.isFree(parts, arg, arg) && isPure(this.checker, arg)) { // { fontSize: size }
                this.keepsOf(parts, arg);
                all.push(this.lines.text(arg, parts.into));
            } else {
                const type = primitive(this.checker, arg) ?? (names[i] === "frame" ? "number" : null);
                if (!type) {
                    this.say(arg, `The match can't keep ${arg.getText()}. Write it in ${this.functionOf(one)}.`);
                    break;
                }
                all.push(`${parts.into.self}.${this.keep(parts, arg, type, names[i])}`);
            }
        }
        return all;
    }

    /** The field that keeps `arg`, which the constructor is handed: the class's own where a line gives it that, or a new one. */
    private keep(parts: Parts, arg: ts.Expression, type: string, name?: string): string {
        const text = arg.getText(), had = parts.keeps.get(text)?.name ?? this.ownOf(parts, text);
        if (had) return had;
        const is = this.fresh(parts.plan, ts.isPropertyAccessExpression(arg) ? arg.name.text : ts.isIdentifier(arg) ? arg.text : name ?? "given");
        parts.keeps.set(text, { name: is, type, by: text, isOptional: this.isOptional(arg) });
        return is;
    }

    /** Whether what hands the constructor things may leave `e` of them out. */
    private isOptional(e: ts.Expression): boolean {
        const symbol = this.checker.getSymbolAtLocation(ts.isPropertyAccessExpression(e) ? e.name : e), made = symbol?.valueDeclaration;
        return !!symbol && !!(symbol.flags & ts.SymbolFlags.Optional) || !!made && ts.isParameter(made) && !!made.questionToken;
    }

    /** The class's own field that its constructor gives `text`, and nothing another. */
    private ownOf(parts: Parts, text: string): string | null {
        const param = parts.maker?.parameters.find(p => p.name.getText() === text);
        if (param && ts.isParameterPropertyDeclaration(param, param.parent) && !this.given.calls.puts(this.checker.getSymbolAtLocation(param.name)!).length) { // constructor(private speed: number)
            this.opens(param);
            return text;
        }
        for (const s of parts.maker?.body?.statements ?? []) {
            const e = ts.isExpressionStatement(s) ? bare(s.expression) : null, to = e && ts.isBinaryExpression(e) && e.operatorToken.kind === ts.SyntaxKind.EqualsToken && e.right.getText() === text ? bare(e.left) : null;
            if (!to || !ts.isPropertyAccessExpression(to) || to.expression.kind !== ts.SyntaxKind.ThisKeyword) continue;
            const symbol = this.checker.getSymbolAtLocation(to.name), made = symbol?.valueDeclaration;
            if (!made || made.getSourceFile().isDeclarationFile || !ts.isPropertyDeclaration(made) || ts.isPrivateIdentifier(made.name) || this.given.calls.puts(symbol!).length !== 1) continue;
            this.opens(made);
            return to.name.text;
        }
        return null;
    }

    private readonly named = new Map<Plan, Set<string>>();

    /** `name`, or another where `plan`'s classes have one. */
    private fresh(plan: Plan, name: string): string {
        const taken = this.named.get(plan) ?? this.named.set(plan, new Set([plan.sprite, plan.turn, plan.turnTo, plan.active, ...plan.line.all.flatMap(one => ownMembers(one.node).map(m => m.name.text))])).get(plan)!;
        let is = name;
        for (let n = 2; taken.has(is); n++) is = `${name}${n}`;
        taken.add(is);
        return is;
    }

    private functionOf(one: Made): string {
        return `${lower(one.name)}Sprite`;
    }

    private opens(made: ts.Declaration, isSet = false): void {
        this.open.set(made, { isSet: isSet || this.open.get(made)?.isSet === true });
    }

    /** Takes what keeps the member to its class away, and says that it's there where only the sprite's function gives it. */
    private show(made: ts.Declaration, isSet: boolean): void {
        if (!ts.canHaveModifiers(made)) return;
        const own = this.own(made), words = ts.getModifiers(made) ?? [];
        for (const m of words) {
            if (m.kind !== ts.SyntaxKind.PrivateKeyword && m.kind !== ts.SyntaxKind.ProtectedKeyword && !(isSet && m.kind === ts.SyntaxKind.ReadonlyKeyword)) continue;
            const { text } = made.getSourceFile();
            // (A parameter is a field by that word)
            if (ts.isParameter(made) && !words.some(w => w.kind === ts.SyntaxKind.ReadonlyKeyword)) own.put(m.getStart(), m.end, "public");
            else own.put(m.getStart(), m.end + /^\s*/.exec(text.slice(m.end))![0].length, "");
        }
        if (isSet && ts.isPropertyDeclaration(made) && !made.initializer && !made.questionToken && !made.exclamationToken) own.put(made.name.end, made.name.end, "!");
    }

    /** The methods that only the constructor calls and of which nothing stays, once what goes is gone. */
    private emptied(parts: Parts): Set<ts.Node> {
        const empty = new Set<ts.Node>(), methods = [...parts.init].filter((m): m is ts.MethodDeclaration => ts.isMethodDeclaration(m));
        for (let some = true; some;) {
            some = false;
            for (const m of methods) {
                if (empty.has(m) || !m.body!.statements.length || this.given.calls.of(m).some(call => ts.findAncestor(call, n => n === parts.one.node) === undefined) || !m.body!.statements.every(s => this.leaves(parts, s, empty))) continue;
                empty.add(m);
                some = true;
            }
        }
        return empty;
    }

    /** Whether `s` of the constructor, or of a method it calls, is gone from there: dropped, or the sprite's function's. */
    private leaves(parts: Parts, s: ts.Statement, empty: ReadonlySet<ts.Node>): boolean {
        return this.isDropped(s) || this.isEmptied(s, empty) || this.isPicture(parts, s) || !!parts.plan.body && this.bodies.isStarted(parts.one, s);
    }

    private isEmptied(s: ts.Statement, empty: ReadonlySet<ts.Node>): boolean {
        const e = ts.isExpressionStatement(s) ? bare(s.expression) : null;
        return !!e && ts.isCallExpression(e) && [...empty].some(m => this.given.calls.of(m as ts.MethodDeclaration).includes(e));
    }

    /** A line that the match needs none of: what puts the object in its scene, its body's, and what keeps the scene. */
    private isDropped(s: ts.Statement): boolean {
        const e = ts.isExpressionStatement(s) ? bare(s.expression) : null;
        if (this.bodies.isDropped(s)) return true;
        if (!e) return false;
        if (ts.isBinaryExpression(e) && e.operatorToken.kind === ts.SyntaxKind.EqualsToken) {
            const to = bare(e.left), symbol = ts.isPropertyAccessExpression(to) ? this.checker.getSymbolAtLocation(to.name) : undefined;
            return !!symbol && this.gone.has(symbol);
        }
        if (!ts.isCallExpression(e)) return false;
        const on = bare(e.expression), first = e.arguments[0] && bare(e.arguments[0]);
        if (!ts.isPropertyAccessExpression(on)) return false;
        if (on.expression.kind === ts.SyntaxKind.SuperKeyword) return !this.ofProject(on);
        return first?.kind === ts.SyntaxKind.ThisKeyword && /^(?:existing|enable|enableBody)$/.test(on.name.text) && !this.ofProject(on);
    }

    private ofProject(on: ts.PropertyAccessExpression): boolean {
        const made = this.checker.getSymbolAtLocation(on.name)?.declarations?.[0];
        return !!made && !made.getSourceFile().isDeclarationFile;
    }

    /** Whether all that `s` does is the picture's, so the function that makes it can do it. `whole`: the line, or the method, that it's in and that goes as one. */
    private isPicture(parts: Parts, s: ts.Statement, whole: ts.Node = s): boolean {
        if (ts.isVariableStatement(s)) return whole !== s && this.isFree(parts, s, whole) && isPure(this.checker, s);
        if (ts.isExpressionStatement(s)) return this.isLook(parts, bare(s.expression)) && this.isFree(parts, s, whole);
        if (ts.isIfStatement(s)) return this.isFree(parts, s.expression, whole) && isPure(this.checker, s.expression) && this.isPicture(parts, s.thenStatement, whole) && (!s.elseStatement || this.isPicture(parts, s.elseStatement, whole));
        if (ts.isBlock(s)) return s.statements.length > 0 && s.statements.every(one => this.isPicture(parts, one, whole));
        if (ts.isForStatement(s)) return (!s.initializer || ts.isVariableDeclarationList(s.initializer)) && this.isFree(parts, s, whole) && this.isPicture(parts, s.statement, whole);
        return ts.isForOfStatement(s) && this.isFree(parts, s, whole) && isPure(this.checker, s.expression) && this.isPicture(parts, s.statement, whole);
    }

    /** `this.setOrigin(0.5)`, `this.barrel = this.scene.add.image(0, 0, "barrel")`, and what is done with that barrel. */
    private isLook(parts: Parts, e: ts.Expression): boolean {
        if (ts.isBinaryExpression(e) && e.operatorToken.kind === ts.SyntaxKind.EqualsToken) {
            const to = bare(e.left), made = bare(e.right);
            if (ts.isPropertyAccessExpression(to) && to.expression.kind === ts.SyntaxKind.ThisKeyword && this.pagesField(to)) return this.makesPicture(made);
            return ts.isPropertyAccessExpression(to) && (this.lines.start(to) ? this.isOfLook(parts, to) : this.onPicture(to));
        }
        if (!ts.isCallExpression(e)) return false;
        if (this.makesPicture(e)) return true;
        if (this.isTween(e)) return !tweensOf(e.arguments[0]).some(n => TWEENS.test(n));
        return this.lines.start(e) ? this.isOfLook(parts, e) : this.onPicture(e) || this.onlyDraws(parts, e);
    }

    /** Whether each that `e` names of its own engine's part is of its look: `this.setOrigin(0.5).setDepth(1)`. */
    private isOfLook({ plan }: Parts, e: ts.Expression): boolean {
        for (let at: ts.Expression = bare(e); ts.isCallExpression(at) || ts.isPropertyAccessExpression(at); at = bare((at as ts.CallExpression).expression)) {
            if (ts.isCallExpression(at) && this.bodies.skips.has(at)) at = bare(at.expression); // (Which goes)
            else if (ts.isPropertyAccessExpression(at) && (isOther(at.name.text, plan) || plan.needs.has("visible") && /^(?:setVisible|visible)$/.test(at.name.text))) return false;
        }
        return true;
    }

    /** `this.redrawLifebar()`, of which every line is the picture's. */
    private onlyDraws(parts: Parts, e: ts.CallExpression): boolean {
        const on = bare(e.expression), made = ts.isPropertyAccessExpression(on) && on.expression.kind === ts.SyntaxKind.ThisKeyword && !ts.isPrivateIdentifier(on.name) ? this.checker.getSymbolAtLocation(on.name)?.valueDeclaration : undefined;
        if (!made || this.asked.has(made) || !ts.isMethodDeclaration(made) || !made.body?.statements.length || e.arguments.length || made.parent !== parts.one.node) return false;
        this.asked.add(made);
        const is = made.body.statements.every(s => this.isPicture(parts, s, made.body));
        this.asked.delete(made);
        return is;
    }

    /** What is being looked into: a method may call itself. */
    private readonly asked = new Set<ts.Node>();

    /** The class's own field of one of the page's objects: `private barrel: Phaser.GameObjects.Image;`. */
    private pagesField(e: ts.PropertyAccessExpression): ts.PropertyDeclaration | null {
        const made = this.checker.getSymbolAtLocation(e.name)?.valueDeclaration;
        return made && ts.isPropertyDeclaration(made) && !made.getSourceFile().isDeclarationFile && !ts.isPrivateIdentifier(made.name) && this.draws.isPages(this.checker.getTypeAtLocation(made)) ? made : null;
    }

    /** `this.scene.add.image(...)`, and what is called on it right away. */
    private makesPicture(e: ts.Expression): boolean {
        for (let at = bare(e); ts.isCallExpression(at);) {
            const on = bare(at.expression);
            if (!ts.isPropertyAccessExpression(on)) return false;
            const from = bare(on.expression);
            if (ts.isPropertyAccessExpression(from) && /^(?:add|sound)$/.test(from.name.text) && this.lines.sceneOf(from.expression)) return from.name.text === "sound" ? on.name.text === "add" : !NO_PICTURE.test(on.name.text);
            at = from;
        }
        return false;
    }

    /** Whether `e` starts at a field that holds another of the page's pictures. */
    private onPicture(e: ts.Expression): boolean {
        for (let at = bare(e); ts.isCallExpression(at) || ts.isPropertyAccessExpression(at); at = bare(at.expression)) {
            if (!ts.isPropertyAccessExpression(at) || at.expression.kind !== ts.SyntaxKind.ThisKeyword) continue;
            const field = this.pagesField(at), type = field && this.checker.getNonNullableType(this.checker.getTypeAtLocation(field)).getSymbol()?.name;
            return at !== e && !!field && !/^(?:Group|StaticGroup|Tween|TimerEvent|Key|CursorKeys|World|Body)$/.test(type!) && this.given.calls.puts(this.checker.getSymbolAtLocation(field.name)!).every(put => put && this.makesPicture(put.by));
        }
        return false;
    }

    /** Fields of `one` that hold what only this machine has: a group, and the timers and the tweens that are said where they're made. */
    private handles(one: Made): void {
        for (const m of one.node.members) {
            const is = ts.isPropertyDeclaration(m) ? this.checker.getNonNullableType(this.checker.getTypeAtLocation(m)).getSymbol() : undefined;
            if (!is || !is.declarations?.some(d => /[\\/]phaser[\\/]/i.test(d.getSourceFile().fileName))) continue;
            const name = m.name!.getText();
            if (/^(?:Group|StaticGroup)$/.test(is.name)) {
                const of = this.given.calls.named(name).map(n => ts.isPropertyAccessExpression(n.parent) && ts.isPropertyAccessExpression(n.parent.parent) && n.parent.parent.name.text === "add" && ts.isCallExpression(n.parent.parent.parent) ? n.parent.parent.parent.arguments[0] : undefined).find(x => x && ts.isNewExpression(x)) as ts.NewExpression | undefined;
                this.say(m, `${name} is a Phaser group, which is this machine's. Make it a list${of ? `: ${name}: ${of.expression.getText()}[] = []` : ""}.`);
            } else if (!/^(?:TimerEvent|Tween|TweenChain)$/.test(is.name)) continue;
            this.hidden.push({ name, one });
        }
    }

    /** What the front end needn't say a word of: what the porter has said already, by its name. */
    private readonly hidden: { readonly name: string; readonly one: Made }[] = [];

    /** A tween that moves the thing itself. */
    private tween(one: Made, n: ts.Node): void {
        if (ts.isCallExpression(n) && this.isTween(n) && tweensOf(n.arguments[0]).some(name => TWEENS.test(name)) && /\btargets\s*:\s*(?:\[\s*)?this\b(?!\s*\.)/.test(n.getText())) this.say(n, `A tween moves ${one.name} on this machine alone. Move it in ${this.lines.tickAt(n)}, before any return.`);
        ts.forEachChild(n, c => this.tween(one, c));
    }

    /** `this.scene.tweens.add({ ... })` and `this.scene.add.tween({ ... })`, by whatever name the class has its scene. */
    private isTween(e: ts.CallExpression): boolean {
        const on = bare(e.expression), from = ts.isPropertyAccessExpression(on) ? bare(on.expression) : null;
        return !!from && ts.isPropertyAccessExpression(from) && (from.name.text === "tweens" ? /^(?:add|chain|create)$/.test((on as ts.PropertyAccessExpression).name.text) : from.name.text === "add" && (on as ts.PropertyAccessExpression).name.text === "tween") && this.lines.sceneOf(from.expression);
    }

    /** Whether a line under `whole` in the constructor gives `this.name` another value: the sprite's function, which runs later, has only that one. */
    private isPutAfter(name: string, whole: ts.Node): boolean {
        const f = ts.findAncestor(whole, ts.isFunctionLike);
        if (!f) return false;
        let last = this.lasts.get(f);
        if (!last) {
            const puts = new Map<string, number>(), put = (e: ts.Expression, at: number) => {
                const to = bare(e);
                if (ts.isPropertyAccessExpression(to) && to.expression.kind === ts.SyntaxKind.ThisKeyword) puts.set(to.name.text, at);
            };
            const look = (n: ts.Node): void => {
                if (ts.isBinaryExpression(n) && n.operatorToken.kind >= ts.SyntaxKind.FirstAssignment && n.operatorToken.kind <= ts.SyntaxKind.LastAssignment) put(n.left, n.end);
                if ((ts.isPrefixUnaryExpression(n) || ts.isPostfixUnaryExpression(n)) && (n.operator === ts.SyntaxKind.PlusPlusToken || n.operator === ts.SyntaxKind.MinusMinusToken)) put(n.operand, n.end);
                ts.forEachChild(n, look);
            };
            look(f);
            this.lasts.set(f, last = puts);
        }
        return (last.get(name) ?? 0) > whole.end;
    }

    private readonly lasts = new Map<ts.Node, ReadonlyMap<string, number>>();

    /** Whether all that `n`, of the line `whole`, names is there in the sprite's function too. */
    private isFree(parts: Parts, n: ts.Node, whole: ts.Node): boolean {
        if (ts.isFunctionLike(n) || ts.isAwaitExpression(n)) return false;
        if (ts.isPrivateIdentifier(n)) return false;
        if (ts.isPropertyAccessExpression(n) && n.expression.kind === ts.SyntaxKind.ThisKeyword && this.isPutAfter(n.name.text, whole) && !this.pagesField(n)) return false;
        if (ts.isPropertyAccessExpression(n) && !(n.expression.kind === ts.SyntaxKind.ThisKeyword)) {
            const symbol = this.checker.getSymbolAtLocation(n.name);
            if (symbol && this.gone.get(symbol)?.isScene || this.isHanded(parts, n)) return true;
        }
        if (ts.isIdentifier(n) && !(ts.isPropertyAccessExpression(n.parent) && n.parent.name === n) && !(ts.isPropertyAssignment(n.parent) && n.parent.name === n)) {
            const symbol = this.checker.getSymbolAtLocation(n), made = symbol?.valueDeclaration ?? symbol?.declarations?.[0];
            if (symbol && this.gone.get(symbol)?.isScene || this.isHanded(parts, n)) return true;
            const f = made && ts.findAncestor(made, a => ts.isFunctionLike(a));
            if (f && made!.getSourceFile() === n.getSourceFile() && !ts.findAncestor(made!, a => a === whole)) return false;
        }
        if (ts.isCallExpression(n) && !isPureCall(this.checker, n) && !this.onlyDraws(parts, n)) return false;
        return !ts.forEachChild(n, c => !this.isFree(parts, c, whole));
    }

    /** A number, a text or a yes or no that the constructor is handed: a field can keep it. */
    private isHanded(parts: Parts, n: ts.Expression): boolean {
        let root: ts.Expression = n;
        while (ts.isPropertyAccessExpression(root)) root = root.expression;
        const made = ts.isIdentifier(root) ? this.checker.getSymbolAtLocation(root)?.valueDeclaration : undefined;
        return !!made && ts.isParameter(made) && made.parent === parts.maker && primitive(this.checker, n) !== null;
    }

    /** Each line of `block`, the constructor's or that of a method it calls: what stays is written there, and the picture's goes to its function. */
    private body(parts: Parts, block: ts.Block, empty: ReadonlySet<ts.Node>, first?: ts.Statement): void {
        const own = this.own(block), stays: ts.Statement[] = [];
        for (let i = 0; i < block.statements.length; i++) {
            const s = block.statements[i]!;
            if (s === first) continue;
            this.wait(parts, s);
            if (!this.leaves(parts, s, empty)) {
                stays.push(s);
                if (!this.parted(parts, s)) this.early(parts, s);
                continue;
            }
            let last = i; // (Those that go after it go as one, with what is said between them)
            while (last + 1 < block.statements.length && block.statements[last + 1] !== first && this.leaves(parts, block.statements[last + 1]!, empty)) last++;
            for (let k = i; k <= last; k++) {
                if (k > i) this.wait(parts, block.statements[k]!);
                this.goesOut(parts, block.statements[k]!, empty);
            }
            own.cut(s, block.statements[last]!);
            i = last;
        }
        this.lines.list(stays);
    }

    /** Takes the look out of a line that says where the thing is too, `this.setScale(2).setTint(red)`, to the sprite's function. */
    private parted(parts: Parts, s: ts.Statement): boolean {
        const e = ts.isExpressionStatement(s) ? bare(s.expression) : null, looks = e ? this.lines.looksOf(e) : [], given = looks.flatMap(c => [...c.arguments]);
        if (!looks.length || !given.every(a => this.isFree(parts, a, s) && isPure(this.checker, a))) return false;
        given.forEach(a => this.keepsOf(parts, a));
        parts.moved.push(`${this.lines.looks(looks, parts.into)}${this.own(s).semicolon ? ";" : ""}`);
        this.lines.lookless.add(e!);
        return true;
    }

    /** Takes `s` out of the constructor: to the sprite's function where it's the picture's. */
    private goesOut(parts: Parts, s: ts.Statement, empty: ReadonlySet<ts.Node>): void {
        if (this.isDropped(s)) return;
        if (parts.plan.body && this.bodies.isStarted(parts.one, s)) {
            parts.started.push(this.later(parts, s));
            return;
        }
        const called = this.isEmptied(s, empty) ? [...empty].find(m => this.given.calls.of(m as ts.MethodDeclaration).includes(bare((s as ts.ExpressionStatement).expression) as ts.CallExpression)) as ts.MethodDeclaration : null;
        if (called) {
            for (const one of called.body!.statements) {
                this.wait(parts, one);
                this.goesOut(parts, one, empty);
            }
            return;
        }
        this.keepsOf(parts, s);
        const own = this.own(s), remark = [...ts.getLeadingCommentRanges(own.text, s.getFullStart()) ?? []].filter(c => own.text.slice(c.end, s.getStart()).split("\n").length <= 2).map(c => own.text.slice(c.pos, c.end));
        const indent = own.indentOf(s.getStart());
        parts.moved.push(...remark, this.lines.text(s, parts.into).replaceAll(`\n${indent}`, "\n"));
    }

    /** What `s` names of the constructor's own, kept in fields, and what it names of the class, for everyone to see: the sprite's function is outside. */
    private keepsOf(parts: Parts, n: ts.Node, into = parts.into): void {
        if (ts.isPropertyAccessExpression(n) || ts.isIdentifier(n)) {
            const symbol = this.checker.getSymbolAtLocation(ts.isPropertyAccessExpression(n) ? n.name : n);
            if (!(symbol && this.gone.has(symbol)) && this.isHanded(parts, n)) {
                const name = this.keep(parts, n, primitive(this.checker, n)!);
                (into.kept as Map<string, string>).set(n.getText(), `${into.self}.${name}`);
                return;
            }
        }
        if (ts.isPropertyAccessExpression(n) && n.expression.kind === ts.SyntaxKind.ThisKeyword) {
            const made = this.checker.getSymbolAtLocation(n.name)?.valueDeclaration, by = n.parent;
            if (made && into === parts.into && !made.getSourceFile().isDeclarationFile) this.opens(made, ts.isBinaryExpression(by) && by.left === n && by.operatorToken.kind === ts.SyntaxKind.EqualsToken);
        }
        ts.forEachChild(n, c => this.keepsOf(parts, c, into));
    }

    /** A line that draws in the constructor and can't go: there is no sprite yet when it runs. */
    private early(parts: Parts, s: ts.Statement): void {
        const look = (n: ts.Node): void => {
            if (ts.isFunctionLike(n)) return;
            const e = ts.isExpressionStatement(n) ? bare(n.expression) : null;
            if (e && !this.isDropped(n as ts.Statement) && (this.isLook(parts, e) || this.alsoDraws(parts, e))) this.say(n, `There is no ${parts.plan.sprite} yet when ${a(parts.one.name)} is made. Draw this in ${this.functionOf(parts.one)}.`);
            else ts.forEachChild(n, look);
        };
        look(s);
    }

    /** Whether `e` calls a method of the class that others call too, and in which a line draws. */
    private alsoDraws(parts: Parts, e: ts.Expression): boolean {
        const on = ts.isCallExpression(e) ? bare(e.expression) : null, made = on && ts.isPropertyAccessExpression(on) && on.expression.kind === ts.SyntaxKind.ThisKeyword ? this.checker.getSymbolAtLocation(on.name)?.valueDeclaration : undefined;
        const draws = (n: ts.Node): boolean => ts.isExpressionStatement(n) && !this.isDropped(n) && this.isLook(parts, bare(n.expression)) || !!ts.forEachChild(n, draws);
        return !!made && ts.isMethodDeclaration(made) && !parts.init.has(made) && !!made.body && draws(made.body);
    }

    private construct(parts: Parts, maker: ts.ConstructorDeclaration, empty: ReadonlySet<ts.Node>, made: readonly string[] | null): void {
        const own = this.own(maker), call = superOf(maker)!, line = call.parent as ts.ExpressionStatement;
        own.without(maker.parameters, maker.parameters.map(p => this.isGone(p.name)));
        for (const p of maker.parameters) if (!this.isGone(p.name)) this.lines.visit(p);
        this.body(parts, maker.body!, empty, line);
        const all = made ? ["super()", ...this.placed(parts.plan, call)] : [this.lines.text(call)];
        for (const { name, by } of parts.keeps.values()) all.push(`this.${name} = ${by}`);
        own.put(call.getStart(), call.end, all.join(between(own, call)));
    }

    private isGone(name: ts.Node): boolean {
        const symbol = this.checker.getSymbolAtLocation(name);
        return !!symbol && this.gone.has(symbol);
    }

    /** Where the constructor puts the object: the second and the third that it hands the engine's. */
    private placed(plan: Plan, call: ts.CallExpression): string[] {
        // (0 where the constructor may be handed nothing, as Phaser has it)
        const [, x, y] = call.arguments, own = this.own(call), write = (e: ts.Expression | undefined) => e ? `${this.lines.text(e)}${this.isOptional(e) ? " ?? 0" : ""}` : "0";
        if (plan.maker === "graphics") {
            const list = x && bare(x), of = (axis: string) => {
                const has = list && ts.isObjectLiteralExpression(list) ? list.properties.find(p => p.name?.getText() === axis) : undefined;
                if (has && (ts.isPropertyAssignment(has) || ts.isShorthandPropertyAssignment(has))) return write(ts.isPropertyAssignment(has) ? has.initializer : has.name); // super(scene, { x, y })
                return this.isOptional(x!) ? `${this.lines.text(x!)}?.${axis} ?? 0` : `${this.lines.text(x!)}.${axis}`;
            };
            return !x ? [] : [`this.position = new ${own.use("Vec3")}(${of("x")}, ${of("y")}, 0)`];
        }
        return !x && !y || write(x) === "0" && write(y) === "0" ? [] : [`this.position = new ${own.use("Vec3")}(${write(x)}, ${write(y)}, 0)`];
    }

    /** `preUpdate(time, delta)`, which Phaser calls each frame, as the tick. */
    private preUpdate(plan: Plan, m: ts.MethodDeclaration): void {
        const own = this.own(m), name = TICKS.find(t => !plan.line.all.some(one => ownMembers(one.node).some(o => o.name.text === t)))!, lines: string[] = [], [time, delta] = m.parameters;
        own.put(m.name.getStart(), m.name.end, name ?? "preUpdate");
        own.without(m.parameters, m.parameters.map(() => true));
        const isNamed = (p: ts.ParameterDeclaration, n: ts.Node): boolean => ts.isIdentifier(n) && n.text === p.name.getText() && n !== p.name && !(ts.isCallExpression(n.parent) && isSupers(n.parent)) || !!ts.forEachChild(n, c => isNamed(p, c));
        for (const [p, says] of [[time, "time"], [delta, "deltaTime"]] as const) if (p && isNamed(p, m.body!)) lines.push(`const ${p.name.getText()} = ${own.use("Match")}.${says} * 1000`);
        own.first(m.body!, lines);
        this.changes.push({ file: m.getSourceFile(), at: m.getStart(), what: `preUpdate to ${name}`, why: "Phaser calls it each frame" });
        this.lines.visit(m.body!);
    }

    /** The function that makes what shows one of `parts`' class. */
    private pictured(parts: Parts, made: readonly string[] | null): void {
        const { plan, one, moved, into } = parts, own = this.own(one.node), isTop = one === plan.line.top, { self, sprite, scene } = into, end = own.semicolon ? ";" : "", nl = own.newline;
        const unit = one.node.members[0] && own.indentOf(one.node.members[0].getStart()) || "    ", of = this.functionOf(one), type = this.phasers(one.file, "Scene");
        if (!isTop && !moved.length) return;
        let above = isTop ? null : one.above;
        while (above && above !== plan.line.top && !this.pictures.has(above)) above = above.above;
        const make = isTop ? `${scene}.add.${plan.maker}(${[...plan.maker === "graphics" ? [] : ["0", "0"], ...made!].join(", ")})` : `${this.imports(one, above!)}(${scene}, ${self})`;
        const rows = moved.length ? [`const ${sprite} = ${make}${end}`, ...isTop ? [`${self}.${plan.sprite} = ${sprite}${end}`] : [], ...moved, `return ${sprite}${end}`] : [`${self}.${plan.sprite} = ${make}${end}`, `return ${self}.${plan.sprite}${end}`];
        own.put(one.node.end, one.node.end, [`${nl}`, `/** Makes what shows ${a(one.name)}. */`, `${this.isShared(one) ? "export " : ""}function ${of}(${scene}: ${type}, ${self}: ${one.name}) {`, ...rows.map(row => unit + row.replaceAll("\n", `\n${unit}`)), "}"].join(nl));
        this.pictures.add(one);
        this.changes.push({ file: one.file, at: one.node.name!.getStart(), what: one.name, why: `its picture is in ${plan.sprite}, which ${of} makes${plan.body && this.bodies.isMade(one) ? `, and its body in ${this.bodies.entityOf(one)}` : ""}` });
        this.say(one.node.name!, `The page shows no ${one.name} yet. Add sim.models(${one.name}, ${self} => ${of}(this, ${self})) to its scene${above ? `, above ${above.name}'s` : ""}.`);
    }

    private readonly pictures = new Set<Made>();

    /** The function that makes what shows `above`, as the file of `one` calls it: imported where that's another file. */
    private imports(one: Made, above: Made): string {
        const name = this.functionOf(above), { file } = one;
        if (file === above.file) return name;
        const from = file.statements.find((s): s is ts.ImportDeclaration => ts.isImportDeclaration(s) && !!s.importClause && !s.importClause.isTypeOnly && this.checker.getSymbolAtLocation(s.moduleSpecifier)?.valueDeclaration === above.file);
        const names = from?.importClause!.namedBindings, own = this.own(one.node), had = this.brought.get(file) ?? this.brought.set(file, new Set()).get(file)!;
        if (names && ts.isNamespaceImport(names)) return `${names.name.text}.${name}`;
        if (had.has(name)) return name;
        had.add(name);
        const last = names?.elements.at(-1);
        if (last) own.put(last.end, last.end, `, ${name}`);
        else if (from) own.put(names?.getStart() ?? from.importClause!.name!.end, names?.end ?? from.importClause!.name!.end, `${names ? "" : ", "}{ ${name} }`);
        else own.bring(name, above.file.fileName);
        return name;
    }

    private readonly brought = new Map<ts.SourceFile, Set<string>>();

    /** What `one` gets: its sprite, what its constructor keeps for that, and its turn. */
    private fields(plan: Plan, one: Made): void {
        const own = this.own(one.node), { members } = one.node, end = own.semicolon ? ";" : "", nl = own.newline, isTop = one === plan.line.top, parts = this.parts.get(one)!;
        // (A class on one line, `class Coin extends Pickup { points = 10; }`, gets lines of its own)
        const isShort = !!members[0] && !/^[ \t]*(?:\/\/[^\n]*|\/\*[^\n]*\*\/[ \t]*)?\r?\n/.test(own.text.slice(members.pos)), outer = own.indentOf(one.node.getStart());
        const indent = isShort ? outer + own.unit : members[0] ? own.indentOf(members[0].getStart()) : "    ", unit = indent || "    ", block = (rows: readonly string[]) => rows.map(row => row && `${nl}${indent}${row}` || nl).join("");
        const keeps = [...parts.keeps.values()].map(k => `${k.name}${k.isOptional ? "?" : ""}: ${k.type}${end}`), rows = isTop ? [`${plan.sprite}: ${plan.type} | null = null${end}`, ...keeps, ...plan.needs.has("turn") ? [`${plan.body ? `@${own.use("rotation")} ` : ""}${plan.turn} = 0${end}`] : [], ...plan.needs.has("active") ? [`${plan.active} = true${end}`] : [], ...plan.needs.has("visible") ? [`${plan.visible} = true${end}`] : []] : keeps;
        if (plan.body && this.bodies.isMade(one)) rows.unshift(this.bodies.remark(one));
        const given = ["x: number", "y: number", ...[...parts.keeps.values()].map(k => `${k.by}: ${k.type}`)];
        const maker = isTop && !parts.maker ? [`constructor(${given.join(", ")}) {`, `${unit}super()${end}`, `${unit}this.position = new ${own.use("Vec3")}(x, y, 0)${end}`, ...[...parts.keeps.values()].map(k => `${unit}this.${k.name} = ${k.by}${end}`), "}"] : [];
        // (An empty line between the fields and what isn't one, where the class has none there, and the one that went with `body`)
        const first = members.find(m => !this.isHolder(m)), isEmpty = (at: number) => /^[ \t]*(?:\/\/[^\n]*)?\r?\n[ \t]*\r?\n/.test(own.text.slice(at));
        const isApart = !first || (first === members[0] ? ts.isPropertyDeclaration(first) || isEmpty(members.pos) : ts.isPropertyDeclaration(first) && !isEmpty(members[members.indexOf(first) - 1]!.end));
        // (Its constructor under its fields, where it had none)
        const fields = members.filter(ts.isPropertyDeclaration).filter(m => !this.isHolder(m)), under = maker.length ? fields.at(-1) : undefined;
        if (maker.length && !under) rows.push("", ...maker);
        if (rows.length && isShort) own.put(members.pos, members[0]!.getStart(), `${block(rows)}${isApart ? "" : nl}${nl}${indent}`);
        else if (rows.length) own.put(members.pos, members.pos, block(rows) + (isApart ? "" : nl));
        const next = under && isShort ? members[members.indexOf(under) + 1] : undefined;
        if (under) own.put(under.end, next?.getStart() ?? under.end, block(["", ...maker]) + (next ? `${nl}${nl}${indent}` : ""));
        if (isShort && rows.length) own.put(members.at(-1)!.end, one.node.end - 1, `${nl}${outer}`);
        if (!isTop || !plan.needs.has("turn") && !plan.needs.has("visible")) return;
        const last = own.text.lastIndexOf("\n", one.node.end - 1) + 1, at = own.text.slice(last, one.node.end - 1).trim() ? one.node.end - 1 : last;
        // (Where a line reads it, it's within half a turn, as Phaser has it)
        const says = plan.needs.has("half") ? [`/** Turns it to \`${plan.turn}\`, in radians, and keeps that within half a turn. */`, `${plan.turnTo}(${plan.turn}: number) {`, `${unit}this.${plan.turn} = ${plan.turn} - Math.round(${plan.turn} / (2 * Math.PI)) * 2 * Math.PI${end}`]
            : [`/** Turns it to \`${plan.turn}\`, in radians. */`, `${plan.turnTo}(${plan.turn}: number) {`, `${unit}this.${plan.turn} = ${plan.turn}${end}`];
        const turns = plan.needs.has("turn") && (!plan.body || plan.needs.has("half")) ? ["", ...says, ...plan.body ? [] : [`${unit}this.rotation = ${own.use("Quat")}.axisAngle(${own.use("Vec3")}.forward, ${plan.turn})${end}`], "}"] : [];
        const shown = [...plan.needs.has("visible") ? [`setVisible(this.${plan.visible})`] : [], ...plan.body && plan.needs.has("turn") ? [`setRotation(this.${plan.turn})`] : []].map(is => `${unit}this.${plan.sprite}?.${is}${end}`);
        const shows = shown.length ? ["", ...plan.body && plan.needs.has("turn") ? ["/** Only the picture turns. The body stays upright, as in Phaser. */"] : [], `@${own.use("view")} ${plan.show}() {`, ...shown, "}"] : [];
        if (isShort) own.put(members.at(-1)!.end, members.at(-1)!.end, block([...turns, ...shows]));
        else own.put(at, at, `${block([...turns, ...shows]).slice(nl.length)}${nl}`);
    }
}

/** The constructor that has a body. */
const makerOf = (node: ts.ClassDeclaration): ts.ConstructorDeclaration | undefined => node.members.find((m): m is ts.ConstructorDeclaration => ts.isConstructorDeclaration(m) && !!m.body);

/** The call of `super` that is a line of `maker` by itself. */
function superOf(maker: ts.ConstructorDeclaration): ts.CallExpression | undefined {
    for (const s of maker.body!.statements) if (ts.isExpressionStatement(s) && ts.isCallExpression(s.expression) && s.expression.expression.kind === ts.SyntaxKind.SuperKeyword && !s.expression.arguments.some(ts.isSpreadElement)) return s.expression;
    return undefined;
}

/** What `e` is where a field of the match can keep it: a text, a number, or a yes or no. */
function primitive(checker: ts.TypeChecker, e: ts.Expression): "string" | "number" | "boolean" | null {
    const type = checker.getNonNullableType(checker.getTypeAtLocation(e)), all = type.isUnion() ? type.types : [type], is = (flag: ts.TypeFlags) => all.every(t => t.flags & flag);
    return is(ts.TypeFlags.StringLike) ? "string" : is(ts.TypeFlags.NumberLike) ? "number" : is(ts.TypeFlags.BooleanLike) ? "boolean" : null;
}

/** Whether `e` is the same wherever the file says it: a number, a text, or what an import or the file's own constant has. */
function isConstant(checker: ts.TypeChecker, e: ts.Expression): boolean {
    e = bare(e);
    if (ts.isLiteralExpression(e) || e.kind === ts.SyntaxKind.TrueKeyword || e.kind === ts.SyntaxKind.FalseKeyword) return true;
    if (ts.isPropertyAccessExpression(e)) return isConstant(checker, e.expression);
    if (ts.isPrefixUnaryExpression(e)) return isConstant(checker, e.operand);
    if (ts.isArrayLiteralExpression(e)) return e.elements.every(x => isConstant(checker, x));
    if (ts.isObjectLiteralExpression(e)) return e.properties.every(p => ts.isPropertyAssignment(p) && isConstant(checker, p.initializer));
    if (!ts.isIdentifier(e)) return false;
    const made = checker.getSymbolAtLocation(e)?.declarations?.[0];
    return !!made && !ts.findAncestor(made, ts.isFunctionLike) && (!ts.isVariableDeclaration(made) || !!(ts.getCombinedNodeFlags(made) & ts.NodeFlags.Const));
}

/** Whether the call is a library's own. */
function isPureCall(checker: ts.TypeChecker, e: ts.CallExpression): boolean {
    const made = checker.getResolvedSignature(e)?.declaration;
    return !!made && made.getSourceFile().isDeclarationFile;
}
