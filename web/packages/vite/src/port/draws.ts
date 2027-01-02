// What only draws: the lines of the page's objects that show something and give nothing back, by the object that has them. Only these
// are put in a View for a developer, so a line that isn't here stays and is said. Where a mesh or a sprite is may be where the thing
// is in the match, so its place, its turn and its size are none of them, but for a part of another (`this.mesh.add(this.wheel)`).

import ts from "@typescript/typescript6";

/** What a line changes of an object of the page's. */
export interface Drawn {
    /** What is read of the object where the line starts: `this.mesh` of `this.mesh.material.color.set(1)`. */
    readonly root: ts.Expression;
    /** What is named of it first: `material`. Null for the object itself: `this.pop()`. */
    readonly first: string | null;
    /** What else has another value after it, by the object's own names. */
    readonly sets: readonly string[];
    /** A sound or a shake, which nobody reads back. */
    readonly once: boolean;
    /** It moves, turns or sizes the object. */
    readonly moves: boolean;
    /** What it sets stays so until a line sets it again: a tint, and no animation that plays. */
    readonly lasts: boolean;
    /** What the line hands over. */
    readonly given: readonly ts.Expression[];
}

interface Listed {
    /** The engine's or the browser's package. */
    readonly from: RegExp;
    /** The class it's on, or one above it. */
    readonly on: RegExp;
    /** Fields that a line sets, or a field of which it sets or calls something: `style.width = "3px"`. */
    readonly set?: RegExp;
    readonly call?: RegExp;
    /** ...that give another thing to draw with: `mixer.clipAction(walk).play()`. */
    readonly gives?: RegExp;
    readonly sets?: readonly string[];
    readonly once?: true;
    readonly moves?: true;
    /** ...that plays: what it shows is another a moment later. */
    readonly plays?: true;
    /** ...where it's a tween that changes only how things look. */
    readonly tweens?: true;
}

/** Where something is, in what a tween changes. */
export const TWEENS = /^(?:x|y|z|angle|rotation|scale|scaleX|scaleY)$/;

/** What a tween changes of its targets, and how: the names in what `add` is `given`. One that isn't written there is an `x`. */
export function tweensOf(given: ts.Expression | undefined): readonly string[] {
    const all: string[] = [], look = (o: ts.Expression | undefined): void => {
        o = o && AWAY(o);
        if (!o || !ts.isObjectLiteralExpression(o)) return void all.push("x");
        for (const p of o.properties) {
            all.push(p.name?.getText() ?? "x");
            if (p.name?.getText() === "props") look(ts.isPropertyAssignment(p) ? p.initializer : undefined);
        }
    };
    look(given);
    return all;
}

const DOM = /[\\/]lib\.dom[^\\/]*\.d\.ts$/, THREE = /[\\/]three[\\/]/, PHASER = /[\\/]phaser[\\/]/i, PIXI = /[\\/]@?pixi(?:\.js)?[\\/]/, HOWLER = /[\\/]howler[\\/]/, PAGES = [DOM, THREE, PHASER, PIXI, HOWLER];
const POSE = ["position", "rotation", "quaternion", "scale", "matrix", "matrixWorld"], PLACE = ["x", "y", "z", "scale", "scaleX", "scaleY", "displayWidth", "displayHeight", "width", "height", "rotation", "angle", "body", "position"];
const TEXT = ["textContent", "innerText", "innerHTML"], LOOK = ["frame", "texture", "anims"];

