import { type i32, Simulated, simulate, Vec3 } from "@purrnet/cheetah";

// What is never null in a match, asked if it is
export class Chest extends Simulated {
    title = "";
    count: i32 = 0;
    open = false;
    items: i32[] = [];
    aim = new Vec3(0, 0, 0);
    holder: Chest | null = null;
    missing: i32 = 0;

    @simulate asked(): void {
        if (this.title === null) this.missing = 1; // expect: PTS0002 includes: Use this.title === "".
        if (null !== this.title) this.missing = 1; // expect: PTS0002 includes: Use this.title !== "".
        if (this.items === null) this.missing = 1; // expect: PTS0002 includes: Use this.items.length === 0.
        if (this.count === null) this.missing = 1; // expect: PTS0002 includes: Keep whether it has a value in a boolean of its own.
        if (this.open !== null) this.missing = 1; // expect: PTS0002 includes: Keep whether it has a value in a boolean of its own.
        if (this.aim === null) this.missing = 1; // expect: PTS0002 includes: Keep whether it has a value in a boolean of its own.
        if (this.owner === null) this.missing = 1; // expect: PTS0002 includes: Use this.owner === noPlayer.
        if (this.holder === null) this.missing = 1;
    }
}
