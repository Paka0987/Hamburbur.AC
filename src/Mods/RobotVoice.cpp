#include "RobotVoice.hpp"
#include "Pronunciations.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <map>
#include <random>
#include <string_view>

namespace Hamburbur::RobotVoice {
    namespace {
        constexpr double kPi = 3.14159265358979323846;
        constexpr int kFrame = kRate / 200;
        constexpr double kPitch = 118.0;

        struct Shape {
            float f1;
            float f2;
            float f3;
            float voice;
            float breath;
            float hiss;
            float hissCentre;
            float hissWidth;
            float seconds;
        };

        struct Track {
            std::vector<float> values;

            void Smooth(int width) {
                std::vector<float> next(values.size());
                const int size = static_cast<int>(values.size());
                for (int i = 0; i < size; ++i) {
                    float sum = 0.0f;
                    int count = 0;
                    for (int j = std::max(0, i - width); j <= std::min(size - 1, i + width); ++j, ++count) sum += values[j];
                    next[i] = sum / static_cast<float>(count);
                }
                values = std::move(next);
            }
        };

        struct Resonator {
            double a = 1.0;
            double b = 0.0;
            double c = 0.0;
            double first = 0.0;
            double second = 0.0;

            void Tune(double frequency, double width) {
                const double r = std::exp(-kPi * width / kRate);
                c = -r * r;
                b = 2.0 * r * std::cos(2.0 * kPi * frequency / kRate);
                a = 1.0 - b - c;
            }

            double Run(double input) {
                const double output = a * input + b * first + c * second;
                second = first;
                first = output;
                return output;
            }
        };

        using Shapes = std::vector<Shape>;