const LIST: readonly Listed[] = [
    { from: DOM, on: /^Console$/, call: /^(?:log|info|debug|warn|error)$/, once: true },
    { from: DOM, on: /^HTMLMediaElement$/, set: /^(?:currentTime|volume|muted|playbackRate|loop)$/, call: /^(?:play|pause|load)$/, sets: ["paused", "ended", "currentTime"], once: true },
    { from: DOM, on: /^Node$/, set: /^textContent$/, call: /^(?:appendChild|removeChild)$/, sets: TEXT },
    { from: DOM, on: /^Element$/, set: /^(?:innerHTML|className)$/, call: /^(?:append|prepend|replaceChildren|remove|insertAdjacentHTML|animate)$/, sets: TEXT },
    { from: DOM, on: /^Element$/, set: /^classList$/, gives: /^querySelector$/ },
    { from: DOM, on: /^HTMLElement$/, set: /^(?:innerText|hidden|title)$/, sets: TEXT },
    { from: DOM, on: /^(?:HTMLElement|ElementCSSInlineStyle|SVGElement)$/, set: /^style$/ },
    { from: DOM, on: /^HTMLImageElement$/, set: /^(?:src|alt)$/ },
    { from: DOM, on: /^Document$/, set: /^title$/, gives: /^(?:getElementById|querySelector)$/ },
    { from: THREE, on: /^Object3D$/, set: /^(?:visible|castShadow|receiveShadow|renderOrder)$/ },
    { from: THREE, on: /^Object3D$/, set: /^(?:position|rotation|quaternion|scale)$/, call: /^(?:lookAt|rotate[XYZ]|rotateOnAxis|translate[XYZ])$/, sets: POSE, moves: true },
    { from: THREE, on: /^Material$/, set: /^(?:color|emissive|emissiveIntensity|opacity|transparent|wireframe|map|emissiveMap|roughness|metalness|needsUpdate|uniforms)$/ },
    { from: THREE, on: /^(?:Mesh|Points|Line|Sprite)$/, set: /^material$/ },
    { from: THREE, on: /^(?:Texture|BufferAttribute)$/, set: /^needsUpdate$/ },
    { from: THREE, on: /^Light$/, set: /^(?:color|intensity|distance|angle|decay|penumbra|groundColor)$/ },
    { from: THREE, on: /^AnimationMixer$/, call: /^(?:update|setTime|stopAllAction)$/, gives: /^clipAction$/, sets: ["time"], plays: true },
    { from: THREE, on: /^AnimationAction$/, set: /^(?:paused|timeScale|weight|time|clampWhenFinished|enabled|loop)$/,
        call: /^(?:play|stop|reset|fadeIn|fadeOut|crossFadeTo|crossFadeFrom|setLoop|setEffectiveTimeScale|setEffectiveWeight|setDuration|halt|warp)$/, sets: ["paused", "weight", "time", "timeScale", "enabled"], plays: true },
    { from: THREE, on: /^Audio$/, call: /^(?:play|stop|pause|setVolume|setPlaybackRate|setLoop)$/, sets: ["isPlaying"], once: true },
    { from: PHASER, on: /^GameObject$/, set: /^(?:alpha|alpha\w+)$/, call: /^(?:setAlpha|clearAlpha)$/, sets: ["alpha"] },
    { from: PHASER, on: /^GameObject$/, set: /^(?:tint|tint\w+)$/, call: /^(?:setTint|setTintFill|clearTint)$/, sets: ["tint", "isTinted"] },
    { from: PHASER, on: /^GameObject$/, set: /^visible$/, call: /^setVisible$/, sets: ["visible"] },
    { from: PHASER, on: /^GameObject$/, set: /^(?:flipX|flipY)$/, call: /^setFlip[XY]?$/, sets: ["flipX", "flipY"] },
    { from: PHASER, on: /^GameObject$/, set: /^depth$/, call: /^setDepth$/, sets: ["depth"] },
    { from: PHASER, on: /^GameObject$/, call: /^(?:setBlendMode|setStrokeStyle|setFillStyle)$/, sets: ["blendMode"] },
    { from: PHASER, on: /^(?:Text|BitmapText)$/, set: /^text$/, call: /^(?:setText|setStyle|setColor|setFill|setFontSize|setFont|setStroke|setShadow)$/, sets: ["text"] },
    { from: PHASER, on: /^Graphics$/, call: /^(?:clear|lineStyle|fillStyle|lineGradientStyle|fillGradientStyle|beginPath|closePath|moveTo|lineTo|arc|slice|lineBetween|(?:fill|stroke)(?:Path|Rect|RoundedRect|Circle|Ellipse|Triangle|Points|Shape|RectShape|CircleShape|LineShape)?|fillPoint)$/ },
    { from: PHASER, on: /^GameObject$/, call: /^(?:play|playReverse|setFrame|setTexture)$/, sets: LOOK },
    { from: PHASER, on: /^AnimationState$/, set: /^timeScale$/, call: /^(?:play|playReverse|chain|pause|resume|stop|restart)$/, sets: ["isPlaying", "currentAnim", "currentFrame"], plays: true },
    { from: PHASER, on: /^GameObject$/, set: /^(?:x|y|z|scale|scaleX|scaleY|rotation|angle|displayWidth|displayHeight)$/, call: /^(?:setPosition|setX|setY|setScale|setRotation|setAngle|setDisplaySize)$/, sets: PLACE, moves: true },
    { from: PHASER, on: /^(?:BaseSoundManager|BaseSound)$/, call: /^(?:play|playAudioSprite|stop|stopAll|stopByKey|pause|pauseAll|resume|resumeAll|setVolume|setRate|setDetune)$/, sets: ["isPlaying", "isPaused"], once: true },
    { from: PHASER, on: /^Camera$/, call: /^(?:shake|flash|fade|fadeIn|fadeOut)$/, once: true },
    { from: PHASER, on: /^TweenManager$/, call: /^add$/, tweens: true, once: true },
    { from: PHASER, on: /^ParticleEmitter$/, call: /^(?:explode|start|stop|flow|emitParticle|emitParticleAt)$/, sets: ["emitting"], once: true },
    { from: PIXI, on: /^Container$/, set: /^(?:alpha|tint|visible|zIndex)$/ },
    { from: PIXI, on: /^(?:Text|BitmapText|HTMLText|AbstractText)$/, set: /^(?:text|style)$/ },
    { from: PIXI, on: /^Sprite$/, set: /^texture$/, sets: LOOK },
    { from: PIXI, on: /^AnimatedSprite$/, set: /^(?:animationSpeed|loop)$/, call: /^(?:play|stop|gotoAndPlay|gotoAndStop)$/, sets: ["playing", "currentFrame", "texture"], plays: true },
    { from: PIXI, on: /^Container$/, set: /^(?:x|y|position|scale|rotation|angle|width|height)$/, sets: PLACE, moves: true },
    { from: HOWLER, on: /^(?:Howl|HowlerGlobal)$/, call: /^(?:play|stop|pause|volume|fade|rate|mute|seek)$/, sets: ["playing"], once: true },
];

