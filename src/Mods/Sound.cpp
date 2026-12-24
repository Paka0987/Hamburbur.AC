#include "Sound.hpp"
#include "Core.hpp"
#include "Pack.hpp"
#include "Speech.hpp"

#include <BNMResolve.hpp>

#include <aaudio/AAudio.h>
#include <android/log.h>
#include <dlfcn.h>
#include <dobby.h>
#include <fcntl.h>
#include <link.h>
#include <media/NdkMediaCodec.h>
#include <media/NdkMediaExtractor.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <mutex>
#include <string_view>
#include <thread>
#include <type_traits>
#include <unordered_map>

namespace Hamburbur {
    namespace {
        constexpr int kBoardRate = 48000;
        constexpr double kLongest = 600.0;
        constexpr std::size_t kChunk = 48000;
        constexpr std::size_t kChunks = 600;
        constexpr std::size_t kHeadStart = 4800;
        constexpr double kIdle = 15.0;
        constexpr int kQuiet = 131;
        constexpr double kLoopMatch = 0.025;
        constexpr std::size_t kLongestGap = 4800;
        constexpr const char* kTag = "Hamburbur";

        class Track {
        public:
            Track() = default;
            explicit Track(const std::vector<std::int16_t>& samples) {
                for (const std::int16_t sample : samples) Push(sample);
                Finish();
            }

            bool Push(std::int16_t sample) {
                const std::size_t index = count.load(std::memory_order_relaxed);
                if (index >= kChunk * kChunks) return false;
                auto& chunk = chunks[index / kChunk];
                if (!chunk) chunk = std::make_unique<std::int16_t[]>(kChunk);
                chunk[index % kChunk] = sample;
                if (std::abs(sample) > kQuiet) loud.store(index + 1, std::memory_order_relaxed);
                count.store(index + 1, std::memory_order_release);
                return true;
            }

            void PushTrimmed(std::int16_t sample, bool& room) {
                if (Size() == 0 && std::abs(sample) <= kQuiet) lead.fetch_add(1, std::memory_order_relaxed);
                else room = Push(sample);
            }

            void Finish() { done.store(true, std::memory_order_release); }
            bool Done() const { return done.load(std::memory_order_acquire); }
            std::size_t Size() const { return count.load(std::memory_order_acquire); }
            std::size_t Lead() const { return lead.load(std::memory_order_relaxed); }

            double Repeats(double dance) const {
                if (dance <= 0.0 || !Done()) return 0.0;
                const double ratio = Period() / dance;
                const double whole = std::round(ratio);
                return whole >= 1.0 && std::fabs(ratio - whole) <= whole * kLoopMatch ? whole : 0.0;
            }

            double Period() const {
                const std::size_t whole = Size() + Lead();
                const std::size_t heard = loud.load(std::memory_order_relaxed);
                return static_cast<double>(whole - heard < kLongestGap ? whole : heard);
            }

            float At(std::size_t index) const { return chunks[index / kChunk][index % kChunk]; }

        private:
            std::array<std::unique_ptr<std::int16_t[]>, kChunks> chunks;
            std::atomic<std::size_t> count{0};
            std::atomic<std::size_t> lead{0};
            std::atomic<std::size_t> loud{0};
            std::atomic<bool> done{false};
        };

        using Samples = std::shared_ptr<Track>;

        struct Voice {
            Samples samples;
            double position = 0.0;
            float gain = 1.0f;
        };

        enum Path { WebRtc, Photon };

        struct Board {
            std::string name;
            Samples samples;
            double heard = 0.0;
            double started = 0.0;
            double dance = 0.0;
            double sent[2] = {};
            bool fed[2] = {};
        };

        std::mutex lock;
        std::vector<Voice> voices;
        Board board;
        int request = 0;
        std::string preparedName;
        Samples prepared;
        std::vector<std::string> names;
        bool listed = false;

        std::mutex outputLock;
        AAudioStream* output = nullptr;
        std::atomic<bool> running{false};
        double lastSound = 0.0;

