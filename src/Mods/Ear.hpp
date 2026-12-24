#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <vector>

namespace Hamburbur {
    class Resampler {
    public:
        static constexpr int kRate = 16000;

        template <typename T>
        void Add(const T* data, int frames, int channels, int rate, std::vector<float>& out) {
            if (rate != from) Prepare(rate);
            for (int frame = 0; frame < frames; ++frame) {
                float value = 0.0f;
                for (int channel = 0; channel < channels; ++channel) value += static_cast<float>(*data++);
                Put(value * (sizeof(T) == sizeof(std::int16_t) ? 1.0f / 32768.0f : 1.0f) / static_cast<float>(channels), out);
            }
        }

    private:
        static constexpr int kSteps = 32;

        void Prepare(int rate);
        void Put(float value, std::vector<float>& out);

        int from = 0;
        int length = 0;
        int at = 0;
        double step = 1.0;
        double wait = 0.0;
        std::vector<float> history;
        std::vector<float> filter;
    };

    class Ear {
    public:
        bool Talking() const { return talking; }
        void Listen(const std::vector<float>& samples, const std::function<void(const std::vector<std::int16_t>&)>& hear, const std::function<void()>& end);

    private:
        static constexpr std::size_t kBlock = 160;

        struct Block {
            std::array<float, kBlock> samples{};
            float level = -120.0f;
        };

        void Take(const std::function<void()>& end);
        void Send(const Block& block, bool voice);

        std::vector<float> rest;
        std::vector<Block> ahead;
        std::vector<std::int16_t> ready;
        float lowIn = 0.0f;
        float lowOut = 0.0f;
        float floorLevel = -70.0f;
        float top = -120.0f;
        float usual = -30.0f;
        float gain = 1.0f;
        float open = 0.0f;
        int loud = 0;
        int quiet = 0;
        int sent = 0;
        bool talking = false;
    };
}
