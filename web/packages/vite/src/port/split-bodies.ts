// The Arcade body of a class that was Phaser's and is the match's now: a Physics2D.Body and a collider beside it, in an entity of its
// own under the class. What moves it by its speed sets that body's (`this.setVelocityX(50)`), in a method that is handed it, and what
// the constructor did with it is done once there is one. What the scene lets bump and meet says what kind of body it is.
//
// Only what is the same in the match is done: a class whose body is pulled, slowed or driven by another stays whole.

import ts from "@typescript/typescript6";
import { memberDeclaration, type Calls } from "./calls.js";
import { a, TICKS, type Line, type Made } from "./classes.js";
import type { Constants, Value } from "./constants.js";
import { bare } from "./draws.js";
import type { Edits } from "./edits.js";
import type { Pictures, Size } from "./pictures.js";
import type { Whole } from "./split.js";
import { factor, isPath, isPure, term, type Into } from "./split-lines.js";
import { engineBase } from "./units.js";

/** What the classes of a line do with their body. */
export interface BodyPlan {
    /** The methods that are handed it, by their names. */
    readonly handed: ReadonlySet<string>;
}

/** A name that a line asks of a body, or calls: `setSize` of `this.body.setSize(8, 8)`. */
interface Link {
    readonly name: string;
    readonly call: ts.CallExpression | null;
}

/** Where a class's own code names its body, and what it asks of it. */
interface Use {
    /** From the body on: `velocity.x`, `setSize()`, and "" for the body alone. */
    readonly path: string;
    readonly links: readonly Link[];
    /** The expression that does it: `this.body.velocity.x = 5`, or what is read. */
    readonly at: ts.Expression;
    readonly does: "set" | "line" | "read";
    /** It's of the sprite's own methods: `this.setVelocity(1, 2)`, which others may stand beside. */
    readonly isOwn: boolean;
    readonly member: ts.ClassElement;
}

/**
 * `setup`: of the entity's, once. `line`: as the same of the match's body. `read`: what that body says too. `note`: left, with what
 * to do instead. Null for what the match's bodies have not.
 */
type Sort = "setup" | "line" | "read" | "note" | null;

/** What a class's constructor says of its body, in Phaser's words. */
interface Shape {
    size: readonly [ts.Expression, ts.Expression] | null;
    circle: ts.Expression | null;
    /** From the picture's corner. `middle`: on the picture's. */
    offset: readonly [ts.Expression, ts.Expression] | "middle" | null;
    immovable: boolean;
    floats: boolean;
    bounce: ts.Expression | null;
    /** Of the picture. Null where that isn't known. */
    scale: readonly [number, number] | null;
    origin: readonly [number, number];
}

/** Two that the scene lets bump, or asks whether they meet. */
interface Pair {
    readonly call: ts.CallExpression;
    readonly of: readonly [Group, Group];
    readonly isBump: boolean;
    /** Something is called for the two. */
    readonly isHeard: boolean;
}

interface Kind {
    readonly type: "dynamic" | "kinematic" | "static";
    readonly isTrigger: boolean;
    readonly isFloating: boolean;
}

interface Group {
    readonly made: ReadonlySet<ts.Node>;
    readonly hasTiles: boolean;
    /** The page's own pictures are in it. */
    readonly hasOthers: boolean;
    /** Nothing says what else is in it. */
    readonly isOpen: boolean;
}

export interface Given {
    readonly checker: ts.TypeChecker;
    readonly calls: Calls;
    readonly constants: Constants;
    readonly editsOf: (file: ts.SourceFile) => Edits;
    readonly pictures: Pictures;
    /** The constructor of a class, and each method that nothing but those calls. */
    readonly initOf: (one: Made) => ReadonlySet<ts.Node>;
    /** Whether all that `n`, of the line `whole` of `one`'s constructor, names is there once the object is made. */
    readonly isFree: (one: Made, n: ts.Node, whole: ts.Node) => boolean;
    readonly isConstant: (e: ts.Expression) => boolean;
    /** Whether the class is one of the match's already. */
    readonly isMatchs: (cls: ts.ClassLikeDeclaration) => boolean;
    readonly text: (n: ts.Node, into: Into | null) => string;
    readonly say: (at: ts.Node, message: string) => void;
}

const A = ts.SyntaxKind;
const isSet = (kind: ts.SyntaxKind) => kind >= A.FirstAssignment && kind <= A.LastAssignment;
const isThis = (e: ts.Expression) => bare(e).kind === A.ThisKeyword;
/** `e` with the brackets and the types round it. */
const outer = (e: ts.Node): ts.Expression => {
    while ((ts.isParenthesizedExpression(e.parent) || ts.isNonNullExpression(e.parent) || ts.isAsExpression(e.parent) || ts.isSatisfiesExpression(e.parent)) && e.parent.expression === e) e = e.parent;
    return e as ts.Expression;
};

/** What moves it, or takes it out of the physics for a while, by the body's methods and the sprite's own. */
const LINES = /^(?:setVelocity[XY]?|stop|reset|setEnable|disableBody|enableBody)$/;
/** What sets it up, where the constructor does. `refreshBody` puts a static one where its picture is, as its entity has it. */
const SETUPS = /^(?:setSize|setBodySize|setOffset|setCircle|setImmovable|setBounce|refreshBody|updateFromGameObject)$/;
/** What is the same in no match, and has something else for it. */
const WORLDS = /^(?:setCollideWorldBounds|collideWorldBounds|onWorldBounds)$/, TOUCHES = /^(?:touching|blocked|wasTouching)\.\w+$|^on(?:Floor|Wall|Ceiling)\(\)$/, SIDES = /^(?:x|y|left|right|top|bottom|width|height|halfWidth|halfHeight|radius|(?:center|position)(?:\.[xy])?)$/;
/** How the page's physics sends a body to a place. */
const WAYS = /\bphysics\.((?:moveTo|accelerateTo)(?:Object)?)$/;
/** What is done to its speed as a whole, and by another: `velocity.copy(way)`. */
const SPEEDS = /^(?:set|setTo|scale|normalize|negate|reset|setLength)$/, BY_OTHERS = /^(?:copy|add|subtract)$/;
/** What to do each tick in place of what the match's body hasn't, by its name. */
const INSTEAD: readonly (readonly [RegExp, string])[] = [[/angular/i, "Add to this.rotation each tick."], [/max(?:Velocity|Speed)/i, "Limit body.velocity each tick."], [/acceler|gravity/i, "Add to body.velocity each tick."], [/drag|damping/i, "Slow body.velocity down each tick."]];
/** What Phaser draws as wide and as high as its constructor is told. */
const DRAWN = /^(?:Zone|Rectangle|Ellipse|TileSprite)$/;
/** What a scene's layer of tiles is called, in Phaser 3 and 4. */
const TILES = /^(?:(?:Static|Dynamic)?TilemapLayer|TilemapGPULayer)$/;

export class Bodies {
    private readonly checker: ts.TypeChecker;
    private readonly calls: Calls;
    private readonly constants: Constants;
    /** The lines that are split and have a body. */
    private readonly plans = new Map<ts.Node, { readonly line: Line; readonly one: Made; readonly plan: BodyPlan }>();
    private readonly used = new Map<Made, readonly Use[]>();
    private readonly lineOf = new Map<ts.Node, Use>();
    private readonly names = new Map<ts.Node, string>();
    private readonly aliases = new Set<ts.Symbol>();
    /** The sprite's own that a line of a constructor no longer calls: `setImmovable(true)` of `this.setOrigin(0).setImmovable(true)`. */
    readonly skips = new Set<ts.Node>();

    constructor(private readonly given: Given) {
        this.checker = given.checker;
        this.calls = given.calls;
        this.constants = given.constants;
    }

    // ---- which classes have one, and what their code does with it

    /** Whether the page gives one of `line` a body, or its own code does. */
    has(line: Line): boolean {
        return (engineBase(this.checker, line.top.node) ?? "").includes("Physics.Arcade") || line.all.some(one => this.bodied.has(one.node) || one.node.members.some(m => ts.isPropertyDeclaration(m) && m.name.getText() === "body") || this.uses(one).length > 0);
    }

    /** The classes that `physics.add.existing(...)`, `physics.world.enable(...)` or a group of the physics' gives a body, and whether that is a static one. */
    private get bodied(): ReadonlyMap<ts.Node, { readonly isStatic: boolean }> {
        if (this.hasOne) return this.hasOne;
        const all = this.hasOne = new Map<ts.Node, { readonly isStatic: boolean }>(), add = (e: ts.Expression | undefined, isStatic: boolean) => {
            if (e) for (const made of this.group(e).made) all.set(made, { isStatic: isStatic || all.get(made)?.isStatic === true });
        };
        for (const name of ["existing", "enable", "enableBody"]) for (const call of this.called(name)) {
            const second = call.arguments[1] && this.constants.of(call.arguments[1]);
            add(call.arguments[0], name === "existing" ? second === true : /STATIC_BODY$/.test(call.arguments[1]?.getText() ?? "") || second === 1);
        }
        for (const name of ["group", "staticGroup"]) for (const call of this.called(name)) {
            const made = ts.findAncestor(call, n => ts.isBinaryExpression(n) || ts.isVariableDeclaration(n) || ts.isPropertyDeclaration(n) || ts.isStatement(n)), to = made && ts.isBinaryExpression(made) ? made.left : made && (ts.isVariableDeclaration(made) || ts.isPropertyDeclaration(made)) ? made.name as ts.Expression : undefined;
            add(to ?? call, name === "staticGroup");
        }
        return all;
    }

    private hasOne: Map<ts.Node, { readonly isStatic: boolean }> | undefined;

    /** Each call of `name` that is the Arcade physics'. */
    private called(name: string): readonly ts.CallExpression[] {
        return this.calls.named(name).flatMap(at => {
            const on = at.parent, call = ts.isPropertyAccessExpression(on) && on.name === at ? outer(on).parent : undefined;
            return call && ts.isCallExpression(call) && call.expression === outer(on) && isArcade(memberDeclaration(this.checker, on as ts.PropertyAccessExpression)) ? [call] : [];
        });
    }

    /** Where `one`'s code names its body. */
    private uses(one: Made): readonly Use[] {
        const had = this.used.get(one);
        if (had) return had;
        const all: Use[] = [];
        this.used.set(one, all);
        const named = (n: ts.Node): void => { // const body = this.body as Phaser.Physics.Arcade.Body;
            if (this.isNamed(n)) this.aliases.add(this.checker.getSymbolAtLocation(n.name)!);
            ts.forEachChild(n, named);
        };
        named(one.node);
        for (const member of one.node.members) {
            const look = (n: ts.Node): void => {
                if (ts.isTypeNode(n) || n !== member && ts.isClassLike(n)) return;
                const isOwn = ts.isPropertyAccessExpression(n) && n.name.text !== "body" && this.isOwn(n);
                if (isOwn || ts.isExpression(n) && n === bare(n) && this.isBody(n)) {
                    const use = this.use(n as ts.Expression, isOwn, member);
                    all.push(use);
                    if (!isOwn && use.does !== "read") this.lineOf.set(bare(use.at), use);
                    if (!isOwn) for (const { call } of use.links) call?.arguments.forEach(look);
                }
                const way = ts.isCallExpression(n) && n.arguments[0] && isThis(n.arguments[0]) ? WAYS.exec(n.expression.getText()) : null;
                if (way && isArcade(memberDeclaration(this.checker, bare((n as ts.CallExpression).expression) as ts.PropertyAccessExpression))) { // this.scene.physics.moveToObject(this, this.hero, 60)
                    const use: Use = { path: `${way[1]}()`, links: [], at: n as ts.CallExpression, does: ts.isExpressionStatement(outer(n).parent) ? "line" : "read", isOwn: false, member };
                    all.push(use);
                    this.lineOf.set(n, use);
                }
                if (isOwn || !(ts.isExpression(n) && n === bare(n) && this.isBody(n))) ts.forEachChild(n, look);
            };
            look(member);
        }
        return all;
    }