        void (*oldMicrophone)(void*, BNM::Structures::Mono::Array<float>*, int, void*) = nullptr;
        void (*oldGate)(void*, void*, int, int, void*) = nullptr;
        void (*oldOutgoing)(void*, float*, int, int, int, void*) = nullptr;
        int (*oldFilter)(int*, std::int16_t*, int, bool*) = nullptr;
        bool (*oldWrapper)(void*, BNM::Structures::Mono::Array<float>*, void*) = nullptr;
        int (*oldEncoderInit)(void*, int, int, int) = nullptr;
        int (*oldEncode)(void*, const std::int16_t*, int, unsigned char*, int) = nullptr;
        int (*oldEncodeFloat)(void*, const float*, int, unsigned char*, int) = nullptr;
        BNM::Method<int> wrapperRate;
        BNM::Method<int> wrapperChannels;
        std::mutex encoderLock;
        std::unordered_map<void*, std::pair<int, int>> encoders;
        std::atomic<double> lastOutgoing{-10.0};
        std::atomic<double> lastFilter{-10.0};
        std::atomic<double> lastWrapper{-10.0};
        std::ptrdiff_t rateOffset = 0;
        std::ptrdiff_t gateOpenOffset = 0;
        std::ptrdiff_t gateQuietOffset = 0;

        const std::filesystem::path& Folder() {
            static const std::filesystem::path folder = Config::Folder() / "Sounds";
            return folder;
        }

        float Read(const Samples& samples, double position) {
            const auto index = static_cast<std::size_t>(position);
            const std::size_t size = samples->Size();
            if (index >= size) return 0.0f;
            const float now = samples->At(index);
            const float next = index + 1 < size ? samples->At(index + 1) : now;
            return (now + (next - now) * static_cast<float>(position - static_cast<double>(index))) / 32768.0f;
        }

        float Next(const Samples& samples, double& position, double step, double dance) {
            const bool done = samples->Done();
            const auto size = static_cast<double>(samples->Size());
            if (!done && position >= size) return 0.0f;
            if (done && dance > 0.0) {
                const double period = samples->Period();
                if (period > 0.0 && position >= period) position = std::fmod(position, period);
            }
            const float value = Read(samples, position);
            position += step;
            return value;
        }

        aaudio_data_callback_result_t Render(AAudioStream* stream, void*, void* data, std::int32_t frames) {
            auto* out = static_cast<float*>(data);
            const int channels = AAudioStream_getChannelCount(stream);
            const double rate = AAudioStream_getSampleRate(stream);
            const float boardGain = Options::boardHear.On() ? Options::boardVolume.Float() : 0.0f;
            std::scoped_lock guard(lock);
            for (std::int32_t frame = 0; frame < frames; ++frame) {
                float value = 0.0f;
                for (Voice& voice : voices) {
                    value += Next(voice.samples, voice.position, Pack::kClipRate / rate, 0.0) * voice.gain;
                }
                if (board.samples) value += Next(board.samples, board.heard, kBoardRate / rate, board.dance) * boardGain;
                value = std::clamp(value, -1.0f, 1.0f);
                for (int channel = 0; channel < channels; ++channel) *out++ = value;
            }
            std::erase_if(voices, [](const Voice& voice) { return voice.position >= static_cast<double>(voice.samples->Size()); });
            const bool playing = !voices.empty() || (board.samples && (board.dance > 0.0 || !board.samples->Done() || board.heard < static_cast<double>(board.samples->Size())));
            const double now = Runtime::Now();
            if (playing) lastSound = now;
            if (now - lastSound < kIdle) return AAUDIO_CALLBACK_RESULT_CONTINUE;
            running = false;
            return AAUDIO_CALLBACK_RESULT_STOP;
        }

        void Failed(AAudioStream*, void*, aaudio_result_t) { running = false; }

