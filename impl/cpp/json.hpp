// Minimal JSON value type: enough of RFC 8259 to round-trip the shapes in
// spec/SCHEMAS.md (objects, arrays, strings, booleans, 64-bit integers, null).
// No floating point support -- the contract forbids floats in this project.
#pragma once

#include <cstdint>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>

namespace json {

enum class Type : std::uint8_t { Null, Bool, Int, String, Array, Object };

// Thrown for both malformed JSON text and JSON that doesn't match the shape
// an algorithm expects (missing field, wrong type, out-of-range value). The
// CLI maps this single hierarchy to exit code 3.
class SchemaError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

class ParseError : public SchemaError {
public:
    using SchemaError::SchemaError;
};

class Value {
public:
    Value() = default;

    static Value null();
    static Value boolean(bool b);
    static Value integer(std::int64_t i);
    static Value string(std::string s);
    static Value array();
    static Value object();

    // Parses a single JSON document from `text`. Throws ParseError on any
    // malformed input or trailing garbage after the top-level value.
    static Value parse(const std::string& text);

    Type type() const noexcept { return type_; }
    bool isArray() const noexcept { return type_ == Type::Array; }
    bool isObject() const noexcept { return type_ == Type::Object; }

    bool asBool() const;
    std::int64_t asInt() const;
    const std::string& asString() const;
    const std::vector<Value>& items() const;
    std::vector<Value>& items();
    const std::map<std::string, Value>& fields() const;

    // Object/array builders used while assembling output values.
    void push(Value v);
    void set(std::string key, Value v);

    // Object field lookup used while validating input values.
    const Value* find(const std::string& key) const;
    const Value& at(const std::string& key) const;  // throws SchemaError if absent

    // Serializes with object keys in ascending order (std::map guarantees
    // this on iteration) and no incidental whitespace, per CONTRACT.md §4.
    std::string dump() const;

private:
    void dumpTo(std::string& out) const;
    static void dumpString(const std::string& s, std::string& out);

    Type type_ = Type::Null;
    bool bool_ = false;
    std::int64_t int_ = 0;
    std::string str_;
    std::vector<Value> arr_;
    std::map<std::string, Value> obj_;
};

}  // namespace json
