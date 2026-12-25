// What a class that only simulated code has throws when the page's own code uses it: the lowering makes its calls the
// match's, so a line that gets here ran on the page.

import { PurrError } from "./errors.js";

/** @internal The error for `what`, with where to write the line instead. */
export function simulatedOnly(what: string, fix = "Call it in a @simulate, @on or @command method."): PurrError {
    return new PurrError("PWB0015", `${what} only works in simulated code. ${fix}`);
}