        void EnsureOutput() {
            std::scoped_lock guard(outputLock);
            if (running.load()) return;
            if (output) AAudioStream_close(output);
            output = nullptr;
            {
                std::scoped_lock soundGuard(lock);
                lastSound = Runtime::Now();
            }
            AAudioStreamBuilder* builder = nullptr;
            if (AAudio_createStreamBuilder(&builder) != AAUDIO_OK) return;
            AAudioStreamBuilder_setFormat(builder, AAUDIO_FORMAT_PCM_FLOAT);
            AAudioStreamBuilder_setChannelCount(builder, 2);
            AAudioStreamBuilder_setPerformanceMode(builder, AAUDIO_PERFORMANCE_MODE_LOW_LATENCY);
            AAudioStreamBuilder_setDataCallback(builder, Render, nullptr);
            AAudioStreamBuilder_setErrorCallback(builder, Failed, nullptr);
            const aaudio_result_t opened = AAudioStreamBuilder_openStream(builder, &output);
            AAudioStreamBuilder_delete(builder);
            if (opened != AAUDIO_OK) {
                output = nullptr;
                return;
            }
            running = true;
            if (AAudioStream_requestStart(output) != AAUDIO_OK) running = false;
        }

        void PlayClip(const std::string& name) {
            static const auto clips = [] {
                std::vector<std::pair<std::string, Samples>> list;
                for (Pack::Clip& clip : Pack::LoadClips()) {
                    list.emplace_back(clip.name, std::make_shared<Track>(clip.samples));
                }
                return list;
            }();
            const float gain = Options::soundVolume.Float();
            if (gain <= 0.0f) return;
            for (const auto& [clip, samples] : clips) {
                if (clip != name) continue;
                {
                    std::scoped_lock guard(lock);
                    if (voices.size() < 16) voices.push_back({samples, 0.0, gain});
                }
                EnsureOutput();
                return;
            }
        }

        float Sample(const std::uint8_t* data, int encoding) {
            switch (encoding) {
                case 4: {
                    float value;
                    std::memcpy(&value, data, 4);
                    return value;
                }
                case 21: return static_cast<float>(static_cast<std::int32_t>(data[0] << 8 | data[1] << 16 | static_cast<std::uint32_t>(data[2]) << 24)) / 2147483648.0f;
                case 22: {
                    std::int32_t value;
                    std::memcpy(&value, data, 4);
                    return static_cast<float>(value) / 2147483648.0f;
                }
                default: {
                    std::int16_t value;
                    std::memcpy(&value, data, 2);
                    return static_cast<float>(value) / 32768.0f;
                }
            }
        }

        int Width(int encoding) { return encoding == 4 || encoding == 22 ? 4 : encoding == 21 ? 3 : 2; }

        void ReadFormat(AMediaFormat* format, int& rate, int& channels, int& encoding) {
            AMediaFormat_getInt32(format, AMEDIAFORMAT_KEY_SAMPLE_RATE, &rate);
            AMediaFormat_getInt32(format, AMEDIAFORMAT_KEY_CHANNEL_COUNT, &channels);
            AMediaFormat_getInt32(format, "pcm-encoding", &encoding);
            rate = std::clamp(rate, 4000, 384000);
            channels = std::clamp(channels, 1, 16);
        }

