#pragma once
#include "WorldValue.h"
#include <map>
#include <string>
#include <vector>
#include <stdexcept>
namespace JetEngine::SceneFramework::Host::JsonDetail {
struct Json {
    enum Type { Null, Text, Number, Array, Table, Boolean } type = Null;
    std::string text;
    std::vector<Json> array;
    std::map<std::string, Json> table;
    const Json& At(const char* key) const {
        auto i = table.find(key);
        if (i == table.end())
            throw std::runtime_error(std::string("manifest missing ") + key);
        return i->second;
    }
    std::string String() const {
        if (type != Text)
            throw std::runtime_error("manifest string type");
        return text;
    }
    std::uint64_t UInt() const {
        if (type != Number || text.empty() ||
            text.find_first_not_of("0123456789") != std::string::npos)
            throw std::runtime_error("manifest unsigned integer");
        return std::stoull(text);
    }
};
struct JsonReader {
    std::string_view input;
    std::size_t at = 0;
    unsigned nodes = 0;
    std::size_t stringLimit = 4096;
    void Space() {
        while (at < input.size() &&
               (input[at] == ' ' || input[at] == '\n' || input[at] == '\r' || input[at] == '\t'))
            ++at;
    }
    char Take() {
        if (at == input.size())
            throw std::runtime_error("manifest truncated");
        return input[at++];
    }
    bool Eat(char c) {
        Space();
        if (at < input.size() && input[at] == c) {
            ++at;
            return true;
        }
        return false;
    }
    std::string String() {
        if (!Eat('"'))
            throw std::runtime_error("manifest string");
        std::string s;
        for (;;) {
            char c = Take();
            if (c == '"')
                break;
            if (static_cast<unsigned char>(c) < 32)
                throw std::runtime_error("manifest control");
            if (c == '\\') {
                c = Take();
                if (c == 'n')
                    c = '\n';
                else if (c == 'r')
                    c = '\r';
                else if (c == 't')
                    c = '\t';
                else if (c != '"' && c != '\\' && c != '/')
                    throw std::runtime_error("manifest escape");
            }
            s += c;
            if (s.size() > stringLimit)
                throw std::runtime_error("manifest string size");
        }
        if (!ValidUtf8(s))
            throw std::runtime_error("manifest UTF-8");
        return s;
    }
    Json Read(unsigned depth = 0) {
        Space();
        if (depth > 16 || ++nodes > 8192 || at == input.size())
            throw std::runtime_error("manifest depth/nodes");
        Json v;
        char c = input[at];
        if (c == '"') {
            v.type = Json::Text;
            v.text = String();
        } else if (Eat('{')) {
            v.type = Json::Table;
            if (!Eat('}'))
                for (;;) {
                    auto key = String();
                    if (!Eat(':'))
                        throw std::runtime_error("manifest colon");
                    if (!v.table.emplace(key, Read(depth + 1)).second)
                        throw std::runtime_error("manifest duplicate key");
                    if (Eat('}'))
                        break;
                    if (!Eat(','))
                        throw std::runtime_error("manifest comma");
                }
        } else if (Eat('[')) {
            v.type = Json::Array;
            if (!Eat(']'))
                for (;;) {
                    v.array.push_back(Read(depth + 1));
                    if (Eat(']'))
                        break;
                    if (!Eat(','))
                        throw std::runtime_error("manifest comma");
                }
        } else {
            auto start = at;
            while (at < input.size() && input[at] != ',' && input[at] != ']' && input[at] != '}' &&
                   input[at] != ' ' && input[at] != '\r' && input[at] != '\n' && input[at] != '\t')
                ++at;
            v.text = input.substr(start, at - start);
            v.type = v.text == "true" || v.text == "false" ? Json::Boolean
                     : v.text == "null"                    ? Json::Null
                                                           : Json::Number;
            if (v.type == Json::Number)
                (void)v.UInt();
        }
        return v;
    }
};
inline std::string Q(std::string_view s) {
    std::string out = "\"";
    for (char c : s) {
        if (c == '\\' || c == '"')
            out += '\\';
        if (c == '\n')
            out += "\\n";
        else if (c == '\r')
            out += "\\r";
        else if (c == '\t')
            out += "\\t";
        else
            out += c;
    }
    return out + '"';
}

inline std::string Serialize(const Json& v) {
    if (v.type == Json::Text)
        return Q(v.text);
    if (v.type == Json::Number || v.type == Json::Boolean || v.type == Json::Null)
        return v.text;
    std::string s = v.type == Json::Array ? "[" : "{";
    bool first = true;
    if (v.type == Json::Array)
        for (const auto& child : v.array) {
            if (!first)
                s += ',';
            first = false;
            s += Serialize(child);
        }
    else
        for (const auto& pair : v.table) {
            if (!first)
                s += ',';
            first = false;
            s += Q(pair.first) + ":" + Serialize(pair.second);
        }
    return s + (v.type == Json::Array ? "]" : "}");
}
}
