// Every way simulated code could get at a field that is this machine's by its type, named or not: each is an error at its
// line, so that none carries what only this machine has into the match
import * as THREE from "three";
import { command, Events, Input, local, MatchEvent, on, onChanged, Simulated, simulate, View, view, type i32 } from "@purrnet/cheetah";

type Tally = { hp: i32; n: i32 };
type Dressed = { hp: i32; mesh: THREE.Mesh }; // expect: PTS0001 includes: The match can't hold mesh, it's this machine's. Remove it from Dressed.

/** A plain class that the match's lists hold keeps to what the match can hold. */
class Slot {
    hp: i32 = 1;
    mesh?: THREE.Mesh; // expect: PTS0001 includes: The match can't hold mesh, it's this machine's. Remove it from Slot.
}
class Worn {
    constructor(public hp: i32, public mesh: THREE.Mesh) {} // expect: PTS0001 includes: The match can't hold mesh, it's this machine's. Remove it from Worn.
}
export class Hit extends MatchEvent {
    by: i32 = 0;
    mesh?: THREE.Mesh; // expect: PTS0001 includes: The match can't hold mesh, it's this machine's. Remove it from Hit.
}
export class Keys extends Input {
    jump = false;
    mesh?: THREE.Mesh; // expect: PTS0001 includes: The match can't hold mesh, it's this machine's. Remove it from Keys.
}

/** The game's own object, still a page's: the match knows it once it's simulated too. */
export class Foe extends THREE.Mesh { hp = 3; }
class Seen { foe?: Foe; } // expect: PTS0001 includes: The match can't hold foe, it's this machine's. Make Foe extend Simulated.

export class Base extends Simulated {
    hp: i32 = 1;
    mesh = new THREE.Mesh();
    pressed: KeyboardEvent | null = null;
}

function seen(from: { mesh: THREE.Mesh }): boolean { return from.mesh.visible; }

export class Ship extends Base {
    n: i32 = 0;
    text = "";
    other: Ship | null = null;
    tally: Tally = { hp: 1, n: 2 };
    slots: Slot[] = [];
    worn: Worn | null = null;
    dressed: Dressed | null = null;
    seenLast: Seen | null = null;
    foe: Foe | null = null;
    foes: Foe[] = [];
    @local shownFoe: Foe | null = null;

    // By its name
    @simulate reads() { this.n = this.mesh.visible ? 1 : 0; } // expect: PTS0002 includes: reads can't use mesh, it's this machine's. Use it in a @view.
    @simulate sets() { this.mesh = new THREE.Mesh(); } // expect: PTS0002 includes: sets can't use mesh, it's this machine's. Use it in a @view.
    @simulate empty() { if (!this.mesh) this.n = 1; } // expect: PTS0002 includes: empty can't use mesh, it's this machine's. Use it in a @view.
    @simulate ofAnother() { if (this.other) this.n = this.other.mesh.visible ? 1 : 0; } // expect: PTS0002 includes: ofAnother can't use mesh, it's this machine's. Use it in a @view.
    @simulate mayBe() { this.n = this.other?.mesh?.visible ? 1 : 0; } // expect: PTS0002 includes: mayBe can't use mesh, it's this machine's. Use it in a @view.
    @simulate same() { if (this.other && this.mesh === this.other.mesh) this.n = 1; } // expect: PTS0002 includes: same can't use mesh, it's this machine's. Use it in a @view.
    @simulate says() { this.text = `${this.mesh}`; } // expect: PTS0002 includes: says can't use mesh, it's this machine's. Use it in a @view.
    @simulate presses() { if (this.pressed !== null) this.n = 1; } // expect: PTS0002 includes: presses can't use pressed, it's this machine's. Send it in the player's Input.
    @on(Events.Spawned) made() { const mesh = this.mesh; } // expect: PTS0002 includes: made can't use mesh, it's this machine's. Use it in a @view.
    @simulate takesApart() { const { mesh, hp } = this; this.n = hp; } // expect: PTS0002 includes: takesApart can't use mesh, it's this machine's. Use it in a @view.
    @simulate takesApartUnder() { const { mesh: { visible } } = this; this.n = 1; } // expect: PTS0002 includes: takesApartUnder can't use mesh, it's this machine's. Use it in a @view.
    @simulate lists() { const all = [this.mesh]; this.n = all.length; } // expect: PTS0002 includes: lists can't use mesh, it's this machine's. Use it in a @view.