        void Drain(AMediaExtractor* extractor, AMediaCodec* codec, int& rate, int& channels, const Samples& track) {
            std::int64_t read = 0;
            std::int64_t written = 0;
            float previous = 0.0f;
            const auto push = [&](float value) {
                const double step = static_cast<double>(rate) / kBoardRate;
                if (read == 0) previous = value;
                for (double at = static_cast<double>(written) * step; at <= static_cast<double>(read); at = static_cast<double>(++written) * step) {
                    const float part = static_cast<float>(at - static_cast<double>(read - 1));
                    const float mixed = previous + (value - previous) * part;
                    bool space = true;
                    track->PushTrimmed(static_cast<std::int16_t>(std::clamp(mixed, -1.0f, 1.0f) * 32767.0f), space);
                    if (!space) return false;
                }
                previous = value;
                ++read;
                return true;
            };
            bool room = true;
            int encoding = 2;
            bool sentAll = false;
            int stalls = 0;
            while (stalls < 200 && room && track.use_count() > 1) {
                if (!sentAll) {
                    const ssize_t slot = AMediaCodec_dequeueInputBuffer(codec, 5000);
                    if (slot >= 0) {
                        std::size_t capacity = 0;
                        std::uint8_t* buffer = AMediaCodec_getInputBuffer(codec, slot, &capacity);
                        const ssize_t size = buffer ? AMediaExtractor_readSampleData(extractor, buffer, capacity) : -1;
                        sentAll = size < 0;
                        AMediaCodec_queueInputBuffer(codec, slot, 0, sentAll ? 0 : size, sentAll ? 0 : AMediaExtractor_getSampleTime(extractor),
                                                     sentAll ? AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM : 0);
                        if (!sentAll) AMediaExtractor_advance(extractor);
                    }
                }
                AMediaCodecBufferInfo info{};
                const ssize_t slot = AMediaCodec_dequeueOutputBuffer(codec, &info, 5000);
                if (slot == AMEDIACODEC_INFO_OUTPUT_FORMAT_CHANGED) {
                    AMediaFormat* format = AMediaCodec_getOutputFormat(codec);
                    ReadFormat(format, rate, channels, encoding);
                    AMediaFormat_delete(format);
                }
                if (slot < 0) {
                    ++stalls;
                    continue;
                }
                stalls = 0;
                std::size_t capacity = 0;
                const std::uint8_t* buffer = AMediaCodec_getOutputBuffer(codec, slot, &capacity);
                const int width = Width(encoding);
                const int frames = buffer ? info.size / (width * channels) : 0;
                const std::uint8_t* at = buffer + info.offset;
                for (int frame = 0; frame < frames; ++frame) {
                    float sum = 0.0f;
                    for (int channel = 0; channel < channels; ++channel, at += width) sum += Sample(at, encoding);
                    room = room && push(sum / static_cast<float>(channels));
                }
                AMediaCodec_releaseOutputBuffer(codec, slot, false);
                if (info.flags & AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM) break;
                if (static_cast<double>(read) > kLongest * rate) break;
            }
        }

        void Decode(const std::filesystem::path& path, const Samples& track) {
            const int file = open(path.c_str(), O_RDONLY | O_CLOEXEC);
            if (file < 0) return;
            struct stat status{};
            fstat(file, &status);
            int rate = kBoardRate;
            int channels = 1;
            AMediaExtractor* extractor = AMediaExtractor_new();
            if (AMediaExtractor_setDataSourceFd(extractor, file, 0, status.st_size) == AMEDIA_OK) {
                for (std::size_t index = 0; index < AMediaExtractor_getTrackCount(extractor); ++index) {
                    AMediaFormat* format = AMediaExtractor_getTrackFormat(extractor, index);
                    const char* mime = nullptr;
                    const bool audio = AMediaFormat_getString(format, AMEDIAFORMAT_KEY_MIME, &mime) && std::strncmp(mime, "audio/", 6) == 0;
                    AMediaCodec* codec = audio ? AMediaCodec_createDecoderByType(mime) : nullptr;
                    if (codec) {
                        int encoding = 2;
                        ReadFormat(format, rate, channels, encoding);
                        AMediaExtractor_selectTrack(extractor, index);
                        if (AMediaCodec_configure(codec, format, nullptr, nullptr, 0) == AMEDIA_OK && AMediaCodec_start(codec) == AMEDIA_OK) {
                            Drain(extractor, codec, rate, channels, track);
                            AMediaCodec_stop(codec);
                        }
                        AMediaCodec_delete(codec);
                    }
                    AMediaFormat_delete(format);
                    if (audio) break;
                }
            }
            AMediaExtractor_delete(extractor);
            close(file);
        }

