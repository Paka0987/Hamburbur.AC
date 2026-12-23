#include "Pack.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <stdexcept>
#include <type_traits>

#include <zlib.h>

extern "C" const std::uint8_t hamburbur_pack[];
extern "C" const std::uint8_t hamburbur_pack_end[];
extern "C" const std::uint8_t hamburbur_emotes[];
extern "C" const std::uint8_t hamburbur_emotes_end[];

namespace Hamburbur::Pack {
    namespace {
        struct Reader {
            const std::uint8_t* at;
            const std::uint8_t* end;

            const std::uint8_t* Take(std::size_t size) {
                if (size > static_cast<std::size_t>(end - at)) throw std::runtime_error("menu pack is damaged");
                const std::uint8_t* start = at;
                at += size;
                return start;
            }

            int Int() {
                int value;
                std::memcpy(&value, Take(4), 4);
                return value;
            }

            float Float() {
                float value;
                std::memcpy(&value, Take(4), 4);
                return value;
            }

            std::size_t Count() {
                const int value = Int();
                if (value < 0 || value > end - at) throw std::runtime_error("menu pack is damaged");
                return static_cast<std::size_t>(value);
            }

            std::string String() {
                const std::size_t size = Count();
                return {reinterpret_cast<const char*>(Take(size)), size};
            }

            template <std::size_t N>
            void Floats(std::array<float, N>& values) {
                std::memcpy(values.data(), Take(N * sizeof(float)), N * sizeof(float));
            }

            template <typename T>
            std::vector<T> Many(std::size_t count) {
                const std::uint8_t* source = Take(count * sizeof(T));
                std::vector<T> values(count);
                if (count) std::memcpy(values.data(), source, count * sizeof(T));
                return values;
            }

            Image Picture() {
                Image image;
                image.width = Int();
                image.height = Int();
                image.pixels = Many<std::uint8_t>(static_cast<std::size_t>(image.width) * image.height * 4);
                return image;
            }
        };

        struct Entry {
            std::string name;
            std::string display;
            const std::uint8_t* data = nullptr;
            uLong packed = 0;
            uLongf size = 0;
        };

        std::string Lower(std::string text) {
            for (char& c : text) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            return text;
        }

        const std::vector<Entry>& Entries() {
            static const std::vector<Entry> entries = [] {
                Reader reader{hamburbur_pack, hamburbur_pack_end};
                if (std::memcmp(reader.Take(4), "HBAC", 4) != 0) throw std::runtime_error("menu pack is damaged");
                std::vector<Entry> list(reader.Count());
                std::vector<int> offsets;
                for (Entry& entry : list) {
                    entry.name = reader.String();
                    entry.display = reader.String();
                    offsets.push_back(reader.Int());
                    entry.packed = static_cast<uLong>(reader.Int());
                    entry.size = static_cast<uLongf>(reader.Int());
                }
                for (std::size_t i = 0; i < list.size(); ++i) list[i].data = reader.at + offsets[i];
                return list;
            }();
            return entries;
        }

        std::vector<std::uint8_t> Unpack(const std::string& name) {
            for (const Entry& entry : Entries()) {
                if (entry.name != name) continue;
                std::vector<std::uint8_t> data(entry.size);
                uLongf size = entry.size;
                if (uncompress(data.data(), &size, entry.data, entry.packed) != Z_OK || size != entry.size) {
                    throw std::runtime_error("menu pack is damaged");
                }
                return data;
            }
            throw std::runtime_error("theme is not in the menu pack");
        }

        std::vector<int> Letters(const std::string& text) {
            std::vector<int> letters;
            for (std::size_t i = 0; i < text.size();) {
                const auto first = static_cast<unsigned char>(text[i]);
                const int length = first < 0x80 ? 1 : first >= 0xF0 ? 4 : first >= 0xE0 ? 3 : 2;
                int letter = length == 1 ? first : first & (0xFF >> (length + 1));
                for (int k = 1; k < length && i + k < text.size(); ++k) letter = letter << 6 | (text[i + k] & 0x3F);
                letters.push_back(letter);
                i += length;
            }
            return letters;
        }

