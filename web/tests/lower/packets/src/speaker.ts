import { Events, Input, local, on, Session, simulate, Simulated, view, type Devices, type i32 } from "@purrnet/cheetah";
import { VoiceFrame } from "./voice.js";

export class Talk extends Input {
    on = false;
    sample(devices: Devices): void { this.on = devices.keyboard.v.down; }
}

export class Speaker extends Simulated {
    talking = false;
    @local last: VoiceFrame | null = null;
    @local sent: i32 = 0;

    @on(Events.PlayerJoined) static joined(event: Events.PlayerJoined): void { Speaker.spawn({ owner: event.player }); }

    @simulate talk(input: Talk): void { this.talking = input.on; }

    @view show(): void {
        if (!this.isOwner || !this.talking) return;
        const frame = new VoiceFrame();
        frame.sequence = this.sent++;
        this.last = frame;
        Session.sendPacket(frame, Session.players);
    }
}

Session.onPacket(VoiceFrame, (sender, frame) => { console.log(sender, frame.sequence, frame.data.length, frame.decoded().length); });
