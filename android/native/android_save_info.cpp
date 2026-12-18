#include "noxcore/client/solo_saves.hpp"
#include "noxcore/strings/string_table.hpp"

#include <jni.h>

extern "C" JNIEXPORT jstring JNICALL
Java_org_noxmac_android_NativeSaveInfo_describe(JNIEnv* env, jobject, jstring path)
{
    const char* file = env->GetStringUTFChars(path, nullptr);
    if (!file) return nullptr;
    const std::filesystem::path nativePath(file);
    env->ReleaseStringUTFChars(path, file);
    try {
        const auto saved = nox::client::solo_saves::readPlr(nativePath);
        const auto& info = saved.info;
        if (!saved.exists || !saved.infoRead || info.name.empty() || info.mapName.empty() ||
            info.mapName.find_first_not_of("0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz_-") != std::string::npos) {
            return nullptr;
        }
        std::u16string label = info.name;
        label += u" · ";
        label += nox::strings::fromUtf8(
            nox::client::solo_saves::className(static_cast<int>(info.characterClass)));
        label += u" · ";
        label += nox::strings::fromUtf8(info.mapName);
        static_assert(sizeof(char16_t) == sizeof(jchar));
        return env->NewString(reinterpret_cast<const jchar*>(label.data()), static_cast<jsize>(label.size()));
    } catch (const std::exception&) {
        return nullptr;
    }
}