        struct Row {
            int first = 0;
            int last = 0;
            float width = 0.0f;
        };
    }

    float ToLinear(float value) { return value <= 0.04045f ? value / 12.92f : std::pow((value + 0.055f) / 1.055f, 2.4f); }
    float ToGamma(float value) { return value <= 0.0031308f ? value * 12.92f : 1.055f * std::pow(value, 1.0f / 2.4f) - 0.055f; }

    int Theme::Find(int parent, const std::string& child) const {
        if (parent < 0) return -1;
        for (std::size_t i = 0; i < nodes.size(); ++i) {
            if (nodes[i].parent == parent && nodes[i].name == child) return static_cast<int>(i);
        }
        return -1;
    }

    int Theme::Find(const std::string& path) const {
        int node = 0;
        for (std::size_t start = 0; start <= path.size() && node >= 0;) {
            const std::size_t stop = std::min(path.find('/', start), path.size());
            node = Find(node, path.substr(start, stop - start));
            start = stop + 1;
        }
        return node;
    }

    std::vector<int> Theme::Children(int parent) const {
        std::vector<int> list;
        for (std::size_t i = 0; i < nodes.size(); ++i) if (nodes[i].parent == parent) list.push_back(static_cast<int>(i));
        return list;
    }

    std::string NameFor(const std::string& display) {
        for (const Entry& entry : Entries()) if (Lower(entry.display) == Lower(display)) return entry.name;
        return "hamburburcanvas";
    }

    std::unique_ptr<Theme> LoadTheme(const std::string& name) {
        const std::vector<std::uint8_t> data = Unpack(name);
        Reader reader{data.data(), data.data() + data.size()};
        auto theme = std::make_unique<Theme>();
        theme->name = name;
        reader.Floats(theme->position);
        reader.Floats(theme->rotation);
        reader.Floats(theme->main);
        reader.Take(sizeof(float));
        reader.Floats(theme->second);
        reader.Take(sizeof(float));
        theme->keyboardHeight = reader.Float();
        theme->canvas = reader.Int() != 0;
        reader.Take(6 * sizeof(float));
        theme->atlas = reader.Picture();
        theme->ramps.resize(reader.Count());
        for (Ramp& ramp : theme->ramps) {
            ramp.name = reader.String();
            ramp.x = reader.Int();
            ramp.y = reader.Int();
            ramp.width = reader.Int();
            ramp.height = reader.Int();
        }
        theme->extras.resize(reader.Count());
        for (Extra& extra : theme->extras) {
            extra.effect = static_cast<Effect>(reader.Int());
            extra.clamp = reader.Int() != 0;
            reader.Floats(extra.params);
            extra.image = reader.Picture();
        }
        theme->meshes.resize(reader.Count());
        for (Mesh& mesh : theme->meshes) {
            const std::size_t vertices = reader.Count();
            const std::size_t indices = reader.Count();
            mesh.positions = reader.Many<float>(vertices * 3);
            mesh.uvs = reader.Many<float>(vertices * 2);
            mesh.colours = reader.Many<std::uint8_t>(vertices * 4);
            mesh.triangles = reader.Many<std::uint16_t>(indices);
            if (indices % 2) reader.Take(2);
        }
        theme->fonts.resize(reader.Count());
        for (Font& font : theme->fonts) {
            font.ascent = reader.Float();
            font.descent = reader.Float();
            font.line = reader.Float();
            const std::size_t count = reader.Count();
            for (std::size_t i = 0; i < count; ++i) {
                Glyph& glyph = font.glyphs[reader.Int()];
                glyph.advance = reader.Float();
                reader.Floats(glyph.box);
                reader.Floats(glyph.uv);
            }
        }
        theme->texts.resize(reader.Count());
        for (Text& text : theme->texts) {
            text.text = reader.String();
            text.font = reader.Int();
            text.autoSize = reader.Int() != 0;
            text.style = reader.Int();
            text.horizontal = reader.Int();
            text.vertical = reader.Int();
            text.wrap = reader.Int() != 0;
            text.size = reader.Float();
            text.smallest = reader.Float();
            text.largest = reader.Float();
            text.unit = reader.Float();
            reader.Take(2 * sizeof(float));
            reader.Floats(text.rect);
            for (auto& corner : text.corners) reader.Floats(corner);
            text.tints.resize(reader.Count());
            for (auto& tint : text.tints) reader.Floats(tint);
        }
        theme->nodes.resize(reader.Count());
        for (Node& node : theme->nodes) {
            node.name = reader.String();
            node.parent = reader.Int();
            node.active = reader.Int() != 0;
            reader.Floats(node.position);
            reader.Floats(node.rotation);
            reader.Floats(node.scale);
            node.parts.resize(reader.Count());
            for (Part& part : node.parts) {
                part.mesh = reader.Int();
                part.material = reader.Int();
            }
            node.touchable = reader.Int() != 0;
            if (node.touchable) {
                reader.Floats(node.centre);
                reader.Floats(node.extents);
            }
            node.text = reader.Int();
        }
        return theme;
    }