        const std::map<std::string_view, Shapes>& Sounds() {
            static const std::map<std::string_view, Shapes> sounds = {
                {"_", {{417, 1363, 3049, 0.00f, 0.00f, 0.000f, 2440, 1954, 0.160f}}},
                {"aa", {{610, 1364, 2626, 1.09f, 0.00f, 0.000f, 2265, 2784, 0.178f}}},
                {"ae", {{577, 1799, 2654, 1.06f, 0.00f, 0.000f, 4967, 3353, 0.155f}}},
                {"ah", {{647, 1470, 2798, 1.05f, 0.00f, 0.000f, 4446, 1231, 0.095f}}},
                {"ao", {{540, 1013, 1908, 1.00f, 0.00f, 0.000f, 3529, 2316, 0.162f}}},
                {"aw", {{685, 1250, 2764, 0.80f, 0.00f, 0.000f, 2277, 1763, 0.116f}, {427, 1088, 2527, 1.16f, 0.00f, 0.000f, 4004, 1246, 0.054f}}},
                {"ax", {{471, 1672, 2334, 0.94f, 0.00f, 0.000f, 4107, 1284, 0.064f}}},
                {"ay", {{714, 1395, 2680, 0.85f, 0.00f, 0.000f, 2324, 3035, 0.088f}, {420, 1971, 2662, 1.16f, 0.00f, 0.000f, 3108, 4318, 0.073f}}},
                {"b", {{220, 964, 2431, 0.06f, 0.00f, 0.000f, 897, 1330, 0.091f}, {257, 653, 2006, 0.30f, 0.00f, 0.070f, 837, 926, 0.007f}}},
                {"ch", {{287, 1873, 2446, 0.00f, 0.00f, 0.000f, 3055, 1043, 0.061f}, {227, 1631, 2497, 0.00f, 0.00f, 0.773f, 3061, 1339, 0.091f}}},
                {"d", {{214, 1630, 2740, 0.22f, 0.00f, 0.000f, 4532, 1855, 0.070f}, {256, 1798, 2613, 0.23f, 0.00f, 0.161f, 1975, 997, 0.012f}}},
                {"dh", {{243, 1452, 2538, 0.39f, 0.00f, 0.069f, 4133, 7129, 0.028f}}},
                {"eh", {{545, 1712, 2751, 1.36f, 0.00f, 0.000f, 2332, 2848, 0.139f}}},
                {"er", {{409, 1365, 1597, 1.84f, 0.00f, 0.000f, 3787, 700, 0.155f}}},
                {"ey", {{513, 1821, 2718, 1.22f, 0.00f, 0.000f, 4055, 2844, 0.068f}, {353, 2025, 2827, 1.24f, 0.00f, 0.000f, 2582, 1726, 0.067f}}},
                {"f", {{308, 1308, 2174, 0.00f, 0.00f, 0.114f, 3299, 5977, 0.079f}}},
                {"g", {{214, 0, 2023, 0.09f, 0.00f, 0.000f, 2353, 855, 0.081f}, {297, 0, 2436, 0.23f, 0.00f, 0.496f, 2131, 1013, 0.028f}}},
                {"h", {{402, 1615, 2568, 0.06f, 0.43f, 0.000f, 2884, 1280, 0.076f}}},
                {"ih", {{403, 1886, 2707, 1.61f, 0.00f, 0.000f, 4995, 1708, 0.081f}}},
                {"iy", {{269, 2284, 2642, 1.45f, 0.00f, 0.000f, 3989, 1355, 0.121f}}},
                {"jh", {{224, 1778, 2557, 0.14f, 0.00f, 0.000f, 1734, 1799, 0.050f}, {279, 2339, 2327, 0.30f, 0.00f, 0.450f, 3112, 717, 0.080f}}},
                {"k", {{297, 0, 2095, 0.00f, 0.00f, 0.000f, 1875, 706, 0.083f}, {325, 0, 2253, 0.00f, 0.15f, 0.326f, 1805, 845, 0.026f}, {364, 0, 2351, 0.00f, 0.32f, 0.047f, 1116, 900, 0.034f}}},
                {"l", {{340, 843, 3460, 0.93f, 0.00f, 0.000f, 2555, 1787, 0.053f}}},
                {"m", {{276, 1265, 2001, 1.09f, 0.00f, 0.000f, 3106, 2469, 0.120f}}},
                {"n", {{282, 1651, 2405, 1.30f, 0.00f, 0.000f, 3542, 1696, 0.112f}}},
                {"ng", {{277, 1932, 2254, 0.94f, 0.00f, 0.000f, 4345, 808, 0.065f}}},
                {"ow", {{568, 1090, 2525, 1.28f, 0.00f, 0.000f, 1701, 2509, 0.080f}, {352, 850, 1771, 1.18f, 0.00f, 0.000f, 1972, 1495, 0.086f}}},
                {"oy", {{537, 1148, 2410, 1.07f, 0.00f, 0.000f, 2324, 1751, 0.141f}, {411, 2032, 2273, 1.00f, 0.00f, 0.000f, 2911, 1844, 0.064f}}},
                {"p", {{328, 873, 1951, 0.00f, 0.00f, 0.000f, 1094, 1083, 0.095f}, {216, 856, 2500, 0.00f, 0.17f, 0.355f, 1570, 2760, 0.014f}, {473, 953, 2303, 0.00f, 0.40f, 0.000f, 2734, 1218, 0.035f}}},
                {"r", {{322, 1366, 1647, 1.28f, 0.00f, 0.000f, 2620, 4871, 0.070f}}},
                {"s", {{273, 1560, 2300, 0.00f, 0.00f, 0.411f, 4585, 2288, 0.112f}}},
                {"sh", {{309, 2176, 2586, 0.00f, 0.00f, 0.582f, 2900, 608, 0.142f}}},
                {"t", {{284, 1646, 2376, 0.00f, 0.00f, 0.000f, 4315, 4128, 0.088f}, {300, 1654, 2650, 0.00f, 0.10f, 0.402f, 4500, 2019, 0.016f}, {398, 1733, 2722, 0.00f, 0.17f, 0.074f, 3974, 5981, 0.030f}}},
                {"th", {{259, 1319, 1852, 0.00f, 0.00f, 0.059f, 2938, 3839, 0.090f}}},
                {"uh", {{430, 1198, 2363, 0.91f, 0.00f, 0.000f, 3412, 1418, 0.063f}}},
                {"uw", {{320, 1282, 2374, 1.34f, 0.00f, 0.000f, 3226, 1360, 0.094f}}},
                {"v", {{225, 1070, 2877, 0.16f, 0.00f, 0.020f, 5424, 9284, 0.061f}}},
                {"w", {{280, 672, 2278, 0.63f, 0.00f, 0.000f, 2600, 913, 0.077f}}},
                {"y", {{286, 2263, 2879, 0.98f, 0.00f, 0.000f, 4929, 1485, 0.070f}}},
                {"z", {{249, 1535, 2922, 0.25f, 0.00f, 0.259f, 5145, 1304, 0.128f}}},
                {"zh", {{276, 2023, 1990, 0.30f, 0.00f, 0.491f, 2965, 889, 0.128f}}},
            };
            return sounds;
        }

