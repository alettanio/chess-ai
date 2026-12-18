#pragma once

#ifdef _WIN32
    #ifdef BPP_CORE_EXPORTS
        #define BPP_CORE __declspec(dllexport)
    #else
        #define BPP_CORE __declspec(dllimport)
    #endif
#else
    #define BPP_CORE
#endif

#include <string_view>
#include <initializer_list>
#include <cstdint>

#ifndef NDEBUG
    namespace BPP::logger {
        struct Arg {
            enum class Type { INT32, UINT32, STR, BOOL, HEX64 } type;
            union {
                int32_t i32_val;
                uint32_t ui32_val;
                const char* s_val;
                bool b_val;
                uint64_t hex_val;
            };

            Arg(int val) : type(Type::INT32), i32_val(val) {}
            Arg(unsigned int val) : type(Type::UINT32), ui32_val(val) {}
            Arg(const char* val) : type(Type::STR), s_val(val) {}
            Arg(std::string_view val) : type(Type::STR), s_val(val.data()) {}
            Arg(bool val) : type(Type::BOOL), b_val(val) {}

            template<typename T>
            Arg(T* ptr) : type(Type::HEX64), hex_val(reinterpret_cast<uint64_t>(ptr)) {}

            template<typename T>
            Arg(const T& obj) : type(Type::HEX64), hex_val(0) {
                if constexpr (sizeof(T) <= 8) {
                    __builtin_memcpy(&hex_val, &obj, sizeof(T));
                } else {
                    hex_val = reinterpret_cast<uint64_t>(&obj);
                }
            }
        };

        BPP_CORE void out(std::string_view fmt, bool write, std::initializer_list<Arg> args);
        BPP_CORE void warn(std::string_view fmt, bool write, const char* file, int line, std::initializer_list<Arg> args);
        BPP_CORE void err(std::string_view fmt, const char* file, int line, std::initializer_list<Arg> args);

        BPP_CORE void initlogger(const char* filename);
        BPP_CORE void destroylogger();
    }

    #define LOG_OUT(fmt, write, ...)  BPP::logger::out(fmt, write, { __VA_ARGS__ })
    #define LOG_WARN(fmt, write, ...) BPP::logger::warn(fmt, write, __FILE__, __LINE__, { __VA_ARGS__ })
    #define LOG_ERR(fmt, ...)         BPP::logger::err(fmt, __FILE__, __LINE__, { __VA_ARGS__ })
    #define LOG_INITLOGGER(filename)  BPP::logger::initlogger(filename)
    #define LOG_DESTROYLOGGER()       BPP::logger::destroylogger()
#else
    #define LOG_OUT(fmt, write, ...)
    #define LOG_WARN(fmt, write, ...)
    #define LOG_ERR(fmt, ...)
    #define LOG_INITLOGGER(filename)
    #define LOG_DESTROYLOGGER()
#endif