        Samples Load(const std::string& name) {
            auto track = std::make_shared<Track>();
            std::thread([name, track] {
                Decode(Folder() / name, track);
                track->Finish();
            }).detach();
            return track;
        }

        bool Finished() {
            return board.samples && board.dance <= 0.0 && board.samples->Done() && Runtime::Now() - board.started > static_cast<double>(board.samples->Size()) / kBoardRate + 0.3;
        }

        bool Sending() {
            if (!Options::boardMic.On()) return false;
            std::scoped_lock guard(lock);
            return board.samples && !Finished();
        }

        void Fed(Path path, const char* name) {
            if (board.fed[path]) return;
            board.fed[path] = true;
            __android_log_print(ANDROID_LOG_INFO, kTag, "sound board goes out through %s", name);
        }

        bool Recent(const std::atomic<double>& time) { return Runtime::Now() - time.load() < 1.0; }

        template <typename T>
        void Mix(Path path, const char* name, const void* source, T* data, int count, int channels, int rate) {
            if (Speech::HearsMe() && (path == WebRtc || !Recent(lastOutgoing))) Speech::Own(source, data, count, channels, rate);
            if (!Options::boardMic.On() || !data || count <= 0 || channels <= 0) return;
            if (rate < 8000 || rate > 192000) rate = kBoardRate;
            const float gain = Options::boardVolume.Float();
            std::scoped_lock guard(lock);
            if (!board.samples) return;
            Fed(path, name);
            for (int frame = 0; frame < count / channels; ++frame) {
                const float value = Next(board.samples, board.sent[path], static_cast<double>(kBoardRate) / rate, board.dance) * gain;
                for (int channel = 0; channel < channels; ++channel, ++data) {
                    if constexpr (std::is_same_v<T, std::int16_t>) {
                        *data = static_cast<std::int16_t>(std::clamp(static_cast<float>(*data) + value * 32767.0f, -32768.0f, 32767.0f));
                    } else {
                        *data = std::clamp(*data + value, -1.0f, 1.0f);
                    }
                }
            }
        }


        void NewOutgoing(void* source, float* data, int rate, int channels, int count, void* method) {
            if (data && count > 0 && count <= 192000 && channels > 0) {
                lastOutgoing = Runtime::Now();
                Mix(WebRtc, "WebRTC", source, data, count, channels, rate);
            }
            oldOutgoing(source, data, rate, channels, count, method);
        }

        void NewMicrophone(void* self, BNM::Structures::Mono::Array<float>* samples, int channels, void* method) {
            if (self && samples && channels > 0 && !Recent(lastOutgoing)) {
                int rate = kBoardRate;
                if (rateOffset > 0) std::memcpy(&rate, static_cast<const char*>(self) + rateOffset, sizeof rate);
                Mix(WebRtc, "VoiceSync microphone", self, samples->GetData(), static_cast<int>(samples->GetSize()), channels, rate);
            }
            oldMicrophone(self, samples, channels, method);
        }

        int NewFilter(int* processor, std::int16_t* data, int offset, bool* voice) {
            const int result = oldFilter(processor, data, offset, voice);
            if (!processor || !data) return result;
            lastFilter = Runtime::Now();
            const int rate = processor[0];
            const int channels = processor[1];
            if (rate < 8000 || rate > 192000 || channels < 1 || channels > 8) return result;
            Mix(Photon, "Photon filter", processor, data + offset, rate / 100 * channels, channels, rate);
            if (voice && Sending()) *voice = true;
            return result;
        }

        bool NewWrapper(void* self, BNM::Structures::Mono::Array<float>* samples, void* method) {
            const bool ready = oldWrapper(self, samples, method);
            if (!ready || !self || !samples || Recent(lastFilter) || !Sending()) return ready;
            lastWrapper = Runtime::Now();
            const int rate = wrapperRate.IsValid() ? wrapperRate[self]() : kBoardRate;
            const int channels = wrapperChannels.IsValid() ? wrapperChannels[self]() : 1;
            Mix(Photon, "Photon microphone", self, samples->GetData(), static_cast<int>(samples->GetSize()), channels, rate);
            return ready;
        }