    /** `const body = this.body as Phaser.Physics.Arcade.Body`, which a method that is handed it has no need of. */
    private isNamed(n: ts.Node): n is ts.VariableDeclaration & { readonly name: ts.Identifier } {
        if (!ts.isVariableDeclaration(n) || !ts.isIdentifier(n.name) || !n.initializer || !(ts.getCombinedNodeFlags(n) & ts.NodeFlags.Const)) return false;
        const from = bare(n.initializer);
        return ts.isPropertyAccessExpression(from) && from.name.text === "body" && isThis(from.expression) && isArcade(memberDeclaration(this.checker, from), true);
    }

    /** Whether `e` is the body of the object whose code it's in. */
    isBody(e: ts.Expression): boolean {
        e = bare(e);
        if (ts.isIdentifier(e)) return this.aliases.has(this.checker.getSymbolAtLocation(e)!) && !ts.isVariableDeclaration(e.parent);
        return ts.isPropertyAccessExpression(e) && e.name.text === "body" && isThis(e.expression) && !(ts.isVariableDeclaration(outer(e).parent) && this.isNamed(outer(e).parent));
    }

    /** Whether `on.name` is the sprite's own word for its body's: `setVelocity` of `this.setVelocity(1, 2)`, and of `this.setTint(red).setVelocity(1, 2)`. */
    private isOwn(on: ts.PropertyAccessExpression): boolean {
        if (!ts.isCallExpression(outer(on).parent) || !this.isBodyWord(memberDeclaration(this.checker, on))) return false;
        let at = bare(on.expression);
        while (ts.isCallExpression(at)) {
            const from = bare(at.expression);
            if (!ts.isPropertyAccessExpression(from) || !memberDeclaration(this.checker, from)?.getSourceFile().isDeclarationFile) return false;
            at = bare(from.expression);
        }
        return at.kind === A.ThisKeyword;
    }

    /** Whether `made`, of an Arcade sprite, is one of those that are its body's: `setVelocity`, and not `setOrigin`, which that class has of every picture. */
    private isBodyWord(made: ts.Declaration | undefined): boolean {
        if (!made || !isArcade(made)) return false;
        if (!this.words) {
            this.words = new Set();
            let at: ts.Node = made;
            while (!(ts.isModuleDeclaration(at) && at.name.text === "Arcade")) at = at.parent;
            const all = this.checker.getSymbolAtLocation(at.name)?.exports?.get("Components" as ts.__String);
            for (const one of all?.exports?.values() ?? []) for (const name of one.members?.keys() ?? []) this.words.add(name as string);
        }
        const name = ts.getNameOfDeclaration(made)?.getText() ?? "";
        return !this.words.size || this.words.has(name);
    }

    private words: Set<string> | undefined;

    private use(from: ts.Expression, isOwn: boolean, member: ts.ClassElement): Use {
        const links: Link[] = [];
        let at = isOwn ? outer((from as ts.PropertyAccessExpression).expression) : outer(from);
        for (;;) {
            const on = at.parent;
            if (!ts.isPropertyAccessExpression(on) || on.expression !== at) break;
            const up = outer(on), call = ts.isCallExpression(up.parent) && up.parent.expression === up ? up.parent : null;
            if (!isOwn || !links.length) links.push({ name: on.name.text, call });
            at = outer(call ?? on);
        }
        const path = links.map(l => l.call ? `${l.name}()` : l.name).join("."), by = at.parent;
        // this.scene.physics.velocityFromRotation(this.rotation, 50, this.body.velocity)
        if (path === "velocity" && ts.isCallExpression(by) && by.arguments[2] === at && /\bvelocityFrom(?:Rotation|Angle)$/.test(by.expression.getText())) return { path: "velocity<-", links, at: by, does: "line", isOwn, member };
        if (ts.isBinaryExpression(by) && by.left === at && isSet(by.operatorToken.kind)) return { path, links, at: by, does: "set", isOwn, member };
        if ((ts.isPrefixUnaryExpression(by) || ts.isPostfixUnaryExpression(by)) && (by.operator === A.PlusPlusToken || by.operator === A.MinusMinusToken)) return { path, links, at: by, does: "set", isOwn, member };
        const isLine = links.at(-1)?.call && (ts.isExpressionStatement(by) || ts.isArrowFunction(by) || ts.isBinaryExpression(by) && by.operatorToken.kind === A.CommaToken);
        return { path, links, at, does: isLine ? "line" : "read", isOwn, member };
    }

    private sort({ path, links, at, does }: Use, isInit: boolean): Sort {
        if (/^(?:move|accelerate)To/.test(path)) return path.startsWith("move") && does === "line" ? "line" : null;
        if (does === "read") return /^(?:|velocity(?:\.(?:[xy]|length\(\)|lengthSq\(\)|angle\(\)))?|speed|enable)$/.test(path) ? "read" : TOUCHES.test(path) || SIDES.test(path) ? "note" : null;
        if (path === "velocity<-") return "line";
        if (does === "set") {
            if (/^(?:velocity\.[xy]|enable|checkCollision\.none)$/.test(path)) return "line";
            if (path === "velocity") return ts.isBinaryExpression(at) && at.operatorToken.kind === A.EqualsToken && this.sides(at.right) ? "line" : null;
            return path === "allowGravity" ? isInit ? "setup" : "line" : isInit && /^(?:immovable|onCollide|onOverlap)$/.test(path) ? "setup" : WORLDS.test(path) ? "note" : null;
        }
        if (links[0]?.name === "velocity" && !links[0].call) return links.length > 1 && links.slice(1).every(l => this.isSpeeds(l)) ? "line" : null;
        // (`disableBody(true, isGone)`: what it does is known from what it's handed)
        if (links.some(l => this.isOpen(l))) return null;
        const sorts = links.map(({ name, call }): Sort => !call ? null : LINES.test(name) ? "line" : name === "setAllowGravity" ? isInit ? "setup" : "line" : SETUPS.test(name) ? isInit ? "setup" : null : WORLDS.test(name) ? "note" : null);
        return sorts.includes(null) ? null : sorts.find(s => s === "line") ?? sorts.find(s => s === "note") ?? "setup";
    }

    private isSpeeds({ name, call }: Link): boolean {
        return !!call && (SPEEDS.test(name) || BY_OTHERS.test(name) && !!call.arguments[0] && !!this.sides(call.arguments[0]));
    }

    /** Whether nothing says what `disableBody(true, isGone)` does. */
    private isOpen({ name, call }: Link): boolean {
        return /^(?:disable|enable)Body$/.test(name) && !!call?.arguments.some((x, i) => name === "enableBody" && (i === 1 || i === 2) ? !isPure(this.checker, x) : typeof this.constants.of(x) !== "boolean");
    }

    /** The two numbers of `e`, which a speed is put to: `new Phaser.Math.Vector2(1, 2)`, `this.way`. Null where asking for them twice isn't the same. */
    private sides(e: ts.Expression): readonly [ts.Expression | null, ts.Expression | null] | "path" | null {
        const of = bare(e);
        if (ts.isNewExpression(of) && /\bVector2$/.test(of.expression.getText()) && !of.arguments?.some(ts.isSpreadElement)) {
            const [x, y] = of.arguments ?? [];
            return !x || y ? [x ?? null, y ?? null] : null; // (Of one: a number for both, or another of these)
        }
        return isPath(of) && ["x", "y"].every(name => this.checker.getPropertyOfType(this.checker.getNonNullableType(this.checker.getTypeAtLocation(of)), name)) ? "path" : null;
    }

    /** ...as the match's. */
    private pair(e: ts.Expression, into: Into | null): string {
        const sides = this.sides(e), text = (x: ts.Expression | null) => x ? this.given.text(x, into) : "0";
        if (sides !== "path") return this.vec(e, text(sides![0]), text(sides![1]));
        const cls = this.checker.getNonNullableType(this.checker.getTypeAtLocation(e)).getSymbol()?.declarations?.find(ts.isClassLike), on = `${text(bare(e))}${cls && (this.plans.has(cls) || this.given.isMatchs(cls)) ? ".position" : ""}`;
        return this.vec(e, `${on}.x`, `${on}.y`);
    }

    /** Why `use` keeps `one` whole, and what to write there. */
    private lacks(one: Made, use: Use, isInit: boolean): Whole {
        const { links, does } = use, path = use.path.replace(/\(\)/g, ""), isSpeed = links[0]?.name === "velocity", stays = `so ${one.name} stays whole.`, stop = (why: string, l?: Link): Whole => ({ one, at: l?.call ? (bare(l.call.expression) as ts.PropertyAccessExpression).name : use.at, why });
        if (isSpeed && does === "set") return stop(`This line sets body.velocity as a whole, ${stays} Set its x and its y.`);
        if (isSpeed) {
            const wrong = links.slice(1).find(l => does === "read" || !this.isSpeeds(l)) ?? links[1]!;
            return stop(`The match's body has no velocity.${wrong.name}, ${stays} ${does === "read" ? "Read velocity.x and velocity.y." : "Set body.velocity in one line."}`, wrong);
        }
        const sortOf = (l: Link) => this.sort({ ...use, links: [l], path: `${l.name}()`, does: "line" }, isInit), wrong = does === "set" ? undefined : links.find(l => l.call && !sortOf(l)), name = wrong?.name ?? path;
        if (wrong && this.isOpen(wrong)) return stop(`Nothing says what ${name} does here, ${stays} Hand it true or false.`, wrong);
        if (!isInit && (does === "set" ? /^(?:immovable|onCollide|onOverlap)$/.test(name) : SETUPS.test(name))) return stop(`${name} is ${does === "set" ? "set" : "called"} outside the constructor, ${stays} ${does === "set" ? "Set" : "Call"} it in the constructor.`, wrong);
        if (does === "read" && (/^moveTo/.test(name) || links.length && !wrong && links.every(l => l.call))) return stop(`${name} gives nothing back in the match, ${stays} Call it in a line of its own.`);
        return stop(`The match's body has no ${name}, ${stays} ${does === "read" ? "Work it out from this.x, this.y and body.velocity." : INSTEAD.find(([is]) => is.test(name))?.[1] ?? "Take this line out."}`, wrong);
    }