        struct Rule {
            std::string_view letters;
            std::string_view sounds;
        };

        constexpr Rule kRules[] = {
            {"tion", "sh ax n"}, {"sion", "zh ax n"}, {"ture", "ch er"}, {"eigh", "ey"}, {"ough", "ao"}, {"augh", "ao"}, {"tch", "ch"}, {"igh", "ay"},
            {"dge", "jh"}, {"sch", "s k"}, {"air", "eh r"}, {"are", "eh r"}, {"ear", "ih r"}, {"eer", "ih r"}, {"ore", "ao r"}, {"oor", "ao r"}, {"our", "ao r"},
            {"ire", "ay er"}, {"ure", "y uh r"}, {"ing", "ih ng"}, {"ang", "ae ng"}, {"ong", "ao ng"}, {"ung", "ah ng"}, {"ck", "k"}, {"ch", "ch"}, {"sh", "sh"},
            {"th", "th"}, {"ph", "f"}, {"wh", "w"}, {"qu", "k w"}, {"kn", "n"}, {"wr", "r"}, {"gh", "g"}, {"ng", "ng"}, {"nk", "ng k"}, {"ee", "iy"}, {"ea", "iy"},
            {"ai", "ey"}, {"ay", "ey"}, {"ei", "ey"}, {"ey", "iy"}, {"oa", "ow"}, {"oe", "ow"}, {"oo", "uw"}, {"ou", "aw"}, {"ow", "ow"}, {"oi", "oy"}, {"oy", "oy"},
            {"au", "ao"}, {"aw", "ao"}, {"ew", "uw"}, {"ie", "iy"}, {"ue", "uw"}, {"ui", "uw"}, {"ar", "aa r"}, {"er", "er"}, {"ir", "er"}, {"or", "ao r"}, {"ur", "er"},
            {"a", "ae"}, {"b", "b"}, {"c", "k"}, {"d", "d"}, {"e", "eh"}, {"f", "f"}, {"g", "g"}, {"h", "h"}, {"i", "ih"}, {"j", "jh"}, {"k", "k"}, {"l", "l"},
            {"m", "m"}, {"n", "n"}, {"o", "aa"}, {"p", "p"}, {"q", "k"}, {"r", "r"}, {"s", "s"}, {"t", "t"}, {"u", "ah"}, {"v", "v"}, {"w", "w"}, {"x", "k s"},
            {"y", "iy"}, {"z", "z"},
        };

        bool Vowel(char c) { return std::string_view("aeiouy").find(c) != std::string_view::npos; }

        void Add(std::vector<std::string_view>& sounds, std::string_view list) {
            while (!list.empty()) {
                const std::size_t end = std::min(list.find(' '), list.size());
                sounds.push_back(list.substr(0, end));
                list.remove_prefix(std::min(end + 1, list.size()));
            }
        }

