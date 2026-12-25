import { Menu, anchor } from "./menu.js";
import { Pages } from "./pages.js";
import { Sounds } from "./sound.js";
import { compose, multiply } from "./space.js";
import { Stage } from "./stage.js";
import { View } from "./view.js";

const kDragStart = 6;
const kSpin = 0.35;
const kHoldAfter = 700;
const kHoldEvery = 100;
const kMostToasts = 5;

const part = (id) => document.getElementById(id);
const canvas = part("stage");
const toasts = part("toasts");
const enabled = part("enabled");
const controls = part("controls");
const field = part("typing");
const finger = window.matchMedia("(pointer: coarse)");
const view = new View();
const fingers = new Map();
const mirrored = new Map();

let stage;
let pages;
let menu;
let sounds;
let mouse = null;
let pointed = null;
let grabbed = null;
let last = 0;
let nextMirror = 0;

function notify(title, name, about) {
    if (!pages.options.notifications.on) return;
    const toast = document.createElement("div");
    toast.className = "toast";
    const line = document.createElement("strong");
    line.textContent = name ? `${title}: ${name}` : title;
    toast.append(line);
    if (about) {
        const more = document.createElement("span");
        more.textContent = about;
        toast.append(more);
    }
    toasts.append(toast);
    while (toasts.children.length > kMostToasts) toasts.firstChild.remove();
    const life = Math.max(pages.options.notification_time.value, about ? 4 : 0) * 1000;
    setTimeout(() => toast.classList.add("leaving"), life - 300);
    setTimeout(() => toast.remove(), life);
}

function showEnabled() {
    const names = pages.options.array_list.on ? pages.mods.filter((mod) => mod.on).map((mod) => pages.label(mod.name)) : [];
    names.sort((a, b) => b.length - a.length);
    enabled.replaceChildren(
        ...names.map((name) => {
            const item = document.createElement("li");
            item.textContent = name;
            return item;
        }),
    );
}

function paintPage() {
    const css = (colour) => `rgb(${colour.map((value) => Math.round(value * 255)).join(" ")})`;
    const bright = ([red, green, blue]) => 0.299 * red + 0.587 * green + 0.114 * blue;
    const { main, second } = menu;
    const root = document.documentElement.style;
    root.setProperty("--main", css(main));
    root.setProperty("--second", css(second));
    root.setProperty("--on-main", bright(main) > 0.55 ? "#111" : "#fff");
    root.setProperty("--on-second", bright(second) > 0.55 ? "#111" : "#fff");
    part("theme").textContent = pages.options.theme.text;
}

async function loadTheme() {
    try {
        if (!(await menu.load())) return;
    } catch (error) {
        console.error(error);
        notify("Theme", "Could not load, try another one", "");
        return;
    }
    controls.replaceChildren();
    mirrored.clear();
    pointed = null;
    grabbed = null;
    paintPage();
    frame();
    document.body.classList.add("ready");
}

function frame() {
    if (!menu.model) return;
    const boxes = [menu.model, menu.keyboard].filter(Boolean).map((model) => {
        model.setRootScale([1, 1, 1]);
        model.update();
        return model.bounds(anchor);
    });
    view.frame([0, 1].map((end) => [0, 1, 2].map((axis) => Math[end ? "max" : "min"](...boxes.map((box) => box[end][axis])))));
}

function measure() {
    const top = part("top").getBoundingClientRect().bottom + 12;
    const bottom = (part("bottom").getBoundingClientRect().top || window.innerHeight) - 12;
    const side = Math.min(24, window.innerWidth * 0.04);
    view.free = { x: side, y: top, width: Math.max(window.innerWidth - side * 2, 50), height: Math.max(bottom - top, 50) };
}

function rayAt(spot) {
    return view.ray((spot.x / canvas.clientWidth) * 2 - 1, 1 - (spot.y / canvas.clientHeight) * 2);
}

function pick(spot) {
    if (!spot || !view.front || !menu.model || menu.phase !== "open") return null;
    const { origin, heading } = rayAt(spot);
    const found = menu.hit(multiply(view.world, anchor), origin, heading);
    return found?.touch ?? null;
}

