import { loadTheme, recolour } from "./pack.js";
import { clamp, compose, euler, mix, smooth } from "./space.js";
import { kFavourites, kMain, kThemes } from "./pages.js";
import { Model } from "./stage.js";

const kSearch = "Search";
const kHome = "Movement";
const kVersion = "v2.0.0";
const kNothingTyped = "You haven't typed any text";
const kSlide = 0.08;
const kLongest = 30;

export const anchor = compose([0, 0, 0], euler(270, 180, 90), [1, 1, 1]);

export class Menu {
    constructor(stage, pages, hooks) {
        this.stage = stage;
        this.pages = pages;
        this.options = pages.options;
        this.hooks = hooks;
        this.model = null;
        this.keyboard = null;
        this.touches = [];
        this.keys = [];
        this.slots = [];
        this.categorySlots = [];
        this.category = kMain;
        this.page = 0;
        this.categoryPage = 0;
        this.history = [];
        this.pageMemory = new Map();
        this.query = "";
        this.typing = null;
        this.typed = "";
        this.capsLock = false;
        this.shift = false;
        this.phase = "closed";
        this.reopen = false;
        this.phaseStart = 0;
        this.titleStart = 0;
        this.transitionStart = -10;
        this.nextRefresh = 0;
        this.lastPress = -10;
        this.size = 0;
        this.now = performance.now() / 1000;
        this.loading = 0;
    }

    get main() {
        const { custom_colours: custom, main_r: red, main_g: green, main_b: blue } = this.options;
        return custom.on ? [red.value, green.value, blue.value] : this.model.theme.main;
    }

    get second() {
        const { custom_colours: custom, second_r: red, second_g: green, second_b: blue } = this.options;
        return custom.on ? [red.value, green.value, blue.value] : this.model.theme.second;
    }

    get title() {
        return this.options.theme_title.on ? this.options.theme.text : this.pages.menuName;
    }

    async load() {
        const ticket = ++this.loading;
        const theme = await loadTheme(this.pages.data.themes[this.options.theme.value]);
        if (ticket !== this.loading) return false;
        const first = !this.model;
        this.model?.remove();
        this.touches = [];
        this.slots = [];
        this.categorySlots = [];
        this.model = new Model(this.stage, theme, theme.position, theme.rotation, 1);
        this.titleNode = theme.find("Title");
        this.model.setText(this.titleNode, this.title);
        this.model.setText(theme.find("Version"), kVersion);
        this.loadButtons(theme);
        if (this.category === kMain && this.categorySlots.length) {
            this.category = kHome;
            this.history = [];
        }
        this.pageMemory.clear();
        this.page = this.category === kThemes ? Math.floor(this.options.theme.value / this.slots.length) : 0;
        this.refresh();
        if (this.keyboard) await this.buildKeyboard();
        if (first) this.open();
        return true;
    }

    addTouch(list, model, node, name, press = null) {
        const touch = { model, node, name, press, hold: null, row: null, animated: -10, quick: false, pressed: -10 };
        list.push(touch);
        return touch;
    }

