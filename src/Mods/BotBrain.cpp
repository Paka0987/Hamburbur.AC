#include "BotBrain.hpp"
#include "Data.hpp"
#include "SpokenNames.hpp"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iterator>
#include <set>
#include <sstream>

namespace Hamburbur::BotBrain {
    namespace {
        using List = std::vector<std::string>;

        constexpr const char* kNumbers[] = {"zero", "one", "two", "three", "four", "five", "six", "seven", "eight", "nine", "ten",
                                            "eleven", "twelve", "thirteen", "fourteen", "fifteen", "sixteen", "seventeen", "eighteen", "nineteen", "twenty"};

        const std::map<std::string, int, std::less<>> kColours = {{"red", 0}, {"orange", 20}, {"yellow", 42}, {"green", 85}, {"cyan", 128}, {"blue", 165}, {"purple", 195}, {"pink", 225}};
        const std::map<std::string, float, std::less<>> kSizes = {{"tiny", -0.8f}, {"small", -0.4f}, {"little", -0.4f}, {"big", 0.4f}, {"large", 0.4f}, {"huge", 0.7f}, {"giant", 1.0f}};

        const std::map<std::string, const char*, std::less<>> kNicknames = {
            {"sniper", "item_precision_rifle"}, {"sniper rifle", "item_precision_rifle"}, {"rifle", "item_precision_rifle"},
            {"mini gun", "item_gatling_gun"}, {"machine gun", "item_gatling_gun"}, {"rocket launcher", "item_rpg"}, {"bazooka", "item_rpg"},
            {"r p g", "item_rpg"}, {"grapple", "item_grappling_hook"}, {"grapple hook", "item_grappling_hook"}, {"light saber", "item_energy_sword_red"},
            {"laser sword", "item_energy_sword_red"}, {"sword", "item_great_sword"}, {"gun", "item_revolver"}, {"bomb", "item_timebomb"},
            {"pistol", "item_arena_pistol"}, {"money", "item_goldbar"}, {"gold", "item_goldbar"}, {"fish", "item_fish_gold_fish"},
            {"camera", "item_disposable_camera"}, {"hammer", "item_dwarven_hammer"}, {"bat", "item_baseball_bat"}, {"ball", "item_soccer_ball"},
            {"dice", "item_d20"}, {"card", "item_rare_card"}, {"pokemon card", "item_rare_card"}, {"egg", "item_egg"}, {"soda", "item_ac_cola"},
            {"coke", "item_cola"}, {"food", "item_pizza"}, {"safe zone", "item_portable_safe_zone"}, {"guitar", "item_ukulele"}, {"nuke", "item_c4_explosive"},
            {"sticky bomb", "item_sticky_dynamite"}, {"flash", "item_flashbang"}, {"duck", "item_rubberducky"}, {"backpack", "item_backpack"},
            {"fishing rod", "item_basic_fishing_rod"}, {"water gun", "item_water_gun_blue"}, {"shield", "item_shield"}, {"balloon", "item_balloon"},
        };

        const std::set<std::string, std::less<>> kSpawnWords = {"spawn", "spawned", "give", "get", "make", "summon", "want", "need", "drop", "bring"};
        const std::set<std::string, std::less<>> kGoWords = {"tp", "teleport", "teleported", "goto", "go", "come", "visit"};
        const std::set<std::string, std::less<>> kSpeakerWords = {"me", "here", "us", "myself"};
        const std::set<std::string, std::less<>> kFiller = {"a", "an", "the", "some", "please", "me", "us", "of", "to", "for", "can", "could", "would", "will", "you", "i", "and", "with",
                                                            "hey", "okay", "now", "one", "just", "um", "uh", "my", "do", "like", "have", "color", "colored", "size", "here", "item"};

        std::string Join(const List& list) {
            std::string text;
            for (const std::string& word : list) text += (text.empty() ? "" : " ") + word;
            return text;
        }

        std::string Single(const std::string& word) {
            if (word.size() > 4 && word.ends_with("ves")) return word.substr(0, word.size() - 3) + "f";
            if (word.size() > 4 && word.ends_with("ies")) return word.substr(0, word.size() - 3) + "y";
            if (word.size() > 4 && (word.ends_with("shes") || word.ends_with("ches") || word.ends_with("xes"))) return word.substr(0, word.size() - 2);
            if (word.size() > 3 && word.back() == 's' && word[word.size() - 2] != 's') return word.substr(0, word.size() - 1);
            return word;
        }

