#include <android/log.h>
#include <dirent.h>
#include <dlfcn.h>
#include <jni.h>
#include <unistd.h>

#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

namespace {
    constexpr const char* kTag = "HamburburLoader";
    constexpr const char* kOriginal = "libmain_original.so";
    constexpr const char* kMenu = "libHamburburAC";
    constexpr const char* kEnding = ".so";
    constexpr unsigned kUsersPerApp = 100000;

    using OnLoad = jint (*)(JavaVM*, void*);

    std::string Folder() {
        Dl_info info{};
        if (!dladdr(reinterpret_cast<void*>(&Folder), &info) || !info.dli_fname) return "";
        const std::string path = info.dli_fname;
        const size_t slash = path.rfind('/');
        return slash == std::string::npos ? "" : path.substr(0, slash + 1);
    }

    std::string Package() {
        char name[256] = {};
        FILE* file = fopen("/proc/self/cmdline", "r");
        if (!file) return "";
        fread(name, 1, sizeof(name) - 1, file);
        fclose(file);
        return name;
    }

    OnLoad Open(const std::string& path) {
        void* library = dlopen(path.c_str(), RTLD_NOW);
        if (!library) {
            __android_log_print(ANDROID_LOG_ERROR, kTag, "Could not load %s: %s", path.c_str(), dlerror());
            return nullptr;
        }
        __android_log_print(ANDROID_LOG_INFO, kTag, "Loaded %s", path.c_str());
        return reinterpret_cast<OnLoad>(dlsym(library, "JNI_OnLoad"));
    }

    std::vector<std::string> OtherMods() {
        std::vector<std::string> mods;
        const std::string package = Package();
        if (package.empty() || package.find(':') != std::string::npos) return mods;
        const std::string folder = "/data/user/" + std::to_string(getuid() / kUsersPerApp) + "/" + package + "/files/nativemods/";
        DIR* directory = opendir(folder.c_str());
        if (!directory) return mods;
        while (const dirent* entry = readdir(directory)) {
            const std::string name = entry->d_name;
            const std::string ending = kEnding;
            if (name.rfind(kMenu, 0) == 0) continue;
            if (name.size() > ending.size() && name.compare(name.size() - ending.size(), ending.size(), ending) == 0) mods.push_back(folder + name);
        }
        closedir(directory);
        std::sort(mods.begin(), mods.end());
        return mods;
    }
}

extern "C" JNIEXPORT jint JNICALL JNI_OnLoad(JavaVM* vm, void* reserved) {
    JNIEnv* env = nullptr;
    if (vm->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_6) != JNI_OK) return JNI_ERR;
    std::vector<std::string> mods = OtherMods();
    mods.insert(mods.begin(), Folder() + kMenu + kEnding);
    for (const std::string& path : mods) {
        if (const OnLoad start = Open(path)) start(vm, nullptr);
        if (env->ExceptionCheck()) env->ExceptionClear();
    }
    const OnLoad original = Open(Folder() + kOriginal);
    return original ? original(vm, reserved) : JNI_ERR;
}