    loadButtons(theme) {
        const misc = theme.find("MiscButtons");
        const add = (parent, child, name, press) => {
            const node = theme.child(parent, child);
            return node < 0 ? null : this.addTouch(this.touches, this.model, node, name, press);
        };
        add(misc, "LastPage", "Page before", () => this.turnPage(-1));
        add(misc, "NextPage", "Next page", () => this.turnPage(1));
        add(misc, "Return", "Back", () => this.back());
        add(misc, "Disconnect", "Disconnect", () => this.hooks.notify("Pressed", "Disconnect", "Leaves the code you are in"));
        this.ownSearch = !!add(misc, "Search", "Search", () => this.openKeyboard("search"));

        const buttons = theme.find("ModButtons");
        for (let i = 1; ; ++i) {
            const node = theme.child(buttons, `Button${i}`);
            if (node < 0) break;
            const normal = theme.child(node, "NormalButton");
            const steps = theme.child(node, "IncrementalButton");
            this.slots.push({
                normal,
                normalText: theme.child(normal, "TMP"),
                background: theme.canvas ? theme.child(normal, "Background") : -1,
                steps,
                stepsText: theme.child(steps, "TMP"),
                button: this.addTouch(this.touches, this.model, normal, ""),
                plus: this.addTouch(this.touches, this.model, theme.child(steps, "PlusButton"), ""),
                minus: this.addTouch(this.touches, this.model, theme.child(steps, "MinusButton"), ""),
            });
        }

        const categories = theme.find("CategoryButtons");
        for (let i = 1; categories >= 0; ++i) {
            const node = theme.child(categories, `Button${i}`);
            if (node < 0) break;
            this.categorySlots.push({ node, text: theme.child(node, "TMP"), button: this.addTouch(this.touches, this.model, node, "") });
        }
        this.categoryLast = theme.child(categories, "LastPage");
        this.categoryNext = theme.child(categories, "NextPage");
        add(categories, "LastPage", "Categories before", () => this.turnCategories(-1));
        add(categories, "NextPage", "More categories", () => this.turnCategories(1));
    }

    mainRows() {
        const rows = this.pages.rows(kMain);
        return this.ownSearch ? rows : [{ label: kSearch, about: "Finds any mod, setting, theme or item", target: kSearch, fixed: true }, ...rows];
    }

    rows() {
        if (this.category === kSearch) return this.pages.search(this.query);
        return this.category === kMain ? this.mainRows() : this.pages.rows(this.category);
    }

    count(rows, perPage) {
        return perPage ? Math.max(1, Math.ceil(rows / perPage)) : 1;
    }

    go(next, remember = true) {
        if (this.typing === "search" && next !== kSearch) this.closeKeyboard();
        const home = next === kMain;
        if (home && this.categorySlots.length) next = kHome;
        this.pageMemory.set(this.category, this.page);
        if (remember) this.history.push(next);
        this.category = next;
        this.page = this.options.remember_category.on ? (this.pageMemory.get(next) ?? 0) : 0;
        if (home) this.history = [];
        if (next !== kSearch) this.query = "";
        this.refresh();
        this.transitionStart = this.now;
        this.hooks.moved(this.category);
    }

    back() {
        if (this.history.length >= 2) {
            this.history.pop();
            this.go(this.history.at(-1), false);
            return;
        }
        const parent = this.pages.parent(this.category);
        this.go(parent, false);
        if (parent !== kMain) this.history = [parent];
    }

    turnPage(step) {
        const count = this.count(this.rows().length, this.slots.length);
        this.page = (this.page + step + count) % count;
        this.refresh();
        this.transitionStart = this.now;
    }

    turnCategories(step) {
        const count = this.count(this.mainRows().length, this.categorySlots.length);
        this.categoryPage = (this.categoryPage + step + count) % count;
        this.refresh();
    }

    choose(row) {
        if (row.target === kSearch) this.openKeyboard("search");
        else if (row.target) this.go(row.target);
        else if (row.ask) this.openKeyboard("name", row.ask);
        else row.click?.();
    }

    fillSlot(slot, row) {
        const steps = !!row?.steps;
        const model = this.model;
        model.setActive(slot.normal, !!row && !steps);
        model.setActive(slot.steps, steps);
        for (const touch of [slot.button, slot.plus, slot.minus]) Object.assign(touch, { press: null, hold: null, row: null });
        if (!row) return;
        if (steps) {
            const label = `${row.label}: ${row.setting.text}`;
            model.setText(slot.stepsText, label);
            Object.assign(slot.plus, { press: () => row.setting.move(1), hold: () => row.setting.move(1), row, name: `${label}, more` });
            Object.assign(slot.minus, { press: () => row.setting.move(-1), hold: () => row.setting.move(-1), row, name: `${label}, less` });
            return;
        }
        const label = row.mod?.favourite ? `* ${row.label}` : row.label;
        const shown = row.fixed || !row.on;
        model.setText(slot.normalText, label);
        if (slot.background >= 0) model.setActive(slot.background, shown);
        else model.setShown(slot.normal, shown);
        Object.assign(slot.button, { press: () => this.choose(row), row, name: label });
    }

