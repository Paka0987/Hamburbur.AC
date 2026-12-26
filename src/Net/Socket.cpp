#include "Socket.hpp"

#include <stdexcept>

namespace Hamburbur::Net {
    namespace {
        constexpr jint kConnectWait = 10000;
        constexpr jint kReadWait = 250;
        constexpr jsize kChunk = 4096;

        JavaVM* java = nullptr;

        struct Thread {
            JNIEnv* env = nullptr;

            Thread() { if (java) java->AttachCurrentThread(&env, nullptr); }
            ~Thread() { if (env) java->DetachCurrentThread(); }
        };

        JNIEnv* Env() {
            thread_local Thread thread;
            if (!thread.env) throw std::runtime_error("Java is not available");
            return thread.env;
        }

        struct Frame {
            JNIEnv* env;

            explicit Frame(JNIEnv* env) : env(env) { env->PushLocalFrame(32); }
            ~Frame() { env->PopLocalFrame(nullptr); }
        };

        std::string Describe(JNIEnv* env, jthrowable error) {
            const jclass type = env->FindClass("java/lang/Object");
            const jmethodID method = type ? env->GetMethodID(type, "toString", "()Ljava/lang/String;") : nullptr;
            const auto text = method ? static_cast<jstring>(env->CallObjectMethod(error, method)) : nullptr;
            if (env->ExceptionCheck() || !text) {
                env->ExceptionClear();
                return "Java error";
            }
            const char* letters = env->GetStringUTFChars(text, nullptr);
            const std::string result = letters ? letters : "Java error";
            if (letters) env->ReleaseStringUTFChars(text, letters);
            return result;
        }

        void Check(JNIEnv* env) {
            const jthrowable error = env->ExceptionOccurred();
            if (!error) return;
            env->ExceptionClear();
            throw std::runtime_error(Describe(env, error));
        }

        jclass Type(JNIEnv* env, const char* name) {
            const jclass type = env->FindClass(name);
            Check(env);
            return type;
        }

        jmethodID Method(JNIEnv* env, const char* type, const char* name, const char* signature) {
            const jmethodID method = env->GetMethodID(Type(env, type), name, signature);
            Check(env);
            return method;
        }

        template <typename... Arguments>
        jobject Make(JNIEnv* env, const char* type, const char* signature, Arguments... arguments) {
            const jobject result = env->NewObject(Type(env, type), Method(env, type, "<init>", signature), arguments...);
            Check(env);
            return result;
        }

        template <typename... Arguments>
        jobject Get(JNIEnv* env, const char* type, jobject target, const char* name, const char* signature, Arguments... arguments) {
            const jobject result = env->CallObjectMethod(target, Method(env, type, name, signature), arguments...);
            Check(env);
            return result;
        }

        template <typename... Arguments>
        void Run(JNIEnv* env, const char* type, jobject target, const char* name, const char* signature, Arguments... arguments) {
            env->CallVoidMethod(target, Method(env, type, name, signature), arguments...);
            Check(env);
        }

        jobject Secure(JNIEnv* env, jobject plain, const Address& address) {
            constexpr const char* kFactory = "javax/net/ssl/SSLSocketFactory";
            constexpr const char* kSocket = "javax/net/ssl/SSLSocket";
            const jclass type = Type(env, kFactory);
            const jmethodID getDefault = env->GetStaticMethodID(type, "getDefault", "()Ljavax/net/SocketFactory;");
            Check(env);
            const jobject factory = env->CallStaticObjectMethod(type, getDefault);
            Check(env);
            const jobject secure = Get(env, kFactory, factory, "createSocket", "(Ljava/net/Socket;Ljava/lang/String;IZ)Ljava/net/Socket;", plain,
                                       env->NewStringUTF(address.host), static_cast<jint>(address.port), static_cast<jboolean>(JNI_TRUE));
            const jobject rules = Get(env, kSocket, secure, "getSSLParameters", "()Ljavax/net/ssl/SSLParameters;");
            Run(env, "javax/net/ssl/SSLParameters", rules, "setEndpointIdentificationAlgorithm", "(Ljava/lang/String;)V", env->NewStringUTF("HTTPS"));
            Run(env, kSocket, secure, "setSSLParameters", "(Ljavax/net/ssl/SSLParameters;)V", rules);
            Run(env, kSocket, secure, "startHandshake", "()V");
            return secure;
        }
    }

