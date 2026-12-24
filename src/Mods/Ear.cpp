#include "Ear.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace Hamburbur {
    namespace {
        constexpr float kSoftest = -58.0f;
        constexpr float kOverNoise = 8.0f;
        constexpr float kStayOverNoise = 5.0f;
        constexpr float kBehindVoice = 17.0f;
        constexpr float kTarget = -20.0f;
        constexpr float kMostGain = 36.0f;
        constexpr float kShut = 0.06f;
        constexpr float kNoiseRise = 0.02f;
        constexpr float kMuted = -85.0f;
        constexpr int kStartBlocks = 4;
        constexpr int kLeadBlocks = 35;
        constexpr int kLookBlocks = 12;
        constexpr int kEndBlocks = 60;
        constexpr int kLongest = 1200;

        float Loudness(float power) { return 10.0f * std::log10(power + 1e-12f); }
        float Gain(float level) { return std::pow(10.0f, level / 20.0f); }
    }

    void Resampler::Prepare(int rate) {
        constexpr double kPi = std::numbers::pi;
        from = rate;
        step = static_cast<double>(rate) / kRate;
        const double cut = std::min(1.0, 1.0 / step) * 0.94;
        const int half = static_cast<int>(std::ceil(12.0 / cut));
        length = half * 2;
        filter.assign(static_cast<std::size_t>(length) * (kSteps + 1), 0.0f);
        for (int part = 0; part <= kSteps; ++part) {
            float* row = filter.data() + part * length;
            double sum = 0.0;
            for (int i = 0; i < length; ++i) {
                const double x = i - half + 1 - static_cast<double>(part) / kSteps;
                const double angle = kPi * x * cut;
                const double window = 0.5 + 0.5 * std::cos(kPi * std::clamp(x / half, -1.0, 1.0));
                row[i] = static_cast<float>((std::abs(angle) < 1e-9 ? 1.0 : std::sin(angle) / angle) * window);
                sum += row[i];
            }
            for (int i = 0; i < length; ++i) row[i] = static_cast<float>(row[i] / sum);
        }
        history.assign(static_cast<std::size_t>(length) * 2, 0.0f);
        at = 0;
        wait = 0.0;
    }

    void Resampler::Put(float value, std::vector<float>& out) {
        history[static_cast<std::size_t>(at)] = history[static_cast<std::size_t>(at + length)] = value;
        at = (at + 1) % length;
        for (wait -= 1.0; wait < 0.0; wait += step) {
            const float* row = filter.data() + static_cast<int>(std::lround((1.0 + wait) * kSteps)) * length;
            const float* past = history.data() + at;
            float sum = 0.0f;
            for (int i = 0; i < length; ++i) sum += past[i] * row[i];
            out.push_back(sum);
        }
    }

    void Ear::Send(const Block& block, bool voice) {
        const float wanted = Gain(std::clamp(kTarget - std::max(usual, top), -12.0f, kMostGain));
        const float target = voice ? 1.0f : kShut;
        for (const float sample : block.samples) {
            gain += (wanted - gain) * 0.0005f;
            open += (target - open) * (target > open ? 0.02f : 0.004f);
            ready.push_back(static_cast<std::int16_t>(std::clamp(sample * gain * open * 32767.0f, -32768.0f, 32767.0f)));
        }
    }

    void Ear::Take(const std::function<void()>& end) {
        const Block& newest = ahead.back();
        if (newest.level > kMuted) floorLevel = newest.level < floorLevel ? floorLevel + (newest.level - floorLevel) * 0.2f : floorLevel + kNoiseRise;
        floorLevel = std::max(floorLevel, -80.0f);
        const float start = std::max(kSoftest, floorLevel + kOverNoise);
        if (!talking) {
            loud = newest.level > start ? loud + 1 : 0;
            if (loud < kStartBlocks) {
                if (ahead.size() > kLeadBlocks) ahead.erase(ahead.begin());
                return;
            }
            talking = true;
            top = newest.level;
            gain = Gain(std::clamp(kTarget - std::max(usual, top), -12.0f, kMostGain));
            open = kShut;
            quiet = sent = 0;
        }
        top = std::max(top, newest.level);
        const auto speaks = [&](const Block& block) { return block.level > std::max({kSoftest - 3.0f, floorLevel + kStayOverNoise, top - kBehindVoice}); };
        quiet = speaks(newest) ? 0 : quiet + 1;
        while (ahead.size() > kLookBlocks) {
            Send(ahead.front(), std::any_of(ahead.begin(), ahead.end(), speaks));
            ahead.erase(ahead.begin());
            ++sent;
        }
        if (quiet < kEndBlocks && sent < kLongest) return;
        usual += (std::max(top, -55.0f) - usual) * 0.5f;
        talking = false;
        loud = 0;
        top = -120.0f;
        end();
    }

    void Ear::Listen(const std::vector<float>& samples, const std::function<void(const std::vector<std::int16_t>&)>& hear, const std::function<void()>& end) {
        const auto flush = [&] {
            if (!ready.empty()) hear(ready);
            ready.clear();
        };
        for (const float sample : samples) {
            lowOut = sample - lowIn + 0.97f * lowOut;
            lowIn = sample;
            rest.push_back(lowOut);
            if (rest.size() < kBlock) continue;
            Block block;
            float power = 0.0f;
            for (std::size_t i = 0; i < kBlock; ++i) {
                block.samples[i] = rest[i];
                power += rest[i] * rest[i];
            }
            rest.clear();
            block.level = Loudness(power / kBlock);
            ahead.push_back(block);
            Take([&] {
                flush();
                end();
            });
        }
        flush();
    }
}