        void Guess(std::vector<std::string_view>& sounds, const std::string& word) {
            constexpr std::string_view kLong[] = {"ey", "iy", "ay", "ow", "uw"};
            if (word.size() == 1 || std::none_of(word.begin(), word.end(), Vowel)) {
                for (const char c : word) {
                    const auto letter = Pronunciations().find(std::string(1, c));
                    if (letter != Pronunciations().end()) Add(sounds, letter->second);
                }
                return;
            }
            for (std::size_t i = 0; i < word.size();) {
                const std::string_view rest = std::string_view(word).substr(i);
                const std::size_t kind = std::string_view("aeiou").find(rest[0]);
                if (i > 0 && rest[0] == word[i - 1] && !Vowel(rest[0])) {
                    ++i;
                    continue;
                }
                if (rest == "e" && word.size() > 2) break;
                if (rest[0] == 'c' && rest.size() > 1 && std::string_view("eiy").find(rest[1]) != std::string_view::npos) {
                    sounds.push_back("s");
                    ++i;
                    continue;
                }
                if (rest[0] == 'y' && i == 0) {
                    sounds.push_back("y");
                    ++i;
                    continue;
                }
                if (kind != std::string_view::npos && ((rest.size() == 3 && !Vowel(rest[1]) && rest[2] == 'e') || (rest.size() == 1 && kind != 0))) {
                    sounds.push_back(kLong[kind]);
                    ++i;
                    continue;
                }
                const Rule* rule = std::find_if(std::begin(kRules), std::end(kRules), [&](const Rule& entry) { return rest.starts_with(entry.letters); });
                if (rule == std::end(kRules)) {
                    ++i;
                    continue;
                }
                Add(sounds, rule->sounds);
                i += rule->letters.size();
            }
        }

        bool SayPlural(std::vector<std::string_view>& sounds, const std::string& word) {
            if (word.size() < 4 || word.back() != 's') return false;
            const auto& known = Pronunciations();
            const auto stem = [&](std::size_t cut, const char* add) { return known.find(word.substr(0, word.size() - cut) + add); };
            auto found = stem(1, "");
            if (found == known.end() && word.ends_with("ies")) found = stem(3, "y");
            const bool longer = found == known.end();
            if (longer) found = word.ends_with("es") ? stem(2, "") : known.end();
            if (found == known.end()) return false;
            Add(sounds, found->second);
            const std::string_view last = sounds.back();
            const auto among = [&](std::initializer_list<std::string_view> list) { return std::find(list.begin(), list.end(), last) != list.end(); };
            if (among({"s", "z", "sh", "ch", "jh", "zh"})) Add(sounds, "ih z");
            else sounds.push_back(among({"p", "t", "k", "f", "th"}) ? "s" : "z");
            return true;
        }

        std::vector<std::string_view> Sounded(const std::string& text) {
            constexpr const char* kDigits[] = {"zero", "one", "two", "three", "four", "five", "six", "seven", "eight", "nine"};
            std::vector<std::string_view> sounds{"_"};
            const auto& known = Pronunciations();
            const auto say = [&](std::string& word) {
                if (word.empty()) return;
                const auto found = known.find(word);
                if (found != known.end()) Add(sounds, found->second);
                else if (!SayPlural(sounds, word)) Guess(sounds, word);
                word.clear();
            };
            std::string word;
            for (const char raw : text) {
                const char c = static_cast<char>(std::tolower(static_cast<unsigned char>(raw)));
                if (c >= 'a' && c <= 'z') {
                    word += c;
                    continue;
                }
                if (c == '\'') continue;
                say(word);
                if (c >= '0' && c <= '9') Add(sounds, known.at(kDigits[c - '0']));
                else if ((c == '.' || c == ',' || c == '?' || c == '!') && sounds.back() != "_") sounds.push_back("_");
            }
            say(word);
            sounds.push_back("_");
            return sounds;
        }
    }

