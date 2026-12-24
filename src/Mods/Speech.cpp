#include "Speech.hpp"
#include "Core.hpp"

#include <json.hpp>

#include <android/log.h>
#include <dlfcn.h>
#include <sys/resource.h>
#include <unistd.h>
#include <zlib.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <mutex>
#include <optional>
#include <thread>

extern "C" const std::uint8_t hamburbur_voice[];
extern "C" const std::uint8_t hamburbur_voice_end[];

namespace Hamburbur::Speech {
    namespace {
        using Clock = std::chrono::steady_clock;
        using FloatArray = BNM::Structures::Mono::Array<float>;

        constexpr int kRate = 16000;
        constexpr std::size_t kMostWaiting = kRate * 4;
        constexpr std::size_t kLeadIn = kRate * 3 / 10;
        constexpr std::size_t kBlock = kRate / 50;
        constexpr float kLoud = 330.0f;
        constexpr double kHang = 0.7;
        constexpr int kVersions = 4;
        constexpr double kForget = 60.0;
        constexpr int kMostSpeakers = 3;
        constexpr const char* kTag = "Hamburbur";
        constexpr const char* kFolder = "hamburbur-voice";
        constexpr const char* kDone = "ready-1";

        struct Vosk {
            void* library = nullptr;
            void* (*loadModel)(const char*) = nullptr;
            void (*freeModel)(void*) = nullptr;
            void* (*create)(void*, float, const char*) = nullptr;
            int (*accept)(void*, const std::int16_t*, int) = nullptr;
            const char* (*result)(void*) = nullptr;
            const char* (*finish)(void*) = nullptr;
            void (*destroy)(void*) = nullptr;
            void (*setLog)(int) = nullptr;
            void (*setVersions)(void*, int) = nullptr;
        };

        struct Stream {
            std::vector<std::int16_t> waiting;
            std::shared_ptr<Game::Pin> source;
            void* filter = nullptr;
            bool mine = false;
            double sum = 0.0;
            int summed = 0;
            double phase = 0.0;
            double lastAudio = 0.0;
        };

        struct Listener {
            void* recognizer = nullptr;
            int version = -1;
            bool talking = false;
            double lastLoud = 0.0;
            BotBrain::Memory memory;
            std::vector<std::int16_t> before;
        };

        void (*oldSink)(void*, FloatArray*, int, int, int, void*) = nullptr;
        void (*oldFilter)(void*, FloatArray*, int, void*) = nullptr;
        thread_local void* currentFilter = nullptr;

        std::atomic<bool> wanted{false};
        std::atomic<bool> hearOthers{false};
        std::atomic<bool> hearMe{false};
        std::atomic<bool> ready{false};
        std::atomic<double> deafUntil{0.0};
        std::atomic<bool> started{false};

        std::mutex lock;
        std::map<void*, Stream> streams;
        std::vector<Heard> heard;
        std::vector<std::string> players;
        std::vector<std::string> mods;
        std::string botName;
        std::string wakeWords;
        int playersVersion = 0;
        std::string status = "Off";
        int ownStream = 0;

        void Say(const std::string& text) {
            {
                std::scoped_lock guard(lock);
                if (status == text) return;
                status = text;
            }
            __android_log_print(ANDROID_LOG_INFO, kTag, "burger bot: %s", text.c_str());
        }

        template <typename T>
        void Push(void* key, bool mine, const T* data, int count, int channels, int rate) {
            if (!ready.load() || !(mine ? hearMe : hearOthers).load() || !data || count <= 0 || channels <= 0 || channels > 8) return;
            const double now = Runtime::Now();
            if (now < deafUntil.load()) return;
            if (rate < 8000 || rate > 192000) rate = 48000;
            std::scoped_lock guard(lock);
            Stream& stream = streams[key];
            stream.mine = mine;
            if (!mine && currentFilter && currentFilter != stream.filter) {
                stream.filter = currentFilter;
                stream.source = std::make_shared<Game::Pin>();
                stream.source->Set(currentFilter);
            }
            stream.lastAudio = now;
            const double step = static_cast<double>(kRate) / rate;
            for (int frame = 0; frame < count / channels; ++frame) {
                float value = 0.0f;
                for (int channel = 0; channel < channels; ++channel) value += static_cast<float>(*data++);
                if constexpr (std::is_same_v<T, float>) value *= 32767.0f;
                stream.sum += value / static_cast<float>(channels);
                ++stream.summed;
                stream.phase += step;
                while (stream.phase >= 1.0) {
                    stream.phase -= 1.0;
                    if (stream.waiting.size() < kMostWaiting) {
                        const double mean = stream.summed > 0 ? stream.sum / stream.summed : 0.0;
                        stream.waiting.push_back(static_cast<std::int16_t>(std::clamp(mean, -32768.0, 32767.0)));
                    }
                    if (stream.phase < 1.0) {
                        stream.sum = 0.0;
                        stream.summed = 0;
                    }
                }
            }
        }

