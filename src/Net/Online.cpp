#include "Online.hpp"
#include "Core.hpp"
#include "Link.hpp"

#include <json.hpp>

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <fstream>
#include <mutex>
#include <random>
#include <stdexcept>
#include <thread>

namespace Hamburbur::Online {
    using nlohmann::json;

    namespace {
        constexpr Net::Address kServer{"astro-online.astro-online.workers.dev", 443, true};
        constexpr const char* kVersion = "2.0.0";
        constexpr double kFirstWait = 5.0;
        constexpr double kLongestWait = 300.0;
        constexpr double kRefusedWait = 900.0;
        constexpr double kPingGap = 25.0;
        constexpr double kSilence = 70.0;
        constexpr std::size_t kOwnerKey = 156;

        using Answer = std::function<void(const json&)>;

        struct Refused : std::runtime_error {
            using std::runtime_error::runtime_error;
        };

        struct Place {
            std::string room;
            std::uint32_t id = 0;

            bool operator==(const Place&) const = default;
        };

        std::mutex lock;
        std::condition_variable changed;
        std::string status = "Off";
        bool connected = false;
        int count = 0;
        int role = 0;
        int newest = 0;
        Place wanted;
        std::map<std::uint32_t, int> members;
        std::deque<std::string> outbox;
        std::map<int, Answer> waiting;
        int nextQuestion = 0;

        std::string Text(const json& from, const char* key) {
            return from.is_object() && from.contains(key) && from[key].is_string() ? from[key].get<std::string>() : "";
        }

        std::int64_t Number(const json& from, const char* key) {
            return from.is_object() && from.contains(key) && from[key].is_number_integer() ? from[key].get<std::int64_t>() : 0;
        }

        json Part(const json& from, const char* key) { return from.is_object() && from.contains(key) ? from[key] : json(); }

        bool Worked(const json& answer) { return answer.is_object() && answer.contains("ok") && answer["ok"] == true; }

        std::string Problem(const json& answer) {
            const std::string text = Text(answer, "error");
            return text.empty() ? "The server had a problem" : text;
        }

        std::filesystem::path AccountFile() { return Config::Folder() / "account.json"; }
        std::filesystem::path OwnerFile() { return Config::Folder() / "owner.txt"; }

        void SetStatus(const std::string& text) {
            std::scoped_lock guard(lock);
            status = text;
        }

        json Call(const std::string& path, const json& body) {
            const json answer = json::parse(Net::Post(kServer, path, body.dump()), nullptr, false);
            if (answer.is_discarded() || Text(answer, "error") == "not found") throw std::runtime_error("The server is not ready");
            return answer;
        }

        json LoadAccount() {
            std::ifstream stream(AccountFile());
            const json account = stream ? json::parse(stream, nullptr, false) : json();
            return Text(account, "id").empty() || Text(account, "key").empty() ? json() : account;
        }

        json Register() {
            const json answer = Call("/ac/api/register", json::object());
            if (!Worked(answer)) throw Refused(Problem(answer));
            const json account = {{"id", Text(Part(answer, "data"), "id")}, {"key", Text(Part(answer, "data"), "key")}};
            std::error_code ignored;
            std::filesystem::create_directories(Config::Folder(), ignored);
            std::ofstream(AccountFile(), std::ios::trunc) << account.dump(2);
            return account;
        }

        std::string Ticket() {
            json account = LoadAccount();
            const bool known = !account.is_null();
            if (!known) account = Register();
            json answer = Call("/ac/api/session", account);
            if (known && Text(answer, "error") == "bad account") answer = Call("/ac/api/session", Register());
            if (Text(answer, "error") == "banned") throw Refused("Banned: " + Text(answer, "reason"));
            if (!Worked(answer)) throw Refused(Problem(answer));
            return Text(Part(answer, "data"), "ticket");
        }

