#include "json.hpp"

#include <cctype>
#include <cstddef>
#include <utility>

namespace json {

namespace {

// Index-based recursive-descent parser. Operates on a reference to the
// caller's buffer rather than an istream so multi-megabyte inputs (dense
// int arrays, large graphs) parse in one pass without stream overhead.
class Parser {
public:
    explicit Parser(const std::string& text) : s_(text) {}

    Value parseDocument() {
        skipWs();
        Value v = parseValue();
        skipWs();
        if (pos_ != s_.size()) fail("trailing data after JSON value");
        return v;
    }

private:
    const std::string& s_;
    std::size_t pos_ = 0;

    [[noreturn]] void fail(const std::string& msg) const {
        throw ParseError("JSON parse error near byte " + std::to_string(pos_) + ": " + msg);
    }

    char peek() const { return pos_ < s_.size() ? s_[pos_] : '\0'; }

    char get() {
        if (pos_ >= s_.size()) fail("unexpected end of input");
        return s_[pos_++];
    }

    void skipWs() {
        while (pos_ < s_.size()) {
            const char c = s_[pos_];
            if (c == ' ' || c == '\t' || c == '\n' || c == '\r') {
                ++pos_;
            } else {
                break;
            }
        }
    }

    void expect(char c) {
        if (get() != c) fail(std::string("expected '") + c + "'");
    }

    Value parseValue() {
        skipWs();
        switch (peek()) {
            case '{':
                return parseObject();
            case '[':
                return parseArray();
            case '"':
                return Value::string(parseStringRaw());
            case 't':
            case 'f':
                return parseBoolLiteral();
            case 'n':
                return parseNullLiteral();
            default:
                return parseNumber();
        }
    }

    Value parseObject() {
        expect('{');
        Value v = Value::object();
        skipWs();
        if (peek() == '}') {
            ++pos_;
            return v;
        }
        while (true) {
            skipWs();
            if (peek() != '"') fail("expected string key");
            std::string key = parseStringRaw();
            skipWs();
            expect(':');
            Value val = parseValue();
            v.set(std::move(key), std::move(val));
            skipWs();
            const char c = get();
            if (c == ',') continue;
            if (c == '}') break;
            fail("expected ',' or '}' in object");
        }
        return v;
    }

    Value parseArray() {
        expect('[');
        Value v = Value::array();
        skipWs();
        if (peek() == ']') {
            ++pos_;
            return v;
        }
        while (true) {
            Value val = parseValue();
            v.push(std::move(val));
            skipWs();
            const char c = get();
            if (c == ',') continue;
            if (c == ']') break;
            fail("expected ',' or ']' in array");
        }
        return v;
    }

    std::string parseStringRaw() {
        expect('"');
        std::string out;
        while (true) {
            if (pos_ >= s_.size()) fail("unterminated string");
            const char c = s_[pos_++];
            if (c == '"') break;
            if (c == '\\') {
                if (pos_ >= s_.size()) fail("unterminated escape");
                const char e = s_[pos_++];
                switch (e) {
                    case '"':
                        out.push_back('"');
                        break;
                    case '\\':
                        out.push_back('\\');
                        break;
                    case '/':
                        out.push_back('/');
                        break;
                    case 'n':
                        out.push_back('\n');
                        break;
                    case 't':
                        out.push_back('\t');
                        break;
                    case 'r':
                        out.push_back('\r');
                        break;
                    case 'b':
                        out.push_back('\b');
                        break;
                    case 'f':
                        out.push_back('\f');
                        break;
                    case 'u':
                        appendUnicodeEscape(out);
                        break;
                    default:
                        fail("unsupported escape sequence");
                }
            } else {
                out.push_back(c);
            }
        }
        return out;
    }

    unsigned hex4() {
        if (pos_ + 4 > s_.size()) fail("truncated \\u escape");
        unsigned v = 0;
        for (int k = 0; k < 4; ++k) {
            const char c = s_[pos_++];
            v <<= 4;
            if (c >= '0' && c <= '9') {
                v |= static_cast<unsigned>(c - '0');
            } else if (c >= 'a' && c <= 'f') {
                v |= static_cast<unsigned>(c - 'a' + 10);
            } else if (c >= 'A' && c <= 'F') {
                v |= static_cast<unsigned>(c - 'A' + 10);
            } else {
                fail("invalid hex digit in \\u escape");
            }
        }
        return v;
    }

    void appendUnicodeEscape(std::string& out) {
        unsigned cp = hex4();
        if (cp >= 0xD800U && cp <= 0xDBFFU && pos_ + 1 < s_.size() && s_[pos_] == '\\' &&
            s_[pos_ + 1] == 'u') {
            const std::size_t save = pos_;
            pos_ += 2;
            const unsigned lo = hex4();
            if (lo >= 0xDC00U && lo <= 0xDFFFU) {
                cp = 0x10000U + ((cp - 0xD800U) << 10) + (lo - 0xDC00U);
            } else {
                pos_ = save;
            }
        }
        if (cp <= 0x7FU) {
            out.push_back(static_cast<char>(cp));
        } else if (cp <= 0x7FFU) {
            out.push_back(static_cast<char>(0xC0U | (cp >> 6)));
            out.push_back(static_cast<char>(0x80U | (cp & 0x3FU)));
        } else if (cp <= 0xFFFFU) {
            out.push_back(static_cast<char>(0xE0U | (cp >> 12)));
            out.push_back(static_cast<char>(0x80U | ((cp >> 6) & 0x3FU)));
            out.push_back(static_cast<char>(0x80U | (cp & 0x3FU)));
        } else {
            out.push_back(static_cast<char>(0xF0U | (cp >> 18)));
            out.push_back(static_cast<char>(0x80U | ((cp >> 12) & 0x3FU)));
            out.push_back(static_cast<char>(0x80U | ((cp >> 6) & 0x3FU)));
            out.push_back(static_cast<char>(0x80U | (cp & 0x3FU)));
        }
    }

