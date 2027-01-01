// Where a helper method's error is: at the line where the match's work and the page's meet, and once.
// (A message says the line of what it is about: count them again where one is put in above.)
import * as THREE from "three";
import { BehaviorStatus, BehaviorTree, command, local, on, Events, simulate, Simulated, view, View, type i32, type Sender } from "@purrnet/cheetah";
import { heal } from "./page.js";

const scene = new THREE.Scene();

export class Hero extends Simulated {
    hp: i32 = 100;
    @local glow = 0;

    // Both, called or not: at the page's line
    hurt(by: i32) {
        this.hp -= by;
        document.title = "hurt"; // expect: PTS0003 includes: hurt uses document, which belongs to the page, and it also changes hp (game.ts:15). Put the page's part in View(() => ...), or in a method of its own.
    }
    uncalled() {
        this.glow = 1; // expect: PTS0003 includes: uncalled uses glow, a @local field, which belongs to the page, and it also changes hp (game.ts:20)
        this.hp = 0;
    }
    through() {
        this.heal();
        this.flash(); // expect: PTS0003 includes: through calls flash, which uses glow, a @local field
    }

    heal() { this.hp += 1; }
    healTwice() { this.heal(); this.heal(); }

    // The page's alone
    flash() { this.glow = 1; }
    show() { this.flash(); }
    add(mesh: THREE.Mesh) { scene.add(mesh); }
    width(): i32 { return Math.trunc(window.innerWidth); }
    doubled(): number { return parseFloat("2") * this.hp; }

    // The match's code calls the page's helper: at the call
    @simulate tick() {
        this.hurt(1);
        this.flash(); // expect: PTS0007 includes: Simulated code can't call flash: it uses glow, a @local field (game.ts:31), which belongs to the page. Write View(() => this.flash()), or mark flash @viewCall.
        this.show(); // expect: PTS0007 includes: can't call show: it calls flash, which uses glow, a @local field (game.ts:31)
        this.hp = this.width(); // expect: PTS0007 includes: it uses window (game.ts:34), which belongs to the page. Read it on the page and send it in the player's Input or a @command.
        if (this.doubled() > 1) this.hp = 1; // expect: PTS0007 includes: it uses parseFloat (game.ts:35). Write what it needs as a method or a static method of a Simulated class.
        for (const other of Hero.findAll()) other.flash(); // expect: PTS0007 includes: Write View(() => other.flash())
        this.chain();
        View(() => this.heal()); // expect: PTS0007 includes: View(() => ...) can't call heal: it changes hp (game.ts:27), which only the match can. Call it before View().
        View(() => this.healTwice()); // expect: PTS0007 includes: can't call healTwice
    }
    @on(Events.Spawned) spawned() { this.flash(); } // expect: PTS0007
    @command ask(sender?: Sender) { this.show(); } // expect: PTS0007

    // A chain: where the two sides meet
    chain() {
        this.hp++;
        this.chained();
    }
    chained() {
        this.hp++;
        this.flash(); // expect: PTS0003 includes: chained calls flash
    }

    // The page calls the match's helper, or names it: there
    @view draw() {
        this.heal(); // expect: PTS0007 includes: draw, which runs on the page, can't call heal: it changes hp (game.ts:27), which only the match can. Call it in a @simulate, @on or @command method.
        this.press();
        window.onclick = this.heal; // expect: PTS0007 includes: draw, which runs on the page, can't use heal
    }
    press() {
        document.title = "pressed";
        this.healTwice(); // expect: PTS0007 includes: press, which uses document (game.ts:69), can't call healTwice
    }
    @on(Events.Shown) @local shown() { this.heal(); } // expect: PTS0007 includes: shown, which runs on the page
    wire(button: HTMLButtonElement) {
        button.onclick = this.heal; // expect: PTS0007 includes: wire, which takes HTMLButtonElement (game.ts:73), can't use heal
    }

    // The page's own writes stay an error where they are
    @view write() { this.hp = 1; } // expect: PTS0009
}

/** A subclass's override is the page's: the call may run it. */
export class Base extends Simulated {
    n: i32 = 0;
    @local seen = 0;
    react() { this.n++; }
    @simulate tick() { this.react(); } // expect: PTS0007 includes: can't call react
}
export class Under extends Base {
    override react() { this.seen = 1; }
}

export class Walker extends Simulated {
    @local steps = 0;
    static readonly mind: BehaviorTree<Walker> = BehaviorTree.selector<Walker>(w => w.think()); // expect: PTS0007 includes: can't call think: it uses steps, a @local field (game.ts:95), which belongs to the page. Call it in View(() => ...) from a method the match runs.
    think(): BehaviorStatus { this.steps++; return BehaviorStatus.Success; }
    @simulate tick() { Walker.mind.run(this); }
}

export const onHeal = heal;

// `...more` is a list here, so what calls a method as it's written can't give it one
export class Crier extends Simulated {
    n: i32 = 0;
    @command say(...words: string[]) { this.n = words.length; } // expect: PTS0002 includes: say can't take ...words. Give it a list.
    pair(...at: [i32, i32]) { this.n = at.length; } // expect: PTS0002 includes: pair can't take ...at. Give it a list.
    each(...all: i32[]) { this.n = all.length; } // expect: PTS0002 includes: each can't take ...all. Give it a list.
    @simulate tick() { this.pair(1, 2); this.each(1, 2); }
}
export class Louder extends Crier {
    each(first: i32, ...all: i32[]) { this.n = first + all.length; } // expect: PTS0002 includes: each can't take ...all. Give it a list.
}
