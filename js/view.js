import { clamp, compose, euler, mix, multiply } from "./space.js";

const kLens = 1 / Math.tan((34 * Math.PI) / 360);
const kSteepest = 80;
const kNearest = 0.45;
const kFarthest = 2.2;
const kFastest = 420;
const kLean = 28;

export class View {
    constructor() {
        this.yaw = 0;
        this.pitch = 0;
        this.zoom = 1;
        this.speed = [0, 0];
        this.touched = false;
        this.homing = false;
        this.lean = 0;
        this.box = null;
        this.centre = [0, 0, 0];
        this.half = [1, 1, 1];
        this.free = { x: 0, y: 0, width: 1, height: 1 };
        this.calm = window.matchMedia("(prefers-reduced-motion: reduce)");
    }

    frame([low, high]) {
        const first = !this.box;
        this.box = [low.map((value, axis) => (value + high[axis]) / 2), low.map((value, axis) => (high[axis] - value) / 2)];
        if (first) [this.centre, this.half] = this.box;
    }

    spin(across, down, seconds) {
        this.touched = true;
        this.homing = false;
        this.yaw -= across;
        this.pitch = clamp(this.pitch - down, -kSteepest, kSteepest);
        this.speed = [across, down].map((moved, axis) => clamp(mix(this.speed[axis], moved / Math.max(seconds, 0.004), 0.35), -kFastest, kFastest));
    }

    scale(factor) {
        this.touched = true;
        this.zoom = clamp(this.zoom * factor, kNearest, kFarthest);
    }

    settle() {
        if (!this.touched) this.home();
    }

    home() {
        this.touched = true;
        this.homing = true;
        this.speed = [0, 0];
        this.yaw -= Math.round(this.yaw / 360) * 360;
    }

    get front() {
        return Math.cos((this.yaw * Math.PI) / 180) * Math.cos((this.pitch * Math.PI) / 180) > 0.05;
    }

    tick(time, step, held, typing) {
        const ease = 1 - Math.exp(-step * 10);
        this.lean = mix(this.lean, typing ? kLean : 0, ease);
        if (this.box) {
            this.centre = this.centre.map((value, axis) => mix(value, this.box[0][axis], ease));
            this.half = this.half.map((value, axis) => mix(value, this.box[1][axis], ease));
        }
        if (!this.touched && !this.calm.matches) {
            this.yaw = Math.sin(time * 0.7) * 24;
            this.pitch = Math.sin(time * 0.45) * 7;
        } else if (this.homing) {
            this.yaw = mix(this.yaw, 0, ease);
            this.pitch = mix(this.pitch, 0, ease);
            this.zoom = mix(this.zoom, 1, ease);
            if (Math.abs(this.yaw) + Math.abs(this.pitch) + Math.abs(this.zoom - 1) < 0.01) this.homing = false;
        } else if (!held) {
            const [across, down] = this.speed;
            this.yaw -= across * step;
            this.pitch = clamp(this.pitch - down * step, -kSteepest, kSteepest);
            const slow = this.calm.matches ? 0 : Math.exp(-step * 4);
            this.speed = [across * slow, down * slow];
        }
    }

    update(width, height, size) {
        const { x, y, width: wide, height: tall } = this.free;
        this.aspect = width / height;
        this.shift = [((2 * x + wide) / width - 1), 1 - (2 * y + tall) / height];
        const [across, up, deep] = this.half;
        const reach = Math.max((up * kLens * height) / tall, (across * kLens * height) / wide);
        const distance = (reach + deep) * this.zoom;
        this.distance = distance;
        const near = distance * 0.05;
        const far = distance * 6;
        const depth = (far + near) / (far - near);
        const lens = new Float32Array([
            kLens / this.aspect, 0, 0, 0,
            0, kLens, 0, 0,
            this.shift[0], this.shift[1], depth, 1,
            0, 0, (-2 * far * near) / (far - near), 0,
        ]);
        const still = [0, 0, 0, 1];
        const camera = compose([0, 0, distance], still, [1, 1, 1]);
        const turn = multiply(compose([0, 0, 0], euler(this.pitch - this.lean, 0, 0), [1, 1, 1]), compose([0, 0, 0], euler(0, this.yaw, 0), [1, 1, 1]));
        this.world = multiply(turn, compose(this.centre.map((value) => -value * size), still, [size, size, size]));
        this.camera = multiply(lens, camera);
    }

    ray(across, up) {
        return { origin: [0, 0, -this.distance], heading: [((across - this.shift[0]) * this.aspect) / kLens, (up - this.shift[1]) / kLens, 1] };
    }
}
