#include "Dumper.hpp"
#include "Categories.hpp"
#include "Core.hpp"

#include <BNM/Class.hpp>
#include <BNM/Image.hpp>
#include <BNM/UnityStructures.hpp>
#include <Internals.hpp>
#include <dlfcn.h>

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>
#include <set>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

namespace Hamburbur::Dumper {
    namespace {
        using namespace BNM::IL2CPP;

        constexpr const char* kTitle = "Il2Cpp Dump";
        constexpr double kBudget = 0.005;
        constexpr double kReportEvery = 8.0;
        constexpr std::uint32_t kStatic = 0x10;
        constexpr std::uint32_t kReadOnly = 0x20;
        constexpr std::uint32_t kLiteral = 0x40;
        constexpr std::uint32_t kInterface = 0x20;
        constexpr std::uint32_t kAbstractClass = 0x80;
        constexpr std::uint32_t kSealedClass = 0x100;
        constexpr std::uint32_t kFinal = 0x20;
        constexpr std::uint32_t kVirtual = 0x40;
        constexpr std::uint32_t kNewSlot = 0x100;
        constexpr std::uint32_t kAbstract = 0x400;
        constexpr std::uint16_t kNoSlot = 0xFFFF;
        constexpr int kHeader = 0x10;
        constexpr const char* kSafe = "none";

        struct Job {
            std::vector<BNM::Image> images;
            std::vector<BNM::Class> classes;
            std::size_t image = 0;
            std::size_t next = 0;
            std::size_t total = 0;
            std::ofstream file;
            std::ofstream place;
            std::set<std::size_t> skipped;
            double report = 0.0;
        };
        std::unique_ptr<Job> job;

        std::filesystem::path PlaceFile() { return Config::Folder() / "dump-place.txt"; }
        std::filesystem::path SkipFile() { return Config::Folder() / "dump-skip.txt"; }

        const Il2CppClass* ClassOf(const Il2CppType* type) { return type ? BNM::Internal::il2cppMethods.il2cpp_class_from_il2cpp_type(type) : nullptr; }

        std::string Short(const char* name) {
            const std::string text = name ? name : "?";
            return text.substr(0, text.find('`'));
        }

        std::string ClassName(const Il2CppClass* type) {
            if (!type) return "?";
            const bool nested = type->declaringType && type->byval_arg.type != IL2CPP_TYPE_VAR && type->byval_arg.type != IL2CPP_TYPE_MVAR;
            return nested ? ClassName(type->declaringType) + "." + Short(type->name) : Short(type->name);
        }

        std::string TypeName(const Il2CppType* type) {
            if (!type) return "?";
            switch (type->type) {
                case IL2CPP_TYPE_VOID: return "void";
                case IL2CPP_TYPE_BOOLEAN: return "bool";
                case IL2CPP_TYPE_CHAR: return "char";
                case IL2CPP_TYPE_I1: return "sbyte";
                case IL2CPP_TYPE_U1: return "byte";
                case IL2CPP_TYPE_I2: return "short";
                case IL2CPP_TYPE_U2: return "ushort";
                case IL2CPP_TYPE_I4: return "int";
                case IL2CPP_TYPE_U4: return "uint";
                case IL2CPP_TYPE_I8: return "long";
                case IL2CPP_TYPE_U8: return "ulong";
                case IL2CPP_TYPE_R4: return "float";
                case IL2CPP_TYPE_R8: return "double";
                case IL2CPP_TYPE_STRING: return "string";
                case IL2CPP_TYPE_OBJECT: return "object";
                case IL2CPP_TYPE_PTR: return TypeName(type->data.type) + "*";
                case IL2CPP_TYPE_SZARRAY: return TypeName(type->data.type) + "[]";
                case IL2CPP_TYPE_ARRAY:
                    return TypeName(type->data.array->etype) + "[" + std::string(type->data.array->rank > 0 ? type->data.array->rank - 1u : 0u, ',') + "]";
                case IL2CPP_TYPE_GENERICINST: {
                    std::string name = ClassName(ClassOf(type->data.generic_class->type));
                    const Il2CppGenericInst* inst = type->data.generic_class->context.class_inst;
                    if (!inst) return name;
                    name += "<";
                    for (std::uint32_t i = 0; i < inst->type_argc; ++i) name += (i ? ", " : "") + TypeName(inst->type_argv[i]);
                    return name + ">";
                }
                default: return ClassName(ClassOf(type));
            }
        }