    /** What `line` does with its body, or the first line of it that does what no body of the match's can. */
    plan(line: Line): BodyPlan | Whole {
        const handed = new Set<string>();
        for (const one of line.all) for (const use of this.uses(one)) {
            const isInit = this.given.initOf(one).has(use.member), sort = this.sort(use, isInit);
            if (!sort) return this.lacks(one, use, isInit);
            if (isInit || sort !== "line" && (sort !== "read" || !use.path)) continue;
            // (A getter, or a field's own function, is handed nothing)
            if (!ts.isMethodDeclaration(use.member) || !ts.isIdentifier(use.member.name) || ts.getCombinedModifierFlags(use.member) & ts.ModifierFlags.Static) return { one, at: use.at, why: `${one.name} uses its body outside a method, so it stays whole. Use it in a method.` };
            handed.add(use.member.name.text);
        }
        const nodes = new Map<ts.Node, Made>(line.all.map(one => [one.node, one]));
        for (const name of handed) for (const one of line.all) for (const m of one.node.members) {
            if (m.name?.getText() !== name) continue;
            if (!ts.isMethodDeclaration(m)) return { one, at: m.name, why: `${name} is no method in ${one.name}, so ${one.name} stays whole. Write it as one.` };
            for (const call of this.calls.of(m)) {
                const by = this.inside(call, nodes);
                if (!by || this.given.initOf(by.one).has(by.member)) continue;
                if (!ts.isMethodDeclaration(by.member) || !ts.isIdentifier(by.member.name)) return { one: by.one, at: call, why: `${by.one.name} calls ${name} outside a method, so it stays whole. Call it in a method.` };
                handed.add(by.member.name.text); // (Which the loop over them goes on with)
            }
        }
        const plan: BodyPlan = { handed };
        for (const one of line.all) this.plans.set(one.node, { line, one, plan });
        return plan;
    }

    forget(line: Line): void {
        for (const one of line.all) this.plans.delete(one.node);
    }

    /** The class of `nodes` in whose own code `call` is, on itself: `this.move()`, `super.move()`. */
    private inside(call: ts.CallExpression, nodes: ReadonlyMap<ts.Node, Made>): { readonly one: Made; readonly member: ts.ClassElement } | null {
        const on = bare(call.expression);
        if (!ts.isPropertyAccessExpression(on) || on.expression.kind !== A.SuperKeyword && !isThis(on.expression)) return null;
        const member = ts.findAncestor(call, (n): n is ts.ClassElement => ts.isClassElement(n) && nodes.has(n.parent)), one = member && nodes.get(member.parent);
        return one && !ts.findAncestor(call, n => n !== member && !!ts.findAncestor(n, m => m === member) && ts.isFunctionLike(n) && !ts.isArrowFunction(n)) ? { one, member } : null;
    }

    /** The first line of a constructor of `line` that does something with the body and can't wait until there is one. */
    unfit(line: Line): Whole | null {
        for (const one of line.all) for (const f of this.given.initOf(one)) {
            const at = (f as ts.MethodDeclaration).body?.statements.find(s => this.isEarly(one, s));
            if (at) return { one, at, why: `The match makes the body after the constructor, so ${one.name} stays whole. Do this in its first update.` };
        }
        return null;
    }

    private isEarly(one: Made, s: ts.Statement): boolean {
        const uses = this.uses(one).filter(u => u.at.pos >= s.pos && u.at.end <= s.end), own = uses.filter(u => u.isOwn), rest = uses.filter(u => !u.isOwn);
        // (A line of the sprite's own, which its look may be in too)
        if (own.length) return !!rest.length || !ts.isExpressionStatement(s) || own.some(u => bare(u.at) !== bare(s.expression) || this.sort(u, true) === "line" && !u.links[0]!.call!.arguments.every(x => this.isThere(one, x, s)));
        if (rest.every(u => ["setup", "note"].includes(this.sort(u, true)!) && u.does !== "read") && !this.hands(one, s)) return rest.some(u => !ts.isExpressionStatement(s) || bare(s.expression) !== bare(u.at));
        return !this.isNamings(s) && !this.isStarted(one, s);
    }

    private isNamings(s: ts.Statement): boolean {
        return ts.isVariableStatement(s) && s.declarationList.declarations.every(d => this.isNamed(d));
    }

    /** Whether `n` calls a method of its class that is handed the body. */
    private hands(one: Made, n: ts.Node): boolean {
        return ts.isCallExpression(n) && this.isHanding(one, n) || !!ts.forEachChild(n, c => this.hands(one, c));
    }

    private isHanding(one: Made, call: ts.CallExpression): boolean {
        const of = this.plans.get(one.node), on = bare(call.expression);
        return !!of && ts.isPropertyAccessExpression(on) && of.plan.handed.has(on.name.text) && !!this.inside(call, new Map(of.line.all.map(o => [o.node as ts.Node, o])));
    }

    /** Whether all that `n` names, in the line `whole` of `one`'s constructor, is there once the object is made, and says the same. */
    private isThere(one: Made, n: ts.Node, whole: ts.Node): boolean {
        const isPictures = (c: ts.Node): boolean => ts.isPropertyAccessExpression(c) && isThis(c.expression) && !/^(?:x|y|rotation|angle|body)$/.test(c.name.text) && !!memberDeclaration(this.checker, c)?.getSourceFile().isDeclarationFile || !!ts.forEachChild(c, isPictures);
        return this.given.isFree(one, n, whole) && !isPictures(n);
    }

    /** Whether all that `s`, of `one`'s constructor or a method it calls, does is its body's: it's done once there is one. */
    isStarted(one: Made, s: ts.Statement, whole: ts.Node = s): boolean {
        if (ts.isExpressionStatement(s)) {
            const e = bare(s.expression), use = this.lineOf.get(e);
            if (ts.isCallExpression(e) && this.isHanding(one, e)) return e.arguments.every(x => this.isThere(one, x, whole) && isPure(this.checker, x));
            return !!use && !use.isOwn && this.sort(use, true) === "line" && (ts.isBinaryExpression(e) ? [e.right] : ts.isCallExpression(e) ? [...use.links.flatMap(l => [...l.call?.arguments ?? []]), ...e.arguments] : []).every(x => this.isBodys(x) || this.isThere(one, x, whole) && isPure(this.checker, x));
        }
        if (ts.isIfStatement(s)) return this.isThere(one, s.expression, whole) && isPure(this.checker, s.expression) && this.isStarted(one, s.thenStatement, whole) && (!s.elseStatement || this.isStarted(one, s.elseStatement, whole));
        return ts.isBlock(s) && s.statements.length > 0 && s.statements.every(x => this.isStarted(one, x, whole));
    }

    /** `this.body.velocity`, where its speed is put. */
    private isBodys(e: ts.Expression): boolean {
        const of = bare(e);
        return ts.isPropertyAccessExpression(of) && of.name.text === "velocity" && this.isBody(of.expression);
    }

    /** Whether the match needs none of `s`: it sets the body up, which the entity says now, or gives it a name. */
    isDropped(s: ts.Statement): boolean {
        if (this.isNamings(s)) return this.plans.has(ts.findAncestor(s, ts.isClassDeclaration)!);
        const e = ts.isExpressionStatement(s) ? bare(s.expression) : null, cls = e && ts.findAncestor(s, ts.isClassDeclaration), one = cls && this.plans.get(cls)?.one;
        if (!e || !one || !this.given.initOf(one).has(ts.findAncestor(s, ts.isClassElement)!)) return false;
        const use = this.lineOf.get(e);
        if (use) return ["setup", "note"].includes(this.sort(use, true)!);
        // this.setImmovable(true).setBounce(1)
        let at = e;
        for (; ts.isCallExpression(at) && this.skips.has(at); at = bare((bare(at.expression) as ts.PropertyAccessExpression).expression));
        return at !== e && at.kind === A.ThisKeyword;
    }

    /** What the sprite's own calls in `s`, of `one`'s constructor, do with its body: those that wait for it. None of them stays in the line. */
    starts(one: Made, s: ts.Statement): readonly ts.CallExpression[] {
        const own = this.uses(one).filter(u => u.isOwn && u.at.pos >= s.pos && u.at.end <= s.end);
        for (const u of own) this.skips.add(u.links[0]!.call!);
        for (const u of this.uses(one)) if (u.at.pos >= s.pos && u.at.end <= s.end && (this.sort(u, true) === "note" || u.links.some(l => WORLDS.test(l.name)))) this.note(u, one);
        return own.filter(u => this.sort(u, true) === "line").map(u => u.links[0]!.call!);
    }

    // ---- the lines

    /** What the method that `n` is in calls the body it's handed. */
    private nameAt(n: ts.Node, into: Into | null): string {
        const m = into ? undefined : ts.findAncestor(n, c => ts.isClassElement(c) && this.plans.has(c.parent));
        if (!m) return "body";
        const had = this.names.get(m);
        if (had) return had;
        const look = (c: ts.Node): boolean => (ts.isVariableDeclaration(c) || ts.isParameter(c) || ts.isBindingElement(c)) && c.name.getText() === "body" && !this.isNamed(c) || !!ts.forEachChild(c, look), is = look(m) ? "itsBody" : "body";
        this.names.set(m, is);
        return is;
    }

    private note(use: Use, one: Made): void {
        const isWorlds = use.links.some(l => WORLDS.test(l.name)), name = use.path.replace(/\(\)/g, ""), at = bare(use.at), file = at.getSourceFile();
        // (`touching.left || touching.right` is one thing to ask)
        const key = TOUCHES.test(use.path) && !isWorlds ? `${file.fileName}:${file.getLineAndCharacterOfPosition(at.getStart()).line}` : at;
        if (this.noted.has(key)) return;
        this.noted.add(key);
        this.given.say(at, /^moveTo/.test(name) ? `Phaser's physics moves nothing of the match. Set body.velocity towards that place.`
            : isWorlds ? `The canvas's edge doesn't stop ${one.name} in the match. Put a static Physics2D.Body along each side.`
            : TOUCHES.test(use.path) ? `The match's body has no ${name}. ${/(?:left|right|onWall)$/.test(name) ? "Its velocity.x is 0 when something stopped it." : `Ask Physics2D.cast for what is ${/(?:down|onFloor)$/.test(name) ? "below" : /(?:up|onCeiling)$/.test(name) ? "above" : "next to"} it.`}`
            : `The match's body has no ${name}. Write it with this.position and a number.`);
    }

    private readonly noted = new Set<ts.Node | string>();

