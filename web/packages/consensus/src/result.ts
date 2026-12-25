// A match's result as its replay says it: the game's own JSON, in which a player is ["$player", 2] and a map by player is
// ["$players", {"2": ...}]. No value of a game's own is an array of a text and a number or of a text and a map, so no
// text a player wrote can pass for one.

/**
 * The result with each player named by `name`, which is given the player's number: 1 for the first seat, as `PlayerID`
 * says it in the game. No player stays null.
 */
export function readResult(json: string, name: (player: number) => string | number): unknown {
    const read = (value: unknown): unknown => {
        if (Array.isArray(value)) {
            const [mark, of] = value as unknown[];
            if (value.length === 2 && mark === "$player" && typeof of === "number") return name(of);
            if (value.length === 2 && mark === "$players" && typeof of === "object" && of !== null && !Array.isArray(of))
                return Object.fromEntries(Object.entries(of).map(([player, held]) => [name(Number(player)), read(held)]));
            return value.map(read);
        }
        if (typeof value !== "object" || value === null) return value;
        return Object.fromEntries(Object.entries(value).map(([key, held]) => [key, read(held)]));
    };
    return read(JSON.parse(json));
}
