export const enum Route {
    Reverse = -1,
    Idle,
    Forward = 1 << 2,
    Fast = Forward + 1,
}

// Page-only string enums stay on the page.
export enum Theme { Night = "night" }