        const char* Access(std::uint32_t flags) {
            constexpr const char* kNames[] = {"private", "private", "private protected", "internal", "protected", "protected internal", "public", "public"};
            return kNames[flags & 7];
        }

        const char* ClassAccess(std::uint32_t flags) {
            constexpr const char* kNames[] = {"internal", "public", "public", "private", "protected", "internal", "private protected", "protected internal"};
            return kNames[flags & 7];
        }

        bool Is(const Il2CppClass* type, const char* name) {
            return type && type->name && type->namespaze && std::strcmp(type->name, name) == 0 && std::strcmp(type->namespaze, "System") == 0;
        }

        std::string Quoted(const std::string& text) {
            std::string result = "\"";
            for (const char letter : text) {
                if (letter == '\n') result += "\\n";
                else if (letter == '\r') result += "\\r";
                else if (letter == '"' || letter == '\\') result += std::string("\\") + letter;
                else result += letter;
            }
            return result + "\"";
        }

        std::string Constant(const FieldInfo* field, const Il2CppType* type) {
            std::uint64_t raw[2] = {0, 0};
            const auto read = [&] { BNM::Internal::il2cppMethods.il2cpp_field_static_get_value(field, raw); };
            const auto as = [&]<typename T>(T value) {
                std::memcpy(&value, raw, sizeof value);
                return value;
            };
            char text[40];
            switch (type->type) {
                case IL2CPP_TYPE_BOOLEAN: read(); return raw[0] & 0xFF ? "true" : "false";
                case IL2CPP_TYPE_I1: read(); return std::to_string(as(std::int8_t{}));
                case IL2CPP_TYPE_U1: read(); return std::to_string(as(std::uint8_t{}));
                case IL2CPP_TYPE_I2: read(); return std::to_string(as(std::int16_t{}));
                case IL2CPP_TYPE_CHAR:
                case IL2CPP_TYPE_U2: read(); return std::to_string(as(std::uint16_t{}));
                case IL2CPP_TYPE_I4: read(); return std::to_string(as(std::int32_t{}));
                case IL2CPP_TYPE_U4: read(); return std::to_string(as(std::uint32_t{}));
                case IL2CPP_TYPE_I8: read(); return std::to_string(as(std::int64_t{}));
                case IL2CPP_TYPE_U8: read(); return std::to_string(raw[0]);
                case IL2CPP_TYPE_R4: read(); std::snprintf(text, sizeof text, "%.9g", static_cast<double>(as(0.0f))); return text;
                case IL2CPP_TYPE_R8: read(); std::snprintf(text, sizeof text, "%.17g", as(0.0)); return text;
                case IL2CPP_TYPE_STRING: {
                    read();
                    auto* value = reinterpret_cast<BNM::Structures::Mono::String*>(raw[0]);
                    return value ? Quoted(value->str()) : "null";
                }
                default: return {};
            }
        }

        const void* GameBase() {
            static const void* base = [] {
                Dl_info info{};
                dladdr(reinterpret_cast<const void*>(BNM::Internal::il2cppMethods.il2cpp_class_from_il2cpp_type), &info);
                return static_cast<const void*>(info.dli_fbase);
            }();
            return base;
        }

        void WriteAddress(std::ofstream& file, const MethodInfo* method) {
            const auto* address = reinterpret_cast<const std::uint8_t*>(method->methodPointer);
            Dl_info info{};
            if (!address || dladdr(address, &info) == 0) {
                file << "-1";
            } else if (info.dli_fbase != GameBase()) {
                file << "-1 (changed by a mod)";
            } else {
                file << "0x" << std::hex << std::uppercase << address - static_cast<const std::uint8_t*>(GameBase()) << std::dec;
            }
        }