        List Singles(const List& list) {
            List result;
            for (const std::string& word : list) result.push_back(Single(word));
            return result;
        }

        std::string Sound(const std::string& word) {
            std::string sound;
            for (std::size_t i = 0; i < word.size(); ++i) {
                const std::string_view rest = std::string_view(word).substr(i);
                char c = rest[0];
                if (rest.starts_with("ph")) c = 'f', ++i;
                else if (rest.starts_with("ck") || rest.starts_with("qu")) c = 'k', ++i;
                else if (rest.starts_with("ce") || rest.starts_with("ci") || rest.starts_with("cy") || c == 'z') c = 's';
                else if (c == 'c' && !rest.starts_with("ch")) c = 'k';
                else if (c == 'x') c = 's';
                else if (c == 'y') c = 'i';
                else if (rest == "e" && sound.size() > 1) break;
                if (sound.empty() || sound.back() != c) sound += c;
            }
            return sound;
        }

        int Apart(const std::string& left, const std::string& right) {
            std::vector<int> row(right.size() + 1);
            for (std::size_t i = 0; i < row.size(); ++i) row[i] = static_cast<int>(i);
            for (std::size_t i = 1; i <= left.size(); ++i) {
                int corner = row[0];
                row[0] = static_cast<int>(i);
                for (std::size_t j = 1; j <= right.size(); ++j) {
                    const int above = row[j];
                    row[j] = std::min({above + 1, row[j - 1] + 1, corner + (left[i - 1] != right[j - 1])});
                    corner = above;
                }
            }
            return row.back();
        }

        struct Named {
            std::string id;
            List words;
        };

        const std::vector<Named>& Items() {
            static const std::vector<Named> list = [] {
                std::vector<Named> all;
                for (const std::string& id : Data::items) all.push_back({id, Singles(Split(SpokenItem(id)))});
                return all;
            }();
            return list;
        }

        const std::vector<Named>& Monsters() {
            static const std::vector<Named> list = [] {
                std::vector<Named> all;
                for (const std::string& id : Data::mobs) all.push_back({id, Singles(Split(SpokenMonster(id)))});
                return all;
            }();
            return list;
        }

        bool Contains(const List& list, const std::string& word) { return std::find(list.begin(), list.end(), word) != list.end(); }

        bool Modifies(const std::string& word) { return kColours.contains(word) || kSizes.contains(word); }

        const Named* Best(const std::vector<Named>& list, const List& asked, float& score) {
            const Named* best = nullptr;
            int most = 0;
            const bool onlyLooks = std::all_of(asked.begin(), asked.end(), Modifies);
            for (const Named& entry : list) {
                int same = 0;
                int real = 0;
                for (const std::string& word : asked) {
                    const bool match = Contains(entry.words, word);
                    same += match;
                    real += match && (onlyLooks || !Modifies(word));
                }
                if (real == 0) continue;
                const int extra = static_cast<int>(std::count_if(asked.begin(), asked.end(), [&](const std::string& word) { return Modifies(word) && !Contains(entry.words, word); }));
                const float points = 2.0f * static_cast<float>(same) / static_cast<float>(entry.words.size() + asked.size() - extra);
                if (points < score || (points == score && same <= most)) continue;
                score = points;
                most = same;
                best = &entry;
            }
            return best;
        }

        bool Any(const List& list, std::initializer_list<const char*> wanted) {
            return std::any_of(wanted.begin(), wanted.end(), [&](const char* word) { return Contains(list, word); });
        }

