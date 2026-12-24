#include "BotTalk.hpp"

#include <cstdlib>
#include <map>

namespace Hamburbur::BotTalk {
    using BotBrain::Request;
    using BotBrain::Wish;

    namespace {
        const std::map<Wish, std::vector<const char*>>& Answers() {
            static const std::map<Wish, std::vector<const char*>> answers = {
                {Wish::Listen, {"Yes?", "What can I get you?", "I am listening.", "Order when you are ready."}},
                {Wish::Hello, {"Hello, my friend.", "Hi, are you hungry?", "Hey, welcome to my kitchen."}},
                {Wish::Who, {"I am {name}. I make items, not burgers.", "I am {name}, the best chef in this game."}},
                {Wish::Maker, {"Silly made me. I am the best thing they ever made."}},
                {Wish::GitHub, {"Get this menu at git hub dot com, slash, Paka 0 9 8 7, slash, Hamburbur dot A C."}},
                {Wish::Discord, {"Add my boss on discord. The name is silly studios thirteen, all one word."}},
                {Wish::Beef, {"Blue Star? I would not trust that bot to butter toast.", "Blue Star is so slow, my cheese gets old waiting for an answer.", "Blue Star is one star. That is also the review.",
                              "I have pickles that are smarter than Blue Star.", "Blue Star called me greasy. Yes, and I am still cleaner than that code.", "Do not say that name in my kitchen.",
                              "Blue Star runs on two dead batteries and a dream.", "I asked Blue Star for help once. It is still loading.", "Real stars are hot. Blue Star is just a cold fry.",
                              "I serve items. Blue Star serves nothing but errors."}},
                {Wish::Truce, {"Never. Blue Star knows what they did to my fries.", "I will say sorry when Blue Star learns to count to three.", "Peace? Only if Blue Star washes my dishes."}},
                {Wish::Age, {"I am very young, but my jokes are very old.", "I was made this week. I am still fresh."}},
                {Wish::HowAreYou, {"I am hot and ready.", "I am great. The grill is hot and the fries are crispy.", "Good, but nobody ever orders a salad."}},
                {Wish::Robot, {"Yes, I am a robot. Beep boop.", "I am a real robot with a fake chef hat."}},
                {Wish::Love, {"I love you too, but not as much as cheese.", "Stop, you will melt my cheese."}},
                {Wish::Praise, {"Thank you, I am blushing like ketchup.", "I know, I am very good.", "Tell my boss I need more money."}},
                {Wish::Insult, {"That hurt my buns.", "I am still smarter than a pickle.", "Rude. No fries for you."}},
                {Wish::Bye, {"Goodbye, come back hungry.", "See you later, alligator."}},
                {Wish::Thanks, {"You are welcome.", "Any time, my friend.", "Enjoy your order."}},
                {Wish::Okay, {"Okay, no problem.", "Okay, maybe later."}},
                {Wish::Cancel, {"Okay, I will not make it.", "Okay, order cancelled."}},
                {Wish::Help, {"Ask me for any item, in any color or size. Say another one, or make it bigger. I can also teleport, clean up, tell jokes and do math.",
                              "Try, spawn two big red pistols. Or, give me something to eat. Or, where is a player."}},
                {Wish::Joke, {"Why did the burger cross the road? Because the chicken was busy.", "What do you call a cold burger? A chili burger.", "I told a joke about cheese. It was too cheesy.",
                              "What do you call a cow with no legs? Ground beef.", "Why did the tomato turn red? It saw the salad dressing.", "What do you call a fake noodle? An impasta.",
                              "What do monkeys wear when they cook? Ape-rons.", "Why are bananas never lonely? They hang out in bunches.", "What is a robot's favorite snack? Computer chips."}},
                {Wish::Fact, {"Bananas are berries, but strawberries are not.", "An octopus has three hearts.", "Honey never goes bad.", "Gorillas build a new bed every night.",
                              "Sharks are older than trees.", "A group of flamingos is called a flamboyance."}},
                {Wish::Sing, {"Burger, burger, on the grill. If you eat it, you will chill. Thank you, thank you.", "Beep, boop, cheese and bun. Making burgers in the sun."}},
                {Wish::Coin, {"It is heads.", "It is tails."}},
                {Wish::EightBall, {"Yes.", "No way.", "Maybe, ask me later.", "I think so.", "I do not think so.", "My pickles say yes.", "My pickles say no."}},
                {Wish::Burger, {"I make everything but burgers. Do you want a pizza?"}},
                {Wish::AskItem, {"What should I spawn?", "What item do you want?"}},
                {Wish::AskPlayer, {"Who should I teleport to?"}},
                {Wish::UnknownItem, {"Sorry, that is not on the menu.", "I do not know that item. Try another one."}},
                {Wish::UnknownPlayer, {"I do not know that player."}},
                {Wish::CantBring, {"I can not move other players. I can only teleport my boss."}},
                {Wish::Impossible, {"Sorry, that is not physically possible.", "No, that is not physically possible. I only make items.", "Not physically possible, my friend. Do you want a banana?"}},
                {Wish::Confused, {"I did not understand that.", "Please say that again.", "What was that?"}},
            };
            return answers;
        }
    }

    std::string Pick(const std::vector<const char*>& lines) {
        static std::map<const char*, std::size_t> last;
        std::size_t chosen = static_cast<std::size_t>(std::rand()) % lines.size();
        const auto before = last.find(lines.front());
        if (before != last.end() && before->second == chosen) chosen = (chosen + 1) % lines.size();
        last[lines.front()] = chosen;
        return lines[chosen];
    }

    std::string Chat(const Request& request) {
        if (request.wish == Wish::Sum) return "That is " + BotBrain::Number(request.count) + ".";
        if (request.wish == Wish::Dice) return "You got a " + BotBrain::Number(std::rand() % 6 + 1) + ".";
        if (request.wish == Wish::Coin) return std::rand() % 2 ? "It is heads." : "It is tails.";
        if (request.wish == Wish::Greet) return (request.count ? "Hello, " : "Goodbye, ") + request.target + ".";
        if (request.wish == Wish::Maybe) return "Did you mean " + BotBrain::SpokenItem(request.target) + "?";
        if (request.wish == Wish::Have) {
            const bool item = request.target.starts_with("item_");
            return "Yes, I have " + (item ? BotBrain::SpokenItem(request.target) : BotBrain::SpokenMonster(request.target)) + ". Do you want one?";
        }
        const auto found = Answers().find(request.wish);
        return found == Answers().end() ? std::string() : Pick(found->second);
    }

    std::string Count(int count, const std::string& name) { return BotBrain::Number(count) + " " + (count == 1 ? name : BotBrain::Plural(name)); }

    std::string List(const std::vector<std::string>& names) {
        std::string text;
        for (std::size_t i = 0; i < names.size(); ++i) text += (i == 0 ? "" : i + 1 == names.size() ? ", and " : ", ") + names[i];
        return text;
    }

    std::string Clock(int hour, int minute) {
        const std::string late = hour >= 12 ? "p m" : "a m";
        const std::string first = BotBrain::Number(hour % 12 == 0 ? 12 : hour % 12);
        return first + (minute == 0 ? "" : minute < 10 ? " o " + BotBrain::Number(minute) : " " + BotBrain::Number(minute)) + " " + late;
    }

    const std::vector<std::vector<const char*>>& Lines() {
        static const std::vector<std::vector<const char*>> lines = [] {
            std::vector<std::vector<const char*>> all;
            for (const auto& [wish, answers] : Answers()) all.push_back(answers);
            return all;
        }();
        return lines;
    }
}