function mirror(now) {
    if (now < nextMirror) return;
    nextMirror = now + 0.2;
    if (menu.typing && field.value !== menu.typed) field.value = menu.typed;
    for (const touch of [...menu.touches, ...menu.keys]) {
        let button = mirrored.get(touch);
        if (!button) {
            button = document.createElement("button");
            button.addEventListener("click", () => menu.press(touch));
            mirrored.set(touch, button);
            controls.append(button);
        }
        button.hidden = !menu.visible(touch);
        if (button.textContent !== touch.name) button.textContent = touch.name;
        if (touch.row && !touch.row.fixed) button.setAttribute("aria-pressed", String(touch.row.on));
        else button.removeAttribute("aria-pressed");
    }
    for (const [touch, button] of mirrored) {
        if (menu.touches.includes(touch) || menu.keys.includes(touch)) continue;
        button.remove();
        mirrored.delete(touch);
    }
}

function focused() {
    if (!document.activeElement?.matches("#controls button:focus-visible")) return null;
    for (const [touch, button] of mirrored) if (button === document.activeElement) return touch;
    return null;
}

function draw(milliseconds) {
    requestAnimationFrame(draw);
    const time = milliseconds / 1000;
    const step = Math.min(time - last, 0.05);
    last = time;
    view.tick(time, step, fingers.size > 0, !!menu.typing);
    menu.tick(pointed ?? focused());
    if (!menu.model) return;
    stage.resize();
    view.update(canvas.clientWidth, canvas.clientHeight, 1);
    pointed = grabbed?.moved ? null : pick(mouse);
    canvas.style.cursor = grabbed?.moved ? "grabbing" : pointed ? "pointer" : "grab";
    mirror(time);
    stage.clear();
    if (menu.size <= 0) return;
    const sized = multiply(view.world, compose(view.centre.map((value) => value * (1 - menu.size)), [0, 0, 0, 1], [menu.size, menu.size, menu.size]));
    const place = multiply(multiply(view.camera, sized), anchor);
    const models = [menu.model, menu.keyboard].filter(Boolean);
    stage.layer(false);
    for (const model of models) model.paint(place, false);
    stage.layer(true);
    for (const model of models) model.paint(place, true);
}

function release() {
    clearTimeout(grabbed?.wait);
    clearInterval(grabbed?.again);
}

function pointerDown(event) {
    document.activeElement?.blur();
    canvas.setPointerCapture(event.pointerId);
    fingers.set(event.pointerId, { x: event.clientX, y: event.clientY });
    mouse = { x: event.clientX, y: event.clientY };
    release();
    if (fingers.size > 1) {
        grabbed = { moved: true };
        return;
    }
    view.settle();
    view.speed = [0, 0];
    const touch = event.button === 0 ? pick(mouse) : null;
    grabbed = { x: event.clientX, y: event.clientY, touch, moved: false, held: false, when: event.timeStamp };
    if (!touch?.hold) return;
    const current = grabbed;
    current.wait = setTimeout(() => {
        current.held = true;
        current.again = setInterval(() => menu.repeat(touch), kHoldEvery);
    }, kHoldAfter);
}

function pointerMove(event) {
    mouse = { x: event.clientX, y: event.clientY };
    const before = fingers.get(event.pointerId);
    if (!before) return;
    const next = { x: event.clientX, y: event.clientY };
    if (fingers.size === 2) {
        const [other] = [...fingers].filter(([id]) => id !== event.pointerId).map(([, spot]) => spot);
        const gap = (spot) => Math.max(Math.hypot(spot.x - other.x, spot.y - other.y), 1);
        view.scale(gap(before) / gap(next));
    } else if (grabbed && !grabbed.held) {
        if (!grabbed.moved && Math.hypot(next.x - grabbed.x, next.y - grabbed.y) > kDragStart) {
            grabbed.moved = true;
            release();
        }
        if (grabbed.moved) view.spin((next.x - before.x) * kSpin, (next.y - before.y) * kSpin, (event.timeStamp - grabbed.when) / 1000);
        grabbed.when = event.timeStamp;
    }
    if (!grabbed || grabbed.moved || fingers.size === 2) fingers.set(event.pointerId, next);
}