        std::string OwnerKey() {
            std::ifstream stream(OwnerFile());
            std::string key;
            stream >> key;
            const bool digits = std::all_of(key.begin(), key.end(), [](char letter) { return letter >= '0' && letter <= '9'; });
            return key.size() == kOwnerKey && digits ? key : "";
        }

        void Welcome(const json& message, bool claimed) {
            static bool greeted = false;
            const int online = static_cast<int>(Number(message, "online"));
            const int mine = static_cast<int>(Number(Part(message, "me"), "role"));
            {
                std::scoped_lock guard(lock);
                connected = true;
                status = "Online";
                count = online;
                role = mine;
            }
            if (claimed && mine == kOwner) {
                std::error_code ignored;
                std::filesystem::remove(OwnerFile(), ignored);
                Runtime::Notify("Owner", "You are now the owner of Hamburbur.AC");
            } else if (claimed) {
                Runtime::Notify("Owner", "The server did not accept the key in owner.txt");
            }
            if (greeted) return;
            greeted = true;
            Runtime::Notify("Online", std::to_string(online) + (online == 1 ? " menu user online" : " menu users online"));
        }

        void ShowRoom(const json& message) {
            std::map<std::uint32_t, int> next;
            for (const json& user : Part(message, "users")) {
                const auto id = static_cast<std::uint32_t>(Number(user, "id"));
                next[id] = std::max(next[id], static_cast<int>(Number(user, "role")));
            }
            std::scoped_lock guard(lock);
            if (Text(message, "room") == wanted.room) members = std::move(next);
        }

        void Finish(const json& message) {
            Answer answer;
            {
                std::scoped_lock guard(lock);
                const auto found = waiting.find(static_cast<int>(Number(message, "seq")));
                if (found == waiting.end()) return;
                answer = std::move(found->second);
                waiting.erase(found);
            }
            Runtime::Post([answer = std::move(answer), message] { answer(message); });
        }

        void ShowNewest(int build) {
            {
                std::scoped_lock guard(lock);
                if (build <= newest) return;
                newest = build;
            }
            if (Outdated()) Runtime::Notify("Update Available", "Build " + std::to_string(build) + " is out, you have " + std::to_string(Build()) + ". Open the launcher and press Update");
        }

        void Handle(const std::string& text, bool claimed) {
            const json message = json::parse(text, nullptr, false);
            const std::string kind = Text(message, "t");
            if (kind == "welcome") Welcome(message, claimed);
            else if (kind == "room") ShowRoom(message);
            else if (kind == "result") Finish(message);
            else if (kind == "build") ShowNewest(static_cast<int>(Number(message, "n")));
            else if (kind == "banned") throw Refused("Banned: " + Text(message, "reason"));
            else if (kind == "online") {
                std::scoped_lock guard(lock);
                count = static_cast<int>(Number(message, "n"));
            }
        }

        void Lose(const std::string& reason) {
            std::map<int, Answer> lost;
            {
                std::scoped_lock guard(lock);
                connected = false;
                status = reason;
                count = 0;
                members.clear();
                outbox.clear();
                lost.swap(waiting);
            }
            for (auto& [id, answer] : lost) Runtime::Post([answer = std::move(answer)] { answer(json::object({{"error", "The connection was lost"}})); });
        }

        void Talk(double& wait) {
            SetStatus("Connecting");
            Net::Link link(kServer, "/ac/api/ws?t=" + Ticket());
            const std::string key = OwnerKey();
            json hello = {{"t", "hello"}, {"ver", kVersion}, {"watch", true}};
            if (!key.empty()) hello["owner"] = key;
            link.Send(hello.dump());
            bool claimed = !key.empty();
            Place told;
            double nextPing = Runtime::Now() + kPingGap;
            while (Options::menuOnline.On()) {
                for (const std::string& text : link.Receive()) {
                    Handle(text, claimed);
                    if (!Connected()) continue;
                    claimed = false;
                    wait = kFirstWait;
                }
                const double now = Runtime::Now();
                if (now - link.LastHeard() > kSilence) throw std::runtime_error("The connection went quiet");
                if (now >= nextPing) {
                    nextPing = now + kPingGap;
                    link.Ping();
                }
                if (!Connected()) continue;
                std::deque<std::string> messages;
                {
                    std::scoped_lock guard(lock);
                    messages.swap(outbox);
                    if (!(wanted == told)) {
                        told = wanted;
                        members.clear();
                        messages.push_front(json({{"t", "room"}, {"room", told.room}, {"id", told.id}}).dump());
                    }
                }
                for (const std::string& message : messages) link.Send(message);
            }
        }

