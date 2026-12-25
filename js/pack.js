const decoder = new TextDecoder();

class Reader {
    constructor(buffer) {
        this.buffer = buffer;
        this.view = new DataView(buffer);
        this.at = 0;
    }

    int() {
        const value = this.view.getInt32(this.at, true);
        this.at += 4;
        return value;
    }

    float() {
        const value = this.view.getFloat32(this.at, true);
        this.at += 4;
        return value;
    }

    floats(count) {
        return Array.from({ length: count }, () => this.float());
    }

    list(make) {
        return Array.from({ length: this.int() }, make);
    }

    raw(size) {
        const part = this.buffer.slice(this.at, this.at + size);
        this.at += size;
        return part;
    }

    string() {
        return decoder.decode(this.raw(this.int()));
    }

    picture() {
        const width = this.int();
        const height = this.int();
        return { width, height, pixels: new Uint8Array(this.raw(width * height * 4)) };
    }
}

async function unpack(name) {
    const response = await fetch(new URL(`../themes/${name}.bin`, import.meta.url));
    if (!response.ok) throw new Error(`${name} is missing`);
    const stream = response.body.pipeThrough(new DecompressionStream("deflate"));
    return new Reader(await new Response(stream).arrayBuffer());
}

export async function loadTheme(name) {
    const reader = await unpack(name);
    const theme = { name, position: reader.floats(3), rotation: reader.floats(4) };
    theme.main = reader.floats(4).slice(0, 3);
    theme.second = reader.floats(4).slice(0, 3);
    theme.keyboardHeight = reader.float();
    theme.canvas = reader.int() !== 0;
    reader.floats(6);
    theme.atlas = reader.picture();
    theme.ramps = reader.list(() => ({ name: reader.string(), x: reader.int(), y: reader.int(), width: reader.int(), height: reader.int() }));
    theme.extras = reader.list(() => ({ effect: reader.int(), clamp: reader.int() !== 0, params: reader.floats(7), image: reader.picture() }));
    theme.meshes = reader.list(() => {
        const vertices = reader.int();
        const indices = reader.int();
        const mesh = {
            positions: new Float32Array(reader.raw(vertices * 12)),
            uvs: new Float32Array(reader.raw(vertices * 8)),
            colours: new Uint8Array(reader.raw(vertices * 4)),
            triangles: new Uint16Array(reader.raw(indices * 2)),
        };
        if (indices % 2) reader.raw(2);
        return mesh;
    });
    theme.fonts = reader.list(() => {
        const font = { ascent: reader.float(), descent: reader.float(), line: reader.float(), glyphs: new Map() };
        const count = reader.int();
        for (let i = 0; i < count; ++i) font.glyphs.set(reader.int(), { advance: reader.float(), box: reader.floats(4), uv: reader.floats(4) });
        return font;
    });
    theme.texts = reader.list(() => {
        const text = {
            text: reader.string(),
            font: reader.int(),
            autoSize: reader.int() !== 0,
            style: reader.int(),
            horizontal: reader.int(),
            vertical: reader.int(),
            wrap: reader.int() !== 0,
            size: reader.float(),
            smallest: reader.float(),
            largest: reader.float(),
            unit: reader.float(),
        };
        reader.floats(2);
        text.rect = reader.floats(4);
        text.corners = Array.from({ length: 4 }, () => reader.floats(4));
        text.tints = reader.list(() => reader.floats(3));
        return text;
    });
    theme.nodes = reader.list(() => {
        const node = {
            name: reader.string(),
            parent: reader.int(),
            active: reader.int() !== 0,
            position: reader.floats(3),
            rotation: reader.floats(4),
            scale: reader.floats(3),
            parts: reader.list(() => ({ mesh: reader.int(), material: reader.int() })),
            touchable: reader.int() !== 0,
        };
        if (node.touchable) {
            node.centre = reader.floats(3);
            node.extents = reader.floats(3);
        }
        node.text = reader.int();
        return node;
    });
    theme.child = (parent, name) => (parent < 0 ? -1 : theme.nodes.findIndex((node) => node.parent === parent && node.name === name));
    theme.find = (path) => path.split("/").reduce((node, name) => theme.child(node, name), 0);
    return theme;
}