    // One of the game's own
    @simulate chases() { if (this.foe && this.foe.hp > 1) this.n = 1; } // expect: PTS0002 includes: chases can't use foe, it's this machine's. Make Foe extend Simulated.
    @simulate chasesMore() {
        this.n = 2;
        if (this.foe !== null) this.n = this.foe.hp; // expect: PTS0002 includes: chasesMore can't use foe, it's this machine's. Make Foe extend Simulated.
    }
    @simulate chasesAll() { for (const foe of this.foes) this.n += 1; } // expect: PTS0002 includes: chasesAll can't use foes, it's this machine's. Make Foe extend Simulated.
    @simulate chasesShown() { if (this.shownFoe) this.n = 1; } // expect: PTS0002 includes: Ship.shownFoe is @local. Read it in a @view method.
    @simulate givenFoe() { Ship.spawn({ foe: new Foe() }); } // expect: PTS0002 includes: spawn can't set foe, it's this machine's. Make Foe extend Simulated.

    // With the whole object
    @simulate spreads() { this.tally = { ...this }; } // expect: PTS0001 includes: Expected a Tally, got a Ship
    @simulate spreadsAlone() { const all = { ...this }; this.n = all.hp; } // expect: PTS0001 includes: The match can't spread this here. Write each field as field: value.
    @simulate assigns() { Object.assign(this.tally, this); } // expect: PTS0003 includes: Object belongs to the page
    @simulate assignsTo() { Object.assign(this, { hp: 3 }); } // expect: PTS0003 includes: Object belongs to the page
    @simulate keys() { this.n = Object.keys(this).length; } // expect: PTS0003 includes: Object.keys needs a constant object here. Use a Map for one that changes.
    @simulate values() { for (const value of Object.values(this)) this.n += 1; } // expect: PTS0003 includes: Object.values needs a constant object here. Use a Map for one that changes.
    @simulate forIn() { for (const key in this) this.n += 1; } // expect: PTS0002 includes: for ... in isn't supported. Use for ... of or a counted for.
    @simulate json() { this.text = JSON.stringify(this); } // expect: PTS0003 includes: JSON belongs to the page
    @simulate rest() { const { hp, ...rest } = this; this.n = hp; } // expect: PTS0002 includes: Destructuring isn't supported here. Declare each variable.
    @simulate has() { if ("mesh" in this) this.n = 1; } // expect: PTS0002 includes: in isn't supported in simulated code
    @simulate typed() { const all: Dressed = this; this.n = all.hp; } // expect: PTS0001 includes: Expected a Dressed, got a Ship

    // By a name that is worked out
    @simulate byName() { const key = "mesh" as const; if (this[key]) this.n = 1; } // expect: PTS0002 includes: a Ship can't be indexed. [i] only works on lists.
    @simulate byText() { if (this["mesh"]) this.n = 1; } // expect: PTS0002 includes: a Ship can't be indexed. [i] only works on lists.

    // Through what it calls
    @simulate hands() { if (seen(this)) this.n = 1; } // expect: PTS0003 includes: seen takes Mesh, which belongs to the page. Call it in View(() => ...).
    @simulate handsIt() { this.takes(this.mesh); }
    takes(mesh: THREE.Mesh) { this.n += 1; } // expect: PTS0001 includes: THREE.Mesh isn't supported in simulated code
    @simulate helped() { this.n = this.help(); } // expect: PTS0007 includes: Simulated code can't call help
    help(): i32 { return this.mesh.visible ? 1 : 0; }

    // Into the match, or out to another machine
    @simulate given() { Ship.spawn({ mesh: new THREE.Mesh() }); } // expect: PTS0002 includes: spawn can't set mesh, it's this machine's. Set it in sim.models(Ship, ...).
    @onChanged("mesh") changed() { this.n = 1; } // expect: PTS0004 includes: @onChanged can't watch mesh, it's this machine's. Watch a field of the match.
    @command put(mesh: THREE.Mesh) { this.n = 1; } // expect: PTS0001 includes: THREE.Mesh isn't supported in simulated code

    // ...and what is right beside them: this machine's own code has it
    @simulate shows() { View(() => { this.mesh.visible = false; }); }
    @simulate sameShip() { if (this.other === this) this.n = 1; }
    @view show() { this.mesh.visible = this.help() > 0; }
    @on(Events.Shown) @local shown() { this.mesh = new THREE.Mesh(); }
    @on(Hit) @local flash() { this.mesh.visible = true; }
}
