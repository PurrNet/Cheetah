// @purrnet/r3f: a PurrNet Cheetah game shown with React Three Fiber. @purrnet/three does the showing:
// each entity has a group it moves every frame. What's here is React's side: the match opens and closes with a component,
// what an entity looks like is JSX put in its group, and a component renders again only when what it reads has changed.
//
//   <Canvas>
//       <Simulation game={game} start>
//           <Entities of={Runner}>{runner => <RunnerModel runner={runner} />}</Entities>
//       </Simulation>
//   </Canvas>

import { memo, useCallback, useEffect, useRef, useState, useSyncExternalStore, type ReactNode } from "react";
import { createPortal, useFrame, useThree } from "@react-three/fiber";
import { Group, type Object3D } from "three";
import { Simulation as ThreeSimulation } from "@purrnet/three";
import type { Component, DefinedEntity, Entity, EntityInstance, Game, LoadOptions, Simulated } from "@purrnet/cheetah";
import { entityInfo, PurrError } from "@purrnet/cheetah/binding";

type Listener = () => void;
type Kind = Component | (abstract new (...args: never[]) => Simulated) | DefinedEntity;

/** The entities of one <Entities>, and the group each has. */
class Shown {
    readonly groups = new Map<Object3D, Entity>();
    list: readonly (readonly [Object3D, Entity])[] = [];
    changed = false;
    listener: Listener | null = null;
}

/** @purrnet/three's simulation, which keeps what each <Entities> shows. */
class Match extends ThreeSimulation {
    private readonly kinds = new Map<Kind, Shown>();

    static override create(...[game, page, schema, options]: Parameters<typeof ThreeSimulation.create>): Match {
        return new Match(game, page, schema, options);
    }

    listOf(kind: Kind): Shown["list"] | undefined { return this.kinds.get(kind)?.list; }

    /** `listener` hears when entities of `kind` come and go. A kind goes on having its groups when no one listens. */
    follow(kind: Kind, listener: Listener): Listener {
        let shown = this.kinds.get(kind);
        if (!shown) {
            const made = shown = new Shown();
            this.models(kind as Component, entity => {
                const group = new Group();
                made.groups.set(group, entity);
                made.changed = true;
                return group;
            });
            this.kinds.set(kind, shown);
        } else if (shown.listener) {
            const name = entityInfo(kind, "<Entities>")?.component.name ?? (kind as Component).name;
            throw new PurrError("PWB0011", `There are two <Entities> for ${name}. Use one, and pick what to show by its entity.`);
        }
        const mine = shown;
        mine.listener = listener;
        return () => { mine.listener = null; };
    }

    protected override discard(model: Object3D): void {
        super.discard(model);
        for (const shown of this.kinds.values()) {
            if (shown.groups.delete(model)) shown.changed = true;
        }
    }

    override frame(): void {
        super.frame();
        for (const shown of this.kinds.values()) {
            if (!shown.changed) continue;
            shown.changed = false;
            shown.list = [...shown.groups];
            shown.listener?.();
        }
    }
}

// A page has one simulation at a time (PWB0002), so the hooks find it here, in <Canvas> and out of it alike
let active: Match | null = null;
/** Resolves once the last <Simulation> to go has let go of the page. */
let turn: Promise<void> = Promise.resolve();
const loadListeners = new Set<Listener>();
const frameListeners = new Set<Listener>();
const listenTo = (listeners: Set<Listener>) => (listener: Listener): Listener => {
    listeners.add(listener);
    return () => { listeners.delete(listener); };
};
const onLoad = listenTo(loadListeners), onFrame = listenTo(frameListeners);
const tell = (listeners: Set<Listener>): void => { for (const listener of [...listeners]) listener(); };

function activate(match: Match | null): void {
    active = match;
    tell(loadListeners);
    tell(frameListeners);
}

/** What `<Simulation>` takes: the game, and `Simulation.load`'s options, which are read once, as it loads. */
export interface SimulationProps extends LoadOptions {
    /** The game to run: `import { game } from "./game/game.js"`. Another one closes the match and loads that. */
    readonly game: Game;
    /** What shows the match. They render once it has loaded. */
    readonly children?: ReactNode;
    /** What to show while it loads. */
    readonly fallback?: ReactNode;
}

/** The simulation, as `useSimulation` gives it: `@purrnet/three`'s. */
export type Simulation = ThreeSimulation;

