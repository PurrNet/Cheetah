import { noPlayer, type i32, type PlayerID, Simulated, simulate, Vec3 } from "@purrnet/cheetah";

// What is never null in a match, asked if it is: false where TypeScript has it so too
export class Chest extends Simulated {
    title = "";
    count: i32 = 0;
    open = false;
    items: i32[] = [];
    aim = new Vec3(0, 0, 0);
    holder: Chest | null = null;
    missing: i32 = 0;
    late!: i32;
    label!: string;
    to: PlayerID = noPlayer;

    @simulate asked(): void {
        if (this.title === null) this.missing = 1;
        if (null !== this.title) this.missing = 1;
        if (this.items === null) this.missing = 1;
        if (this.count === null) this.missing = 1;
        if (this.open !== null) this.missing = 1;
        if (this.aim === null) this.missing = 1;
        if (this.owner === null) this.missing = 1; // expect: PTS0002 includes: Use this.owner === noPlayer.
        if (this.holder === null) this.missing = 1;
        this.to = this.owner ?? this.to; // expect: PTS0002 includes: this.owner is noPlayer when empty, never undefined. Check === noPlayer instead of ??.
        this.to ??= this.owner; // expect: PTS0002 includes: this.to is noPlayer when empty, never undefined. Check === noPlayer instead of ??=.
        if (this.late === undefined) this.late = 1; // expect: PTS0002 includes: this.late is 0 until it's set, never undefined. Write late?: i32.
        this.missing = this.late ?? 3; // expect: PTS0002 includes: this.late is 0 until it's set, never undefined. Write late?: i32.
        this.label ??= "none"; // expect: PTS0002 includes: this.label is "" until it's set, never undefined. Write label?: string.
        let last!: i32;
        if (last == null) last = 4; // expect: PTS0002 includes: last is 0 until it's set, never undefined. Write last: i32 | undefined.
    }
}
