#include "Builder.hpp"
#include "Categories.hpp"
#include "Core.hpp"
#include "Data.hpp"
#include "Frozen.hpp"
#include "Game.hpp"
#include "Gun.hpp"
#include "ItemMods.hpp"
#include "Prefabs.hpp"
#include "SpawnPace.hpp"
#include "Scene.hpp"

#include <android/log.h>

#include <algorithm>
#include <cmath>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <list>
#include <string>

namespace Hamburbur::Builder {
    using namespace Game;

    namespace {
        constexpr double kSpawnGap = 0.12;
        constexpr double kCleanGap = 0.1;
        constexpr double kCleanTime = 6.0;
        constexpr double kRetryGap = 0.5;
        constexpr int kHoldsPerTick = 8;
        constexpr int kLargestCell = 200;
        constexpr const char* kItems[] = {"item_wood_pallet", "item_crate", "item_cardboard_box", "item_plank", "item_wood_log",
                                          "item_wireframe_cube", "item_cube_frame"};
        constexpr const char* kHeader = "hamburbur-build-1";
        const std::string kTitle = "Builder Mode";

        struct Cell {
            int x = 0;
            int y = 0;
            int z = 0;

            bool operator==(const Cell&) const = default;
        };

        struct Style {
            std::string id;
            int turn = 0;
            int hue = 0;
            int strength = 0;
            float size = 0.0f;
        };

        struct Block {
            Cell cell;
            Style style;
            Frozen frozen;
            Ref<::GameObject> solid;
            bool filled = false;
        };

        struct Leaving {
            Frozen frozen;
            double expires = 0.0;
            double nextTry = 0.0;
            int tries = 0;
        };

        std::list<Block> blocks;
        std::list<Leaving> leaving;
        Gun gun;
        Line outline;
        Vector3 origin;
        float grid = 0.5f;
        double nextSpawn = 0.0;
        double nextClean = 0.0;
        int turnToHold = 0;

        Vector3 Centre(const Cell& cell) {
            return origin + Vector3(static_cast<float>(cell.x) + 0.5f, static_cast<float>(cell.y) + 0.5f, static_cast<float>(cell.z) + 0.5f) * grid;
        }

        Cell CellAt(Vector3 point) {
            const Vector3 local = (point - origin) / grid;
            return {static_cast<int>(std::floor(local.x)), static_cast<int>(std::floor(local.y)), static_cast<int>(std::floor(local.z))};
        }

        auto FindBlock(const Cell& cell) {
            return std::find_if(blocks.begin(), blocks.end(), [&](const Block& block) { return block.cell == cell; });
        }

        void Drop(std::list<Block>::iterator block) {
            if (::Component* object = block->frozen.object.Get()) {
                Leaving& entry = leaving.emplace_back();
                entry.frozen.Catch(object);
                entry.expires = Runtime::Now() + kCleanTime;
            }
            block->frozen.Release();
            block->solid.Destroy();
            blocks.erase(block);
        }

        void DropAll() { while (!blocks.empty()) Drop(blocks.begin()); }

        Style PickedStyle() {
            Style style;
            const int item = Options::builderItem.Int();
            style.id = item < static_cast<int>(std::size(kItems)) ? kItems[item] : Data::items[Options::item.Int()];
            const Vector3 forward = player->Head()->GetForward();
            style.turn = (static_cast<int>(std::lround(std::atan2(forward.x, forward.z) / 1.5707963f)) + 4) % 4;
            style.size = Options::builderSize.Float() / 100.0f;
            if (Options::builderColour.Int() == 1) {
                style.hue = Options::itemHue.Int();
                style.strength = Options::itemSaturation.Int() * 127 / 100;
            } else if (Options::builderColour.Int() == 2) {
                style.hue = static_cast<int>(blocks.size()) * 12 % 256;
                style.strength = 127;
            }
            return style;
        }

        Vector3 Beside(const RaycastHit& hit, float side) { return hit.point + hit.normal * (grid * 0.5f * side); }

        void Prepare(const RaycastHit& hit) {
            if (!blocks.empty()) return;
            grid = Options::builderGrid.Float();
            origin = Beside(hit, 1.0f) - Vector3(grid, grid, grid) * 0.5f;
        }

        void Place(const RaycastHit& hit) {
            Prepare(hit);
            const Cell cell = CellAt(Beside(hit, 1.0f));
            if (FindBlock(cell) != blocks.end()) return;
            if (static_cast<int>(blocks.size()) >= Options::builderLimit.Int()) {
                Runtime::Notify(kTitle, "Block limit reached, raise it in Builder Settings");
                return;
            }
            Block& block = blocks.emplace_back();
            block.cell = cell;
            block.style = PickedStyle();
        }

