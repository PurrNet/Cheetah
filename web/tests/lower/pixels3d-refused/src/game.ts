// A 3D game can't count in the page's pixels (settings.json)
import { defineEntity, Physics3D, Simulated } from "@purrnet/cheetah";

export class Crate extends Simulated {}

export const CrateBody = defineEntity({
    crate: Crate,
    body: new Physics3D.Body(), // expect: PTS0002 includes: can't use Physics3D. Remove `pixels` from purr() in your Vite config.
    box: new Physics3D.BoxCollider(),
});
