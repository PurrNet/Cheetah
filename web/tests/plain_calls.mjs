// What the packages' functions that only simulated code has do when the page's own code calls one: each throws PWB0015 and
// says where to call it instead, and what a value holds is answered. godot/tests/plain_calls.gd is Godot's.
//
//   node web/tests/plain_calls.mjs        (after `npm run build` in web/)
import assert from 'node:assert/strict';

const cheetah = await import(new URL('../packages/cheetah/dist/index.js', import.meta.url).href);
const { Audience, BehaviorTree, Chunks, Geometry, Navigation, Physics2D, Physics3D, PurrAnimator, PurrError, PurrMeshCollider, StateMachine, Vec3, Visibility } = cheetah;

// What a value holds, and what declares a tree or a machine, which a class does as the page loads
const answered = new Set(['Mesh.triangleCount', 'Mesh.clear', 'Bounds.center', 'Bounds.extents', 'NavMesh.triangleCount', 'PurrAnimator.stringToHash',
    'StateMachine.of', 'StateMachine.state', ...['selector', 'sequence', 'inverter', 'succeeder', 'repeat', 'cooldown', 'wait', 'leaf'].map(name => `BehaviorTree.${name}`)]);
let said = 0;

function refuses(of, on, name) {
    assert.throws(() => on[name](new Vec3(0, 0, 0), new Vec3(1, 1, 1), 1, 1), error => {
        assert(error instanceof PurrError && error.code === 'PWB0015', `${of}.${name} threw ${error.stack}`);
        assert.match(error.message, new RegExp(`${name}\\b.* only works in simulated code\\. Call it in a @simulate, @on or @command method\\.$`));
        return true;
    }, `${of}.${name} on the page`);
    said++;
}

const methods = object => Object.getOwnPropertyNames(object).filter(name => name !== 'constructor' && typeof Object.getOwnPropertyDescriptor(object, name).value === 'function');
for (const [name, type] of Object.entries({ PurrAnimator, BehaviorTree, StateMachine, Chunks, Mesh: Geometry.Mesh, PurrMeshCollider, NavMesh: Navigation.NavMesh, Audience, Visibility })) {
    const before = said;
    if (typeof type === 'function') for (const method of methods(type.prototype)) if (!answered.has(`${name}.${method}`)) refuses(name, Object.create(type.prototype), method);
    for (const method of methods(type)) if (!/^[A-Z]/.test(method) && !answered.has(`${name}.${method}`)) refuses(name, type, method);
    assert(said > before, `${name} has functions`);
}
for (const [name, space] of Object.entries({ Physics2D, Physics3D })) for (const method of ['raycast', 'raycastAll', 'cast', 'castAll', 'sweep', 'sweepAll', 'overlap', 'inside', 'ignoreCollision']) refuses(name, space, method);

const mesh = new Geometry.Mesh();
mesh.indices = [0, 1, 2, 2, 1, 0];
assert.equal(mesh.triangleCount(), 2, "a mesh's triangles are counted");
console.log(`passed: ${said} functions of the packages outside simulated code`);