        Request Order(List said, bool named) {
            Request request;
            for (std::size_t i = 0; i < said.size(); ++i) {
                const auto number = std::find(std::begin(kNumbers), std::end(kNumbers), said[i]);
                if (number == std::end(kNumbers)) {
                    if (!kFiller.contains(said[i])) break;
                    continue;
                }
                request.count = std::max(1, static_cast<int>(number - std::begin(kNumbers)));
                said.erase(said.begin() + static_cast<std::ptrdiff_t>(i));
                break;
            }
            if (request.count == 1 && Any(said, {"some", "few"})) request.count = 3;
            std::erase_if(said, [](const std::string& word) { return kFiller.contains(word) || (kSpawnWords.contains(word) && word != "drop"); });
            if (!Any(said, {"box", "boxes"}) && Any(said, {"random", "something", "anything", "surprise", "stuff"})) {
                request.wish = Wish::RandomItem;
                return request;
            }
            const List asked = Singles(said);
            if (asked.empty()) {
                request.wish = Wish::Confused;
                return request;
            }
            List used;
            List plain = asked;
            std::erase_if(plain, Modifies);
            float itemScore = 0.0f;
            const Named* item = Best(Items(), asked, itemScore);
            float monsterScore = 0.0f;
            const Named* monster = Best(Monsters(), asked, monsterScore);
            auto nickname = kNicknames.find(Join(asked));
            if (nickname == kNicknames.end()) nickname = kNicknames.find(Join(plain));
            const bool exact = item && itemScore > 0.99f && std::any_of(asked.begin(), asked.end(), [&](const std::string& word) { return Modifies(word) && Contains(item->words, word); });
            if (nickname != kNicknames.end() && !exact) {
                request.wish = Wish::Item;
                request.target = nickname->second;
            } else if (monster && monsterScore > itemScore && monsterScore >= 0.6f) {
                request.wish = Wish::Monster;
                request.target = monster->id;
                used = monster->words;
            } else if (item && itemScore >= (named ? 0.5f : 0.99f)) {
                request.wish = Wish::Item;
                request.target = item->id;
                used = item->words;
            } else {
                request.wish = Wish::UnknownItem;
                request.target = Join(said);
            }
            for (const std::string& word : asked) {
                if (Contains(used, word)) continue;
                if (const auto colour = kColours.find(word); colour != kColours.end()) request.hue = colour->second;
                if (const auto size = kSizes.find(word); size != kSizes.end()) request.size = size->second;
            }
            return request;
        }
    }

    List Split(const std::string& text) {
        std::istringstream stream(text);
        return {std::istream_iterator<std::string>(stream), {}};
    }

    std::string Number(int value) { return kNumbers[std::clamp(value, 0, 20)]; }

    std::string SpokenItem(const std::string& id) {
        const auto& names = SpokenNames();
        std::string text;
        std::istringstream parts(id.starts_with("item_") ? id.substr(5) : id);
        for (std::string part; std::getline(parts, part, '_');) {
            const auto found = names.find(part);
            if (found != names.end()) part = found->second;
            else if (part.size() == 1 && std::isdigit(static_cast<unsigned char>(part[0]))) part = kNumbers[part[0] - '0'];
            if (!part.empty()) text += (text.empty() ? "" : " ") + part;
        }
        return text;
    }

    std::string SpokenMonster(const std::string& controller) {
        std::string text;
        for (const char c : controller.substr(0, controller.find("Controller"))) {
            if (std::isupper(static_cast<unsigned char>(c)) && !text.empty()) text += ' ';
            text += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        }
        if (controller.ends_with("GraveyardBoss")) text = "graveyard boss";
        const std::size_t joined = text.find("flashbang");
        if (joined != std::string::npos) text.replace(joined, 9, "flash bang");
        return text;
    }

    void Words::Set(List list) {
        known.clear();
        all = std::move(list);
        for (const std::string& word : all) known.insert(word);
    }

    bool Words::Load(const std::string& graph) {
        constexpr std::int32_t kMagic = 2125658996;
        std::ifstream file(graph, std::ios::binary);
        std::string head(4096, '\0');
        file.read(head.data(), static_cast<std::streamsize>(head.size()));
        const std::size_t start = head.find(std::string(reinterpret_cast<const char*>(&kMagic), sizeof kMagic));
        if (start == std::string::npos) return false;
        file.clear();
        file.seekg(static_cast<std::streamoff>(start + sizeof kMagic));
        const auto text = [&] {
            std::int32_t size = 0;
            file.read(reinterpret_cast<char*>(&size), sizeof size);
            std::string value(file && size >= 0 && size < 1024 ? static_cast<std::size_t>(size) : 0, '\0');
            file.read(value.data(), static_cast<std::streamsize>(value.size()));
            return value;
        };
        text();
        std::int64_t sizes[2] = {};
        file.read(reinterpret_cast<char*>(sizes), sizeof sizes);
        if (!file || sizes[1] <= 0 || sizes[1] > 1000000) return false;
        List list;
        list.reserve(static_cast<std::size_t>(sizes[1]));
        for (std::int64_t i = 0; i < sizes[1] && file; ++i) {
            list.push_back(text());
            file.seekg(sizeof(std::int64_t), std::ios::cur);
        }
        if (!file) return false;
        Set(std::move(list));
        return true;
    }

