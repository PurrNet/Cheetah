/**
 * Says a failure on the page, besides the PurrError the page's next call throws: a `purr:failure` event on the window,
 * whose `detail` is the error. A dev server's client hears it (@purrnet/vite's sends it to the terminal and the
 * overlay); this package knows none.
 */
export function reportFailure(error: Error): void {
    if (typeof window === "undefined" || typeof CustomEvent === "undefined") return;
    window.dispatchEvent(new CustomEvent("purr:failure", { detail: error }));
}