    std::vector<std::int16_t> Say(const std::string& text) {
        const std::vector<std::string_view> names = Sounded(text);
        std::array<Track, 8> tracks;
        for (std::size_t i = 0; i < names.size(); ++i) {
            const auto found = Sounds().find(names[i]);
            if (found == Sounds().end()) continue;
            float following = 1700.0f;
            for (const std::size_t other : {i + 1, i - 1}) {
                const auto near = other < names.size() ? Sounds().find(names[other]) : Sounds().end();
                if (near == Sounds().end() || near->second[0].f2 <= 0.0f) continue;
                following = std::clamp(near->second[0].f2 + 150.0f, 1000.0f, 2400.0f);
                break;
            }
            const bool last = i + 2 == names.size() || (i + 1 < names.size() && names[i + 1] == "_");
            for (Shape shape : found->second) {
                if (shape.f2 <= 0.0f) {
                    shape.f2 = following;
                    shape.hissCentre = following;
                }
                const float stretch = last && shape.voice > 0.6f ? 1.35f : 1.0f;
                const int frames = std::max(2, static_cast<int>(std::lround(shape.seconds * 1.1f * stretch * kRate / kFrame)));
                const float values[] = {shape.f1, shape.f2, shape.f3, shape.voice, shape.breath, shape.hiss, shape.hissCentre, shape.hissWidth};
                for (std::size_t t = 0; t < tracks.size(); ++t) tracks[t].values.insert(tracks[t].values.end(), frames, values[t]);
            }
        }
        for (int t = 0; t < 3; ++t) {
            tracks[t].Smooth(6);
            tracks[t].Smooth(4);
        }
        tracks[3].Smooth(2);
        for (int t = 4; t < 6; ++t) tracks[t].Smooth(1);

        const std::size_t frames = tracks[0].values.size();
        std::vector<double> wave;
        wave.reserve(frames * kFrame);
        std::array<Resonator, 5> mouth;
        Resonator noise;
        std::minstd_rand random(7);
        std::uniform_real_distribution<double> white(-1.0, 1.0);
        double phase = 0.0;
        double before = 0.0;
        double soft = 0.0;
        double lastHiss = 0.0;
        for (std::size_t frame = 0; frame < frames; ++frame) {
            const auto at = [&](int t) { return static_cast<double>(tracks[t].values[frame]); };
            mouth[0].Tune(at(0), 70.0);
            mouth[1].Tune(at(1), 90.0);
            mouth[2].Tune(at(2), 130.0);
            mouth[3].Tune(3500.0, 250.0);
            mouth[4].Tune(4600.0, 350.0);
            noise.Tune(at(6), at(7));
            const double gone = static_cast<double>(frame) / static_cast<double>(frames);
            const double pitch = kPitch * (1.08 - 0.2 * gone + 0.03 * std::sin(static_cast<double>(frame) * 0.07));
            for (int i = 0; i < kFrame; ++i) {
                phase += pitch / kRate;
                if (phase >= 1.0) phase -= 1.0;
                constexpr double kOpen = 0.4;
                constexpr double kClose = 0.46;
                double flow = 0.0;
                if (phase < kOpen) flow = 0.5 * (1.0 - std::cos(kPi * phase / kOpen));
                else if (phase < kClose) flow = std::cos(0.5 * kPi * (phase - kOpen) / (kClose - kOpen));
                const double pulse = (flow - before) * 5.0;
                before = flow;
                const double hiss = white(random);
                double value = pulse * at(3) + hiss * at(4) * 0.35;
                soft = value * 1.6 - soft * 0.6;
                value = soft;
                for (Resonator& part : mouth) value = part.Run(value);
                const double rough = noise.Run(hiss - 0.9 * lastHiss) * at(5) * 0.1;
                lastHiss = hiss;
                wave.push_back(value * 0.9 + rough * (1.0 - 0.4 * at(3) * flow));
            }
        }
        double peak = 0.001;
        for (const double value : wave) peak = std::max(peak, std::abs(value));
        std::vector<std::int16_t> samples;
        samples.reserve(wave.size());
        for (const double value : wave) samples.push_back(static_cast<std::int16_t>(value / peak * 30000.0 + white(random) * 40.0));
        return samples;
    }
}