    Value parseBoolLiteral() {
        if (s_.compare(pos_, 4, "true") == 0) {
            pos_ += 4;
            return Value::boolean(true);
        }
        if (s_.compare(pos_, 5, "false") == 0) {
            pos_ += 5;
            return Value::boolean(false);
        }
        fail("invalid literal");
    }

    Value parseNullLiteral() {
        if (s_.compare(pos_, 4, "null") == 0) {
            pos_ += 4;
            return Value::null();
        }
        fail("invalid literal");
    }

    Value parseNumber() {
        const std::size_t start = pos_;
        if (peek() == '-') ++pos_;
        if (!std::isdigit(static_cast<unsigned char>(peek()))) fail("invalid number");
        while (std::isdigit(static_cast<unsigned char>(peek()))) ++pos_;
        if (peek() == '.' || peek() == 'e' || peek() == 'E') {
            fail("floating point numbers are not supported (contract forbids them)");
        }
        const bool negative = s_[start] == '-';
        std::size_t i = negative ? start + 1 : start;
        std::uint64_t magnitude = 0;
        for (; i < pos_; ++i) {
            magnitude = magnitude * 10U + static_cast<unsigned>(s_[i] - '0');
        }
        const std::int64_t value =
            negative ? -static_cast<std::int64_t>(magnitude) : static_cast<std::int64_t>(magnitude);
        return Value::integer(value);
    }
};

}  // namespace

Value Value::null() { return Value(); }

Value Value::boolean(bool b) {
    Value v;
    v.type_ = Type::Bool;
    v.bool_ = b;
    return v;
}

Value Value::integer(std::int64_t i) {
    Value v;
    v.type_ = Type::Int;
    v.int_ = i;
    return v;
}

Value Value::string(std::string s) {
    Value v;
    v.type_ = Type::String;
    v.str_ = std::move(s);
    return v;
}

Value Value::array() {
    Value v;
    v.type_ = Type::Array;
    return v;
}

Value Value::object() {
    Value v;
    v.type_ = Type::Object;
    return v;
}

Value Value::parse(const std::string& text) {
    Parser parser(text);
    return parser.parseDocument();
}

bool Value::asBool() const {
    if (type_ != Type::Bool) throw SchemaError("expected a JSON boolean");
    return bool_;
}

std::int64_t Value::asInt() const {
    if (type_ != Type::Int) throw SchemaError("expected a JSON integer");
    return int_;
}

const std::string& Value::asString() const {
    if (type_ != Type::String) throw SchemaError("expected a JSON string");
    return str_;
}

const std::vector<Value>& Value::items() const {
    if (type_ != Type::Array) throw SchemaError("expected a JSON array");
    return arr_;
}

std::vector<Value>& Value::items() {
    if (type_ != Type::Array) throw SchemaError("expected a JSON array");
    return arr_;
}

const std::map<std::string, Value>& Value::fields() const {
    if (type_ != Type::Object) throw SchemaError("expected a JSON object");
    return obj_;
}

void Value::push(Value v) {
    if (type_ != Type::Array) throw SchemaError("push() on a non-array Value");
    arr_.push_back(std::move(v));
}

void Value::set(std::string key, Value v) {
    if (type_ != Type::Object) throw SchemaError("set() on a non-object Value");
    obj_[std::move(key)] = std::move(v);
}

const Value* Value::find(const std::string& key) const {
    if (type_ != Type::Object) return nullptr;
    const auto it = obj_.find(key);
    return it == obj_.end() ? nullptr : &it->second;
}

const Value& Value::at(const std::string& key) const {
    const Value* p = find(key);
    if (p == nullptr) throw SchemaError("missing required field: " + key);
    return *p;
}

void Value::dumpString(const std::string& s, std::string& out) {
    out.push_back('"');
    for (const unsigned char c : s) {
        switch (c) {
            case '"':
                out += "\\\"";
                break;
            case '\\':
                out += "\\\\";
                break;
            case '\n':
                out += "\\n";
                break;
            case '\t':
                out += "\\t";
                break;
            case '\r':
                out += "\\r";
                break;
            case '\b':
                out += "\\b";
                break;
            case '\f':
                out += "\\f";
                break;
            default:
                if (c < 0x20U) {
                    static const char hexDigits[] = "0123456789abcdef";
                    out += "\\u00";
                    out.push_back(hexDigits[(c >> 4) & 0xFU]);
                    out.push_back(hexDigits[c & 0xFU]);
                } else {
                    out.push_back(static_cast<char>(c));
                }
        }
    }
    out.push_back('"');
}

void Value::dumpTo(std::string& out) const {
    switch (type_) {
        case Type::Null:
            out += "null";
            break;
        case Type::Bool:
            out += bool_ ? "true" : "false";
            break;
        case Type::Int:
            out += std::to_string(int_);
            break;
        case Type::String:
            dumpString(str_, out);
            break;
        case Type::Array: {
            out.push_back('[');
            bool first = true;
            for (const auto& e : arr_) {
                if (!first) out.push_back(',');
                first = false;
                e.dumpTo(out);
            }
            out.push_back(']');
            break;
        }
        case Type::Object: {
            out.push_back('{');
            bool first = true;
            for (const auto& [key, val] : obj_) {  // std::map iterates keys ascending
                if (!first) out.push_back(',');
                first = false;
                dumpString(key, out);
                out.push_back(':');
                val.dumpTo(out);
            }
            out.push_back('}');
            break;
        }
    }
}

std::string Value::dump() const {
    std::string out;
    dumpTo(out);
    return out;
}

}  // namespace json