    fillCategories() {
        if (!this.categorySlots.length) return;
        const rows = this.mainRows();
        const count = this.count(rows.length, this.categorySlots.length);
        this.categoryPage = clamp(this.categoryPage, 0, count - 1);
        this.categorySlots.forEach((slot, i) => {
            const row = rows[this.categoryPage * this.categorySlots.length + i];
            this.model.setActive(slot.node, !!row);
            Object.assign(slot.button, { press: row ? () => this.choose(row) : null, row: row ?? null, name: row?.label ?? "" });
            if (row) this.model.setText(slot.text, row.label);
        });
        this.model.setActive(this.categoryLast, count > 1);
        this.model.setActive(this.categoryNext, count > 1);
    }

    refresh() {
        if (!this.model) return;
        this.nextRefresh = this.now + 0.2;
        let rows = this.rows();
        if (this.category === kFavourites && !rows.length) {
            this.category = this.categorySlots.length ? kHome : kMain;
            this.page = 0;
            this.history = [];
            rows = this.rows();
        }
        this.page = clamp(this.page, 0, this.count(rows.length, this.slots.length) - 1);
        this.slots.forEach((slot, i) => this.fillSlot(slot, rows[this.page * this.slots.length + i]));
        this.fillCategories();
        this.pageCount = this.count(rows.length, this.slots.length);
    }

    showTyped() {
        const theme = this.keyboard.theme;
        this.keyboard.setText(theme.find("KeyboardBase/TypedText"), this.typed || kNothingTyped);
        for (const { text, key } of this.letters) this.keyboard.setText(text, this.capsLock !== this.shift ? key.toUpperCase() : key);
    }

    async buildKeyboard() {
        const theme = await loadTheme("keyboard");
        if (!this.typing) return;
        this.keyboard?.remove();
        recolour(theme, "KeyboardMainMaterial", this.main);
        recolour(theme, "KeyboardSecondaryMaterial", this.second);
        this.keys = [];
        this.letters = [];
        this.keyboard = new Model(this.stage, theme, [-0.12, 0, this.model.theme.keyboardHeight], euler(0, 250, 270), 0.3);
        theme.nodes.forEach((node, index) => {
            const text = theme.child(index, "TMP");
            if (!node.touchable || text < 0) return;
            const key = theme.texts[theme.nodes[text].text].text.trim().toLowerCase();
            if (/^[a-z]$/.test(key)) this.letters.push({ text, key });
            this.addTouch(this.keys, this.keyboard, index, `Key ${key}`, () => this.pressKey(key)).key = key;
        });
        this.showTyped();
        this.hooks.framed();
    }

    openKeyboard(purpose, done = null) {
        this.typing = purpose;
        this.done = done;
        this.typed = "";
        this.capsLock = false;
        this.shift = false;
        if (purpose === "search") this.go(kSearch);
        if (this.hooks.typing(true)) return;
        this.buildKeyboard().catch(() => this.hooks.notify("Keyboard", "Could not load, just type on yours", ""));
    }

    closeKeyboard() {
        this.typing = null;
        this.keyboard?.remove();
        this.keyboard = null;
        this.keys = [];
        this.hooks.typing(false);
        this.hooks.framed();
    }

    pressKey(key) {
        if (key === "esc" || key === "enter") {
            const done = this.done;
            const typed = this.typed;
            const naming = this.typing === "name";
            this.closeKeyboard();
            if (key === "enter" && naming && typed) done(typed);
            this.refresh();
            return;
        }
        const shifted = this.shift;
        if (key === "backspace") this.typed = this.typed.slice(0, -1);
        else if (key === "caps lock") this.capsLock = !this.capsLock;
        else if (key === "shift") this.shift = !this.shift;
        else this.type(key === "space" ? " " : key === "tab" ? "   " : this.capsLock !== this.shift ? key.toUpperCase() : key);
        if (shifted) this.shift = false;
        this.typedMore();
    }

