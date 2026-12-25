// Three.js before 0.186: WebGPURenderer doesn't hear that an object is disposed of, so it goes on drawing the instance
// matrices and colors the object first had. Before 0.180 it also makes room for no more instances than the object's
// `count` was at that first draw. Here those versions, which won't change any more, do as 0.186 does for the objects given.

import { REVISION, type InstancedMesh, type WebGLRenderer } from "three";

const OLDER = Number.parseInt(REVISION) < 186;

/** What WebGPURenderer keeps of an object for one material, target and set of lights: Three.js's own RenderObject. */
interface Kept {
    readonly object: InstancedMesh;
    onDispose(): void;
    dispose(): void;
    getNodeBuilderState(): unknown;
}
interface Keeper { createRenderObject(...given: unknown[]): Kept }

const heard = new WeakSet<InstancedMesh>(), hearing = new WeakSet<Keeper>();

/** WebGPURenderer lets go of what it keeps of `mesh` when it's disposed of, and has room for all its `instanceMatrix` holds. */
export function heardByOlderRenderers(mesh: InstancedMesh): void {
    if (!OLDER) return;
    heard.add(mesh);
    // Called before a renderer first keeps anything of the mesh, for its shadows too. One the page sets is called as well
    const hearFirst = (page: InstancedMesh["onBeforeRender"]): typeof page => function (this: InstancedMesh, ...given) {
        hear(given[0]);
        page.apply(this, given);
    };
    let before = hearFirst(mesh.onBeforeRender);
    Object.defineProperty(mesh, "onBeforeRender", {
        enumerable: true, configurable: true, get: () => before, set: given => { before = hearFirst(given); },
    });
}

function hear(renderer: WebGLRenderer): void {
    const keeper = (renderer as unknown as { _objects?: Keeper })._objects; // WebGLRenderer has none
    if (!keeper || hearing.has(keeper)) return;
    hearing.add(keeper);
    const create = keeper.createRenderObject;
    keeper.createRenderObject = function (...given) {
        const kept = create.apply(this, given), mesh = kept.object;
        if (!heard.has(mesh)) return kept;
        const letGo = () => kept.dispose(), { onDispose, getNodeBuilderState } = kept;
        mesh.addEventListener("dispose", letGo);
        kept.onDispose = () => {
            mesh.removeEventListener("dispose", letGo);
            onDispose.call(kept);
        };
        kept.getNodeBuilderState = () => {
            const { count } = mesh;
            mesh.count = mesh.instanceMatrix.count;
            try {
                return getNodeBuilderState.call(kept);
            } finally {
                mesh.count = count;
            }
        };
        return kept;
    };
}