    std::vector<Clip> LoadClips(const std::string& entry) {
        const std::vector<std::uint8_t> data = Unpack(entry);
        Reader reader{data.data(), data.data() + data.size()};
        std::vector<Clip> clips(reader.Count());
        for (Clip& clip : clips) {
            clip.name = reader.String();
            clip.samples = reader.Many<std::int16_t>(reader.Count());
            while ((reader.at - data.data()) % 4 != 0) reader.Take(1);
        }
        return clips;
    }

    EmoteBook LoadEmotes() {
        Reader packed{hamburbur_emotes, hamburbur_emotes_end};
        if (std::memcmp(packed.Take(4), "HBEM", 4) != 0) throw std::runtime_error("emote pack is damaged");
        std::vector<std::uint8_t> data(static_cast<std::size_t>(packed.Int()));
        uLongf size = static_cast<uLongf>(data.size());
        if (uncompress(data.data(), &size, packed.at, static_cast<uLong>(packed.end - packed.at)) != Z_OK || size != data.size()) {
            throw std::runtime_error("emote pack is damaged");
        }
        Reader reader{data.data(), data.data() + data.size()};
        EmoteBook book;
        book.pages.resize(reader.Count());
        book.motions.resize(reader.Count());
        for (EmotePage& page : book.pages) {
            page.title = reader.String();
            page.emotes.resize(reader.Count());
            for (EmoteEntry& emote : page.emotes) {
                emote.name = reader.String();
                emote.motion = reader.Int();
                if (emote.motion < 0 || emote.motion >= static_cast<int>(book.motions.size())) throw std::runtime_error("emote pack is damaged");
            }
        }
        for (Motion& motion : book.motions) {
            motion.frames = reader.Int();
            motion.loop = reader.Int() != 0;
            motion.rate = reader.Float();
            if (motion.frames < 2) throw std::runtime_error("emote pack is damaged");
            const std::size_t count = static_cast<std::size_t>(motion.frames) * Motion::kValues;
            const std::uint8_t* low = reader.Take(count * 2);
            const std::uint8_t* high = low + count;
            motion.samples.resize(count);
            for (int value = 0; value < Motion::kValues; ++value) {
                std::uint16_t sum = 0;
                for (int frame = 0; frame < motion.frames; ++frame) {
                    const std::size_t source = static_cast<std::size_t>(value) * motion.frames + frame;
                    sum = static_cast<std::uint16_t>(sum + (low[source] | high[source] << 8));
                    motion.samples[static_cast<std::size_t>(frame) * Motion::kValues + value] = static_cast<std::int16_t>(sum);
                }
            }
        }
        return book;
    }