        void NewSink(void* sink, FloatArray* data, int length, int channels, int rate, void* method) {
            oldSink(sink, data, length, channels, rate, method);
            if (!sink || !data) return;
            Push(sink, false, data->GetData(), std::min(length, static_cast<int>(data->GetSize())), channels, rate);
        }

        void NewFilter(void* self, FloatArray* data, int channels, void* method) {
            void* const outer = currentFilter;
            currentFilter = self;
            oldFilter(self, data, channels, method);
            currentFilter = outer;
        }

        std::filesystem::path Folder() {
            std::string package;
            std::ifstream("/proc/self/cmdline") >> package;
            package.resize(std::strlen(package.c_str()));
            package = package.substr(0, package.find(':'));
            return std::filesystem::path("/data/data") / package / "files" / kFolder;
        }

        bool WriteFile(const std::filesystem::path& path, const std::uint8_t* packed, std::uint32_t packedSize, std::uint32_t size, std::uint32_t check) {
            std::error_code error;
            std::filesystem::create_directories(path.parent_path(), error);
            std::ofstream file(path, std::ios::binary | std::ios::trunc);
            z_stream stream{};
            if (!file || inflateInit(&stream) != Z_OK) return false;
            stream.next_in = const_cast<Bytef*>(packed);
            stream.avail_in = packedSize;
            std::vector<Bytef> chunk(1 << 18);
            uLong sum = crc32(0, nullptr, 0);
            int state = Z_OK;
            while (state == Z_OK && file) {
                stream.next_out = chunk.data();
                stream.avail_out = static_cast<uInt>(chunk.size());
                state = inflate(&stream, Z_NO_FLUSH);
                const std::size_t made = chunk.size() - stream.avail_out;
                sum = crc32(sum, chunk.data(), static_cast<uInt>(made));
                file.write(reinterpret_cast<const char*>(chunk.data()), static_cast<std::streamsize>(made));
            }
            const bool whole = state == Z_STREAM_END && stream.total_out == size && sum == check;
            inflateEnd(&stream);
            file.close();
            return whole && file;
        }

        bool Unpack(const std::filesystem::path& folder) {
            if (std::filesystem::exists(folder / kDone)) return true;
            const std::uint8_t* at = hamburbur_voice;
            const auto number = [&at](auto& value) {
                std::memcpy(&value, at, sizeof value);
                at += sizeof value;
            };
            if (std::memcmp(at, "HBVO", 4) != 0) return false;
            at += 4;
            std::uint32_t count = 0;
            number(count);
            for (std::uint32_t i = 0; i < count; ++i) {
                std::uint16_t length = 0;
                number(length);
                const std::string name(reinterpret_cast<const char*>(at), length);
                at += length;
                std::uint32_t size = 0;
                std::uint32_t packed = 0;
                std::uint32_t check = 0;
                number(size);
                number(packed);
                number(check);
                if (packed > static_cast<std::size_t>(hamburbur_voice_end - at) || !WriteFile(folder / name, at, packed, size, check)) return false;
                at += packed;
            }
            return static_cast<bool>(std::ofstream(folder / kDone) << "1");
        }

        bool Open(Vosk& vosk, const std::filesystem::path& folder) {
            if (vosk.library) return true;
            void* library = dlopen((folder / "libvosk.so").c_str(), RTLD_NOW | RTLD_LOCAL);
            if (!library) {
                const char* why = dlerror();
                __android_log_print(ANDROID_LOG_WARN, kTag, "speech library: %s", why ? why : "unknown");
                return false;
            }
            const auto find = [&](auto& function, const char* name) {
                function = reinterpret_cast<std::remove_reference_t<decltype(function)>>(dlsym(library, name));
                return function != nullptr;
            };
            if (!find(vosk.loadModel, "vosk_model_new") || !find(vosk.freeModel, "vosk_model_free") || !find(vosk.create, "vosk_recognizer_new_grm") ||
                !find(vosk.accept, "vosk_recognizer_accept_waveform_s") || !find(vosk.result, "vosk_recognizer_result") ||
                !find(vosk.finish, "vosk_recognizer_final_result") || !find(vosk.destroy, "vosk_recognizer_free") || !find(vosk.setLog, "vosk_set_log_level") || !find(vosk.setVersions, "vosk_recognizer_set_max_alternatives")) return false;
            vosk.library = library;
            vosk.setLog(-1);
            return true;
        }

