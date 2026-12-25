import { loadClips } from "./pack.js";

const kRate = 24000;
const kNames = {
    open: ["openMenu", "DynamicOpen", "UntitledOpen", "SeralythOpen", "minimalOpen", "UiEnter", "Breeze", "QubitOpen", ""],
    close: ["", "DynamicClose", "UntitledClose", "SeralythClose", "minimalClose", "", "", "QubitClose", ""],
    press: ["Default", "KeyboardClick", "Pop", "Discord", "SmoothClick", "HardClick", "UiEnter", "Wii", "Minecraft", "untitled", "vividclick", "destiny", "watch", "creamy", "minimalPress", "Boop", "QubitClick", ""],
};

export class Sounds {
    constructor(options) {
        this.options = options;
        this.muted = false;
        this.woken = false;
        this.clips = new Map();
        this.context = new AudioContext();
        this.gain = this.context.createGain();
        this.gain.connect(this.context.destination);
    }

    wake() {
        this.woken = true;
        if (this.context.state !== "running") this.context.resume();
    }

    async load() {
        for (const [name, samples] of await loadClips()) {
            const buffer = this.context.createBuffer(1, samples.length, kRate);
            buffer.copyToChannel(Float32Array.from(samples, (sample) => sample / 32768), 0);
            this.clips.set(name, buffer);
        }
    }

    play(kind) {
        const choice = kind === "press" ? this.options.press_sound : this.options.menu_sound;
        this.start(this.clips.get(kNames[kind][choice.value]));
    }

    start(buffer) {
        if (!buffer || this.muted || !this.woken) return;
        this.gain.gain.value = this.options.sound_volume.value;
        const source = this.context.createBufferSource();
        source.buffer = buffer;
        source.connect(this.gain);
        source.start();
    }

    async speak(name) {
        if (this.muted) return;
        if (name !== "Burger Bot") {
            window.speechSynthesis?.speak(new SpeechSynthesisUtterance(`Hello, I am ${name}. Say ${name}, and then what you want.`));
            return;
        }
        if (!this.voice) {
            const response = await fetch(new URL("../voice.mp3", import.meta.url));
            this.voice = await this.context.decodeAudioData(await response.arrayBuffer());
        }
        this.start(this.voice);
    }
}