    type(text) {
        if (this.typed.length < kLongest) this.typed += text;
    }

    typedMore() {
        if (this.keyboard) this.showTyped();
        if (this.typing !== "search") return;
        this.query = this.typed;
        this.page = 0;
        this.refresh();
    }

    realKey(key) {
        const names = { Escape: "esc", Enter: "enter", Backspace: "backspace", " ": "space" };
        const name = names[key] ?? key.toLowerCase();
        const touch = this.keys.find((entry) => entry.key === name);
        if (touch) Object.assign(touch, { animated: this.now, quick: false });
        if (names[key]) this.pressKey(name);
        else if ([...key].length === 1) {
            this.type(key);
            this.typedMore();
        } else return false;
        this.hooks.pressed();
        return true;
    }

    get kind() {
        return [5, 0, 1, 6, 7, 8, 9][this.options.open_animation.value];
    }

    get duration() {
        const kind = this.kind;
        return kind === 5 ? 0 : kind === 1 ? 0.16 : kind >= 6 ? 0.18 : 0.1;
    }

    begin(phase) {
        this.phase = phase;
        this.phaseStart = this.now;
    }

    open() {
        this.refresh();
        this.transitionStart = this.now;
        this.titleStart = this.now + this.duration;
        this.hooks.sound("open");
        this.begin("opening");
    }

    replay() {
        if (this.phase !== "open") return;
        this.reopen = true;
        this.hooks.sound("close");
        this.begin("closing");
    }

    pop(t, opening) {
        if (opening) return t < 0.7 ? mix(0, 1.12, smooth(t / 0.7)) : mix(1.12, 1, smooth((t - 0.7) / 0.3));
        return t < 0.25 ? mix(1, 1.08, smooth(t / 0.25)) : mix(1.08, 0, smooth((t - 0.25) / 0.75));
    }

    applySize(t, opening) {
        const seen = opening ? smooth(t) : 1 - smooth(t);
        let size = 1;
        let shape = [1, 1, 1];
        if (this.kind === 0) size = seen;
        else if (this.kind === 1) size = this.pop(t, opening);
        else if (this.kind === 6) shape = [mix(0.025, 1, seen), 1, 1];
        else if (this.kind === 7) shape = [1, mix(0.025, 1, seen), 1];
        else if (this.kind === 8) shape = [mix(1.3, 1, seen), mix(0.04, 1, seen), 1];
        else if (this.kind === 9) shape = [mix(0.04, 1, seen), mix(1.3, 1, seen), 1];
        else size = opening ? 1 : 0;
        this.size = this.options.menu_size.value * Math.max(size, 0.0001);
        this.model.setRootScale(shape);
    }

    stepPhase() {
        if (this.phase === "closed" && this.reopen) {
            this.reopen = false;
            this.open();
        }
        if (this.phase === "closed") {
            this.size = 0;
            return;
        }
        if (this.phase === "open") return this.applySize(1, true);
        const opening = this.phase === "opening";
        const t = this.duration <= 0 ? 1 : Math.min((this.now - this.phaseStart) / this.duration, 1);
        this.applySize(t, opening);
        if (t >= 1) this.begin(opening ? "open" : "closed");
    }

    animateTitle() {
        const title = this.title;
        const letters = title.length;
        const start = Math.max(this.now - this.titleStart, 0);
        const kind = this.options.title_animation.value;
        let alpha = 1;
        let count = letters;
        if (kind === 1 || kind === 3) {
            const inTime = kind === 1 ? 0.2 : 0.075;
            const outTime = kind === 1 ? 0.1 : 0.05;
            const typing = (letters + 1) * inTime;
            const t = start % (typing + 2 + (letters + 1) * outTime + (kind === 1 ? 0.5 : 0.4));
            if (t < typing) count = Math.floor(t / inTime);
            else if (t > typing + 2) count = letters - Math.floor((t - typing - 2) / outTime);
        } else if (kind === 2) {
            const t = start % 3.15;
            alpha = t < 0.45 ? smooth(t / 0.45) : t < 2.45 ? 1 : 1 - smooth((t - 2.45) / 0.35);
        } else if (kind === 4) {
            alpha = mix(0.45, 1, (Math.sin(start * 3) + 1) / 2);
        }
        const cut = clamp(count, 0, letters);
        this.model.setAlpha(this.titleNode, alpha);
        if (kind === 1) this.model.setText(this.titleNode, title.slice(0, cut));
        else this.model.setText(this.titleNode, title, kind === 3 ? cut : -1);
    }

