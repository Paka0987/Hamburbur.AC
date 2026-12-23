#pragma once

#include <map>
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>

namespace Hamburbur::BotBrain {
    enum class Wish { None, Listen, Item, RandomItem, Monster, ToPlayer, ToSpeaker, UnknownItem, UnknownPlayer, Hello, Help, Who, Joke, Thanks, Quiet, Confused };

    struct Request {
        Wish wish = Wish::None;
        std::string target;
        int count = 1;
        float size = 0.0f;
        int hue = -1;
    };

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

        void SetPlayers(const std::vector<std::string>& names);
        std::vector<std::string> Phrases() const;
        Request Understand(const std::string& heard, bool awake) const;

    private:
        const Words& words;
        std::map<std::string, std::vector<std::vector<std::string>>> players;
    };

    std::vector<std::string> Split(const std::string& text);
    std::string Number(int value);
    std::string SpokenItem(const std::string& id);
    std::string SpokenMonster(const std::string& controller);
}