        void Outline(const RaycastHit& hit) {
            const Vector3 middle = Centre(CellAt(Beside(hit, 1.0f)));
            const float half = grid * 0.5f;
            const auto corner = [&](int i, bool top) {
                return middle + Vector3(i == 1 || i == 2 ? half : -half, top ? half : -half, i >= 2 ? half : -half);
            };
            std::vector<Vector3> points = {corner(0, false), corner(1, false), corner(2, false), corner(3, false), corner(0, false)};
            points.push_back(corner(0, true));
            for (int i = 1; i <= 3; ++i) {
                points.push_back(corner(i, true));
                points.push_back(corner(i, false));
                points.push_back(corner(i, true));
            }
            points.push_back(corner(0, true));
            outline.Draw(points, 0.01f, ThemeColour(), false);
        }

        void Aim() {
            gun.Tick(-1.0f, Place);
            const RaycastHit* hit = gun.Target();
            if (!hit) {
                outline.Hide();
                return;
            }
            Prepare(*hit);
            Outline(*hit);
            if (!input.Pressed(&Buttons::a)) return;
            const auto block = FindBlock(CellAt(Beside(*hit, -1.0f)));
            if (block != blocks.end()) Drop(block);
        }

        void StopAiming() {
            gun.Hide();
            outline.Hide();
        }

        std::filesystem::path File(int slot) { return Config::Folder() / "builds" / ("build" + std::to_string(slot) + ".txt"); }

        std::string SlotName() { return "slot " + std::to_string(Options::builderSlot.Int()); }

        bool Write(int slot) {
            Cell low = blocks.front().cell;
            for (const Block& block : blocks) low = {std::min(low.x, block.cell.x), std::min(low.y, block.cell.y), std::min(low.z, block.cell.z)};
            std::error_code ignored;
            std::filesystem::create_directories(File(slot).parent_path(), ignored);
            std::ofstream file(File(slot), std::ios::trunc);
            file << kHeader << " " << grid << "\n";
            for (const auto& [cell, style, frozen, solid, filled] : blocks) {
                file << style.id << " " << cell.x - low.x << " " << cell.y - low.y << " " << cell.z - low.z << " " << style.turn << " " << style.hue << " "
                     << style.strength << " " << style.size << "\n";
            }
            file.close();
            return static_cast<bool>(file);
        }

        void Clear() {
            if (blocks.empty()) return;
            Write(0);
            DropAll();
        }

        void TurnOff() {
            StopAiming();
            if (Options::builderRemove.On()) Clear();
        }

        void Fill() {
            const double now = Runtime::Now();
            if (now < nextSpawn || !SpawnPace::Ready()) return;
            const auto empty = std::find_if(blocks.begin(), blocks.end(), [](const Block& block) { return !block.filled; });
            if (empty == blocks.end()) return;
            nextSpawn = now + kSpawnGap;
            const Style& style = empty->style;
            ::Component* object = ItemMods::SpawnStyled(style.id, Centre(empty->cell), Scene::Euler(0.0f, static_cast<float>(style.turn) * 90.0f, 0.0f),
                                                        style.hue, style.strength, style.size);
            if (object) {
                empty->frozen.Catch(object);
                empty->filled = true;
                return;
            }
            blocks.remove_if([](const Block& block) { return !block.filled; });
        }

        bool PlayerInside(const Block& block) {
            const Vector3 away = player->Head()->GetPosition() - Centre(block.cell);
            const float reach = grid * 0.5f + 0.35f * player->Scale();
            return std::fabs(away.x) < reach && std::fabs(away.z) < reach && away.y > -reach && away.y < reach + 0.6f * player->Scale();
        }

        void HoldBlocks() {
            const int stride = std::max(1, (static_cast<int>(blocks.size()) + kHoldsPerTick - 1) / kHoldsPerTick);
            turnToHold = (turnToHold + 1) % stride;
            int gone = 0;
            for (auto block = blocks.begin(); block != blocks.end();) {
                const auto next = std::next(block);
                if (block->filled && !block->frozen.object.Get()) {
                    ++gone;
                    Drop(block);
                }
                block = next;
            }
            if (gone >= 5) Runtime::Notify(kTitle, "The game removed " + std::to_string(gone) + " blocks");
            int index = 0;
            for (Block& block : blocks) {
                if (index++ % stride != turnToHold || !block.filled) continue;
                block.frozen.Hold(Centre(block.cell));
                if (block.solid.Get() || PlayerInside(block)) continue;
                ::GameObject* cube = Primitive(::PrimitiveType::Cube, Centre(block.cell), Quaternion(0.0f, 0.0f, 0.0f, 1.0f), Vector3(grid, grid, grid),
                                               ThemeColour(), true);
                reinterpret_cast<::Renderer*>(cube->GetComponent(::Renderer::GetType()))->SetEnabled(false);
                block.solid.Set(cube);
            }
        }

