import { Match, Simulated, simulate, type i32 } from "@purrnet/cheetah";

interface View {
	readonly wide: i32;
}

/** Simulated already: its lines that only draw are wrapped too, by the name that View has here. */
export class Gate extends Simulated {
	hp: i32 = 3;
	declare label: HTMLElement;
	declare view?: View;

	@simulate fall() {
		this.hp -= Match.tick % 2;
		this.label.textContent = `${this.hp}`;
		this.label.className = "gate";
	}

	update() {
		this.label.hidden = true;
	}
}
