import { command, Events, local, on, onChanged, Simulated, Vec3, View, viewCall, worker, type i32, type Sender } from "@purrnet/cheetah";

/** A value left out is undefined, and one that may be null is null: on the page as in the match. */
export type Thing = { name: string; count?: i32; from: Vec3 | null; by?: Locker };

export const lockerSeen = { views: [] as unknown[][], called: [] as unknown[][], changed: [] as unknown[][] };

export class Locker extends Simulated {
    static opened?: i32;
    static last: string | null = null;
    static until?: i32 = 4;
    best?: i32;
    none: i32 | null = null;
    held?: Thing;
    things: Thing[] = [{ name: "key", from: null }, { name: "coin", count: 5, from: Vec3.up }];
    other?: Locker;
    friend: Locker | null = null;
    said: string = "";

    @on(Events.Started) static begin() { Locker.spawn(); }

    @command put(name: string, count?: i32, from: Vec3 | null = null, twice: i32 = this.things.length, _sender?: Sender) {
        this.held = { name, count, from, by: this };
        this.best = count;
        this.said = `${count} ${from === null} ${twice}`;
        this.call(count);
        this.call(twice, Vec3.one);
        View(() => { lockerSeen.views.push([this.best, this.none, this.held?.count, this.held?.from, this.other, this.friend]); });
    }

    @command keep(thing?: Thing, _sender?: Sender) {
        this.held = thing;
        Locker.opened = (Locker.opened ?? 0) + 1;
        Locker.last = thing?.name ?? null;
        Locker.until = undefined;
    }

    @viewCall call(count?: i32, from: Vec3 | null = null) { lockerSeen.called.push([count, from]); }

    @onChanged("best") @local changed(old: i32 | undefined, value: i32 | undefined) { lockerSeen.changed.push([old, value]); }

    @worker static async half(of?: i32): Promise<i32 | undefined> { return of !== undefined && of > 1 ? of >> 1 : undefined; }
    @worker static async third(of: i32 | null, by: i32 = 3): Promise<i32 | null> { return of === null ? null : of * by; }
}