        int NewEncoderInit(void* encoder, int rate, int channels, int application) {
            const int result = oldEncoderInit(encoder, rate, channels, application);
            std::scoped_lock guard(encoderLock);
            encoders[encoder] = {rate, channels};
            return result;
        }

        template <typename T>
        void MixEncoder(void* encoder, const T* data, int frames) {
            if (Recent(lastFilter) || Recent(lastWrapper) || !Sending()) return;
            std::pair<int, int> format{kBoardRate, 1};
            {
                std::scoped_lock guard(encoderLock);
                const auto known = encoders.find(encoder);
                if (known == encoders.end()) return;
                format = known->second;
            }
            Mix(Photon, "Photon encoder", encoder, const_cast<T*>(data), frames * format.second, format.second, format.first);
        }

        int NewEncode(void* encoder, const std::int16_t* data, int frames, unsigned char* out, int size) {
            MixEncoder(encoder, data, frames);
            return oldEncode(encoder, data, frames, out, size);
        }

        int NewEncodeFloat(void* encoder, const float* data, int frames, unsigned char* out, int size) {
            MixEncoder(encoder, data, frames);
            return oldEncodeFloat(encoder, data, frames, out, size);
        }

        void* OpenGameLibrary(const char* name) {
            if (void* library = dlopen(name, RTLD_NOW)) return library;
            std::string folder;
            dl_iterate_phdr([](dl_phdr_info* info, std::size_t, void* data) {
                const std::string_view path = info->dlpi_name ? info->dlpi_name : "";
                const std::size_t end = path.find("libil2cpp.so");
                if (end == std::string_view::npos) return 0;
                *static_cast<std::string*>(data) = path.substr(0, end);
                return 1;
            }, &folder);
            return dlopen((folder + name).c_str(), RTLD_NOW);
        }

        template <typename T>
        bool HookNative(void* library, const char* name, T replacement, T& original) {
            void* target = library ? dlsym(library, name) : nullptr;
            return target && DobbyHook(target, reinterpret_cast<dobby_dummy_func_t>(replacement), reinterpret_cast<dobby_dummy_func_t*>(&original)) == 0;
        }

        void NewGate(void* self, void* samples, int first, int second, void* method) {
            oldGate(self, samples, first, second, method);
            if (!self || !Sending()) return;
            if (gateOpenOffset > 0) *(static_cast<char*>(self) + gateOpenOffset) = 1;
            if (gateQuietOffset > 0) std::memset(static_cast<char*>(self) + gateQuietOffset, 0, sizeof(int));
        }

        void WarnIfUnheard(int ticket) {
            std::this_thread::sleep_for(std::chrono::seconds(2));
            {
                std::scoped_lock guard(lock);
                if (ticket != request || !board.samples || Finished() || board.fed[WebRtc] || board.fed[Photon]) return;
            }
            __android_log_print(ANDROID_LOG_WARN, kTag, "sound board found no open voice stream");
            Runtime::Notify("Sound Board", "Your voice chat is off, only you hear it");
        }

        std::ptrdiff_t Offset(BNM::Class type, const char* name) {
            const auto field = type.GetField(name);
            return field.IsValid() ? static_cast<std::ptrdiff_t>(field.GetOffset()) : 0;
        }
    }

    namespace Sound {
        void MenuOpened() {
            constexpr const char* clips[] = {"openMenu", "DynamicOpen", "UntitledOpen", "SeralythOpen", "minimalOpen", "UiEnter", "Breeze", "QubitOpen", ""};
            PlayClip(clips[Options::menuSound.Int()]);
        }

        void MenuClosed() {
            constexpr const char* clips[] = {"", "DynamicClose", "UntitledClose", "SeralythClose", "minimalClose", "", "", "QubitClose", ""};
            PlayClip(clips[Options::menuSound.Int()]);
        }

