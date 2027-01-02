import { command, Events, local, on, onChanged, simulate, Simulated, verified, withOwnership, type i32 } from "@purrnet/cheetah";
import { Route as Direction } from "./route";

export enum ConvoyAlert { Green, Amber, Red }
const initial = ConvoyAlert.Amber;

export class Convoy extends Simulated {
    alert: ConvoyAlert = initial;
    route = Direction.Reverse;
    history: ConvoyAlert[] = [ConvoyAlert.Green, ConvoyAlert.Amber];
    counts = new Map<ConvoyAlert, i32>();
    routes = new Set<Direction>();
    caption = "";
    @local last = ConvoyAlert.Green;

    @on(Events.Started)
    static start() {
        Convoy.spawn({ route: Direction.Idle });
    }

    @simulate
    step() {
        if (this.route !== Direction.Fast && this.alert >= ConvoyAlert.Amber) {
            this.route = Direction.Forward;
            this.routes.add(this.route);
            this.alert = ConvoyAlert.Red;
        }
        if (this.alert === ConvoyAlert.Green) this.alert = initial;
    }

    @simulate
    turn() {
        this.alert = Math.floor(Math.random() * 3);
        this.route = Math.floor(this.pick());
    }

    private pick(): number {
        return Math.floor(Math.random() * 2);
    }

    @command @withOwnership
    drive(route: Direction) {
        this.route = route;
    }

    @onChanged("alert")
    changed(before: ConvoyAlert, after: ConvoyAlert) {
        if (before < after) this.history.push(after);
        this.caption = `Alert ${after}`;
        this.counts.set(after, (this.counts.get(after) ?? 0) + 1);
    }

    @onChanged("alert") @local @verified
    confirmed(after: ConvoyAlert) {
        this.last = after;
    }
}
