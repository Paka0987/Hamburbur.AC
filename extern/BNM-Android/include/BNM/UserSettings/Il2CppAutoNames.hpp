#pragma once
#include <android/log.h>
#include <elf.h>
#include <link.h>
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace Il2CppAuto {

    constexpr size_t kExpectedObfuscatedExports = 243;

    inline const std::vector<std::pair<const char*, int>>& Ranks() {
        static const std::vector<std::pair<const char*, int>> r = {
            {"il2cpp_init", 0}, {"il2cpp_get_corlib", 13}, {"il2cpp_resolve_icall", 15}, {"il2cpp_alloc", 16}, {"il2cpp_free", 17},
            {"il2cpp_array_class_get", 18}, {"il2cpp_array_new", 21}, {"il2cpp_array_new_specific", 22}, {"il2cpp_assembly_get_image", 26},
            {"il2cpp_class_from_il2cpp_type", 35}, {"il2cpp_class_from_name", 36}, {"il2cpp_class_from_type", 60}, {"il2cpp_domain_get", 73},
            {"il2cpp_domain_assembly_open", 74}, {"il2cpp_domain_get_assemblies", 75}, {"il2cpp_field_static_get_value", 95},
            {"il2cpp_field_static_set_value", 96}, {"il2cpp_method_get_param_name", 148}, {"il2cpp_object_new", 164}, {"il2cpp_value_box", 166},
            {"il2cpp_runtime_invoke", 175}, {"il2cpp_string_new", 182}, {"il2cpp_thread_current", 188}, {"il2cpp_thread_attach", 189},
            {"il2cpp_thread_detach", 190}, {"il2cpp_type_get_object", 202}, {"il2cpp_type_get_class_or_element_class", 204},
            {"il2cpp_image_get_class", 218}};
        return r;
    }

    inline const std::vector<std::pair<const char*, int>>& ExactRanks() {
        static const std::vector<std::pair<const char*, int>> r = {
            {"il2cpp_gchandle_new", 115}, {"il2cpp_gchandle_get_target", 117}, {"il2cpp_gchandle_free", 123}};
        return r;
    }

    struct LibInfo { uintptr_t base = 0; const ElfW(Phdr)* phdr = nullptr; int phnum = 0; bool found = false; };

    inline bool LooksScrambled(const char* s) {
        size_t n = 0;
        for (; s[n]; ++n) {
            const char c = s[n];
            if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '_')) return false;
            if (n > 11) return false;
        }
        return n == 11;
    }

    inline uint32_t SymbolCount(uintptr_t hashAddr, bool gnu) {
        if (!hashAddr) return 0;
        if (!gnu) return reinterpret_cast<const uint32_t*>(hashAddr)[1];
        const uint32_t* h = reinterpret_cast<const uint32_t*>(hashAddr);
        const uint32_t nbuckets = h[0], symoffset = h[1], bloomSize = h[2];
        const uint64_t* bloom = reinterpret_cast<const uint64_t*>(h + 4);
        const uint32_t* buckets = reinterpret_cast<const uint32_t*>(bloom + bloomSize);
        const uint32_t* chain = buckets + nbuckets;
        uint32_t last = 0;
        for (uint32_t i = 0; i < nbuckets; ++i) last = std::max(last, buckets[i]);
        if (last < symoffset) return symoffset;
        while (!(chain[last - symoffset] & 1)) ++last;
        return last + 1;
    }

    inline bool Build(std::unordered_map<std::string, std::string>& out) {
        LibInfo info;
        dl_iterate_phdr([](struct dl_phdr_info* i, size_t, void* d) -> int {
            auto* c = static_cast<LibInfo*>(d);
            if (i->dlpi_name && std::strstr(i->dlpi_name, "libil2cpp.so")) { c->base = i->dlpi_addr; c->phdr = i->dlpi_phdr; c->phnum = i->dlpi_phnum; c->found = true; return 1; }
            return 0;
        }, &info);
        if (!info.found) { __android_log_print(ANDROID_LOG_WARN, "Il2CppAuto", "libil2cpp.so is not loaded yet"); return false; }

        const ElfW(Dyn)* dyn = nullptr;
        for (int i = 0; i < info.phnum; ++i)
            if (info.phdr[i].p_type == PT_DYNAMIC) dyn = reinterpret_cast<const ElfW(Dyn)*>(info.base + info.phdr[i].p_vaddr);
        if (!dyn) return true;

        auto fix = [&](uintptr_t p) { return p < info.base ? info.base + p : p; };
        uintptr_t symtab = 0, strtab = 0, hash = 0, gnuHash = 0;
        for (const ElfW(Dyn)* d = dyn; d->d_tag != DT_NULL; ++d) {
            if (d->d_tag == DT_SYMTAB) symtab = fix(d->d_un.d_ptr);
            else if (d->d_tag == DT_STRTAB) strtab = fix(d->d_un.d_ptr);
            else if (d->d_tag == DT_HASH) hash = fix(d->d_un.d_ptr);
            else if (d->d_tag == DT_GNU_HASH) gnuHash = fix(d->d_un.d_ptr);
        }
        if (!symtab || !strtab) return true;
        const uint32_t count = gnuHash ? SymbolCount(gnuHash, true) : SymbolCount(hash, false);
        if (!count || count > 200000) return true;

        const ElfW(Sym)* syms = reinterpret_cast<const ElfW(Sym)*>(symtab);
        std::vector<std::pair<uintptr_t, std::string>> scrambled;
        for (uint32_t i = 0; i < count; ++i) {
            if (syms[i].st_shndx == 0 || syms[i].st_value == 0) continue;
            const char* name = reinterpret_cast<const char*>(strtab + syms[i].st_name);
            if (std::strcmp(name, "il2cpp_init") == 0) {
                __android_log_print(ANDROID_LOG_INFO, "Il2CppAuto", "libil2cpp.so exports the normal il2cpp_* names");
                return true;
            }
            if (LooksScrambled(name)) scrambled.emplace_back(syms[i].st_value, name);
        }
        std::sort(scrambled.begin(), scrambled.end());
        __android_log_print(ANDROID_LOG_INFO, "Il2CppAuto", "%zu scrambled exports found (expected %zu)", scrambled.size(), kExpectedObfuscatedExports);
        if (scrambled.size() != kExpectedObfuscatedExports)
            __android_log_print(ANDROID_LOG_WARN, "Il2CppAuto", "the number of exports differs: the order may have shifted, check that the game starts");
        for (const auto& r : Ranks())
            if (r.second < (int)scrambled.size()) out[r.first] = scrambled[r.second].second;
        if (scrambled.size() == kExpectedObfuscatedExports)
            for (const auto& r : ExactRanks()) out[r.first] = scrambled[r.second].second;
        __android_log_print(ANDROID_LOG_INFO, "Il2CppAuto", "resolved %zu il2cpp names", out.size());
        return true;
    }

    inline const char* Name(const char* api) {
        static std::unordered_map<std::string, std::string> table;
        static bool built = false;
        if (!built) built = Build(table);
        auto it = table.find(api);
        return it != table.end() ? it->second.c_str() : api;
    }
}
