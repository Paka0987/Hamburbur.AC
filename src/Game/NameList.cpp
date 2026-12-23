#include "NameList.hpp"
#include "Core.hpp"
#include "Game.hpp"

#include <Internals.hpp>

#include <algorithm>
#include <cstdint>
#include <fstream>
#include <memory>
#include <string>
#include <vector>

namespace Hamburbur::NameList {
    namespace {
        constexpr std::size_t kPerFrame = 25;

        struct Job {
            std::vector<BNM::Class> classes;
            std::ofstream file;
            std::size_t next = 0;
        };
        std::unique_ptr<Job> job;

        std::string TypeName(const BNM::IL2CPP::Il2CppType* type) {
            const BNM::IL2CPP::Il2CppClass* found = type ? BNM::Internal::il2cppMethods.il2cpp_class_from_il2cpp_type(type) : nullptr;
            return found && found->name ? found->name : "?";
        }

        std::string FullName(const BNM::IL2CPP::Il2CppClass* type) {
            if (type->declaringType) return FullName(type->declaringType) + "+" + type->name;
            const std::string space = type->namespaze ? type->namespaze : "";
            return space.empty() ? type->name : space + "." + type->name;
        }

        void Write(std::ofstream& file, const BNM::Class& type) {
            const auto* data = type.GetClass();
            if (!data || !data->name) return;
            file << "\n" << FullName(data);
            if (data->parent) file << " : " << data->parent->name;
            file << "\n";
            for (const BNM::FieldBase& field : type.GetFields(false)) {
                const auto* info = field.GetInfo();
                if (info && info->name) file << "  " << TypeName(info->type) << " " << info->name << "\n";
            }
            for (const BNM::MethodBase& method : type.GetMethods(false)) {
                const auto* info = method.GetInfo();
                if (!info || !info->name) continue;
                file << "  " << TypeName(info->return_type) << " " << info->name << "(";
                for (int i = 0; i < info->parameters_count; ++i) {
                    const char* name = BNM::Internal::il2cppMethods.il2cpp_method_get_param_name(info, static_cast<std::uint32_t>(i));
                    file << (i ? ", " : "") << TypeName(info->parameters[i]) << " " << (name ? name : "?");
                }
                file << ")\n";
            }
        }
    }

    void Start() {
        if (job) {
            Runtime::Notify("Save Game Names", "Already saving");
            return;
        }
        const BNM::Image image("AnimalCompany.dll");
        auto next = std::make_unique<Job>();
        next->classes = image.GetClasses(true);
        next->file.open(Config::Folder() / "names.txt", std::ios::trunc);
        if (next->classes.empty() || !next->file) {
            Runtime::Notify("Save Game Names", "Could not start");
            return;
        }
        job = std::move(next);
        Runtime::Notify("Save Game Names", "Saving, this takes a little while");
    }

    void Tick() {
        if (!job) return;
        const std::size_t end = std::min(job->next + kPerFrame, job->classes.size());
        for (; job->next < end; ++job->next) Write(job->file, job->classes[job->next]);
        if (job->next < job->classes.size()) return;
        job->file.flush();
        Runtime::Notify("Save Game Names", job->file.good() ? "Saved " + std::to_string(job->classes.size()) + " classes to names.txt" : "Could not save");
        job.reset();
    }
}