    List Words::Nearest(const std::string& word) const {
        const std::string wanted = Sound(word);
        const int limit = std::max(1, static_cast<int>(wanted.size()) / 3);
        std::vector<std::pair<int, const std::string*>> close;
        for (const std::string& other : all) {
            if (other.size() < 2 || other.size() + 3 < word.size() || other.size() > word.size() + 3 || !std::isalpha(static_cast<unsigned char>(other[0]))) continue;
            const std::string sound = Sound(other);
            if (sound.empty() || std::abs(static_cast<int>(sound.size()) - static_cast<int>(wanted.size())) > limit) continue;
            const int apart = Apart(wanted, sound) * 2 + (sound[0] != wanted[0]);
            if (apart <= limit * 2) close.emplace_back(apart, &other);
        }
        const std::size_t count = std::min<std::size_t>(3, close.size());
        std::partial_sort(close.begin(), close.begin() + static_cast<std::ptrdiff_t>(count), close.end(), [](const auto& left, const auto& right) { return left.first < right.first; });
        List result;
        for (std::size_t i = 0; i < count; ++i) result.push_back(*close[i].second);
        return result;
    }

    void Brain::SetPlayers(const List& names) {
        std::map<std::string, std::vector<List>> next;
        for (const std::string& name : names) {
            if (const auto known = players.find(name); known != players.end()) {
                next.insert(*known);
                continue;
            }
            List tokens;
            std::string token;
            const auto finish = [&] {
                if (!token.empty()) tokens.push_back(token);
                token.clear();
            };
            bool wasUpper = false;
            for (const char c : name) {
                const auto letter = static_cast<unsigned char>(c);
                if (letter >= 128 || !std::isalpha(letter)) {
                    finish();
                    wasUpper = false;
                    continue;
                }
                const bool upper = std::isupper(letter);
                if (upper && !wasUpper) finish();
                token += static_cast<char>(std::tolower(letter));
                wasUpper = upper;
            }
            finish();
            const bool anyLong = std::any_of(tokens.begin(), tokens.end(), [](const std::string& entry) { return entry.size() > 2; });
            if (anyLong) std::erase_if(tokens, [](const std::string& entry) { return entry.size() < 3; });
            else if (!tokens.empty()) tokens = {std::string()};
            if (!anyLong && !tokens.empty()) {
                tokens[0].clear();
                for (const char c : name) if (std::isalpha(static_cast<unsigned char>(c))) tokens[0] += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            }

            std::vector<List> spoken;
            for (const std::string& entry : tokens) {
                if (words.Has(entry)) {
                    spoken.push_back({entry});
                    continue;
                }
                std::size_t cut = 0;
                for (std::size_t i = entry.size() > 5 ? entry.size() - 3 : 0; i >= 3; --i) {
                    if (words.Has(std::string_view(entry).substr(0, i)) && words.Has(std::string_view(entry).substr(i))) {
                        cut = i;
                        break;
                    }
                }
                if (cut > 0) {
                    spoken.push_back({entry.substr(0, cut)});
                    spoken.push_back({entry.substr(cut)});
                    continue;
                }
                List close = words.Nearest(entry);
                if (!close.empty()) spoken.push_back(std::move(close));
            }
            next[name] = std::move(spoken);
        }
        players = std::move(next);
    }