function pointerUp(event) {
    if (!fingers.delete(event.pointerId)) return;
    release();
    if (grabbed && !grabbed.moved && !grabbed.held && event.type === "pointerup") menu.press(grabbed.touch);
    if (event.timeStamp - (grabbed?.when ?? 0) > 60) view.speed = [0, 0];
    if (!fingers.size) grabbed = null;
    if (event.pointerType !== "mouse") mouse = null;
}

function typing(on) {
    const native = on && finger.matches;
    document.body.classList.toggle("typing", native);
    measure();
    if (on) view.settle();
    if (native) {
        field.value = "";
        field.focus();
    } else if (!controls.contains(document.activeElement)) document.activeElement?.blur();
    return native;
}

function keyDown(event) {
    if (event.ctrlKey || event.metaKey || event.altKey) return;
    if (event.target === field && !["Enter", "Escape"].includes(event.key)) return;
    if (event.target.closest("a, button") && ["Enter", " "].includes(event.key)) return;
    if (menu.typing) {
        if (menu.realKey(event.key)) event.preventDefault();
        return;
    }
    if (event.key === "ArrowLeft") menu.turnPage(-1);
    else if (event.key === "ArrowRight") menu.turnPage(1);
    else if (event.key === "Escape" || event.key === "Backspace") menu.back();
    else if (event.key === "/") menu.openKeyboard("search");
    else return;
    event.preventDefault();
    sounds.play("press");
}

function openAddress() {
    const name = pages.bySlug(location.hash.slice(1)) ?? "Main";
    if (name === menu.category || (name === "Main" && !location.hash && menu.categorySlots.length && menu.category === "Movement")) return;
    if (menu.model) menu.go(name);
    else {
        menu.category = name;
        menu.history = name === "Main" ? [] : [name];
    }
}

function moved(category) {
    const slug = category === "Main" ? "" : pages.slug(category);
    if (category === "Search" || slug === location.hash.slice(1)) return;
    history.pushState(null, "", slug ? `#${slug}` : location.pathname + location.search);
}

function changed(setting) {
    if (!menu) return;
    if (setting.key === "theme") loadTheme();
    else if (setting.group === "Color" && menu.model) paintPage();
    else if (setting.key === "open_animation") menu.replay();
    showEnabled();
}

async function start() {
    stage = new Stage(canvas);
    const response = await fetch(new URL("../data.json", import.meta.url));
    if (!response.ok) throw new Error("data.json is missing");
    pages = new Pages(await response.json(), { notify, changed, switched: showEnabled, speak: () => sounds.speak(pages.botName).catch(console.error) });
    sounds = new Sounds(pages.options);
    menu = new Menu(stage, pages, {
        notify,
        moved,
        framed: frame,
        typing,
        pressed: () => sounds.play("press"),
        sound: (kind) => sounds.play(kind),
    });
    openAddress();
    showEnabled();
    measure();
    await loadTheme();
    canvas.addEventListener("pointerdown", pointerDown);
    canvas.addEventListener("pointermove", pointerMove);
    canvas.addEventListener("pointerup", pointerUp);
    canvas.addEventListener("pointercancel", pointerUp);
    canvas.addEventListener("pointerleave", () => (mouse = null));
    canvas.addEventListener("wheel", (event) => {
        event.preventDefault();
        view.scale(Math.exp(Math.max(-60, Math.min(60, event.deltaY)) * 0.002));
    }, { passive: false });
    canvas.addEventListener("webglcontextlost", () => location.reload());
    field.addEventListener("input", () => {
        menu.typed = field.value;
        menu.typedMore();
    });
    window.addEventListener("pointerup", () => sounds.wake(), true);
    window.addEventListener("keydown", () => sounds.wake(), true);
    window.addEventListener("keydown", keyDown);
    window.addEventListener("resize", measure);
    window.addEventListener("popstate", openAddress);
    part("face").addEventListener("click", () => view.home());
    part("before").addEventListener("click", () => pages.options.theme.move(-1));
    part("after").addEventListener("click", () => pages.options.theme.move(1));
    part("sound").addEventListener("click", () => {
        sounds.muted = !sounds.muted;
        part("sound").textContent = sounds.muted ? "Sound off" : "Sound on";
        part("sound").setAttribute("aria-pressed", String(!sounds.muted));
    });
    requestAnimationFrame(draw);
    sounds.load().catch(console.error);
}

start().catch((error) => {
    console.error(error);
    document.body.classList.add("broken");
});
