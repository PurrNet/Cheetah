// Another entity used with no test of it, each a method, and tested in each way simulated TypeScript has.
// expected.untested is what purrc says of them: the first untested use of each in a method.
import { Audience, Events, MatchEvent, Physics3D, Quat, Simulated, Vec3, Visibility, defineEntity, on, simulate, type f32, type i32 } from "@purrnet/cheetah";

export class Seen extends MatchEvent {}

export class Health extends Simulated {
    next: Health | null = null;
    hp: f32 = 100;
    shut: boolean = false;

    hurt(by: f32) {
        this.hp -= by;
    }

    heal(by: f32) {
        this.hp += by;
    }

    look() {
        this.send(Seen, {});
    }

    lives(): boolean {
        return this.hp > 0;
    }
}

export class Boss extends Health {
    override heal(by: f32) {
        this.hp += by * 2;
    }
}

export class Shell extends Simulated {
    shut: boolean = false;
}

export const Crate = defineEntity({ shell: Shell, body: new Physics3D.Body(), box: new Physics3D.BoxCollider() });

export class Seeker extends Simulated {
    target: Health | null = null;
    spare: Health | null = null;
    all: Health[] = [];
    read: f32 = 0;
    facing: Quat = Quat.identity;
    sees: boolean = false;

    @on(Events.Started) static start() {
        Health.spawn({ position: Vec3.zero });
        Boss.spawn({ position: Vec3.zero });
        Seeker.spawn({ position: Vec3.up });
        Crate.spawn({ position: Vec3.right });
    }

    @simulate reads() { this.read = this.target!.hp; }
    @simulate changes() {
        this.target!.hp -= 1;
        this.spare!.hp = 3;
    }
    @simulate calls() { this.target!.hurt(1); }
    @simulate asks() { if (this.target!.lives()) this.read = 1; }
    @simulate chain() { this.read = this.target!.next!.hp; }
    @simulate elements() {
        for (const each of this.all) this.read += each.hp;
        for (let i: i32 = 0; i < this.all.length; i++) this.read += this.all[i]!.hp;
    }
    @simulate places() { this.read = this.target!.position.x; }
    @simulate turns() { this.facing = this.target!.rotation; }
    @simulate moves() { this.target!.position = new Vec3(1, 2, 3); }
    @simulate kept() {
        const now = this.target!;
        this.read = now.hp;
    }
    @simulate gives() { this.read = this.worth(); }
    @simulate compared() { if (this.target?.hp === 0) this.read = 1; }
    @simulate destroys() { this.target!.destroy(); }
    @simulate hangs() {
        this.target!.setParent(this);
        this.setParent(this.spare!);
    }
    @simulate hides() {
        Visibility.setGroup(this.target!, Visibility.createGroup(Audience.none));
        Visibility.setComponent(this.spare!, Health, Audience.none);
    }
    @simulate shows() { Visibility.resetComponent(this.target!, Health); }

    @simulate tested() {
        if (this.target !== null) this.read = this.target.hp;
        if (this.spare != null) this.spare.hurt(1);
    }
    @simulate returns() {
        if (this.target === null) return;
        this.read = this.target.hp;
        if (this.target.lives()) this.target.hurt(1);
    }
    @simulate returnsEither() {
        if (this.target === null || this.spare === null) return;
        this.read = this.target.hp + this.spare.hp;
    }
    @simulate and() {
        if (this.target !== null && this.target.hp > 0) this.target.hp -= 1;
        if (this.target !== null && this.target.next !== null) this.read = this.target.next.hp;
    }
    @simulate either() { this.read = this.target !== null ? this.target.hp : 0; }
    // `?.` is a test itself, false where it's a condition's
    @simulate optional() {
        this.target?.hurt(1);
        this.target?.look();
        this.target?.heal(1);
        if (this.target?.lives()) this.read = 1;
        if (!this.target?.shut) this.read = 2;
        if (this.target?.next?.lives() && this.spare?.shut) this.read = 3;
        if (this.target?.next != null) this.read = this.target.next.hp;
        const next = this.target?.next;
        if (next != null) next.heal(1);
    }
    @simulate alives() {
        if (!this.target?.alive) return;
        this.target.hp -= 1;
        if (this.spare?.alive) this.spare.hurt(1);
    }
    @simulate held() {
        const now = this.target;
        if (now === null) return;
        now.hp -= 1;
        const has = this.spare !== null;
        if (has) this.read = this.spare!.hp;
    }
    @simulate narrows() {
        const above = this.parent;
        if (above instanceof Health) above.hurt(1);
    }
    @simulate loops() {
        for (const each of this.all) {
            if (each === null) continue;
            this.read += each.hp;
        }
    }
    @simulate walks() {
        let at = this.target;
        while (at !== null) {
            this.read += at.hp;
            at = at.next;
        }
    }
    @simulate finds() {
        let best: Health | null = null;
        for (const each of Health.findAll()) if (best === null || each.hp < best.hp) best = each;
        if (best !== null) best.hurt(1);
    }
    @simulate helped() { if (this.hasTarget()) this.read = this.target!.hp; }
    @simulate testedPlaces() {
        if (this.target === null) return;
        this.target.position = this.target.position.add(Vec3.up);
        this.facing = this.target.rotation;
        if (this.target.parent === null) this.target.setParent(this);
    }
    @simulate testedChanges() {
        this.target?.destroy();
        this.spare?.setParent(this);
        this.spare?.removeOwnership();
        // (`null` is a parent to give, no parent)
        this.setParent(this.target);
        Health.spawn({ position: Vec3.zero, parent: this.spare });
        if (this.spare === null) return;
        this.setParent(this.spare);
        Visibility.setComponent(this.spare, Health, Audience.none);
        Visibility.resetComponent(this.spare, Health);
        this.spare.destroy();
    }
    @simulate looks() { this.sees = this.target !== null; }
    @simulate acts() { if (this.sees) this.read = this.target!.hp; }
    @simulate filters() {
        const there = this.all.filter(each => each !== null && each.hp > 0);
        for (const each of there) this.read += each.hp;
    }
    @simulate crates() {
        for (const crate of Crate.findAll()) crate.body.velocity = Vec3.up;
    }
    @on(Seen) seen() { this.read = 0; }
    @on(Physics3D.Touched) struck(hit: Physics3D.Touched) {
        if (hit.other instanceof Health) hit.other.hurt(1);
    }

    hasTarget(): boolean {
        return this.target !== null;
    }

    worth(): f32 {
        return this.spare!.hp;
    }
}
