#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <vector>

namespace Hamburbur {
    struct Handshake {
        enum class Kind : std::uint8_t { Hello = 1, Here = 2, Bye = 3 };

        std::function<void(std::uint32_t player, Kind kind)> send;

        void Receive(std::uint32_t from, Kind kind, double now) {
            auto [found, fresh] = peers.try_emplace(from);
            Peer& peer = found->second;
            if (fresh) peer.seen = now;
            peer.uses = kind != Kind::Bye;
            if (kind != Kind::Hello || !announcing || now - peer.replied < kReplyGap) return;
            peer.replied = now;
            peer.greeted = true;
            send(from, Kind::Here);
        }

        void Scan(const std::vector<std::uint32_t>& present, bool announce, double now) {
            announcing = announce;
            for (std::uint32_t player : present) {
                Peer& peer = peers[player];
                peer.seen = now;
                if (peer.greeted == announce) continue;
                peer.greeted = announce;
                send(player, announce ? Kind::Hello : Kind::Bye);
            }
            std::erase_if(peers, [now](const auto& entry) { return now - entry.second.seen > kForget; });
        }

        bool Uses(std::uint32_t player) const {
            const auto found = peers.find(player);
            return found != peers.end() && found->second.uses;
        }

        void Clear() { peers.clear(); }

    private:
        static constexpr double kReplyGap = 2.0;
        static constexpr double kForget = 5.0;

        struct Peer {
            double seen = 0.0;
            double replied = -kReplyGap;
            bool greeted = false;
            bool uses = false;
        };

        std::map<std::uint32_t, Peer> peers;
        bool announcing = false;
    };
}
