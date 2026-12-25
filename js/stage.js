import { layoutText, toGamma } from "./pack.js";
import { clamp, compose, invert, multiply, point, direction, rayBox } from "./space.js";

const kStride = 9;
const kScroll = 3;
const kHue = 1;

const vertexCode = `#version 300 es
in vec3 place;
in vec2 uv;
in vec4 tint;
uniform mat4 view;
uniform vec2 shift;
out vec2 spot;
out vec4 shade;
void main() {
    spot = uv + shift;
    shade = tint;
    gl_Position = view * vec4(place, 1.0);
}`;

const pixelCode = `#version 300 es
precision mediump float;
uniform sampler2D image;
uniform vec4 colour;
uniform float solid;
in vec2 spot;
in vec4 shade;
out vec4 result;
void main() {
    vec4 seen = texture(image, spot, -0.6) * colour;
    vec4 mixed = seen * shade;
    result = solid > 0.5 ? vec4(seen.rgb, 1.0) : vec4(mixed.rgb * mixed.a, mixed.a);
}`;

function hue(value) {
    const turned = (value - Math.floor(value)) * 6;
    return [5, 3, 1].map((offset) => {
        const k = (offset + turned) % 6;
        return 1 - Math.max(0, Math.min(k, 4 - k, 1));
    });
}

export class Stage {
    constructor(canvas) {
        this.canvas = canvas;
        const gl = canvas.getContext("webgl2", { alpha: true, antialias: true, premultipliedAlpha: true });
        if (!gl) throw new Error("WebGL is not available");
        this.gl = gl;
        const program = gl.createProgram();
        for (const [kind, code] of [[gl.VERTEX_SHADER, vertexCode], [gl.FRAGMENT_SHADER, pixelCode]]) {
            const shader = gl.createShader(kind);
            gl.shaderSource(shader, code);
            gl.compileShader(shader);
            if (!gl.getShaderParameter(shader, gl.COMPILE_STATUS) && !gl.isContextLost()) throw new Error(gl.getShaderInfoLog(shader));
            gl.attachShader(program, shader);
        }
        ["place", "uv", "tint"].forEach((name, index) => gl.bindAttribLocation(program, index, name));
        gl.linkProgram(program);
        gl.useProgram(program);
        this.at = Object.fromEntries(["view", "shift", "colour", "solid"].map((name) => [name, gl.getUniformLocation(program, name)]));
        this.sharpest = gl.getExtension("EXT_texture_filter_anisotropic");
        gl.enable(gl.DEPTH_TEST);
        gl.depthFunc(gl.LEQUAL);
        gl.frontFace(gl.CW);
        gl.blendFunc(gl.ONE, gl.ONE_MINUS_SRC_ALPHA);
        this.white = this.texture({ width: 1, height: 1, pixels: new Uint8Array([255, 255, 255, 255]) }, true);
    }

