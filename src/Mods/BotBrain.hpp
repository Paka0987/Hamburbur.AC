#pragma once

#include <map>
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>

namespace Hamburbur::BotBrain {
    enum class Wish {
        None, Listen, Item, RandomItem, Monster, ToPlayer, ToSpeaker, NearestPlayer, RandomPlayer, GoBack, Clean, Cancel, AskItem, AskPlayer, Maybe, Have,
        UnknownItem, UnknownPlayer, CantBring, Greet, WhereIs, WhoIsHere, Time, Coin, Dice, Sum, MyName, Repeat, Menu, Hello, Help, Who, Maker, GitHub, Discord, Beef, Truce, Age, HowAreYou,
        Robot, Love, Praise, Insult, Bye, Joke, Fact, Sing, EightBall, Burger, Thanks, Okay, Quiet, Impossible, Confused,
        Switch, UnknownMod
    };

    struct Request {
        Wish wish = Wish::None;
        std::string target;
        int count = 1;
        float size = 0.0f;
        int hue = -1;
        std::string player;
    };

    struct Memory {
        double awakeUntil = 0.0;
        double chatUntil = 0.0;
        double guessUntil = 0.0;
        Wish waiting = Wish::None;
        Request last;
        Request guess;
    };

    inline constexpr const char* kEveryone = "*";
    inline constexpr const char* kOverheard = "overheard";
    inline constexpr int kTurnOff = 0;
    inline constexpr int kTurnOn = 1;
    inline constexpr int kFlip = 2;
    inline constexpr const char* kGiveawayBag = "giveaway_bag";
    inline constexpr const char* kMoneyBag = "money_bag";
    inline bool IsBag(std::string_view id) { return id == kGiveawayBag || id == kMoneyBag; }

    class Words {
    public:
        bool Load(const std::string& graph);
        void Set(std::vector<std::string> list);
        bool Has(std::string_view word) const { return known.contains(word); }
        bool Empty() const { return known.empty(); }
        std::vector<std::string> Nearest(const std::string& word) const;

    private:
        std::vector<std::string> all;
        std::unordered_set<std::string_view> known;
    };

    class Brain {
    public:
        explicit Brain(const Words& words) : words(words) {}

        bool SetName(const std::string& name);
        std::string WakeWords() const;
        void SetPlayers(const std::vector<std::string>& names);
        void SetMods(const std::vector<std::string>& names);
        std::vector<std::string> Phrases() const;
        std::vector<Request> Hear(const std::vector<std::string>& versions, Memory& memory, double now, std::size_t* used = nullptr) const;

    private:
        enum class Level { Chat, Awake, Named };

        struct Control {
            std::string name;
            std::vector<std::string> phrases;
            std::vector<std::vector<std::vector<std::string>>> spoken;
        };

        void Sounds(const std::string& token, std::vector<std::vector<std::string>>& spoken) const;
        bool Called(const std::vector<std::string>& said, std::size_t& start, std::size_t& end) const;
        std::string Player(const std::vector<std::string>& said, float least) const;
        bool Named(const std::string& player, const std::string& word) const;
        std::vector<Request> Parse(const std::string& heard, const Memory& memory, double now) const;
        const Control* Match(const std::vector<std::string>& asked, float least) const;
        std::vector<Request> Switches(const std::vector<std::string>& said, Level level) const;
        Request Question(const std::vector<std::string>& said) const;
        Request Go(const std::vector<std::string>& rest) const;
        Request Clause(std::vector<std::string> said, const std::string& verb, Level level, const Memory& memory) const;

        const Words& words;
        std::vector<std::vector<std::string>> called = {{"burger"}, {"bot", "boat"}};
        bool numbered = false;
        std::map<std::string, std::vector<std::vector<std::string>>> players;
        std::vector<Control> mods;
    };

    std::vector<std::string> Split(const std::string& text);
    std::string Number(int value);
    std::string Plural(const std::string& name);
    std::vector<std::string> Choices(const std::string& kind);
    bool Harmful(const std::string& id);
    std::string SpokenItem(const std::string& id);
    std::string SpokenMonster(const std::string& controller);
}