const AWAY = (e: ts.Expression): ts.Expression => {
    while (ts.isParenthesizedExpression(e) || ts.isNonNullExpression(e) || ts.isAsExpression(e) || ts.isSatisfiesExpression(e)) e = e.expression;
    return e;
};

/** `e` without what only its type says: `(this.mesh.material as MeshBasicMaterial)`. */
export const bare = AWAY;

export class Draws {
    private readonly above = new Map<ts.Symbol, readonly ts.Symbol[]>();

    constructor(private readonly checker: ts.TypeChecker) {}

    /** What `e`, a line by itself, draws. Null where it's none of these. */
    of(e: ts.Expression): Drawn | null {
        e = AWAY(e);
        if (ts.isVoidExpression(e)) return this.of(e.expression);
        if (ts.isBinaryExpression(e) && e.operatorToken.kind >= ts.SyntaxKind.FirstAssignment && e.operatorToken.kind <= ts.SyntaxKind.LastAssignment) {
            const to = AWAY(e.left);
            return ts.isPropertyAccessExpression(to) ? this.changed(to, [e.right], false) : null;
        }
        if (!ts.isCallExpression(e)) return null;
        const on = AWAY(e.expression);
        if (!ts.isPropertyAccessExpression(on)) return null;
        // void audio.play().catch(() => {});
        if (on.name.text === "catch" && ts.isCallExpression(AWAY(on.expression)) && e.arguments.length === 1 && isNothing(e.arguments[0]!)) return this.of(on.expression);
        return this.changed(on, e.arguments, true);
    }

    /** What the line that sets `to`, or calls it, draws: by the first name on the way there that is listed. */
    private changed(to: ts.PropertyAccessExpression, given: readonly ts.Expression[], isCall: boolean): Drawn | null {
        const way: ts.PropertyAccessExpression[] = [], handed = [...given];
        let root: ts.Expression = to;
        for (;;) {
            root = AWAY(root);
            if (ts.isCallExpression(root)) { // this.bar.setAlpha(1).setTint(2), mixer.clipAction(walk).play()
                const on = AWAY(root.expression);
                if (!ts.isPropertyAccessExpression(on)) break;
                const own = this.listed(on), before = own?.gives?.test(on.name.text) ? null : this.of(root);
                if (!own?.gives?.test(on.name.text) && !before) break;
                handed.push(...root.arguments);
                if (before) {
                    const last = way[0] && this.listed(way[0]), sets = last && way.length === 1 && isCall && last.call?.test(to.name.text) ? [...before.sets, ...last.sets ?? []] : null;
                    return sets && { ...before, sets, once: before.once && !!last!.once, moves: before.moves || !!last!.moves, lasts: before.lasts || isLasting(last!, to.name.text), given: handed };
                }
                root = on.expression;
                continue;
            }
            if (!ts.isPropertyAccessExpression(root) || this.isHeld(root)) break;
            way.unshift(root);
            root = root.expression;
        }
        const at = way.findIndex(link => {
            const own = this.listed(link), isLast = link === to;
            return own && (isLast && isCall ? own.call : own.set)?.test(link.name.text);
        }), own = way[at] && this.listed(way[at]!);
        if (!own || own.tweens && tweensOf(given[0]).some(n => TWEENS.test(n))) return null;
        const first = AWAY(way[0]!) as ts.PropertyAccessExpression, called = ts.isCallExpression(AWAY(first.expression));
        return { root, first: called ? null : first.name.text, sets: [...own.sets ?? [], way[at]!.name.text], once: !!own.once, moves: !!own.moves, lasts: isLasting(own, way[at]!.name.text), given: handed };
    }