    texture(image, clamped) {
        const gl = this.gl;
        const texture = gl.createTexture();
        gl.bindTexture(gl.TEXTURE_2D, texture);
        gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA, image.width, image.height, 0, gl.RGBA, gl.UNSIGNED_BYTE, image.pixels);
        gl.generateMipmap(gl.TEXTURE_2D);
        gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.LINEAR_MIPMAP_LINEAR);
        for (const side of [gl.TEXTURE_WRAP_S, gl.TEXTURE_WRAP_T]) gl.texParameteri(gl.TEXTURE_2D, side, clamped ? gl.CLAMP_TO_EDGE : gl.REPEAT);
        if (this.sharpest) gl.texParameterf(gl.TEXTURE_2D, this.sharpest.TEXTURE_MAX_ANISOTROPY_EXT, Math.min(8, gl.getParameter(this.sharpest.MAX_TEXTURE_MAX_ANISOTROPY_EXT)));
        return texture;
    }

    shape(vertices, triangles) {
        const gl = this.gl;
        const shape = { array: gl.createVertexArray(), vertices: gl.createBuffer(), triangles: gl.createBuffer(), count: 0 };
        gl.bindVertexArray(shape.array);
        gl.bindBuffer(gl.ARRAY_BUFFER, shape.vertices);
        gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER, shape.triangles);
        [[3, 0], [2, 3], [4, 5]].forEach(([size, offset], index) => {
            gl.enableVertexAttribArray(index);
            gl.vertexAttribPointer(index, size, gl.FLOAT, false, kStride * 4, offset * 4);
        });
        this.fill(shape, vertices, triangles);
        return shape;
    }

    fill(shape, vertices, triangles) {
        const gl = this.gl;
        gl.bindVertexArray(shape.array);
        gl.bindBuffer(gl.ARRAY_BUFFER, shape.vertices);
        gl.bufferData(gl.ARRAY_BUFFER, vertices, gl.DYNAMIC_DRAW);
        gl.bufferData(gl.ELEMENT_ARRAY_BUFFER, triangles, gl.DYNAMIC_DRAW);
        shape.count = triangles.length;
    }

    drop(shape) {
        this.gl.deleteVertexArray(shape.array);
        this.gl.deleteBuffer(shape.vertices);
        this.gl.deleteBuffer(shape.triangles);
    }

    resize() {
        const ratio = Math.min(window.devicePixelRatio || 1, 2);
        const width = Math.max(1, Math.round(this.canvas.clientWidth * ratio));
        const height = Math.max(1, Math.round(this.canvas.clientHeight * ratio));
        if (this.canvas.width !== width || this.canvas.height !== height) {
            this.canvas.width = width;
            this.canvas.height = height;
        }
    }

    clear() {
        const gl = this.gl;
        gl.viewport(0, 0, this.canvas.width, this.canvas.height);
        gl.depthMask(true);
        gl.clearColor(0, 0, 0, 0);
        gl.clear(gl.COLOR_BUFFER_BIT | gl.DEPTH_BUFFER_BIT);
    }

    layer(blended) {
        const gl = this.gl;
        gl.depthMask(!blended);
        gl[blended ? "enable" : "disable"](gl.BLEND);
        gl[blended ? "disable" : "enable"](gl.CULL_FACE);
        gl.uniform1f(this.at.solid, blended ? 0 : 1);
    }

    draw(shape, texture, view, colour, shift = [0, 0]) {
        const gl = this.gl;
        if (!shape.count) return;
        gl.bindTexture(gl.TEXTURE_2D, texture);
        gl.uniformMatrix4fv(this.at.view, false, view);
        gl.uniform4fv(this.at.colour, colour);
        gl.uniform2fv(this.at.shift, shift);
        gl.bindVertexArray(shape.array);
        gl.drawElements(gl.TRIANGLES, shape.count, gl.UNSIGNED_SHORT, 0);
    }
}

export class Model {
    constructor(stage, theme, position, rotation, scale) {
        this.stage = stage;
        this.theme = theme;
        theme.nodes[0].position = position;
        theme.nodes[0].rotation = rotation;
        theme.nodes[0].scale = theme.nodes[0].scale.map((value) => value * scale);
        this.atlas = stage.texture(theme.atlas, true);
        this.extras = theme.extras.map((extra) => (extra.image.width > 0 ? stage.texture(extra.image, extra.clamp) : stage.white));
        this.looks = theme.extras.map(() => ({ colour: [1, 1, 1, 1], shift: [0, 0] }));
        this.shapes = theme.meshes.map((mesh) => {
            const count = mesh.positions.length / 3;
            const vertices = new Float32Array(count * kStride);
            mesh.box = [[Infinity, Infinity, Infinity], [-Infinity, -Infinity, -Infinity]];
            for (let i = 0; i < count; ++i) {
                vertices.set(mesh.positions.subarray(i * 3, i * 3 + 3), i * kStride);
                vertices.set(mesh.uvs.subarray(i * 2, i * 2 + 2), i * kStride + 3);
                for (let c = 0; c < 4; ++c) vertices[i * kStride + 5 + c] = mesh.colours[i * 4 + c] / 255;
                for (let axis = 0; axis < 3; ++axis) {
                    mesh.box[0][axis] = Math.min(mesh.box[0][axis], mesh.positions[i * 3 + axis]);
                    mesh.box[1][axis] = Math.max(mesh.box[1][axis], mesh.positions[i * 3 + axis]);
                }
            }
            return stage.shape(vertices, mesh.triangles);
        });
        this.locals = theme.nodes.map((node) => ({
            position: [...node.position],
            scale: [...node.scale],
            active: node.active,
            shown: true,
            text: node.text >= 0 ? theme.texts[node.text].text : "",
            visible: -1,
            alpha: 1,
            shape: node.text >= 0 ? stage.shape(new Float32Array(), new Uint16Array()) : null,
            stale: node.text >= 0,
        }));
        this.places = [];
        this.seen = [];
        this.update();
    }

    remove() {
        const gl = this.stage.gl;
        gl.deleteTexture(this.atlas);
        for (const texture of this.extras) if (texture !== this.stage.white) gl.deleteTexture(texture);
        for (const shape of this.shapes) this.stage.drop(shape);
        for (const local of this.locals) if (local.shape) this.stage.drop(local.shape);
    }

    setRootScale(shape) {
        this.locals[0].scale = this.theme.nodes[0].scale.map((value, axis) => value * shape[axis]);
    }

    setScale(node, factor) {
        this.locals[node].scale = this.theme.nodes[node].scale.map((value) => value * factor);
    }