    /** What stands for the line `e`, where that is all its body's. Null where it isn't. */
    line(e: ts.Expression, into: Into | null): string[] | null {
        const use = this.lineOf.get(e), cls = ts.findAncestor(e, ts.isClassDeclaration), of = cls && this.plans.get(cls);
        if (!use || !of) return null;
        const sort = this.sort(use, !!into), b = this.nameAt(e, into);
        const to = /^moveTo/.test(use.path) ? this.goal(e as ts.CallExpression, into) : null;
        if (to) return to;
        if (sort === "note" || /^moveTo/.test(use.path)) {
            this.note(use, of.one);
            return [e.getText()];
        }
        if (use.path === "velocity<-") return [this.from(e as ts.CallExpression, b, into)];
        if (ts.isBinaryExpression(e)) {
            if (/^velocity\.[xy]$/.test(use.path)) return this.one(b, use.path.at(-1) as "x" | "y", e.operatorToken.kind, e.right, into, e);
            if (e.operatorToken.kind !== A.EqualsToken) return null;
            if (use.path === "velocity") return [`${b}.velocity = ${this.pair(e.right, into)}`];
            return [use.path === "enable" ? `${b}.paused = ${this.not(e.right, into)}` : use.path === "allowGravity" ? `${b}.gravityScale = ${this.picked(e.right, "1", "0", into)}` : `${b}.mask = ${this.picked(e.right, "0", this.passes.get(of.one)?.mask ?? "-1", into)}`];
        }
        if (ts.isPrefixUnaryExpression(e) || ts.isPostfixUnaryExpression(e)) return /^velocity\.[xy]$/.test(use.path) ? this.one(b, use.path.at(-1) as "x" | "y", e.operator === A.PlusPlusToken ? A.PlusEqualsToken : A.MinusEqualsToken, null, into, e) : null;
        if (use.links[0]!.name !== "velocity") {
            const all = use.links.filter(l => !into || this.sort({ ...use, links: [l], path: "" }, true) === "line").map(l => this.does(l.call!, l.name, into));
            return all.every(x => x) ? all.flatMap(x => x!) : null;
        }
        // this.body.velocity.normalize().scale(this.speed)
        let is = `${b}.velocity`;
        for (const { name, call } of use.links.slice(1)) {
            if (BY_OTHERS.test(name)) {
                const by = this.pair(call!.arguments[0]!, into);
                is = name === "copy" ? by : `${is}.${name === "add" ? "add" : "sub"}(${by})`;
                continue;
            }
            const [x, y] = call!.arguments.map(arg => this.given.text(arg, into));
            is = name === "set" || name === "setTo" ? this.vec(e, x ?? "0", y ?? x ?? "0") : name === "scale" ? `${is}.scale(${x})` : name === "normalize" ? `${is}.normalized()` : name === "setLength" ? `${is}.normalized().scale(${x})` : name === "negate" ? `${is}.neg()` : `${this.word(e, "Vec2")}.zero`;
        }
        return [`${b}.velocity = ${is}`];
    }

    /** What stands for `call` of a body's own `name`, or the sprite's. Null where it can't be written. */
    does(call: ts.CallExpression, name: string, into: Into | null): string[] | null {
        const [x, y] = call.arguments, text = (e: ts.Expression) => this.given.text(e, into), b = this.nameAt(call, into), zero = () => `${b}.velocity = ${this.word(call, "Vec2")}.zero`;
        if (call.arguments.some(ts.isSpreadElement)) return null;
        switch (name) {
            case "setVelocity": return !x ? [zero()] : [x, y ?? x].every(v => this.constants.of(v) === 0) ? [zero()] : y || isPure(this.checker, x) ? [`${b}.velocity = ${this.vec(call, text(x), text(y ?? x))}`] : null;
            case "setVelocityX": case "setVelocityY": return x ? this.one(b, name === "setVelocityX" ? "x" : "y", A.EqualsToken, x, into, call) : null;
            case "stop": return [zero()];
            case "on": case "off": return [`${b}.paused = ${name === "off"}`];
            case "setCollideWorldBounds": case "collideWorldBounds":
                for (const { one } of this.plans.values()) for (const u of this.uses(one)) if (u.links.some(l => l.call === call)) this.note(u, one);
                return [`${call.expression.getText()}(${call.arguments.map(text).join(", ")})`];
            case "reset": return x && y ? [`this.position = new ${this.word(call, "Vec3")}(${text(x)}, ${text(y)}, 0)`, zero()] : null;
            case "setEnable": return [`${b}.paused = ${x ? this.not(x, into) : "false"}`];
            case "setAllowGravity": return [`${b}.gravityScale = ${x ? this.picked(x, "1", "0", into) : "1"}`];
            default: return null;
        }
    }