        void Answer(const char* json, const BotBrain::Brain& brain, Listener& listener, const std::shared_ptr<Game::Pin>& source, bool mine) {
            const auto parsed = nlohmann::json::parse(json ? json : "", nullptr, false);
            if (!parsed.is_object()) return;
            std::vector<std::string> versions;
            if (const auto list = parsed.find("alternatives"); list != parsed.end() && list->is_array()) {
                for (const auto& entry : *list) versions.push_back(entry.value("text", ""));
            } else {
                versions.push_back(parsed.value("text", ""));
            }
            if (versions.empty() || versions.front().empty()) return;
            std::size_t used = 0;
            std::vector<BotBrain::Request> requests = brain.Hear(versions, listener.memory, Runtime::Now(), &used);
            if (requests.empty()) return;
            std::scoped_lock guard(lock);
            if (heard.size() < 8) heard.push_back({std::move(requests), versions[used], source, mine});
        }

        void Listen(const Vosk& vosk, void* model, const BotBrain::Words& words) {
            BotBrain::Brain brain(words);
            std::map<void*, Listener> listeners;
            std::string grammar;
            std::string name;
            std::vector<std::string> known;
            int version = -1;
            const auto drop = [&](Listener& listener) {
                if (listener.recognizer) vosk.destroy(listener.recognizer);
                listener.recognizer = nullptr;
            };
            while (wanted.load()) {
                std::this_thread::sleep_for(std::chrono::milliseconds(60));
                struct Turn {
                    void* key;
                    std::vector<std::int16_t> samples;
                    std::shared_ptr<Game::Pin> source;
                    bool mine;
                };
                std::vector<Turn> turns;
                std::optional<std::vector<std::string>> names;
                std::vector<std::string> controls;
                std::string called;
                int nextVersion = 0;
                {
                    std::scoped_lock guard(lock);
                    nextVersion = playersVersion;
                    if (nextVersion != version) {
                        names = players;
                        controls = mods;
                        called = botName;
                    }
                    const double now = Runtime::Now();
                    for (auto entry = streams.begin(); entry != streams.end();) {
                        if (now - entry->second.lastAudio > kForget) {
                            if (const auto old = listeners.find(entry->first); old != listeners.end()) {
                                drop(old->second);
                                listeners.erase(old);
                            }
                            entry = streams.erase(entry);
                            continue;
                        }
                        turns.push_back({entry->first, std::exchange(entry->second.waiting, {}), entry->second.source, entry->second.mine});
                        ++entry;
                    }
                }
                if (names) {
                    if (called != name) {
                        name = called;
                        const bool heard = brain.SetName(name);
                        if (!heard) Runtime::Notify("Can't listen for " + name, "Call it Burger Bot when you talk to it");
                        std::scoped_lock guard(lock);
                        wakeWords = brain.WakeWords();
                    }
                    brain.SetPlayers(*names);
                    if (controls != known) {
                        brain.SetMods(controls);
                        known = std::move(controls);
                    }
                    grammar = nlohmann::json(brain.Phrases()).dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
                    version = nextVersion;
                }
                int talking = static_cast<int>(std::count_if(listeners.begin(), listeners.end(), [](const auto& entry) { return entry.second.talking; }));
                for (Turn& turn : turns) {
                    Listener& listener = listeners[turn.key];
                    const double now = Runtime::Now();
                    bool loud = false;
                    for (std::size_t start = 0; start + kBlock <= turn.samples.size() && !loud; start += kBlock) {
                        double power = 0.0;
                        for (std::size_t i = start; i < start + kBlock; ++i) power += static_cast<double>(turn.samples[i]) * turn.samples[i];
                        loud = std::sqrt(power / kBlock) > kLoud;
                    }
                    if (loud) listener.lastLoud = now;
                    if (loud && !listener.talking && talking < kMostSpeakers) {
                        if (!listener.recognizer || listener.version != version) {
                            drop(listener);
                            listener.recognizer = vosk.create(model, static_cast<float>(kRate), grammar.c_str());
                            listener.version = version;
                            if (listener.recognizer) vosk.setVersions(listener.recognizer, kVersions);
                        }
                        if (!listener.recognizer) continue;
                        listener.talking = true;
                        ++talking;
                        turn.samples.insert(turn.samples.begin(), listener.before.begin(), listener.before.end());
                        listener.before.clear();
                    }
                    if (!listener.talking) {
                        listener.before.insert(listener.before.end(), turn.samples.begin(), turn.samples.end());
                        if (listener.before.size() > kLeadIn) listener.before.erase(listener.before.begin(), listener.before.end() - static_cast<std::ptrdiff_t>(kLeadIn));
                        continue;
                    }
                    if (!turn.samples.empty() && vosk.accept(listener.recognizer, turn.samples.data(), static_cast<int>(turn.samples.size())) == 1) {
                        Answer(vosk.result(listener.recognizer), brain, listener, turn.source, turn.mine);
                    }
                    if (now - listener.lastLoud > kHang) {
                        Answer(vosk.finish(listener.recognizer), brain, listener, turn.source, turn.mine);
                        listener.talking = false;
                        --talking;
                    }
                }
            }
            for (auto& [key, listener] : listeners) drop(listener);
        }

