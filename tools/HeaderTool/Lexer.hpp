#pragma once
#include <string>
#include <vector>

namespace uht {
enum class Tok { End, Identifier, Number, String, Char, Symbol };
struct Token {
    Tok kind = Tok::End;
    std::string text;
    std::string comment;        ///< Comment block directly above this token.
    int line = 0;
    size_t begin = 0, end = 0;  ///< Byte range in the source file.
    bool Is(const char* value) const { return text == value && kind != Tok::String && kind != Tok::Char; }
};
/**
 * @brief Split a C++ header into tokens.
 * Preprocessor lines are skipped, so markers inside a disabled #if 0 block are ignored as well.
 */
std::vector<Token> Tokenize(const std::string& source, const std::string& file);
}
