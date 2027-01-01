/** A Map and a Set that can go back to what they had: what is only tried is taken out again, with no look at all the others. */

export class GrowingMap<K, V> extends Map<K, V> {
    private readonly order: K[] = [];

    override set(key: K, value: V): this {
        if (!this.has(key)) this.order.push(key);
        return super.set(key, value);
    }

    /** Takes out all but the `count` that came first. */
    back(count: number): void {
        while (this.order.length > count) super.delete(this.order.pop()!);
    }
}

export class GrowingSet<K> extends Set<K> {
    private readonly order: K[] = [];

    override add(key: K): this {
        if (!this.has(key)) this.order.push(key);
        return super.add(key);
    }

    /** ...as a Map does. */
    back(count: number): void {
        while (this.order.length > count) super.delete(this.order.pop()!);
    }
}