    struct Socket::Body {
        jobject socket = nullptr;
        jobject input = nullptr;
        jobject output = nullptr;
        jbyteArray buffer = nullptr;

        ~Body() {
            JNIEnv* env = Env();
            const Frame frame(env);
            if (socket) {
                const jclass type = env->FindClass("java/net/Socket");
                const jmethodID close = type ? env->GetMethodID(type, "close", "()V") : nullptr;
                if (close) env->CallVoidMethod(socket, close);
                env->ExceptionClear();
            }
            for (const jobject held : {socket, input, output, static_cast<jobject>(buffer)}) if (held) env->DeleteGlobalRef(held);
        }

        void Hold(JNIEnv* env, jobject next) {
            if (socket) env->DeleteGlobalRef(socket);
            socket = env->NewGlobalRef(next);
        }
    };

    void UseJava(JavaVM* vm) { java = vm; }

    Socket::Socket(const Address& address) {
        constexpr const char* kSocket = "java/net/Socket";
        JNIEnv* env = Env();
        const Frame frame(env);
        body = std::make_unique<Body>();
        const jobject plain = Make(env, kSocket, "()V");
        body->Hold(env, plain);
        const jobject place = Make(env, "java/net/InetSocketAddress", "(Ljava/lang/String;I)V", env->NewStringUTF(address.host), static_cast<jint>(address.port));
        Run(env, kSocket, plain, "connect", "(Ljava/net/SocketAddress;I)V", place, kConnectWait);
        Run(env, kSocket, plain, "setTcpNoDelay", "(Z)V", static_cast<jboolean>(JNI_TRUE));
        Run(env, kSocket, plain, "setSoTimeout", "(I)V", kConnectWait);
        if (address.secure) body->Hold(env, Secure(env, plain, address));
        Run(env, kSocket, body->socket, "setSoTimeout", "(I)V", kReadWait);
        body->input = env->NewGlobalRef(Get(env, kSocket, body->socket, "getInputStream", "()Ljava/io/InputStream;"));
        body->output = env->NewGlobalRef(Get(env, kSocket, body->socket, "getOutputStream", "()Ljava/io/OutputStream;"));
        body->buffer = static_cast<jbyteArray>(env->NewGlobalRef(env->NewByteArray(kChunk)));
    }

    Socket::~Socket() = default;

    void Socket::Write(const std::string& bytes) {
        JNIEnv* env = Env();
        const Frame frame(env);
        const auto size = static_cast<jsize>(bytes.size());
        const jbyteArray data = env->NewByteArray(size);
        Check(env);
        env->SetByteArrayRegion(data, 0, size, reinterpret_cast<const jbyte*>(bytes.data()));
        Run(env, "java/io/OutputStream", body->output, "write", "([B)V", data);
        Run(env, "java/io/OutputStream", body->output, "flush", "()V");
    }

    bool Socket::Read(std::string& into) {
        JNIEnv* env = Env();
        const Frame frame(env);
        const jint count = env->CallIntMethod(body->input, Method(env, "java/io/InputStream", "read", "([B)I"), body->buffer);
        if (const jthrowable error = env->ExceptionOccurred()) {
            env->ExceptionClear();
            if (env->IsInstanceOf(error, Type(env, "java/net/SocketTimeoutException"))) return true;
            throw std::runtime_error(Describe(env, error));
        }
        if (count < 0) return false;
        const std::size_t before = into.size();
        into.resize(before + static_cast<std::size_t>(count));
        env->GetByteArrayRegion(body->buffer, 0, count, reinterpret_cast<jbyte*>(into.data() + before));
        return true;
    }
}