    /** What is listed of `link.name` for the class of `link`'s object. */
    private listed(link: ts.PropertyAccessExpression): Listed | undefined {
        const type = this.checker.getNonNullableType(this.checker.getTypeAtLocation(link.expression)), { text } = link.name;
        const has = LIST.filter(l => l.set?.test(text) || l.call?.test(text) || l.gives?.test(text));
        return has.length ? has.find(l => (type.isUnion() ? type.types : [type]).every(t => this.names(t).some(s => l.on.test(s.name) && isFrom(s, l.from)))) : undefined;
    }

    /** The class of `type`, and all that it extends. */
    private names(type: ts.Type): readonly ts.Symbol[] {
        const own = type.getSymbol();
        if (!own) return [];
        const had = this.above.get(own);
        if (had) return had;
        this.above.set(own, [own]);
        const up = (type.getBaseTypes() ?? (type as Partial<ts.TypeReference>).target?.getBaseTypes() ?? []).flatMap(t => [...this.names(t)]), all = [own, ...up];
        this.above.set(own, all);
        return all;
    }

    /** Whether `at` is a field of one of the project's own classes: where an object of the page's is kept. */
    private isHeld(at: ts.PropertyAccessExpression): boolean {
        const made = this.checker.getSymbolAtLocation(at.name)?.valueDeclaration;
        return !!made && !made.getSourceFile().isDeclarationFile && (ts.isPropertyDeclaration(made) || ts.isParameter(made) || ts.isPropertySignature(made) || ts.isGetAccessor(made));
    }

    /** Whether `type` is one of the page's: of the browser or an engine, a class of the project's that extends one, or a list of those. */
    isPages(type: ts.Type): boolean {
        type = this.checker.getNonNullableType(type);
        if (type.isUnion()) return type.types.every(t => this.isPages(t));
        if (this.checker.isArrayType(type)) return this.checker.getTypeArguments(type as ts.TypeReference).every(t => this.isPages(t));
        return this.names(type).some(s => PAGES.some(from => isFrom(s, from)));
    }
}

/** Whether a frame shows `type` between two ticks: a number with a fraction, what is made of those, and not a list. A View copies it where the line is, and a method that the View calls reads the frame's. */
export function isBlended(checker: ts.TypeChecker, type: ts.Type, deep = 2): boolean {
    type = checker.getNonNullableType(type);
    const name = type.aliasSymbol?.name ?? type.getSymbol()?.name ?? "";
    if (/^(?:i8|i16|i32|i64|u8|u16|u32|u64|PlayerID)$/.test(name)) return false;
    if (/^(?:f32|f64|Vec[234]|Quat|Color)$/.test(name) || type.flags & ts.TypeFlags.Number) return true;
    return deep > 0 && !!(type.flags & ts.TypeFlags.Object) && !checker.isArrayType(type) && !!type.getSymbol()?.declarations?.some(d => !d.getSourceFile().isDeclarationFile && (ts.isInterfaceDeclaration(d) || ts.isTypeLiteralNode(d) || ts.isClassDeclaration(d)))
        && type.getProperties().some(p => !!p.valueDeclaration && !ts.isMethodDeclaration(p.valueDeclaration) && isBlended(checker, checker.getTypeOfSymbol(p), deep - 1));
}

const isLasting = (own: Listed, name: string): boolean => !own.once && !own.plays && !/^(?:play|playReverse|animate)$/.test(name);

const isFrom = (s: ts.Symbol, from: RegExp): boolean => !!s.declarations?.some(d => from.test(d.getSourceFile().fileName));

/** `() => {}` */
const isNothing = (e: ts.Expression): boolean => (ts.isArrowFunction(e) || ts.isFunctionExpression(e)) && ts.isBlock(e.body) && !e.body.statements.length;