    /** `this.setVelocityX(1); this.setVelocityY(2);` as one line. Null where the two are no such. */
    both(one: ts.Statement, next: ts.Statement, into: Into | null): string | null {
        const [a, b] = [one, next].map(s => ts.isExpressionStatement(s) ? this.side(bare(s.expression)) : null);
        if (!a || !b || a.axis === b.axis || !isPure(this.checker, a.by) || !isPure(this.checker, b.by) || this.asks(b.by) || /\/[/*]/.test(one.getSourceFile().text.slice(one.end, next.getStart()))) return null;
        const [x, y] = a.axis === "x" ? [a, b] : [b, a];
        return `${this.nameAt(one, into)}.velocity = ${this.vec(one, this.given.text(x.by, into), this.given.text(y.by, into))}`;
    }

    /** What `e` gives one side of the speed: `this.setVelocityX(1)`, `this.body.velocity.x = 1`. */
    private side(e: ts.Expression): { readonly axis: "x" | "y"; readonly by: ts.Expression } | null {
        const cls = ts.findAncestor(e, ts.isClassDeclaration);
        if (!cls || !this.plans.has(cls)) return null;
        if (ts.isBinaryExpression(e) && e.operatorToken.kind === A.EqualsToken) {
            const to = bare(e.left);
            return ts.isPropertyAccessExpression(to) && /^[xy]$/.test(to.name.text) && this.isBodys(to.expression) ? { axis: to.name.text as "x" | "y", by: e.right } : null;
        }
        const on = ts.isCallExpression(e) ? bare(e.expression) : null, of = on && ts.isPropertyAccessExpression(on) ? /^setVelocity([XY])$/.exec(on.name.text) : null, [by] = ts.isCallExpression(e) ? e.arguments : [];
        return of && by && !ts.isSpreadElement(by) && (this.isBody((on as ts.PropertyAccessExpression).expression) || isThis((on as ts.PropertyAccessExpression).expression) && this.isOwn(on as ts.PropertyAccessExpression)) ? { axis: of[1]!.toLowerCase() as "x" | "y", by } : null;
    }

    /** Whether `n` reads the body. */
    private asks(n: ts.Node): boolean {
        return ts.isExpression(n) && this.isBody(n) || !!ts.forEachChild(n, c => this.asks(c));
    }

    /** `velocity.x = by`, and what adds to it. */
    private one(b: string, axis: "x" | "y", op: ts.SyntaxKind, by: ts.Expression | null, into: Into | null, at: ts.Node): string[] | null {
        const v = by ? this.given.text(by, into) : "1", was = `${b}.velocity`, sign = { [A.PlusEqualsToken]: "+", [A.MinusEqualsToken]: "-", [A.AsteriskEqualsToken]: "*", [A.SlashEqualsToken]: "/" }[op as number], pure = !by || isPure(this.checker, by);
        if (op !== A.EqualsToken && !sign) return null;
        if (pure && (sign === "+" || sign === "-")) return [`${was} = ${was}.${sign === "+" ? "add" : "sub"}(${axis === "x" ? this.vec(at, v, "0") : this.vec(at, "0", v)})`];
        const is = (from: string) => !sign ? v : `${from} ${sign} ${sign === "-" ? by ? term(by, v) : v : by ? factor(by, v) : v}`;
        if (axis === "x") return [`${was} = ${this.vec(at, is(`${was}.x`), `${was}.y`)}`];
        // (What it calls may change the speed: that is worked out first, as it was)
        return pure ? [`${was} = ${this.vec(at, `${was}.x`, is(`${was}.y`))}`] : sign ? null : [`${was} = ${this.vec(at, "0", v)}.add(${this.vec(at, `${was}.x`, "0")})`];
    }

    /** `physics.velocityFromRotation(turn, speed, this.body.velocity)`, as Phaser works it out. */
    private from(e: ts.CallExpression, b: string, into: Into | null): string {
        const [turn, speed] = e.arguments, isRound = e.expression.getText().endsWith("Rotation"), is = this.given.text(turn!, into), way = isRound ? is : `${factor(turn!, is)} * Math.PI / 180`, math = (name: string) => `Math.${name}(${way})`;
        return `${b}.velocity = ${this.vec(e, math("cos"), math("sin"))}.scale(${this.given.text(speed!, into)})`;
    }

    /** `physics.moveToObject(this, this.hero, 60)` and `physics.moveTo(this, x, y, 60)`. Null where nothing says where that is, or how long it may take is asked. */
    private goal(e: ts.CallExpression, into: Into | null): string[] | null {
        const isTo = /\bmoveTo$/.test(e.expression.getText()), [, ...given] = e.arguments, [x, y] = given, speed = given[isTo ? 2 : 1], most = isTo ? 3 : 2;
        if (!x || isTo && !y || given.length > most || given.some(g => ts.isSpreadElement(g) || !isPure(this.checker, g)) || !isTo && !isPath(x)) return null;
        const cls = this.checker.getNonNullableType(this.checker.getTypeAtLocation(x)).getSymbol()?.declarations?.find(ts.isClassLike), isOurs = !!cls && (this.plans.has(cls) || this.given.isMatchs(cls));
        if (!isTo && cls && !isOurs) return null; // (A picture of the page's)
        const text = (g: ts.Expression) => this.given.text(g, into), to = isTo ? [term(x, text(x)), term(y!, text(y!))] : ["x", "y"].map(axis => `${text(x)}${isOurs ? ".position" : ""}.${axis}`), on = into ? into.self : "this";
        return [`${this.nameAt(e, into)}.velocity = ${this.vec(e, `${to[0]} - ${on}.position.x`, `${to[1]} - ${on}.position.y`)}.normalized().scale(${speed ? text(speed) : 60})`];
    }

    private vec(at: ts.Node, x: string, y: string): string {
        return `new ${this.word(at, "Vec2")}(${x}, ${y})`;
    }

    private word(at: ts.Node, name: string): string {
        return this.given.editsOf(at.getSourceFile()).use(name);
    }

    private not(e: ts.Expression, into: Into | null): string {
        const is = this.constants.of(e), of = bare(e), text = this.given.text(e, into);
        return typeof is === "boolean" ? `${!is}` : ts.isPrefixUnaryExpression(of) && of.operator === A.ExclamationToken ? this.given.text(of.operand, into) : ts.isBinaryExpression(of) || ts.isConditionalExpression(of) ? `!(${text})` : `!${text}`;
    }

    private picked(e: ts.Expression, yes: string, no: string, into: Into | null): string {
        const is = this.constants.of(e);
        return typeof is === "boolean" ? is ? yes : no : `${factor(e, this.given.text(e, into))} ? ${yes} : ${no}`;
    }

    /** Writes `e` where its line reads the body, or only names it. Whether it was that. */
    read(e: ts.Expression, into: Into | null): boolean {
        const cls = ts.findAncestor(e, ts.isClassDeclaration), of = cls && this.plans.get(cls);
        if (!of) return false;
        const own = this.given.editsOf(e.getSourceFile()), on = ts.isPropertyAccessExpression(e) ? e : null, member = ts.findAncestor(e, n => ts.isClassElement(n) && n.parent === cls);
        const use = (at: ts.Expression) => this.uses(of.one).find(u => !u.isOwn && u.does === "read" && u.at === outer(at));
        if (on && this.isBody(on.expression)) {
            const b = this.nameAt(e, into), isNot = ts.isPrefixUnaryExpression(e.parent) && e.parent.operator === A.ExclamationToken;
            if (on.name.text === "speed") return own.put(e.getStart(), e.end, `${b}.velocity.length()`), true;
            if (on.name.text === "enable") return own.put(isNot ? e.parent.getStart() : e.getStart(), e.end, `${isNot ? "" : "!"}${b}.paused`), true;
        }
        const all = use(e);
        if (all && this.sort(all, false) === "note") return this.note(all, of.one), true;
        if (!this.isBody(e)) return false;
        // (`getBody() { return this.body; }`, for the page: that is its sprite's)
        if (!into && !(member && of.plan.handed.has((member as ts.ClassElement).name?.getText() ?? ""))) return false;
        const at = outer(e), by = at.parent, isAsked = ts.isPropertyAccessExpression(by) && !!by.questionDotToken;
        own.put(at.getStart(), isAsked ? by.questionDotToken!.end : at.end, `${this.nameAt(e, into)}${isAsked ? "." : ""}`);
        return true;
    }

    /** Writes `call` where it asks the speed for its angle, or calls a method that is handed the body. Whether nothing of it is left to write. */
    call(e: ts.CallExpression, into: Into | null): boolean {
        const on = bare(e.expression), cls = ts.findAncestor(e, ts.isClassDeclaration), here = cls && this.plans.get(cls), own = this.given.editsOf(e.getSourceFile());
        if (!ts.isPropertyAccessExpression(on)) return false;
        if (here && on.name.text === "angle" && this.isBodys(on.expression)) {
            const b = this.nameAt(e, into);
            own.put(e.getStart(), e.end, `Math.atan2(${b}.velocity.y, ${b}.velocity.x)`);
            return true;
        }
        if (here && this.isHanding(here.one, e)) {
            const b = this.nameAt(e, into), isTick = TICKS.includes(on.name.text), [first] = e.arguments, last = e.arguments.at(-1);
            if (!first) own.put(e.end - 1, e.end - 1, b);
            else if (isTick) own.put(last!.end, last!.end, `, ${b}`);
            else own.put(first.getStart(), first.getStart(), `${b}, `);
        }
        return false;
    }

    /** Gives the methods of `one` that do something with the body a parameter for it. `isBare`: one whose own parameters all go. */
    parameter(one: Made, m: ts.MethodDeclaration, isBare = false): void {
        const of = this.plans.get(one.node);
        if (!of || !ts.isIdentifier(m.name) || !of.plan.handed.has(m.name.text)) return;
        const own = this.given.editsOf(one.file), is = `${this.nameAt(m, null)}: ${own.use("Physics2D")}.Body`, { parameters } = m, first = isBare ? undefined : parameters[0];
        if (!first) own.put(parameters.end, parameters.end, is);
        else if (TICKS.includes(m.name.text)) own.put(parameters.at(-1)!.end, parameters.at(-1)!.end, `, ${is}`);
        else own.put(first.getStart(), first.getStart(), `${is}, `);
    }

    /** The calls of a method that is handed the body which aren't its own class's: nobody else has it. */
    strangers(): void {
        const seen = new Set<ts.Node>();
        for (const { line, one, plan } of this.plans.values()) for (const m of one.node.members) {
            if (!ts.isMethodDeclaration(m) || !ts.isIdentifier(m.name) || !plan.handed.has(m.name.text) || TICKS.includes(m.name.text)) continue;
            const nodes = new Map<ts.Node, Made>(line.all.map(o => [o.node, o]));
            // (Another class's of that name, which one above both has, is nothing to it)
            const isIts = (call: ts.CallExpression) => {
                const on = bare(call.expression), of = ts.isPropertyAccessExpression(on) && on.expression.kind !== A.SuperKeyword ? this.checker.getNonNullableType(this.checker.getTypeAtLocation(on.expression)) : undefined;
                return !!of && (of.isUnion() ? of.types : [of]).some(t => t.getSymbol()?.declarations?.some(d => nodes.has(d)));
            };
            for (const at of [...this.calls.of(m).filter(call => !this.inside(call, nodes) && isIts(call)), ...this.calls.handed(m)]) {
                if (!seen.has(at)) this.given.say(at, `Only ${one.name}'s own code has its body. Call ${m.name.text} in ${one.name}'s ${line.ticks[0]?.name.getText() ?? "update"}.`);
                seen.add(at);
            }
        }
    }

    // ---- what it is made of

    /** What `one`'s constructor says of its body, and those of the classes above it. */
    private shape(one: Made): Shape {
        const line = this.plans.get(one.node)!.line, shape: Shape = one.above && line.all.includes(one.above) ? { ...this.shape(one.above) } : { size: null, circle: null, offset: null, immovable: false, floats: false, bounce: null, scale: [1, 1], origin: [0.5, 0.5] };
        const engines = engineBase(this.checker, line.top.node) ?? "", isCentred = !/\.(?:Graphics|Container)$/.test(engines), yes = (e: ts.Expression | undefined) => !e || this.constants.of(e) !== false, init = this.given.initOf(one), number = (e: ts.Expression | undefined) => {
            const is = e && this.constants.of(e);
            return typeof is === "number" ? is : null;
        };
        /** `this.width` of a Zone, as its constructor is told it. */
        const drawn = this.drawn(one), its = (e: ts.Expression) => drawn && ts.isPropertyAccessExpression(bare(e)) && /^this\.(?:width|height)$/.test(bare(e).getText()) ? drawn[bare(e).getText() === "this.width" ? 0 : 1] : e;
        /** `setSize` of an Arcade sprite is its body's, whatever its types say. */
        const isArcades = /\.Arcade\.(?:Image|Sprite)$/.test(engines);
        const call = (name: string, [x, y, z]: readonly ts.Expression[], isBodys: boolean): void => {
            if ((name === "setSize" && isBodys || name === "setBodySize") && x) {
                Object.assign(shape, { size: [its(x), its(y ?? x)], circle: null });
                if (isCentred && yes(z)) shape.offset = "middle";
            } else if (name === "setCircle" && x) Object.assign(shape, { circle: x, size: null, ...y ? { offset: [y, z ?? y] } : {} });
            else if (name === "setOffset" && x) shape.offset = [x, y ?? x];
            else if (name === "setImmovable") shape.immovable = yes(x);
            else if (name === "setAllowGravity") shape.floats = !yes(x);
            else if (name === "setBounce" && x) shape.bounce = x;
            else if (name === "setOrigin") shape.origin = [number(x) ?? 0.5, number(y ?? x) ?? 0.5];
            else if (name === "setScale") shape.scale = number(x) === null || y && number(y) === null ? null : [number(x)!, number(y ?? x)!];
        };
        const run = (f: ts.Node): void => {
            for (const s of (f as ts.MethodDeclaration).body?.statements ?? []) {
                const e = ts.isExpressionStatement(s) ? bare(s.expression) : null, to = e && ts.isBinaryExpression(e) ? bare(e.left) : null;
                if (to && ts.isPropertyAccessExpression(to)) {
                    const { right } = e as ts.BinaryExpression, { text } = to.name;
                    if (this.isBody(to.expression)) text === "immovable" ? shape.immovable = yes(right) : text === "allowGravity" && (shape.floats = !yes(right));
                    else if (isThis(to.expression) && /^scale[XY]?$/.test(text) && shape.scale) {
                        const n = number(right), [x, y] = shape.scale;
                        shape.scale = n === null ? null : [text === "scaleY" ? x : n, text === "scaleX" ? y : n];
                    }
                }
                const links: { readonly name: string; readonly call: ts.CallExpression }[] = [];
                let at = e;
                for (; at && ts.isCallExpression(at) && ts.isPropertyAccessExpression(bare(at.expression)); at = bare((bare(at.expression) as ts.PropertyAccessExpression).expression)) links.unshift({ name: (bare(at.expression) as ts.PropertyAccessExpression).name.text, call: at });
                if (!at || !links.length || at.kind !== A.ThisKeyword && !this.isBody(at)) continue;
                const of = [...init].find(m => ts.isMethodDeclaration(m) && this.calls.of(m).includes(links[0]!.call));
                if (of) run(of);
                else for (const l of links) call(l.name, l.call.arguments, isArcades || this.isBody(at));
            }
        };
        const maker = [...init].find(ts.isConstructorDeclaration);
        if (maker) run(maker);
        return shape;
    }

    /** How large the picture of `one` is, before its scale. Null where nothing says so. */
    private picture(one: Made): Size | null {
        const line = this.plans.get(one.node)!.line, kind = this.kindOf(one), all: (Size | null)[] = [], value = (e: ts.Expression | undefined) => e ? this.constants.of(e) : null;
        const { maker, supers } = this.supers(line);
        if (kind === "Graphics" || kind === "Container") return null;
        /** What each that makes one of the line's first class hands the engine's own constructor at `i`. */
        const handed = (i: number): readonly (ReturnType<typeof value>)[] => {
            const makers = [one, ...line.all.filter(o => o !== one && under(o, one))].flatMap(o => [...this.calls.made(o.node)]), gets = this.gets(one);
            if (!supers) return [...makers, ...gets.map(g => ({ arguments: [undefined, ...g.arguments] }))].map(n => value((n.arguments as readonly (ts.Expression | undefined)[] | undefined)?.[i]));
            const arg = supers.arguments[i], is = value(arg);
            if (!arg || is !== null) return [is];
            const root = bare(arg), from = ts.isPropertyAccessExpression(root) ? bare(root.expression) : root, at = ts.isIdentifier(from) ? maker!.parameters.findIndex(p => p.name.getText() === from.text) : -1;
            if (at < 0) return [null];
            const given = [...makers.filter(n => this.checker.getResolvedSignature(n)?.declaration === maker), ...at ? gets.map(g => ({ arguments: [undefined, ...g.arguments] })) : []].map(n => (n.arguments as readonly (ts.Expression | undefined)[] | undefined)?.[at]);
            return given.map(g => {
                if (!ts.isPropertyAccessExpression(root)) return value(g);
                const list = g && bare(g), p = list && ts.isObjectLiteralExpression(list) ? list.properties.filter(ts.isPropertyAssignment).find(p => p.name.getText() === root.name.text) : undefined;
                return value(p?.initializer);
            });
        };
        if (kind === "Arc" || DRAWN.test(kind)) {
            const [w, h] = kind === "Arc" ? [handed(3).map(r => typeof r === "number" ? r * 2 : r), handed(3).map(r => typeof r === "number" ? r * 2 : r)] : [handed(3), handed(4)];
            for (let i = 0; i < w.length; i++) all.push(typeof w[i] === "number" && typeof h[i] === "number" ? [w[i] as number, h[i] as number] : null);
        } else {
            const keys = handed(3), frames = handed(4);
            keys.forEach((key, i) => all.push(typeof key === "string" ? this.given.pictures.size(key, typeof frames[i] === "string" || typeof frames[i] === "number" ? frames[i] as string : null) : null));
        }
        const [first] = all;
        return first && all.every(s => s && s[0] === first[0] && s[1] === first[1]) ? first : null;
    }

    /** What Phaser's own object it is: `Sprite`. */
    private kindOf(one: Made): string {
        return (engineBase(this.checker, this.plans.get(one.node)!.line.top.node) ?? "").split(".").at(-1)!;
    }

    /** What the first class of `line` hands the engine's own constructor. */
    private supers(line: Line): { readonly maker: ts.ConstructorDeclaration | undefined; readonly supers: ts.CallExpression | undefined } {
        const maker = line.top.node.members.find((m): m is ts.ConstructorDeclaration => ts.isConstructorDeclaration(m) && !!m.body);
        return { maker, supers: maker?.body!.statements.flatMap(s => ts.isExpressionStatement(s) && ts.isCallExpression(s.expression) && s.expression.expression.kind === A.SuperKeyword ? [s.expression] : [])[0] };
    }

    /** How wide and how high the constructor of `one` says that it is: a Zone is told so. Null for what has a picture. */
    private drawn(one: Made): readonly [ts.Expression, ts.Expression] | null {
        const { line } = this.plans.get(one.node)!, [, , , wide, high] = one === line.top && DRAWN.test(this.kindOf(one)) ? this.supers(line).supers?.arguments ?? [] : [];
        return wide && high ? [wide, high] : null;
    }

    /** What the groups that make `one` are asked for it with: `this.lizards.get(x, y, "lizard")`. */
    private gets(one: Made): readonly ts.CallExpression[] {
        return ["get", "create", "getFirstDead"].flatMap(name => this.calls.named(name)).flatMap(at => {
            const on = at.parent, call = ts.isPropertyAccessExpression(on) && on.name === at ? on.parent : undefined;
            return call && ts.isCallExpression(call) && call.expression === on && isGroup(this.checker.getTypeAtLocation((on as ts.PropertyAccessExpression).expression)) && this.group((on as ts.PropertyAccessExpression).expression).made.has(one.node) ? [call] : [];
        });
    }

    /** The middle of its box or its circle, from where the object is. Null where that takes the picture's size, which nothing says. */
    private middle(one: Made, shape: Shape, half: readonly [number, number] | null, size: Size | null, value: (e: ts.Expression) => Value): readonly [number, number] | null {
        const isOwn = this.kindOf(one) === "Graphics", scale = shape.scale ?? [NaN, NaN], [ox, oy] = shape.origin;
        const all = ([0, 1] as const).map(i => {
            const o = [ox, oy][i]!;
            if (shape.offset === "middle" || !shape.size && !shape.circle && !shape.offset) return o === 0.5 ? 0 : size ? (0.5 - o) * size[i]! * scale[i]! : NaN;
            const e = shape.offset?.[i], is = e ? value(e) : 0, from = isOwn ? 0 : size ? o * size[i]! : NaN;
            // (`setCircle(this.radius)` and `setOffset(-this.radius)` of a drawing is round it)
            if (isOwn && shape.circle && e && e.getText() === `-${shape.circle.getText()}`) return 0;
            return typeof is === "number" && half ? (is + half[i]! - from) * scale[i]! : NaN;
        });
        return all.some(Number.isNaN) ? null : [all[0]!, all[1]!];
    }

    /** Its box's or its circle's corner, from where the object is, for a picture that starts there. Null where it doesn't, or nothing says. */
    private corner(one: Made, shape: Shape, value: (e: ts.Expression) => Value): readonly [number, number] | null {
        if (shape.offset === "middle" || !shape.scale || this.kindOf(one) !== "Graphics" && shape.origin.some(o => o !== 0)) return null;
        const all = [0, 1].map(i => shape.offset ? value((shape.offset as readonly ts.Expression[])[i]!) : 0);
        return all.every(n => typeof n === "number") ? [all[0] as number * shape.scale[0], all[1] as number * shape.scale[1]] : null;
    }

    /** The entity of `one`, and the lines that set its collider once it's there, for what its constructor is handed. */
    entity(one: Made, wait: (n: ts.Expression) => string): { readonly name: string; readonly rows: readonly string[]; readonly sets: readonly string[]; readonly collider: string | null } {
        const own = this.given.editsOf(one.file), shape = this.shape(one), size = this.picture(one), kind = this.kind(one), name = this.entityOf(one), key = one.name[0]!.toLowerCase() + one.name.slice(1), sets: string[] = [], physics = own.use("Physics2D"), vec = (x: string, y: string) => `new ${own.use("Vec2")}(${x}, ${y})`;
        /** (`this.width * 0.5` is half its picture's) */
        const value = (e: ts.Expression) => this.constants.of(e, of => size && /^this\.(?:width|height)$/.test(of.getText()) ? size[of.getText() === "this.width" ? 0 : 1] : null);
        const what = key === "body" ? "physics" : "body", box = (is: string) => key === is ? "shape" : is, [sx, sy] = shape.scale ?? [NaN, NaN];
        /** `e` in the entity: as it's written where that is the file's own constant, and a number else. */
        const written = (e: ts.Expression, scale: number): string | null => {
            const is = value(e);
            return typeof is !== "number" || Number.isNaN(scale) ? null : scale === 1 && this.given.isConstant(e) ? e.getText() : numbered(is * scale);
        };
        const waits = (e: ts.Expression, scale: number) => Number.isNaN(scale) || !this.isThere(one, e, e) || !isPure(this.checker, e) ? null : scale === 1 ? wait(e) : `${factor(e, wait(e))} * ${numbered(scale)}`;
        const extra = [...shape.bounce && this.bounceOf(shape.bounce) ? [`bounce: ${this.bounceOf(shape.bounce)}`] : [], ...kind.type === "dynamic" && !kind.isTrigger ? ["friction: 0"] : [], ...kind.isTrigger ? ["trigger: true"] : []];
        let collider: string | null = null, type = "", half: readonly [number, number] | null = null, fields: string[] = [], isSized = true;
        if (shape.circle) {
            const r = value(shape.circle), is = written(shape.circle, sx);
            type = "CircleCollider", collider = box("circle");
            half = typeof r === "number" ? [r, r] : null;
            if (is) fields = [`radius: ${is}`];
            else {
                const later = waits(shape.circle, sx);
                if (later) sets.push(`${collider}.radius = ${later}`);
                else isSized = false;
            }
        } else {
            const [w, h] = shape.size ?? (size ? [] : this.drawn(one) ?? []), n = w && h ? [value(w), value(h)] : size ? [size[0], size[1]] : null;
            type = "BoxCollider", collider = box("box");
            half = n && typeof n[0] === "number" && typeof n[1] === "number" ? [n[0] / 2, n[1] / 2] : null;
            const is = w && h ? [written(w, sx), written(h, sy)] : size && shape.scale ? [numbered(size[0] * sx), numbered(size[1] * sy)] : [null, null];
            if (is[0] && is[1]) fields = [`size: ${vec(is[0], is[1])}`];
            else {
                const later = w && h ? [waits(w, sx), waits(h, sy)] : [null, null];
                if (later[0] && later[1]) sets.push(`${collider}.size = ${vec(later[0], later[1])}`);
                else isSized = false;
            }
        }
        const middle = isSized ? this.middle(one, shape, half, size, value) : null, corner = isSized && sets.length ? this.corner(one, shape, value) : null;
        if (!isSized) this.given.say(one.node.name!, `Nothing says how large ${one.name}'s picture is. Give its ${collider} in ${name} a size.`);
        else if (!middle && corner) sets.push(`${collider}.offset = ${shape.circle ? vec(`${collider}.radius`, `${collider}.radius`) : `${collider}.size.scale(0.5)`}${corner.some(n => n) ? `.add(${vec(numbered(corner[0]), numbered(corner[1]))})` : ""}`);
        else if (!middle) this.given.say(one.node.name!, `Nothing says how large ${one.name}'s picture is. Give its ${collider} in ${name} an offset.`);
        else if (Math.abs(middle[0]) > 1e-6 || Math.abs(middle[1]) > 1e-6) fields.push(`offset: ${vec(numbered(middle[0]), numbered(middle[1]))}`);
        const pass = this.passes.get(one), body = [...kind.type === "dynamic" ? [...kind.isFloating ? ["gravityScale: 0"] : [], "fixedRotation: true"] : [`type: "${kind.type}"`], ...pass ? [`layer: ${pass.layer}`, `mask: ${pass.mask}`] : []], list = (all: readonly string[]) => all.length ? `{ ${all.join(", ")} }` : "";
        return { name, collider: sets.length ? `${collider}: ${physics}.${type}` : null, sets, rows: [`${key}: ${one.name},`, `${what}: new ${physics}.Body(${list(body)}),`, `${collider}: new ${physics}.${type}(${list([...fields, ...extra])}),`] };
    }

    private bounceOf(e: ts.Expression): string | null {
        const is = this.constants.of(e);
        return typeof is !== "number" ? null : this.given.isConstant(e) ? e.getText() : numbered(is);
    }

    /** What the entity of `one` is called. */
    entityOf(one: Made): string {
        const had = this.entities.get(one);
        if (had) return had;
        const taken = new Set(this.checker.getSymbolsInScope(one.node, ts.SymbolFlags.Value | ts.SymbolFlags.Type).filter(s => s.declarations?.some(d => d.getSourceFile() === one.file)).map(s => s.name));
        let is = `${one.name}Entity`;
        for (let n = 2; taken.has(is); n++) is = `${one.name}Entity${n}`;
        this.entities.set(one, is);
        return is;
    }

    private readonly entities = new Map<Made, string>();

    /** Whether the game has one of `one` itself, and not only of those that extend it. */
    isMade(one: Made): boolean {
        const { line } = this.plans.get(one.node)!;
        return !(ts.getCombinedModifierFlags(one.node) & ts.ModifierFlags.Abstract) && (this.calls.made(one.node).length > 0 || this.gets(one).length > 0 || !line.all.some(o => o.above === one));
    }

    // ---- what the scene lets bump and meet

    /** What kind of body `one` has, so that the match's tell of each other what Phaser's did. */
    private kind(one: Made): Kind {
        const had = this.kinds.get(one);
        if (had) return had;
        const is = this.sorted(one, this.shape(one));
        this.kinds.set(one, is);
        return is;
    }

    private readonly kinds = new Map<Made, Kind>();

    private sorted(one: Made, shape: Shape): Kind {
        const pairs = this.of(one), bumps = pairs.filter(p => p.isBump), isTrigger = this.triggers.has(one.node), isPulled = this.isHeavy && !shape.floats, isOpen = this.pairs.some(p => p.of.some(g => g.isOpen));
        const isStatic = [...lineage(one)].some(o => this.bodied.get(o.node)?.isStatic);
        if (isStatic || shape.immovable) return { type: !isStatic && this.isMoved(one) ? "kinematic" : "static", isTrigger: isTrigger || !pairs.length && !isOpen, isFloating: true };
        const type = bumps.length && !isTrigger || isPulled || !pairs.length && isOpen ? "dynamic" : "kinematic";
        // (What the scene lets bump into nothing goes through everything)
        return { type, isTrigger: isTrigger || !bumps.length && (!pairs.length && !isOpen || type === "dynamic" && !!pairs.length), isFloating: !isPulled };
    }

    /**
     * What bumps into nothing of its kind, or of another's, as the scene names no such two: each has a layer then, and a mask without
     * those that it goes through. A body of the match bumps into each that its mask has.
     */
    private get passes(): ReadonlyMap<Made, { readonly layer: number; readonly mask: string; readonly of: readonly string[] }> {
        if (this.hasPasses) return this.hasPasses;
        const all = this.hasPasses = new Map<Made, { readonly layer: number; readonly mask: string; readonly of: readonly string[] }>(), sides = new Map<string, Made[]>();
        // (Those that the same lines name are one to all others)
        for (const { one } of this.plans.values()) {
            if (!this.isMade(one) || this.kind(one).isTrigger) continue;
            const own = new Set<ts.Node>([...lineage(one)].map(o => o.node)), key = `${this.kind(one).type === "dynamic"} ${this.pairs.flatMap((p, i) => p.isBump ? p.of.flatMap((g, j) => [...g.made].some(m => own.has(m)) ? [`${i}.${j}`] : []) : []).join()}`;
            (sides.get(key) ?? sides.set(key, []).get(key)!).push(one);
        }
        const kinds = [...sides], most = 24; // (There are 32 layers)
        if (kinds.length > most) return all;
        const named = kinds.map(([key]) => new Set(key.split(" ")[1]!.split(",").filter(Boolean))), isOpen = (i: number) => [...named[i]!].some(s => this.pairs[+s.split(".")[0]!]!.of[1 - +s.split(".")[1]!]!.isOpen);
        /** Whether two of them go through each other. Null where it's all one: neither is pushed, or there's only one of it. */
        const passes = kinds.map(([one, made], i) => kinds.map(([two], j) => {
            if (!one.startsWith("true") && !two.startsWith("true") || i === j && made.length === 1 && this.isAlone(made[0]!)) return null;
            return !isOpen(i) && !isOpen(j) && ![...named[i]!].some(s => named[j]!.has(`${s.split(".")[0]}.${1 - +s.split(".")[1]!}`));
        }));
        const layers: number[][] = kinds.flatMap((_, i) => passes[i]!.includes(true) ? [[i]] : []), rest = kinds.flatMap((_, i) => passes[i]!.includes(true) ? [] : [i]);
        const isOne = (of: readonly (readonly number[])[]) => of.every(a => of.every(b => !(a.some(i => b.some(j => passes[i]![j] === true)) && a.some(i => b.some(j => passes[i]![j] === false)))));
        for (let i = 0; i < layers.length; i++) for (let j = i + 1; j < layers.length;) {
            const both = [...layers.slice(0, i), [...layers[i]!, ...layers[j]!], ...layers.slice(i + 1, j), ...layers.slice(j + 1)];
            if (isOne([...both, rest])) layers.splice(0, layers.length, ...both);
            else j++;
        }
        const bit = (i: number) => 2 ** (i + 1);
        for (const [i, kindsOf] of layers.entries()) {
            const through = layers.flatMap((b, j) => kindsOf.some(x => b.some(y => passes[x]![y] === true)) ? [j] : []), mask = through.reduce((sum, j) => sum + bit(j), 0);
            for (const k of kindsOf) for (const one of kinds[k]![1]) all.set(one, { layer: bit(i), mask: `~${mask}`, of: kinds.flatMap(([, made], j) => passes[k]![j] === true ? made.map(m => m.name) : []) });
        }
        return all;
    }

    private hasPasses: Map<Made, { readonly layer: number; readonly mask: string; readonly of: readonly string[] }> | undefined;

    /** Whether the page makes one of it and no more: by one line, which isn't in a loop or a function that one calls. */
    private isAlone(one: Made): boolean {
        const [made, more] = this.calls.made(one.node);
        return !!made && !more && !this.gets(one).length && !ts.findAncestor(made, n => ts.isIterationStatement(n, false) || ts.isArrowFunction(n) || ts.isFunctionExpression(n));
    }

    /** Whether a line of `one`, but for what its constructor does, moves it. */
    private isMoved(one: Made): boolean {
        const look = (n: ts.Node): boolean => {
            if (ts.isPropertyAccessExpression(n) && isThis(n.expression) && /^(?:setPosition|setX|setY|setVelocity[XY]?)$/.test(n.name.text)) return true;
            if (ts.isPropertyAccessExpression(n) && /^(?:x|y)$/.test(n.name.text) && isThis(n.expression)) {
                const by = n.parent;
                if (ts.isBinaryExpression(by) && by.left === n && isSet(by.operatorToken.kind) || ts.isPrefixUnaryExpression(by) || ts.isPostfixUnaryExpression(by)) return true;
            }
            if (ts.isPropertyAssignment(n) && n.name.getText() === "targets" && /^(?:\[\s*)?this\b(?!\s*\.)/.test(n.initializer.getText())) return true;
            return !!ts.forEachChild(n, look);
        };
        return [...lineage(one)].some(o => this.plans.has(o.node) && (this.uses(o).some(u => !this.given.initOf(o).has(u.member) && this.sort(u, false) === "line") || o.node.members.some(m => ts.isConstructorDeclaration(m) || this.given.initOf(o).has(m) ? /\btargets\s*:\s*(?:\[\s*)?this\b(?!\s*\.)/.test(m.getText()) : look(m))));
    }

    /** The pairs that `one` is in, by its own class or one above it. */
    private of(one: Made): readonly Pair[] {
        const own = new Set<ts.Node>([...lineage(one)].map(o => o.node));
        return this.pairs.filter(p => p.of.some(g => [...g.made].some(m => own.has(m))));
    }

    /** Each `physics.add.collider(...)`, `physics.add.overlap(...)` and the like of the page's. */
    private get everyPair(): readonly Pair[] {
        return this.hasEvery ??= ["collider", "overlap", "collide"].flatMap(name => this.called(name).flatMap(call => {
            const [first, second, heard] = call.arguments;
            if (!first) return [];
            const one = this.group(first), two = second && !/^(?:null|undefined)$/.test(second.getText()) ? this.group(second) : one;
            return [{ call, of: [one, two] as const, isBump: name !== "overlap", isHeard: !!heard && !/^(?:null|undefined)$/.test(heard.getText()) }];
        }));
    }

    private hasEvery: readonly Pair[] | undefined;

    /** ...of which one is split. */
    private get pairs(): readonly Pair[] {
        return this.hasPairs ??= this.everyPair.filter(p => p.of.some(g => [...g.made].some(m => this.plans.has(m))));
    }

    private hasPairs: readonly Pair[] | undefined;

    /** The classes that the scene pairs with one of `line`. */
    beside(line: Line): ReadonlySet<ts.Node> {
        if (!this.withs) {
            this.withs = new Map();
            for (const { of: [one, two] } of this.everyPair) for (const [g, other] of [[one, two], [two, one]] as const) for (const m of g.made) {
                const all = this.withs.get(m) ?? this.withs.set(m, new Set()).get(m)!;
                if (!all.has(other)) all.add(other);
            }
        }
        return new Set(line.all.flatMap(one => [...this.withs!.get(one.node) ?? []].flatMap(g => [...g.made])));
    }

    private withs: Map<ts.Node, Set<Group>> | undefined;

    /** What is in `e`: one of the game's objects, a list of them, a group, or a layer of tiles. */
    private group(e: ts.Expression, deep = 6): Group {
        const made = new Set<ts.Node>(), is = { hasTiles: false, hasOthers: false, isOpen: false }, add = (g: Group) => {
            g.made.forEach(m => made.add(m));
            for (const name of ["hasTiles", "hasOthers", "isOpen"] as const) is[name] ||= g[name];
        };
        const type = (t: ts.Type): void => {
            t = this.checker.getNonNullableType(t);
            if (t.isUnion()) return t.types.forEach(type);
            if (this.checker.isArrayType(t)) return this.checker.getTypeArguments(t as ts.TypeReference).forEach(type);
            const symbol = t.getSymbol(), cls = symbol?.declarations?.find(ts.isClassDeclaration), isPages = !!symbol?.declarations?.some(d => d.getSourceFile().isDeclarationFile);
            if (cls && !isPages) made.add(cls);
            else if (symbol && TILES.test(symbol.name)) is.hasTiles = true;
            else if (symbol && isPages) is.hasOthers = true;
            else is.isOpen = true;
        };
        const on = bare(e), held = ts.isCallExpression(on) && /\.getChildren$/.test(on.expression.getText()) ? (bare(on.expression) as ts.PropertyAccessExpression).expression : on;
        if (ts.isArrayLiteralExpression(on)) on.elements.forEach(x => add(this.group(x, deep - 1)));
        else if (!isGroup(this.checker.getTypeAtLocation(held))) type(this.checker.getTypeAtLocation(on));
        else if (!deep) is.isOpen = true;
        else this.held(held, deep, add, () => is.isOpen = true);
        return { made, ...is };
    }

    /** What the lines that name the group `e` put in it. */
    private held(e: ts.Expression, deep: number, add: (g: Group) => void, open: () => void): void {
        e = bare(e);
        if (ts.isCallExpression(e)) {
            const f = this.checker.getResolvedSignature(e)?.declaration, given = e.arguments[0] && bare(e.arguments[0]);
            if (f && !f.getSourceFile().isDeclarationFile) { // this.player.getBullets()
                const backs: ts.Expression[] = [], look = (n: ts.Node): void => { if (ts.isReturnStatement(n) && n.expression) backs.push(n.expression); ts.forEachChild(n, look); };
                if ("body" in f && f.body) look(f.body as ts.Node);
                return backs.length ? backs.forEach(b => this.held(b, deep - 1, add, open)) : open();
            }
            const all = [given, e.arguments[1] && bare(e.arguments[1])], type = all.flatMap(x => x && ts.isObjectLiteralExpression(x) ? [...x.properties] : []).find(p => p.name?.getText() === "classType");
            if (given && ts.isArrayLiteralExpression(given)) add(this.group(given, deep - 1));
            if (type && ts.isPropertyAssignment(type)) {
                const cls = this.checker.getTypeAtLocation(type.initializer).getSymbol()?.declarations?.find(ts.isClassDeclaration);
                const isPages = !cls || cls.getSourceFile().isDeclarationFile;
                add({ made: new Set(isPages ? [] : [cls]), hasTiles: false, hasOthers: isPages, isOpen: false });
            }
            return;
        }
        const name = ts.isPropertyAccessExpression(e) ? e.name : ts.isIdentifier(e) ? e : null, symbol = name && this.checker.getSymbolAtLocation(name);
        if (!symbol) return open();
        let some = false;
        const put = (g: Group) => { some = true; add(g); };
        for (const at of this.calls.named(name.text)) {
            if (this.checker.getSymbolAtLocation(at) !== symbol) continue;
            const of = outer(ts.isPropertyAccessExpression(at.parent) && at.parent.name === at ? at.parent : at), by = of.parent;
            if (ts.isBinaryExpression(by) && by.left === of || ts.isVariableDeclaration(by) && by.name === at || ts.isPropertyDeclaration(by) && by.name === at) {
                const from = ts.isBinaryExpression(by) ? by.right : by.initializer;
                if (from && ts.isCallExpression(bare(from))) this.held(from, deep - 1, put, () => undefined);
            }
            const call = ts.isPropertyAccessExpression(by) && by.expression === of && ts.isCallExpression(by.parent) && by.parent.expression === by ? by.parent : null;
            if (call && /^(?:add|addMultiple)$/.test((by as ts.PropertyAccessExpression).name.text) && call.arguments[0]) put(this.group(call.arguments[0], deep - 1));
            else if (call && /^(?:create|createMultiple)$/.test((by as ts.PropertyAccessExpression).name.text)) put({ made: new Set(), hasTiles: false, hasOthers: true, isOpen: false });
        }
        if (!some) open();
    }

    /** Whether the page's world pulls its bodies. */
    private get isHeavy(): boolean {
        return !!this.gravity;
    }

    /** What its config says: `arcade: { gravity: { y: 300 } }`. Null for none. */
    private get gravity(): { readonly x: number; readonly y: number; readonly at: ts.Node } | null {
        if (this.hasGravity !== undefined) return this.hasGravity;
        for (const at of this.calls.named("gravity")) {
            const p = at.parent, list = ts.isPropertyAssignment(p) && p.name === at && ts.isObjectLiteralExpression(bare(p.initializer)) ? bare(p.initializer) as ts.ObjectLiteralExpression : null, holder = list && p.parent.parent;
            if (!list || !holder || !ts.isPropertyAssignment(holder) || holder.name.getText() !== "arcade") continue;
            const of = (name: string) => {
                const is = list.properties.filter(ts.isPropertyAssignment).find(x => x.name.getText() === name), n = is && this.constants.of(is.initializer);
                return typeof n === "number" ? n : 0;
            }, [x, y] = [of("x"), of("y")];
            if (x || y) return this.hasGravity = { x, y, at: p };
        }
        return this.hasGravity = null;
    }

    private hasGravity: { readonly x: number; readonly y: number; readonly at: ts.Node } | null | undefined;

    /** The classes whose colliders let others through and tell of them: one of each two that the scene only asks whether they meet, or the one that is split. */
    private get triggers(): ReadonlySet<ts.Node> {
        if (this.hasTriggers) return this.hasTriggers;
        const all = this.hasTriggers = new Set<ts.Node>(), asked: (readonly ts.Node[])[] = this.pairs.filter(p => !p.isBump).flatMap(p => [...p.of[0].made].flatMap(one => [...p.of[1].made].map(two => [one, two].filter(n => this.plans.has(n))))).filter(two => two.length);
        const isHard = (n: ts.Node) => this.pairs.some(p => p.isBump && !p.isHeard && p.of.some(g => g.made.has(n))), bumps = (n: ts.Node) => this.pairs.filter(p => p.isBump && p.of.some(g => g.made.has(n))).length;
        for (let left = asked; left.length;) {
            const count = new Map<ts.Node, number>();
            for (const two of left) for (const n of new Set([...two].reverse())) if (!isHard(n)) count.set(n, (count.get(n) ?? 0) + 1);
            const best = [...count].sort(([m, a], [n, b]) => b - a || bumps(m) - bumps(n))[0]?.[0];
            if (!best) break;
            all.add(best);
            left = left.filter(two => !two.includes(best));
        }
        return all;
    }

    private hasTriggers: Set<ts.Node> | undefined;

    /** What is left to do for the scene's own: what it hears goes to the match, and so does its gravity. */
    scenes(): void {
        const all = (g: Group) => [...g.made] as ts.ClassDeclaration[], name = (g: Group) => (all(g).find(m => this.plans.has(m)) ?? all(g).find(m => this.given.isMatchs(m)))?.name?.text;
        for (const { call, of: [one, two], isHeard, isBump } of this.pairs) {
            const [x, y] = [name(one), name(two)], first = x ?? y!, other = x ? two : one, ours = x && y ? x === y ? `another ${x}` : y : null, named = bare(call.arguments[x ? 1 : 0] ?? call);
            /** One of the project's that is still Phaser's. */
            const stays = all(other).map(m => m.name?.text).filter(Boolean)[0], word = ts.isPropertyAccessExpression(named) ? named.name.text : ts.isIdentifier(named) ? named.text : "something";
            const made = [one, two].map(g => all(g).map(m => this.plans.get(m)).find(Boolean)), [p, q] = made, isTrigger = (g: Group) => all(g).some(m => this.triggers.has(m)), isBoth = isTrigger(one) && isTrigger(two);
            // (Two that each bump into something else can't be triggers: they're on layers that don't meet)
            const isDeaf = !isBump && !!p && !!q && (isBoth || !isTrigger(one) && !isTrigger(two) && !!this.passes.get(p.one)?.of.includes(q.one.name));
            if (isDeaf) this.given.say(call, `${x === y ? `No ${x} hears another` : `Neither ${x} nor ${y} hears the other`}, as ${isBoth ? "both are triggers" : "they pass through each other"}. Ask Physics2D.overlap in ${(made.find(of => of!.line.ticks.length) ?? p!)!.one.name}'s update.`);
            // (First what it has to have: one that is still Phaser's is heard of nowhere)
            if (!ours) this.given.say(call, stays ? `${first} ${isBump ? "doesn't bump into" : "can't meet"} ${stays}, which is still Phaser's. Give ${stays} a Physics2D.Body.`
                : other.hasTiles ? `${first} ${isBump ? "bumps into" : "meets"} none of Phaser's tiles. Give the match a Physics2D.TilemapCollider.`
                : other.hasOthers ? `${first} ${isBump ? "bumps into" : "meets"} none of Phaser's pictures. Give those a static Physics2D.Body.`
                : `${first} ${isBump ? "doesn't bump into" : "can't meet"} ${word}, which is still Phaser's. Give the match a collider for it.`);
            else if (isBump && !isHeard) this.given.say(call, `${first} bumps into ${ours} by its own body. Take this line out.`);
            if (!isDeaf && (isHeard || !isBump) && (ours || !stays)) this.given.say(call, `Phaser no longer tells when ${first} meets ${ours ?? (other.hasTiles ? "a tile" : word)}. Hear it in ${first} with @on(Physics2D.Touched).`);
        }
        for (const { one } of this.plans.values()) this.hears(one);
        for (const at of ["setScale", "scale", "scaleX", "scaleY"].flatMap(name => this.calls.named(name))) this.scaled(at);
        const falls = [...this.plans.values()].some(({ one }) => this.isMade(one) && this.kind(one).type === "dynamic" && !this.kind(one).isFloating);
        if (this.gravity && falls) this.given.say(this.gravity.at, `The match has a gravity of its own. Set Physics2D.gravity = new Vec2(${numbered(this.gravity.x)}, ${numbered(this.gravity.y)}) in @on(Events.Started).`);
    }

    /** Lines of `one` that wait for what Phaser's world tells of all bodies: `scene.physics.world.on(TILE_COLLIDE, ...)`. */
    private hears(one: Made): void {
        const look = (n: ts.Node): void => {
            const on = ts.isCallExpression(n) ? bare(n.expression) : null, from = on && ts.isPropertyAccessExpression(on) && /^(?:on|once|addListener)$/.test(on.name.text) ? bare(on.expression) : null;
            if (from && ts.isPropertyAccessExpression(from) && from.name.text === "world") this.given.say(n, `Phaser no longer tells what ${one.name} bumps into. In update, its body.velocity is 0 when something stopped it.`);
            ts.forEachChild(n, look);
        };
        one.node.members.forEach(look);
    }

    /** A line of the match's that scales what has a body: Phaser's goes with its picture. */
    private scaled(at: ts.Identifier): void {
        const on = at.parent, e = ts.isPropertyAccessExpression(on) && on.name === at ? on : null, member = e && ts.findAncestor(e, ts.isClassElement), here = member && this.plans.get(member.parent);
        if (!here || this.given.initOf(here.one).has(member) || !memberDeclaration(this.checker, e)?.getSourceFile().isDeclarationFile) return;
        const by = outer(e).parent, isSets = ts.isCallExpression(by) && by.expression === outer(e) || ts.isBinaryExpression(by) && by.left === outer(e) && isSet(by.operatorToken.kind);
        const of = isSets && this.checker.getNonNullableType(this.checker.getTypeAtLocation(e.expression)), cls = of && (of.isTypeParameter() ? this.checker.getBaseConstraintOfType(of) ?? of : of).getSymbol()?.declarations?.find(d => this.plans.has(d)), one = cls && this.plans.get(cls)!.one;
        if (one) this.given.say(by, `${one.name}'s body doesn't grow with its picture. Set its ${this.shape(one).circle ? "circle's radius" : "box's size"} too.`);
    }

    /** What is said in the class of its body. */
    remark(one: Made): string {
        return `// Its body is in ${this.entityOf(one)}. Boxes bump into each other a little differently than in Phaser.`;
    }

    /** What is said of the entity. */
    says(one: Made): string {
        const through = (this.passes.get(one)?.of ?? []).map(name => name === one.name ? `another ${name}` : name).sort((m, n) => +m.startsWith("another ") - +n.startsWith("another ")), list = through.length > 1 ? `${through.slice(0, -1).join(", ")} and ${through.at(-1)}` : through[0];
        return `/** ${a(one.name)[0]!.toUpperCase()}${a(one.name).slice(1)} with its body.${list ? ` It passes through ${list}, as in Phaser.` : ""} */`;
    }
}

/** `one`, and each class above it. */
function* lineage(one: Made): Generator<Made> {
    const seen = new Set<Made>();
    for (let at: Made | null = one; at && !seen.has(at); at = at.above) {
        seen.add(at);
        yield at;
    }
}

const under = (one: Made, top: Made): boolean => [...lineage(one)].includes(top);

/** Up to four places, as a line has it. */
const numbered = (n: number): string => `${Number(n.toFixed(4))}`;

const isGroup = (type: ts.Type): boolean => /^(?:Group|StaticGroup|PhysicsGroup)$/.test(type.getSymbol()?.name ?? "") && !!type.getSymbol()!.declarations?.some(d => d.getSourceFile().isDeclarationFile);

/** Whether `made` is the Arcade physics' own. `isHolder`: or the project's word for the body that it gives: `body: Phaser.Physics.Arcade.Body;`. */
function isArcade(made: ts.Declaration | undefined, isHolder = false): boolean {
    for (let at: ts.Node | undefined = made; at; at = at.parent) if (ts.isModuleDeclaration(at) && at.name.text === "Arcade") return true;
    return isHolder && !!made && (ts.isPropertyDeclaration(made) && !made.initializer || made.getSourceFile().isDeclarationFile);
}