        void Rest(double seconds) {
            std::unique_lock guard(lock);
            changed.wait_for(guard, std::chrono::duration<double>(seconds), [] { return !Options::menuOnline.On(); });
        }

        void Run() {
            std::mt19937 random{std::random_device{}()};
            double wait = kFirstWait;
            while (true) {
                if (!Options::menuOnline.On()) {
                    std::unique_lock guard(lock);
                    changed.wait(guard, [] { return Options::menuOnline.On(); });
                }
                try {
                    Talk(wait);
                    Lose("Off");
                    continue;
                } catch (const Refused& problem) {
                    wait = kRefusedWait;
                    Lose(problem.what());
                } catch (const std::exception& problem) {
                    Lose("Can't reach the server");
                    std::ofstream(Config::Folder() / "online.txt", std::ios::trunc) << problem.what() << "\n";
                }
                Rest(wait * std::uniform_real_distribution(0.75, 1.25)(random));
                wait = std::min(wait * 2.0, kLongestWait);
            }
        }

        void Ask(json question, Answer answer) {
            {
                std::scoped_lock guard(lock);
                if (connected) {
                    question["seq"] = ++nextQuestion;
                    waiting.emplace(nextQuestion, std::move(answer));
                    outbox.push_back(question.dump(-1, ' ', false, json::error_handler_t::replace));
                    return;
                }
            }
            answer(json::object({{"error", "You are not online"}}));
        }
    }

    void Tick(const std::string& room, std::uint32_t id) {
        static bool started = false;
        static bool on = false;
        if (!started && Options::menuOnline.On()) {
            started = true;
            std::thread(Run).detach();
        }
        std::scoped_lock guard(lock);
        wanted = id == 0 || room.empty() ? Place{} : Place{room, id};
        if (on != Options::menuOnline.On()) changed.notify_all();
        on = Options::menuOnline.On();
    }

    bool Connected() {
        std::scoped_lock guard(lock);
        return connected;
    }

    int Count() {
        std::scoped_lock guard(lock);
        return connected ? count : 0;
    }

    int Role() {
        std::scoped_lock guard(lock);
        return connected ? role : 0;
    }

    std::string Status() {
        std::scoped_lock guard(lock);
        return status;
    }

    int Build() { return HAMBURBUR_BUILD; }

    int NewestBuild() {
        std::scoped_lock guard(lock);
        return newest;
    }

    bool Outdated() { return Build() > 0 && NewestBuild() > Build(); }

    std::map<std::uint32_t, int> Room() {
        std::scoped_lock guard(lock);
        return members;
    }

    void SaveBuild(const std::string& name, const std::string& data, Saved done) {
        Ask({{"t", "build_save"}, {"name", name}, {"data", data}}, [done = std::move(done)](const json& answer) {
            if (Worked(answer)) done(true, Text(Part(answer, "data"), "code"));
            else done(false, Problem(answer));
        });
    }

    void FindBuild(const std::string& code, Found done) {
        Ask({{"t", "build_get"}, {"code", code}}, [done = std::move(done)](const json& answer) {
            const json data = Part(answer, "data");
            if (Worked(answer)) done(true, Text(data, "name"), Text(data, "data"));
            else done(false, Problem(answer), "");
        });
    }

    void DeleteBuild(const std::string& code) {
        Ask({{"t", "build_delete"}, {"code", code}}, [](const json&) {});
    }
}