    setOffset(node, offset) {
        this.locals[node].position = this.theme.nodes[node].position.map((value, axis) => value + offset[axis]);
    }

    setActive(node, active) {
        if (node >= 0) this.locals[node].active = active;
    }

    setShown(node, shown) {
        if (node >= 0) this.locals[node].shown = shown;
    }

    setAlpha(node, alpha) {
        if (node >= 0) this.locals[node].alpha = alpha;
    }

    setText(node, text, visible = -1) {
        if (node < 0 || this.theme.nodes[node].text < 0) return;
        const local = this.locals[node];
        if (local.text === text && local.visible === visible) return;
        Object.assign(local, { text, visible, stale: true });
    }

    buildText(node) {
        const local = this.locals[node];
        const text = this.theme.texts[this.theme.nodes[node].text];
        const tinted = text.tints.length > 0 && local.text === text.text;
        const vertices = [];
        const triangles = [];
        for (const quad of layoutText(text, this.theme.fonts[text.font], local.text)) {
            if (local.visible >= 0 && quad.letter >= local.visible) continue;
            const first = vertices.length / kStride;
            const [left, bottom, right, top] = quad.box;
            const [u0, v0, u1, v1] = quad.uv;
            const corners = [[left, bottom, u0, v0, 2], [left, top, u0, v1, 0], [right, top, u1, v1, 1], [right, bottom, u1, v0, 3]];
            for (const [x, y, u, v, corner] of corners) {
                const colour = [...text.corners[corner]];
                if (tinted) text.tints[Math.min(quad.letter, text.tints.length - 1)].forEach((tint, c) => (colour[c] *= tint));
                vertices.push(x, y, 0, u, v, ...colour);
            }
            triangles.push(first, first + 1, first + 2, first + 2, first + 3, first);
        }
        this.stage.fill(local.shape, new Float32Array(vertices), new Uint16Array(triangles));
        local.stale = false;
    }

    animate(time) {
        this.theme.extras.forEach(({ effect, clamp: still, params }, index) => {
            const look = this.looks[index];
            if (effect === kScroll) {
                if (!still) look.shift = [(time * params[0]) % 1, (time * params[1]) % 1];
            } else if (effect === kHue) {
                look.colour = [...hue((time * params[0]) % 1).map(toGamma), 1];
            } else {
                const wave = 1 + Math.sin(time * params[0]);
                look.colour = [...[0, 1, 2].map((c) => toGamma(clamp(wave * params[1 + c] + params[4 + c], 0, 1))), 1];
            }
        });
    }

    update() {
        this.theme.nodes.forEach((node, index) => {
            const local = this.locals[index];
            const own = compose(local.position, node.rotation, local.scale);
            this.places[index] = node.parent < 0 ? own : multiply(this.places[node.parent], own);
            this.seen[index] = local.active && (node.parent < 0 || this.seen[node.parent]);
        });
    }

    paint(view, blended) {
        this.theme.nodes.forEach((node, index) => {
            if (!this.seen[index]) return;
            const local = this.locals[index];
            const place = node.parts.length || node.text >= 0 ? multiply(view, this.places[index]) : null;
            node.parts.forEach((part, order) => {
                if ((order === 0 && !local.shown) || (part.material === 1) !== blended) return;
                const look = part.material > 1 ? this.looks[part.material - 2] : null;
                this.stage.draw(this.shapes[part.mesh], look ? this.extras[part.material - 2] : this.atlas, place, look?.colour ?? [1, 1, 1, 1], look?.shift);
            });
            if (!blended || !local.shape) return;
            if (local.stale) this.buildText(index);
            this.stage.draw(local.shape, this.atlas, place, [1, 1, 1, local.alpha]);
        });
    }

    bounds(anchor) {
        const low = [Infinity, Infinity, Infinity];
        const high = [-Infinity, -Infinity, -Infinity];
        this.theme.nodes.forEach((node, index) => {
            if (!this.seen[index]) return;
            const place = multiply(anchor, this.places[index]);
            for (const part of node.parts) {
                const box = this.theme.meshes[part.mesh].box;
                for (let corner = 0; corner < 8; ++corner) {
                    const spot = point(place, [0, 1, 2].map((axis) => box[(corner >> axis) & 1][axis]));
                    for (let axis = 0; axis < 3; ++axis) {
                        low[axis] = Math.min(low[axis], spot[axis]);
                        high[axis] = Math.max(high[axis], spot[axis]);
                    }
                }
            }
        });
        return [low, high];
    }

    hit(node, world, origin, heading) {
        const source = this.theme.nodes[node];
        if (!source.touchable || !this.seen[node]) return null;
        const inside = invert(multiply(world, this.places[node]));
        return inside && rayBox(point(inside, origin), direction(inside, heading), source.centre, source.extents);
    }
}