        void Pressed() {
            constexpr const char* clips[] = {"Default", "KeyboardClick", "Pop", "Discord", "SmoothClick", "HardClick", "UiEnter", "Wii", "Minecraft",
                                             "untitled", "vividclick", "destiny", "watch", "creamy", "minimalPress", "Boop", "QubitClick", ""};
            PlayClip(clips[Options::pressSound.Int()]);
        }

        void InstallHooks() {
            const BNM::Class microphone("VoiceSync.WebRTC", "MicrophoneCapture");
            if (microphone.IsValid()) {
                rateOffset = Offset(microphone, "_outputSampleRate");
                const auto handle = microphone.GetMethod("HandleDataAvailable", 2);
                if (handle.IsValid()) BNM::BasicHook(handle, NewMicrophone, oldMicrophone);
            }
            const BNM::Class track("Unity.WebRTC", "AudioStreamTrack");
            if (track.IsValid()) {
                const auto outgoing = track.GetMethod("ProcessAudio", 5);
                if (outgoing.IsValid()) BNM::BasicHook(outgoing, NewOutgoing, oldOutgoing);
            }
            const BNM::Class gate("VoiceSync", "SpeechGateDetector");
            if (gate.IsValid()) {
                gateOpenOffset = Offset(gate, "_open");
                gateQuietOffset = Offset(gate, "_quietWindows");
                const auto process = gate.GetMethod("Process", 3);
                if (process.IsValid()) BNM::BasicHook(process, NewGate, oldGate);
            }
            const BNM::Class wrapper("Photon.Voice.Unity", "MicWrapper");
            if (wrapper.IsValid()) {
                wrapperRate = wrapper.GetMethod("get_SamplingRate", 0);
                wrapperChannels = wrapper.GetMethod("get_Channels", 0);
                const auto read = wrapper.GetMethod("Read", 1);
                if (read.IsValid()) BNM::BasicHook(read, NewWrapper, oldWrapper);
            }
            HookNative(OpenGameLibrary("libwebrtc-audio.so"), "webrtc_audio_processor_process", NewFilter, oldFilter);
            void* opus = OpenGameLibrary("libopus_egpv.so");
            if (HookNative(opus, "opus_encoder_init", NewEncoderInit, oldEncoderInit)) {
                HookNative(opus, "opus_encode", NewEncode, oldEncode);
                HookNative(opus, "opus_encode_float", NewEncodeFloat, oldEncodeFloat);
            }
            __android_log_print(ANDROID_LOG_INFO, kTag, "voice hooks: microphone=%d webrtc=%d gate=%d photon microphone=%d filter=%d encoder=%d,%d",
                                oldMicrophone != nullptr, oldOutgoing != nullptr, oldGate != nullptr, oldWrapper != nullptr, oldFilter != nullptr,
                                oldEncode != nullptr, oldEncodeFloat != nullptr);
        }
    }

    namespace SoundBoard {
        std::vector<std::string> Names() {
            {
                std::scoped_lock guard(lock);
                if (listed) return names;
            }
            Reload();
            std::scoped_lock guard(lock);
            return names;
        }

        bool Playing(const std::string& name) {
            std::scoped_lock guard(lock);
            if (Finished()) board = {};
            return board.name == name;
        }

        void Stop() {
            std::scoped_lock guard(lock);
            ++request;
            board = {};
        }

        bool Started(const std::string& name) {
            std::scoped_lock guard(lock);
            return board.name == name && board.samples;
        }

        void Toggle(const std::string& name) {
            if (Playing(name)) Stop();
            else Play(name, 0.0);
        }

        void Wake() { std::thread(EnsureOutput).detach(); }

        double Lead() {
            std::scoped_lock guard(lock);
            return board.samples ? static_cast<double>(board.samples->Lead()) / kBoardRate : 0.0;
        }

        double DanceSpeed() {
            std::scoped_lock guard(lock);
            const double repeats = board.samples ? board.samples->Repeats(board.dance) : 0.0;
            return repeats > 0.0 ? repeats * board.dance / board.samples->Period() : 1.0;
        }

