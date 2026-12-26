// A message purrnet.dev sends a studio's server once a match is over or checked, signed as Standard Webhooks (standardwebhooks.com)
// says. Its address is anyone's to send to, so nothing in a message is read before its signature is checked.
import { createHmac, timingSafeEqual } from "node:crypto";
import type { ConsensusMatch } from "./index.js";

/** How old a message can be, in seconds: one that's sent again is signed again. */
const AGE = 300;

/**
 * The match a message to your webhook is about, or null for a test. Its `check` says what it came to when you asked for that,
 * and is null before. It throws when purrnet.dev didn't sign it: answer 400
 * then.
 *
 * `body` is the request's own bytes or text, not what a framework made of its JSON. `headers` are the request's, of Node's
 * `http` or a `Headers`. `secret` is the one `setWebhook` gave.
 */
export function readWebhook(secret: string, headers: Headers | Record<string, string | string[] | undefined>, body: string | Uint8Array): ConsensusMatch | null {
    const header = (name: string): string => {
        const said = headers instanceof Headers ? headers.get(name) : headers[name];
        return typeof said === "string" ? said : "";
    };
    if (!secret.startsWith("whsec_")) throw new Error("secret is the webhook's own, which starts with whsec_.");
    const id = header("webhook-id"), at = header("webhook-timestamp");
    const signed = createHmac("sha256", Buffer.from(secret.slice(6), "base64")).update(`${id}.${at}.`).update(body).digest();
    const same = header("webhook-signature").split(" ").some(one => {
        const given = Buffer.from(one.startsWith("v1,") ? one.slice(3) : "", "base64");
        return given.length === signed.length && timingSafeEqual(given, signed);
    });
    if (!same) throw new Error("This message isn't signed with the webhook's secret.");
    if (!(Math.abs(Date.now() / 1000 - Number(at)) <= AGE)) throw new Error("This message is too old, or this machine's clock is wrong.");
    const { type, data } = JSON.parse(typeof body === "string" ? body : Buffer.from(body).toString("utf8")) as { type: string; data: ConsensusMatch };
    return type.startsWith("match.") ? data : null;
}