    std::vector<Quad> Layout(const Text& text, const Font& font, const std::string& value) {
        constexpr int kLowerCase = 8;
        constexpr int kUpperCase = 16;
        std::vector<int> letters = Letters(value);
        for (int& letter : letters) {
            if (letter > 127) continue;
            if (text.style & kUpperCase) letter = std::toupper(letter);
            else if (text.style & kLowerCase) letter = std::tolower(letter);
        }
        while (!letters.empty() && letters.back() == '\n') letters.pop_back();
        const int count = static_cast<int>(letters.size());
        const auto advance = [&](int letter) {
            const auto found = font.glyphs.find(letter);
            return found == font.glyphs.end() ? 0.0f : found->second.advance;
        };
        const float width = text.rect[2] - text.rect[0];
        const float height = text.rect[3] - text.rect[1];

        std::vector<Row> rows;
        const auto arrange = [&](float scale) {
            rows.clear();
            Row row;
            bool filled = false;
            for (int i = 0; i <= count;) {
                int stop = i;
                float word = 0.0f;
                while (stop < count && letters[stop] != ' ' && letters[stop] != '\n') word += advance(letters[stop++]) * scale;
                const float space = advance(' ') * scale;
                if (filled && text.wrap && row.width + space + word > width) {
                    rows.push_back(row);
                    row = {i, stop, word};
                } else if (filled) {
                    row.last = stop;
                    row.width += space + word;
                } else {
                    row = {i, stop, word};
                }
                filled = true;
                if (stop >= count) break;
                if (letters[stop] == '\n') {
                    rows.push_back(row);
                    filled = false;
                }
                i = stop + 1;
                if (!filled) row = {i, i, 0.0f};
            }
            rows.push_back(row);
            return ((font.ascent - font.descent) + static_cast<float>(rows.size() - 1) * font.line) * scale;
        };

        float size = text.size;
        if (text.autoSize) {
            float low = text.smallest;
            float high = text.largest;
            for (int step = 0; step < 14; ++step) {
                const float middle = (low + high) * 0.5f;
                bool fits = arrange(middle * text.unit) <= height * 1.0001f;
                for (const Row& row : rows) fits = fits && row.width <= width * 1.0001f;
                (fits ? low : high) = middle;
            }
            size = low;
        }
        const float scale = size * text.unit;
        const float total = arrange(scale);
        constexpr int kTop = 256;
        constexpr int kBottom = 1024;
        float top = (text.rect[1] + text.rect[3] + total) * 0.5f;
        if (text.vertical == kTop) top = text.rect[3];
        else if (text.vertical == kBottom) top = text.rect[1] + total;

        std::vector<Quad> quads;
        float y = top - font.ascent * scale;
        for (const Row& row : rows) {
            float x = (text.rect[0] + text.rect[2] - row.width) * 0.5f;
            if (text.horizontal == 1 || text.horizontal == 8) x = text.rect[0];
            else if (text.horizontal == 4) x = text.rect[2] - row.width;
            for (int i = row.first; i < row.last; ++i) {
                const auto found = font.glyphs.find(letters[i]);
                if (found == font.glyphs.end()) continue;
                const Glyph& glyph = found->second;
                if (glyph.box[2] > glyph.box[0]) {
                    quads.push_back({{x + glyph.box[0] * scale, y + glyph.box[1] * scale, x + glyph.box[2] * scale, y + glyph.box[3] * scale}, glyph.uv, i});
                }
                x += glyph.advance * scale;
            }
            y -= font.line * scale;
        }
        return quads;
    }

    void Recolour(Theme& theme, const std::string& name, const std::array<float, 3>& colour) {
        for (const Ramp& ramp : theme.ramps) {
            if (ramp.name != name) continue;
            for (int y = 0; y < ramp.height; ++y) {
                for (int x = 0; x < ramp.width; ++x) {
                    const float shade = 0.42f + 0.64f * static_cast<float>(x) / static_cast<float>(ramp.width - 1);
                    std::uint8_t* pixel = &theme.atlas.pixels[4 * (static_cast<std::size_t>(ramp.y + y) * theme.atlas.width + ramp.x + x)];
                    for (int c = 0; c < 3; ++c) {
                        pixel[c] = static_cast<std::uint8_t>(std::lround(std::clamp(ToGamma(std::min(ToLinear(colour[c]) * shade, 1.0f)), 0.0f, 1.0f) * 255.0f));
                    }
                }
            }
        }
    }
}