    pressScale(touch) {
        if (!this.options.animate_buttons.on) return 1;
        const grow = touch.quick ? 0.015 : 0.055;
        const shrink = touch.quick ? 0.025 : 0.08;
        const steps = [
            [[1.08, grow], [1, shrink]],
            [[0.92, grow], [1, shrink]],
            [[1.1, grow], [0.96, shrink * 0.55], [1, shrink * 0.45]],
            [[1.06, grow * 0.65], [0.96, grow * 0.65], [1.025, shrink * 0.45], [1, shrink * 0.55]],
        ][this.options.press_animation.value];
        let t = this.now - touch.animated;
        let scale = 1;
        for (const [next, duration] of steps) {
            if (t < duration) return mix(scale, next, smooth(t / duration));
            t -= duration;
            scale = next;
        }
        return 1;
    }

    animateButtons(pointed) {
        const speed = this.options.transition_speed.value;
        const duration = [0.18, 0.12, 0.075][speed];
        const delay = [0.075, 0.045, 0.025][speed];
        const kind = this.options.animate_buttons.on ? this.options.transition.value : 4;
        const shrunk = new Map();
        let order = 0;
        for (const slot of this.slots) {
            const steps = !!slot.plus.press;
            if (!steps && !slot.button.press) continue;
            const node = steps ? slot.steps : slot.normal;
            const elapsed = this.now - this.transitionStart - delay * order++;
            const t = kind === 4 || kind === 0 ? 1 : smooth(elapsed / duration);
            this.model.setActive(node, kind === 4 || elapsed >= 0);
            this.model.setOffset(node, [0, kind === 1 || kind === 3 ? kSlide * (1 - t) : 0, 0]);
            const scale = kind === 2 || kind === 3 ? t : 1;
            if (steps) this.model.setScale(node, scale);
            else shrunk.set(node, scale);
        }
        for (const touch of [...this.touches, ...this.keys]) {
            if (touch.node < 0) continue;
            const lift = touch === pointed && touch.press ? 1.03 : 1;
            touch.model.setScale(touch.node, this.pressScale(touch) * lift * (touch.model === this.model ? (shrunk.get(touch.node) ?? 1) : 1));
        }
    }

    press(touch) {
        if (!touch?.press || this.now - this.lastPress < 0.1) return false;
        this.lastPress = this.now;
        Object.assign(touch, { animated: this.now, quick: false });
        touch.press();
        this.hooks.pressed();
        this.nextRefresh = Math.min(this.nextRefresh, this.now + 0.02);
        return true;
    }

    repeat(touch) {
        if (!touch.hold || !this.options.hold_repeat.on) return;
        Object.assign(touch, { animated: this.now, quick: true });
        touch.hold();
        this.nextRefresh = this.now;
    }

    tick(pointed) {
        this.now = performance.now() / 1000;
        if (!this.model) return;
        this.stepPhase();
        if (this.now >= this.nextRefresh) this.refresh();
        this.animateButtons(pointed);
        this.animateTitle();
        this.model.animate(this.now);
        this.model.update();
        this.keyboard?.update();
    }

    visible(touch) {
        return touch.node >= 0 && !!touch.press && touch.model.seen[touch.node];
    }

    hit(world, origin, heading) {
        let best = null;
        for (const touch of [...this.keys, ...this.touches]) {
            if (touch.node < 0 || !touch.press) continue;
            const far = touch.model.hit(touch.node, world, origin, heading);
            if (far !== null && (!best || far < best.far)) best = { touch, far };
        }
        return best;
    }
}