        void Clean() {
            const double now = Runtime::Now();
            if (leaving.empty() || now < nextClean) return;
            nextClean = now + kCleanGap;
            static int removed = 0;
            static int retried = 0;
            static int failed = 0;
            int left = 0;
            for (auto entry = leaving.begin(); entry != leaving.end();) {
                ::Component* object = entry->frozen.object.Get();
                bool finished = !Prefabs::Exists(object);
                if (finished) {
                    ++removed;
                    retried += entry->tries > 1;
                } else if (now >= entry->expires) {
                    ++left;
                    finished = true;
                } else if (!Prefabs::Mine(object)) {
                    Prefabs::Reclaim(object);
                } else if (now >= entry->nextTry) {
                    entry->nextTry = now + kRetryGap;
                    if (entry->tries++ % 2 == 0) Prefabs::Remove(object);
                    else ItemMods::Despawn(object);
                }
                if (!finished) {
                    ++entry;
                    continue;
                }
                entry->frozen.Release();
                entry = leaving.erase(entry);
            }
            failed += left;
            if (left > 0) Runtime::Notify(kTitle, std::to_string(left) + " blocks could not be removed, use Delete All Prefabs");
            if (!leaving.empty()) return;
            __android_log_print(ANDROID_LOG_INFO, "Hamburbur", "builder: %d blocks removed, %d needed another try, %d stayed", removed, retried, failed);
            removed = 0;
            retried = 0;
            failed = 0;
        }

        void Save() {
            if (blocks.empty()) {
                Runtime::Notify("Save Build", "Place some blocks first");
                return;
            }
            const bool written = Write(Options::builderSlot.Int());
            Runtime::Notify("Save Build", written ? std::to_string(blocks.size()) + " blocks saved to " + SlotName() : "Could not write the file");
        }

        void Load() {
            std::ifstream file(File(Options::builderSlot.Int()));
            std::string header;
            float size = 0.0f;
            if (!(file >> header >> size) || header != kHeader) {
                Runtime::Notify("Load Build", "Nothing is saved in " + SlotName());
                return;
            }
            std::list<Block> loaded;
            Cell high;
            Cell cell;
            Style style;
            while (static_cast<int>(loaded.size()) < Options::builderLimit.Int()
                   && file >> style.id >> cell.x >> cell.y >> cell.z >> style.turn >> style.hue >> style.strength >> style.size) {
                const auto fits = [](int value) { return value >= 0 && value <= kLargestCell; };
                if (!fits(cell.x) || !fits(cell.y) || !fits(cell.z)) continue;
                if (std::find(Data::items.begin(), Data::items.end(), style.id) == Data::items.end()) continue;
                Block& block = loaded.emplace_back();
                block.cell = cell;
                block.style = {style.id, std::clamp(style.turn, 0, 3), std::clamp(style.hue, 0, 255), std::clamp(style.strength, -127, 127),
                               std::clamp(style.size, -1.0f, 1.0f)};
                high = {std::max(high.x, cell.x), std::max(high.y, cell.y), std::max(high.z, cell.z)};
            }
            if (loaded.empty()) {
                Runtime::Notify("Load Build", "That build has no blocks this menu knows");
                return;
            }
            DropAll();
            grid = std::clamp(size, 0.1f, 5.0f);
            Vector3 forward = player->Head()->GetForward();
            forward.y = 0.0f;
            forward = forward.sqrMagnitude() > 0.0001f ? Vector3::Normalize(forward) : Vector3(0.0f, 0.0f, 1.0f);
            const Vector3 half = Vector3(static_cast<float>(high.x + 1), 0.0f, static_cast<float>(high.z + 1)) * (grid * 0.5f);
            const Vector3 head = player->Head()->GetPosition();
            Vector3 middle = head + forward * (half.magnitude() + 1.5f);
            RaycastHit hit;
            middle.y = FindWall(middle, Vector3(0.0f, -1.0f, 0.0f), hit, 10.0f) ? hit.point.y : head.y - 1.0f;
            origin = middle - half;
            blocks.splice(blocks.end(), loaded);
            Runtime::Notify("Load Build", "Building " + std::to_string(blocks.size()) + " blocks");
        }

        void Undo() {
            if (blocks.empty()) Runtime::Notify("Undo Block", "There are no blocks");
            else Drop(std::prev(blocks.end()));
        }
    }

    void Tick() {
        if (blocks.empty() && leaving.empty()) return;
        try {
            Fill();
            HoldBlocks();
            Clean();
        } catch (const std::exception& error) {
            DropAll();
            Runtime::Notify("Builder Mode stopped", error.what());
        }
    }

    void Register() {
        using namespace Registry;
        const std::string category = Category::kBuilder;
        const auto supported = [] { return ItemMods::CanSpawn() && ItemMods::CanEdit() && Prefabs::CanDelete(); };
        AddToggle(category, kTitle, "Grip to aim, trigger places a block, right A removes the one you point at", Aim, {}, TurnOff, kGunNames)
                .supported = supported;
        AddButton(category, "Undo Block", "Removes the last block you placed", Undo).supported = supported;
        AddButton(category, "Clear Build", "Removes every block you placed, slot 0 keeps a copy", Clear).supported = supported;
        AddButton(category, "Save Build", "Saves your blocks to the slot in Builder Settings", Save).supported = supported;
        AddButton(category, "Load Build", "Replaces your blocks with the saved build, in front of you", Load).supported = supported;
    }
}
