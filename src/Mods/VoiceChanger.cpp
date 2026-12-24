#include "VoiceChanger.hpp"
#include "Categories.hpp"
#include "Core.hpp"
#include "Game.hpp"

#include <cstdint>

namespace Hamburbur::VoiceChanger {
    using namespace Game;

    namespace {
        constexpr double kCheckGap = 0.25;
        constexpr std::uint8_t kNormal = 0;
        constexpr std::uint8_t kMuffled = 1;
        constexpr std::uint8_t kSqueaky = 2;

        double nextCheck = 0.0;

        void Speak(std::uint8_t voice) {
            static BNM::Method<std::uint8_t> current = NetPlayer::Type().GetMethod("get_specialVoice", 0);
            static BNM::Method<void> change = NetPlayer::Type().GetMethod("set_specialVoice", 1);
            NetPlayer* me = NetPlayer::Local();
            if (!me || !me->Alive() || current[me]() == voice) return;
            change[me](voice);
        }

        void Update() {
            const double now = Runtime::Now();
            if (now < nextCheck) return;
            nextCheck = now + kCheckGap;
            Speak(Options::voiceKind.Int() == 0 ? kSqueaky : kMuffled);
        }

        void Start() { nextCheck = 0.0; }

        void Restore() { Speak(kNormal); }
    }

    void Register() {
        Registry::AddToggle(Category::kSelf, "Voice Changer", "Others hear you squeaky or muffled, pick which in Yourself Settings", Update, Start, Restore)
                .supported = [] { return HasMethod("NetPlayer", "get_specialVoice", 0) && HasMethod("NetPlayer", "set_specialVoice", 1); };
    }
}