        void Work() {
            setpriority(PRIO_PROCESS, static_cast<id_t>(gettid()), 10);
            const std::filesystem::path folder = Folder();
            Vosk vosk;
            BotBrain::Words words;
            while (true) {
                if (!wanted.load()) {
                    std::this_thread::sleep_for(std::chrono::milliseconds(200));
                    continue;
                }
                std::string problem;
                void* model = nullptr;
                try {
                    Say("Unpacking (first time only)");
                    if (!Unpack(folder)) problem = "Could not unpack, is the storage full?";
                    if (problem.empty()) Say("Waking up");
                    if (problem.empty() && !Open(vosk, folder)) problem = "The speech library did not load";
                    if (problem.empty() && words.Empty() && !words.Load((folder / "model/graph/Gr.fst").string())) problem = "The word list is damaged";
                    if (problem.empty() && !(model = vosk.loadModel((folder / "model").c_str()))) problem = "The speech model did not load";
                    if (problem.empty()) {
                        ready = true;
                        Say("Listening");
                        Listen(vosk, model, words);
                    }
                } catch (const std::exception& error) {
                    problem = error.what();
                }
                ready = false;
                if (model) vosk.freeModel(model);
                {
                    std::scoped_lock guard(lock);
                    streams.clear();
                    heard.clear();
                }
                Say(problem.empty() ? "Off" : problem);
                if (!problem.empty()) Runtime::Notify(Config::BotName(), problem);
                while (!problem.empty() && wanted.load()) std::this_thread::sleep_for(std::chrono::milliseconds(200));
            }
        }
    }

    void InstallHooks() {
        const BNM::Class native("Unity.WebRTC", "NativeMethods");
        const auto sink = native.IsValid() ? native.GetMethod("AudioTrackSinkProcessAudio", 5) : BNM::MethodBase();
        if (sink.IsValid()) BNM::BasicHook(sink, NewSink, oldSink);
        const BNM::Class filter("Unity.WebRTC", "AudioCustomFilter");
        const auto read = filter.IsValid() ? filter.GetMethod("OnAudioFilterRead", 2) : BNM::MethodBase();
        if (read.IsValid()) BNM::BasicHook(read, NewFilter, oldFilter);
        __android_log_print(ANDROID_LOG_INFO, kTag, "burger bot hooks: voices=%d speaker=%d", oldSink != nullptr, oldFilter != nullptr);
    }

    bool CanHear() { return oldSink != nullptr; }

    void Hear(bool others, bool me) {
        hearOthers = others;
        hearMe = me;
        wanted = others || me;
        if (wanted.load() && !started.exchange(true)) std::thread(Work).detach();
    }

    bool HearsMe() { return hearMe.load(); }

    void SetPlayers(const std::vector<std::string>& names) {
        std::scoped_lock guard(lock);
        if (players == names) return;
        players = names;
        ++playersVersion;
    }

    void SetMods(const std::vector<std::string>& names) {
        std::scoped_lock guard(lock);
        if (mods == names) return;
        mods = names;
        ++playersVersion;
    }

    void SetName(const std::string& name) {
        std::scoped_lock guard(lock);
        if (botName == name) return;
        botName = name;
        ++playersVersion;
    }

    std::string WakeWords() {
        std::scoped_lock guard(lock);
        return wakeWords;
    }

    void Own(const float* data, int count, int channels, int rate) { Push(&ownStream, true, data, count, channels, rate); }
    void Own(const std::int16_t* data, int count, int channels, int rate) { Push(&ownStream, true, data, count, channels, rate); }

    void Deafen(double seconds) {
        deafUntil = std::max(deafUntil.load(), Runtime::Now() + seconds);
        std::scoped_lock guard(lock);
        for (auto& [key, stream] : streams) stream.waiting.clear();
    }

    std::vector<Heard> Take() {
        std::scoped_lock guard(lock);
        return std::exchange(heard, {});
    }

    std::string Status() {
        std::scoped_lock guard(lock);
        return status;
    }
}
