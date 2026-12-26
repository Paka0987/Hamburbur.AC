#pragma once

#include <jni.h>

#include <memory>
#include <string>

namespace Hamburbur::Net {
    struct Address {
        const char* host;
        int port;
        bool secure;
    };

    void UseJava(JavaVM* vm);

    class Socket {
    public:
        explicit Socket(const Address& address);
        ~Socket();
        Socket(const Socket&) = delete;
        Socket& operator=(const Socket&) = delete;

        void Write(const std::string& bytes);
        bool Read(std::string& into);

    private:
        struct Body;
        std::unique_ptr<Body> body;
    };
}