    List Brain::Phrases() const {
        std::set<std::string> phrases = {"burger bot", "hey burger bot", "okay burger bot", "[unk]"};
        const auto add = [&](const std::string& phrase) {
            const List parts = Split(phrase);
            if (!parts.empty() && std::all_of(parts.begin(), parts.end(), [&](const std::string& word) { return words.Has(word); })) phrases.insert(phrase);
            for (const std::string& word : parts) if (words.Has(word)) phrases.insert(word);
        };
        for (const char* phrase : {"tp to me", "teleport to me", "tp to", "teleport to", "come here", "go to", "spawn a", "spawn me a", "give me a", "can you spawn", "can i get a", "i want a", "spawn an",
                                   "what can you do", "who are you", "tell me a joke", "thank you", "thanks", "be quiet", "shut up", "stop talking", "hello", "hi", "help", "something random", "random item",
                                   "anything", "surprise me", "some", "few", "please", "the", "and", "with", "item", "monster", "what", "how", "why", "yes", "no", "t p", "stuff"}) add(phrase);
        for (const char* number : kNumbers) add(number);
        for (const auto& [name, hue] : kColours) add(name);
        for (const auto& [name, size] : kSizes) add(name);
        for (const auto& [name, id] : kNicknames) add(name);
        for (const auto& group : {kSpawnWords, kGoWords}) for (const std::string& word : group) add(word);
        for (const std::string& id : Data::items) {
            add(SpokenItem(id));
            for (const std::string& word : Split(SpokenItem(id))) if (word.size() > 2 && words.Has(word + "s")) add(word + "s");
        }
        for (const std::string& id : Data::mobs) add(SpokenMonster(id));
        for (const auto& [name, parts] : players) for (const List& choices : parts) for (const std::string& word : choices) add(word);
        return {phrases.begin(), phrases.end()};
    }

    Request Brain::Understand(const std::string& heard, bool awake) const {
        List said = Split(heard);
        std::erase(said, "[unk]");
        const auto name = std::find_if(said.rbegin(), said.rend(), [](const std::string& word) { return word == "burger" || word == "burgers"; });
        const bool named = name != said.rend();
        if (!named && !awake) return {};
        if (named) {
            const std::size_t at = said.size() - 1 - static_cast<std::size_t>(name - said.rbegin());
            const std::size_t end = at + 1 < said.size() && Single(said[at + 1]) == "bot" ? at + 2 : at + 1;
            List after(said.begin() + static_cast<std::ptrdiff_t>(end), said.end());
            std::erase_if(said, [](const std::string& word) { return word == "hey" || word == "okay"; });
            if (after.empty()) {
                said.resize(at < said.size() ? at : said.size());
                std::erase(said, "burger");
            } else {
                said = std::move(after);
            }
        }
        for (std::size_t i = 0; i + 1 < said.size(); ++i) {
            if (said[i] != "t" || said[i + 1] != "p") continue;
            said[i] = "tp";
            said.erase(said.begin() + static_cast<std::ptrdiff_t>(i) + 1);
        }
        if (said.empty()) return {named ? Wish::Listen : Wish::None};

        const auto go = std::find_if(said.begin(), said.end(), [](const std::string& word) { return kGoWords.contains(word); });
        const auto spawn = std::find_if(said.begin(), said.end(), [](const std::string& word) { return kSpawnWords.contains(word); });
        if (go != said.end() && go < spawn) {
            const List rest(go + 1, said.end());
            std::string best;
            float score = 0.0f;
            for (const auto& [player, parts] : players) {
                if (parts.empty()) continue;
                float same = 0.0f;
                for (const List& choices : parts) same += std::any_of(choices.begin(), choices.end(), [&](const std::string& word) { return Contains(rest, word); });
                same /= static_cast<float>(parts.size());
                if (same <= score) continue;
                score = same;
                best = player;
            }
            if (score >= 0.3f) return {Wish::ToPlayer, best};
            if (std::any_of(rest.begin(), rest.end(), [](const std::string& word) { return kSpeakerWords.contains(word); }) || (*go == "come" && rest.empty())) return {Wish::ToSpeaker};
            List asked = rest;
            std::erase_if(asked, [](const std::string& word) { return kFiller.contains(word); });
            return {Wish::UnknownPlayer, Join(asked)};
        }
        if (Any(said, {"joke"})) return {Wish::Joke};
        if (spawn != said.end()) return Order(List(spawn + 1, said.end()), true);
        if (Any(said, {"quiet", "shut", "stop"})) return {Wish::Quiet};
        if (Any(said, {"help"}) || (Contains(said, "what") && Contains(said, "do"))) return {Wish::Help};
        if (Contains(said, "who")) return {Wish::Who};
        if (Any(said, {"thanks", "thank"})) return {Wish::Thanks};
        if (Any(said, {"hello", "hi"})) return {Wish::Hello};
        Request order = Order(said, false);
        if (order.wish == Wish::UnknownItem) return {named ? Wish::Confused : Wish::None};
        return order;
    }
}
