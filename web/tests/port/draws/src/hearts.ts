export class Hearts {
    hp = 3;
    private asked = 0;
    declare hearts: HTMLElement[];
    declare frame: HTMLElement;
    declare warning: HTMLElement;
    declare song: HTMLAudioElement;

    private get lost() {
        return 3 - this.hp;
    }

    private get next() {
        return this.asked++;
    }

    update(dt: number) {
        for (let i = 0; i < this.hearts.length; i++) this.hearts[i]!.hidden = i >= this.hp;
        this.hp -= dt;
        for (let i = 0; i < 3; i++) {
            this.hearts[i]!.title = `${i}`;
            this.hp += 0.001;
        }

        this.frame.hidden = true; this.frame.title = `${this.lost}`;
        if (this.hp > 2)
            this.warning.textContent = "All is" +
                " well";
        else this.warning.textContent = "Careful";
        this.hp > 1 ? this.warning.remove() : this.frame.append(this.warning);
        this.hp > 3 && console.log("more than all");

        // What it hands over changes the match, and the match asks for the song
        this.frame.className = `${this.next}`;
        void this.song.play().catch(() => {});
        if (this.song.paused) this.hp = 3;
    }
}
