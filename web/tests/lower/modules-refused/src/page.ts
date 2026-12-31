export function title(n: number): number { return document.title.length + n; }
export function wrong(n: number): number {
    const text: string = // expect: PTS0010 includes: TypeScript says: Type 'number' is not assignable to type 'string'.
        n; // expect: PTS0001 includes: Expected a string, got a number
    return n;
}