        void WriteFields(std::ofstream& file, const Il2CppClass* type, bool isEnum, bool isStruct) {
            if (type->field_count == 0 || !type->fields) return;
            file << "\t// Fields\n";
            const Il2CppType* number = nullptr;
            for (int i = 0; isEnum && i < type->field_count; ++i) if (type->fields[i].type && !(type->fields[i].type->attrs & kStatic)) number = type->fields[i].type;
            for (int i = 0; i < type->field_count; ++i) {
                const FieldInfo& field = type->fields[i];
                if (!field.name || !field.type) continue;
                const std::uint32_t flags = field.type->attrs;
                const bool constant = flags & kLiteral;
                file << "\t" << Access(flags) << " " << (constant ? "const " : flags & kStatic ? "static " : "") << (!constant && flags & kReadOnly ? "readonly " : "")
                     << TypeName(field.type) << " " << field.name;
                const std::string value = constant ? Constant(&field, isEnum && number ? number : field.type) : std::string();
                if (!value.empty()) file << " = " << value;
                file << ";";
                const int offset = isStruct && !(flags & kStatic) ? field.offset - kHeader : field.offset;
                if (!constant) file << " // 0x" << std::hex << std::uppercase << offset << std::dec;
                file << "\n";
            }
        }

        void WriteProperties(std::ofstream& file, const Il2CppClass* type) {
            if (type->property_count == 0 || !type->properties) return;
            file << "\n\t// Properties\n";
            for (int i = 0; i < type->property_count; ++i) {
                const PropertyInfo& property = type->properties[i];
                const MethodInfo* main = property.get ? property.get : property.set;
                if (!property.name || !main) continue;
                const Il2CppType* kind = property.get ? main->return_type : main->parameters_count > 0 ? main->parameters[main->parameters_count - 1] : nullptr;
                file << "\t" << Access(main->flags) << " " << (main->flags & kStatic ? "static " : "") << TypeName(kind) << " " << property.name << " { "
                     << (property.get ? "get; " : "") << (property.set ? "set; " : "") << "}\n";
            }
        }

        void WriteMethods(std::ofstream& file, const Il2CppClass* type) {
            if (type->method_count == 0 || !type->methods) return;
            file << "\n\t// Methods\n";
            for (int i = 0; i < type->method_count; ++i) {
                const MethodInfo* method = type->methods[i];
                if (!method || !method->name) continue;
                file << "\t// RVA: ";
                WriteAddress(file, method);
                if (method->slot != kNoSlot) file << " Slot: " << method->slot;
                const std::uint32_t flags = method->flags;
                const char* kind = flags & kStatic ? "static " : flags & kAbstract ? "abstract " : !(flags & kVirtual) ? "" : flags & kNewSlot ? (flags & kFinal ? "" : "virtual ") : "override ";
                file << "\n\t" << Access(flags) << " " << kind << TypeName(method->return_type) << " " << method->name << (method->is_generic ? "<T>" : "") << "(";
                for (int p = 0; p < method->parameters_count; ++p) {
                    const Il2CppType* parameter = method->parameters ? method->parameters[p] : nullptr;
                    const char* name = BNM::Internal::il2cppMethods.il2cpp_method_get_param_name(method, static_cast<std::uint32_t>(p));
                    file << (p ? ", " : "") << (parameter && parameter->byref ? "ref " : "") << TypeName(parameter) << " " << (name ? name : "?");
                }
                file << ") { }\n";
            }
        }