export async function loadClips() {
    const reader = await unpack("sounds");
    const clips = new Map();
    const count = reader.int();
    for (let i = 0; i < count; ++i) {
        const name = reader.string();
        clips.set(name, new Int16Array(reader.raw(reader.int() * 2)));
        reader.at += (4 - (reader.at % 4)) % 4;
    }
    return clips;
}

const toLinear = (value) => (value <= 0.04045 ? value / 12.92 : ((value + 0.055) / 1.055) ** 2.4);
export const toGamma = (value) => (value <= 0.0031308 ? value * 12.92 : 1.055 * value ** (1 / 2.4) - 0.055);

export function recolour(theme, name, colour) {
    for (const ramp of theme.ramps) {
        if (ramp.name !== name) continue;
        for (let y = 0; y < ramp.height; ++y) {
            for (let x = 0; x < ramp.width; ++x) {
                const shade = 0.42 + (0.64 * x) / (ramp.width - 1);
                const pixel = 4 * ((ramp.y + y) * theme.atlas.width + ramp.x + x);
                for (let c = 0; c < 3; ++c) theme.atlas.pixels[pixel + c] = Math.round(255 * Math.min(Math.max(toGamma(Math.min(toLinear(colour[c]) * shade, 1)), 0), 1));
            }
        }
    }
}

const kLowerCase = 8;
const kUpperCase = 16;
const kSpace = 32;
const kNewLine = 10;

export function layoutText(text, font, value) {
    const cased = text.style & kUpperCase ? value.toUpperCase() : text.style & kLowerCase ? value.toLowerCase() : value;
    const letters = Array.from(cased, (letter) => letter.codePointAt(0));
    while (letters.length && letters.at(-1) === kNewLine) letters.pop();
    const count = letters.length;
    const advance = (letter) => font.glyphs.get(letter)?.advance ?? 0;
    const width = text.rect[2] - text.rect[0];
    const height = text.rect[3] - text.rect[1];

    let rows = [];
    const arrange = (scale) => {
        rows = [];
        let row = { first: 0, last: 0, width: 0 };
        let filled = false;
        for (let i = 0; i <= count; ) {
            let stop = i;
            let word = 0;
            while (stop < count && letters[stop] !== kSpace && letters[stop] !== kNewLine) word += advance(letters[stop++]) * scale;
            const space = advance(kSpace) * scale;
            if (filled && text.wrap && row.width + space + word > width) {
                rows.push(row);
                row = { first: i, last: stop, width: word };
            } else if (filled) {
                row.last = stop;
                row.width += space + word;
            } else {
                row = { first: i, last: stop, width: word };
            }
            filled = true;
            if (stop >= count) break;
            if (letters[stop] === kNewLine) {
                rows.push(row);
                filled = false;
            }
            i = stop + 1;
            if (!filled) row = { first: i, last: i, width: 0 };
        }
        rows.push(row);
        return (font.ascent - font.descent + (rows.length - 1) * font.line) * scale;
    };

    let size = text.size;
    if (text.autoSize) {
        let low = text.smallest;
        let high = text.largest;
        for (let step = 0; step < 14; ++step) {
            const middle = (low + high) / 2;
            const fits = arrange(middle * text.unit) <= height * 1.0001 && rows.every((row) => row.width <= width * 1.0001);
            if (fits) low = middle;
            else high = middle;
        }
        size = low;
    }
    const scale = size * text.unit;
    const total = arrange(scale);
    let top = (text.rect[1] + text.rect[3] + total) / 2;
    if (text.vertical === 256) top = text.rect[3];
    else if (text.vertical === 1024) top = text.rect[1] + total;

    const quads = [];
    let y = top - font.ascent * scale;
    for (const row of rows) {
        let x = (text.rect[0] + text.rect[2] - row.width) / 2;
        if (text.horizontal === 1 || text.horizontal === 8) x = text.rect[0];
        else if (text.horizontal === 4) x = text.rect[2] - row.width;
        for (let i = row.first; i < row.last; ++i) {
            const glyph = font.glyphs.get(letters[i]);
            if (!glyph) continue;
            const [left, bottom, right, high] = glyph.box;
            if (right > left) quads.push({ box: [x + left * scale, y + bottom * scale, x + right * scale, y + high * scale], uv: glyph.uv, letter: i });
            x += glyph.advance * scale;
        }
        y -= font.line * scale;
    }
    return quads;
}