/**
 * Runs the game while it's mounted, a frame of it before each of the canvas's. A page has one. An error, in loading or
 * from the running game, is thrown to the nearest error boundary.
 */
export function Simulation({ game, children, fallback = null, ...options }: SimulationProps): ReactNode {
    const [scene] = useState(() => new Group());
    const [match, setMatch] = useState<Match | null>(null);
    const [failure, setFailure] = useState<{ readonly error: unknown } | null>(null);
    const canvas = useThree(state => state.gl.domElement);
    const given = useRef(options);
    given.current = options;

    useEffect(() => {
        let over = false, mine: Match | null = null;
        // One at a time: StrictMode mounts this twice, and a page's next <Simulation> can mount as the last one still loads
        turn = turn.then(async () => {
            if (over) return;
            const loaded = await Match.load(game, { canvas, ...given.current, scene }) as Match;
            if (over) return loaded.close();
            mine = loaded;
            activate(loaded);
            setMatch(loaded);
        }).catch((error: unknown) => { if (!over) setFailure({ error }); });
        return () => {
            over = true;
            if (!mine) return;
            if (active === mine) activate(null);
            mine.close();
            setMatch(null);
        };
    }, [game, canvas, scene]);

    // Before the page's own useFrame, whose priority is 0: they see where this frame has the match
    useFrame(() => {
        if (!match || match !== active) return;
        try {
            match.frame();
        } catch (error) {
            setFailure({ error });
            return;
        }
        tell(frameListeners);
    }, -1);

    if (failure) throw failure.error;
    return <>
        <primitive object={scene} />
        {match ? children : fallback}
    </>;
}

const nothing: Shown["list"] = [];

/** What `<Entities>` takes. */
export interface EntitiesProps<E> {
    /** The simulated class, `defineEntity` or component whose entities to show. */
    readonly of: E;
    /** What shows one of them. Its place is the entity's: (0, 0, 0) is where the match has it. */
    readonly children: (entity: Shows<E>) => ReactNode;
}
/** What `<Entities of={...}>` hands its function: the class's object, or the entity. */
export type Shows<E> = E extends abstract new (...args: never[]) => infer T ? T
    : E extends DefinedEntity<infer D> ? EntityInstance<D> : Entity;

/**
 * Shows each entity of a class with what its function returns, in a group the match moves every frame. The function runs
 * when an entity comes, and again when the component around it renders.
 */
export function Entities<E extends Kind>({ of, children }: EntitiesProps<E>): ReactNode {
    const match = useSyncExternalStore(onLoad, () => active, () => null);
    const listen = useCallback((listener: Listener) => match ? match.follow(of, listener) : () => {}, [match, of]);
    const list = useSyncExternalStore(listen, () => match?.listOf(of) ?? nothing, () => nothing);
    return list.map(([group, entity]) => <One key={group.uuid} group={group} entity={entity} show={children as (entity: Entity) => ReactNode} />);
}

/** One entity's. Another's coming or going doesn't render it. */
const One = memo(function One({ group, entity, show }: { group: Object3D; entity: Entity; show: (entity: Entity) => ReactNode }) {
    return createPortal(show(entity), group);
});

/**
 * The running simulation, or null until it has loaded. For its commands and `sim.modelOf`, in events and `useFrame`. Works
 * outside `<Canvas>` too.
 */
export function useSimulation(): Simulation | null {
    return useSyncExternalStore(onLoad, () => active, () => null);
}

const same = (a: unknown, b: unknown): boolean => Object.is(a, b)
    || (Array.isArray(a) && Array.isArray(b) && a.length === b.length && a.every((x, i) => Object.is(x, b[i])));

/**
 * What `read` returns of the match, or undefined until it has loaded. It's read after every frame, and the component
 * renders again only when it's another value: return a number, a string, or an array of them or of entities. Works
 * outside `<Canvas>` too, as for a HUD.
 */
export function useMatch<T>(read: (sim: Simulation) => T): T | undefined {
    const last = useRef<T | undefined>(undefined);
    return useSyncExternalStore(onFrame, () => {
        const now = active ? read(active) : undefined;
        // An array is kept as a copy, as the match may fill the same one again
        if (!same(last.current, now)) last.current = Array.isArray(now) ? [...now] as T : now;
        return last.current;
    }, () => undefined);
}

export { PurrError, Session } from "@purrnet/cheetah";
export type { Component, Entity, Game, LoadOptions, Status } from "@purrnet/cheetah";