        void Write(std::ofstream& file, const Il2CppClass* type, std::size_t index) {
            const bool isEnum = Is(type->parent, "Enum");
            const bool isStruct = !isEnum && Is(type->parent, "ValueType");
            const std::uint32_t flags = type->flags;
            const bool isInterface = flags & kInterface;
            const bool isStatic = (flags & kAbstractClass) && (flags & kSealedClass);
            const char* limit = isEnum || isStruct || isInterface ? "" : isStatic ? "static " : flags & kAbstractClass ? "abstract " : flags & kSealedClass ? "sealed " : "";
            const char* kind = isEnum ? "enum " : isStruct ? "struct " : isInterface ? "interface " : "class ";
            const Il2CppClass* outer = type;
            while (outer->declaringType) outer = outer->declaringType;
            file << "\n// Namespace: " << (outer->namespaze ? outer->namespaze : "") << "\n" << ClassAccess(flags) << " " << limit << kind << ClassName(type);
            bool first = true;
            const auto inherit = [&](const std::string& name) {
                file << (first ? " : " : ", ") << name;
                first = false;
            };
            if (type->parent && !isEnum && !isStruct && !Is(type->parent, "Object")) inherit(TypeName(&type->parent->byval_arg));
            for (int i = 0; !isEnum && type->implementedInterfaces && i < type->interfaces_count; ++i) {
                if (type->implementedInterfaces[i]) inherit(TypeName(&type->implementedInterfaces[i]->byval_arg));
            }
            file << " // Class: " << index << "\n{\n";
            WriteFields(file, type, isEnum, isEnum || isStruct);
            WriteProperties(file, type);
            WriteMethods(file, type);
            file << "}\n";
        }

        void Remember(const std::string& place) {
            job->place.seekp(0);
            job->place << place << "          ";
            job->place.flush();
        }

        void Finish(const std::string& message) {
            job.reset();
            std::error_code ignored;
            std::filesystem::remove(PlaceFile(), ignored);
            Runtime::Notify(kTitle, message);
        }

        bool NextImage() {
            if (job->image == job->images.size()) return false;
            const BNM::Image& image = job->images[job->image++];
            job->classes = image.GetClasses(true);
            job->next = 0;
            job->file << "\n// Image " << job->image - 1 << ": " << image.GetInfo()->name << " - " << job->classes.size() << " classes\n";
            return true;
        }

        void Start() {
            if (job) return Runtime::Notify(kTitle, "Still saving, " + std::to_string(job->total) + " classes so far");
            auto next = std::make_unique<Job>();
            std::size_t index = 0;
            std::ifstream known(SkipFile());
            while (known >> index) next->skipped.insert(index);
            known.close();
            std::ifstream last(PlaceFile());
            if (last >> index && next->skipped.insert(index).second) std::ofstream(SkipFile(), std::ios::app) << index << "\n";
            last.close();
            for (const BNM::Image& image : BNM::Image::GetImages()) if (image.IsValid()) next->images.push_back(image);
            next->file.open(Config::Folder() / "dump.cs", std::ios::trunc);
            next->place.open(PlaceFile(), std::ios::trunc);
            if (next->images.empty() || !next->file || !next->place) return Runtime::Notify(kTitle, "Could not start");
            next->report = Runtime::Now() + kReportEvery;
            job = std::move(next);
            job->file << "// Made by Hamburbur.AC\n";
            Runtime::Notify(kTitle, "Saving every class of the game, this takes a little while");
        }
    }

    void Tick() {
        if (!job) return;
        const double end = Runtime::Now() + kBudget;
        do {
            if (job->next == job->classes.size()) {
                if (NextImage()) return;
                job->file.flush();
                const bool good = job->file.good();
                return Finish(good ? "Saved " + std::to_string(job->total) + " classes to dump.cs in the HamburburAC folder" : "Could not save, is your headset full?");
            }
            const std::size_t index = job->total++;
            const BNM::Class& type = job->classes[job->next++];
            if (job->skipped.contains(index)) {
                job->file << "\n// Class " << index << " was skipped, it closed the game last time\n";
                continue;
            }
            Remember(std::to_string(index));
            const Il2CppClass* data = type.GetClass();
            if (data && data->name) Write(job->file, data, index);
        } while (Runtime::Now() < end);
        Remember(kSafe);
        if (Runtime::Now() < job->report) return;
        job->report = Runtime::Now() + kReportEvery;
        Runtime::Notify(kTitle, "Still saving, " + std::to_string(job->total) + " classes so far");
    }

    void Register() {
        Registry::AddButton(Category::kExperimental, kTitle,
                            "Not tested. Saves every class, field, method and address of the game to dump.cs in the HamburburAC folder", Start);
    }
}