        int DanceRestarts() {
            std::scoped_lock guard(lock);
            if (!board.samples || board.dance <= 0.0 || !board.samples->Done()) return 0;
            const double period = board.samples->Period();
            if (period < board.dance || board.samples->Repeats(board.dance) > 0.0) return 0;
            return static_cast<int>((Runtime::Now() - board.started) * kBoardRate / period);
        }

        void Prepare(const std::string& name) {
            {
                std::scoped_lock guard(lock);
                if (preparedName == name) return;
                preparedName = name;
                prepared = nullptr;
            }
            if (name.empty()) return;
            Samples track = Load(name);
            {
                std::scoped_lock guard(lock);
                prepared = track;
            }
            Wake();
        }

        void Play(const std::string& name, double dance) {
            Stop();
            int ticket = 0;
            Samples ready;
            {
                std::scoped_lock guard(lock);
                ticket = request;
                board.name = name;
                if (preparedName == name) ready = prepared;
                prepared = nullptr;
                preparedName.clear();
            }
            if (!ready) ready = Load(name);
            std::thread([name, ticket, dance, samples = std::move(ready)] {
                while (!samples->Done() && samples->Size() < kHeadStart) std::this_thread::sleep_for(std::chrono::milliseconds(2));
                const bool usable = samples->Size() > 0;
                if (usable) EnsureOutput();
                {
                    std::scoped_lock guard(lock);
                    if (ticket != request) return;
                    board = usable ? Board{name, samples, 0.0, Runtime::Now(), dance * kBoardRate} : Board{};
                }
                if (!usable) {
                    Runtime::Notify("Sound Board", "Could not play " + name);
                    return;
                }
                if (Options::boardMic.On()) WarnIfUnheard(ticket);
            }).detach();
        }

        void PlayBuiltIn(const std::string& name) {
            static const std::vector<Pack::Clip> clips = Pack::LoadClips("effects");
            const auto clip = std::find_if(clips.begin(), clips.end(), [&](const Pack::Clip& entry) { return entry.name == name; });
            if (clip == clips.end()) return;
            PlaySamples(name, clip->samples, Pack::kClipRate);
        }

        bool FreeFor(const std::string& name) {
            std::scoped_lock guard(lock);
            if (Finished()) board = {};
            return board.name.empty() || board.name == name;
        }

        void PlaySamples(const std::string& name, const std::vector<std::int16_t>& speech, int rate) {
            const std::size_t scale = static_cast<std::size_t>(kBoardRate / rate);
            std::vector<std::int16_t> samples(speech.size() * scale);
            for (std::size_t i = 0; i < samples.size(); ++i) {
                const std::size_t index = i / scale;
                const int now = speech[index];
                const int next = index + 1 < speech.size() ? speech[index + 1] : 0;
                samples[i] = static_cast<std::int16_t>(now + (next - now) * static_cast<int>(i % scale) / static_cast<int>(scale));
            }
            Stop();
            {
                std::scoped_lock guard(lock);
                board = {name, std::make_shared<Track>(samples), 0.0, Runtime::Now()};
            }
            EnsureOutput();
        }

        void Reload() {
            std::error_code error;
            std::filesystem::create_directories(Folder(), error);
            std::vector<std::string> found;
            for (std::filesystem::directory_iterator file(Folder(), error), end; !error && file != end; file.increment(error)) {
                std::string extension = file->path().extension().string();
                for (char& c : extension) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
                if (extension == ".wav" || extension == ".mp3" || extension == ".ogg" || extension == ".m4a") found.push_back(file->path().filename().string());
            }
            std::sort(found.begin(), found.end());
            std::scoped_lock guard(lock);
            names = std::move(found);
            listed = true;
        }

        void ShowFolder() { Runtime::Notify("Sound Board", "Put mp3, wav or ogg files in HamburburAC/Sounds"); }
    }
}
