export const clamp = (value, low, high) => Math.min(Math.max(value, low), high);
export const mix = (a, b, t) => a + (b - a) * t;

export function smooth(value) {
    const t = clamp(value, 0, 1);
    return t * t * (3 - 2 * t);
}

export function euler(x, y, z) {
    const half = Math.PI / 360;
    const [sx, cx, sy, cy, sz, cz] = [Math.sin(x * half), Math.cos(x * half), Math.sin(y * half), Math.cos(y * half), Math.sin(z * half), Math.cos(z * half)];
    return [cy * sx * cz + sy * cx * sz, sy * cx * cz - cy * sx * sz, cy * cx * sz - sy * sx * cz, cy * cx * cz + sy * sx * sz];
}

export function compose([px, py, pz], [x, y, z, w], [sx, sy, sz]) {
    return new Float32Array([
        (1 - 2 * (y * y + z * z)) * sx, 2 * (x * y + z * w) * sx, 2 * (x * z - y * w) * sx, 0,
        2 * (x * y - z * w) * sy, (1 - 2 * (x * x + z * z)) * sy, 2 * (y * z + x * w) * sy, 0,
        2 * (x * z + y * w) * sz, 2 * (y * z - x * w) * sz, (1 - 2 * (x * x + y * y)) * sz, 0,
        px, py, pz, 1,
    ]);
}

export function multiply(a, b) {
    const out = new Float32Array(16);
    for (let column = 0; column < 4; ++column) {
        for (let row = 0; row < 4; ++row) {
            let sum = 0;
            for (let k = 0; k < 4; ++k) sum += a[k * 4 + row] * b[column * 4 + k];
            out[column * 4 + row] = sum;
        }
    }
    return out;
}

export const point = (m, [x, y, z]) => [0, 1, 2].map((row) => m[row] * x + m[4 + row] * y + m[8 + row] * z + m[12 + row]);
export const direction = (m, [x, y, z]) => [0, 1, 2].map((row) => m[row] * x + m[4 + row] * y + m[8 + row] * z);

export function invert(m) {
    const [a, b, c, , d, e, f, , g, h, i] = m;
    const size = a * (e * i - f * h) - d * (b * i - c * h) + g * (b * f - c * e);
    if (Math.abs(size) < 1e-24) return null;
    const out = new Float32Array([
        (e * i - f * h) / size, (c * h - b * i) / size, (b * f - c * e) / size, 0,
        (f * g - d * i) / size, (a * i - c * g) / size, (c * d - a * f) / size, 0,
        (d * h - e * g) / size, (b * g - a * h) / size, (a * e - b * d) / size, 0,
        0, 0, 0, 1,
    ]);
    const [x, y, z] = direction(out, [m[12], m[13], m[14]]);
    out.set([-x, -y, -z], 12);
    return out;
}

export function rayBox(origin, heading, centre, extents) {
    let near = -Infinity;
    let far = Infinity;
    for (let axis = 0; axis < 3; ++axis) {
        const half = Math.abs(extents[axis]) / 2;
        const low = centre[axis] - half - origin[axis];
        const high = centre[axis] + half - origin[axis];
        if (Math.abs(heading[axis]) < 1e-12) {
            if (low > 0 || high < 0) return null;
            continue;
        }
        const first = low / heading[axis];
        const second = high / heading[axis];
        near = Math.max(near, Math.min(first, second));
        far = Math.min(far, Math.max(first, second));
    }
    return near <= far && far > 0 ? Math.max(near, 0) : null;
}
