#include "HeaderTool/Lexer.hpp"
#include "Common/Files.hpp"
#include <cstring>

namespace uht {
namespace {
bool Start(char c) { return std::isalpha((unsigned char)c) || c == '_'; }
bool Part(char c) { return std::isalnum((unsigned char)c) || c == '_'; }

/** @brief Remove comment decoration and join lines into one tooltip. */
std::string CleanComment(const std::string& raw) {
    std::string result;
    std::string line;
    auto flush = [&] {
        auto text = tool::Trim(line);
        while (!text.empty() && (text[0] == '*' || text[0] == '/' || text[0] == '!' || text[0] == '<')) text.erase(0, 1);
        text = tool::Trim(text);
        // Lines such as "---- Menus ----" separate sections of a class. They do not describe the next function.
        if (text.rfind("---", 0) == 0) text.clear();
        if (text.rfind("@brief", 0) == 0) text = tool::Trim(text.substr(6));
        if (!text.empty()) { if (!result.empty()) result += ' '; result += text; }
        line.clear();
    };
    for (char c : raw) if (c == '\n') flush(); else if (c != '\r') line += c;
    flush();
    return result;
}
}

std::vector<Token> Tokenize(const std::string& s, const std::string& file) {
    std::vector<Token> out;
    size_t i = 0;
    int line = 1;
    std::string comment;
    int commentEnd = -2;
    int disabled = 0;               // Nesting depth inside "#if 0".
    std::vector<bool> conditions;   // True when this level started the disabled region.
    bool lineStart = true;
    auto fail = [&](const std::string& message) {
        throw std::runtime_error(file + "(" + std::to_string(line) + "): error: " + message);
    };
    auto push = [&](Tok kind, size_t first, size_t last, int startLine) {
        if (disabled) return;
        Token t;
        t.kind = kind;
        t.text = s.substr(first, last - first);
        t.line = startLine;
        t.begin = first;
        t.end = last;
        if (!comment.empty() && startLine - commentEnd <= 1) t.comment = CleanComment(comment);
        comment.clear();
        out.push_back(std::move(t));
    };
    while (i < s.size()) {
        const char c = s[i];
        if (c == '\n') { ++line; ++i; lineStart = true; continue; }
        if (std::isspace((unsigned char)c)) { ++i; continue; }
        if (c == '#' && lineStart) {
            size_t end = i;
            int lines = 0;
            while (end < s.size() && s[end] != '\n') {
                if (s[end] == '\\' && end + 1 < s.size() && (s[end + 1] == '\n' || (s[end + 1] == '\r' && end + 2 < s.size() && s[end + 2] == '\n'))) {
                    end += s[end + 1] == '\r' ? 3 : 2; ++lines; continue;
                }
                ++end;
            }
            auto directive = tool::Trim(s.substr(i + 1, end - i - 1));
            if (directive.rfind("if", 0) == 0) {
                const bool zero = directive == "if 0" || directive.rfind("if 0 ", 0) == 0;
                conditions.push_back(zero || disabled);
                if (zero || disabled) ++disabled;
            } else if (directive.rfind("else", 0) == 0) {
                if (!conditions.empty() && conditions.back() && disabled == 1) { --disabled; conditions.back() = false; }
            } else if (directive.rfind("endif", 0) == 0 && !conditions.empty()) {
                if (conditions.back()) --disabled;
                conditions.pop_back();
            }
            line += lines;
            i = end;
            comment.clear();
            continue;
        }
        lineStart = false;
        if (c == '/' && i + 1 < s.size() && s[i + 1] == '/') {
            size_t end = s.find('\n', i);
            if (end == std::string::npos) end = s.size();
            // Consecutive // lines form one block.
            if (line - commentEnd > 1) comment.clear();
            comment += s.substr(i + 2, end - i - 2) + "\n";
            commentEnd = line;
            i = end;
            continue;
        }
        if (c == '/' && i + 1 < s.size() && s[i + 1] == '*') {
            size_t end = s.find("*/", i + 2);
            if (end == std::string::npos) fail("Unterminated comment");
            comment = s.substr(i + 2, end - i - 2);
            line += int(std::count(comment.begin(), comment.end(), '\n'));
            commentEnd = line;
            i = end + 2;
            continue;
        }
        const int startLine = line;
        if (c == 'R' && i + 1 < s.size() && s[i + 1] == '"') {
            size_t open = s.find('(', i + 2);
            if (open == std::string::npos) fail("Invalid raw string");
            const std::string close = ")" + s.substr(i + 2, open - i - 2) + "\"";
            size_t end = s.find(close, open);
            if (end == std::string::npos) fail("Unterminated raw string");
            line += int(std::count(s.begin() + i, s.begin() + end, '\n'));
            push(Tok::String, open + 1, end, startLine);
            i = end + close.size();
            continue;
        }
        if (Start(c)) {
            size_t end = i + 1;
            while (end < s.size() && Part(s[end])) ++end;
            push(Tok::Identifier, i, end, startLine);
            i = end;
            continue;
        }
        if (std::isdigit((unsigned char)c) || (c == '.' && i + 1 < s.size() && std::isdigit((unsigned char)s[i + 1]))) {
            size_t end = i + 1;
            while (end < s.size() && (Part(s[end]) || s[end] == '.' || s[end] == '\'' ||
                   ((s[end] == '+' || s[end] == '-') && std::strchr("eEpP", s[end - 1])))) ++end;
            push(Tok::Number, i, end, startLine);
            i = end;
            continue;
        }
        if (c == '"' || c == '\'') {
            size_t end = i + 1;
            while (end < s.size() && s[end] != c) {
                if (s[end] == '\n') fail("Unterminated literal");
                end += s[end] == '\\' ? 2 : 1;
            }
            if (end >= s.size()) fail("Unterminated literal");
            push(c == '"' ? Tok::String : Tok::Char, i + 1, end, startLine);
            i = end + 1;
            continue;
        }
        const size_t length = (c == ':' && i + 1 < s.size() && s[i + 1] == ':') ? 2 : 1;
        push(Tok::Symbol, i, i + length, startLine);
        i += length;
    }
    Token end;
    end.line = line;
    end.begin = end.end = s.size();
    out.push_back(end);
    return out;
}
}
