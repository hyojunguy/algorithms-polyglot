// karatsuba / fast-exponentiation -- spec/SCHEMAS.md "arithmetic"
#include <algorithm>
#include <string>
#include <vector>

#include "common.hpp"

namespace algo {
namespace {

// Base-10, little-endian (least significant digit first) big integer.
// Never empty; the value zero is represented as {0}.
using Digits = std::vector<int>;

Digits trim(Digits d) {
    while (d.size() > 1 && d.back() == 0) d.pop_back();
    return d;
}

Digits digitsFromString(const std::string& s) {
    if (s.empty()) throw json::SchemaError("karatsuba operand must not be empty");
    Digits d;
    d.reserve(s.size());
    for (auto it = s.rbegin(); it != s.rend(); ++it) {
        if (*it < '0' || *it > '9') {
            throw json::SchemaError("karatsuba operand must be an unsigned decimal digit string");
        }
        d.push_back(*it - '0');
    }
    return d;
}

std::string digitsToString(const Digits& d) {
    std::string s;
    s.reserve(d.size());
    for (auto it = d.rbegin(); it != d.rend(); ++it) s.push_back(static_cast<char>('0' + *it));
    return s;
}

Digits addDigits(const Digits& a, const Digits& b) {
    Digits r;
    r.reserve(std::max(a.size(), b.size()) + 1);
    int carry = 0;
    for (std::size_t i = 0; i < a.size() || i < b.size() || carry != 0; ++i) {
        int sum = carry;
        if (i < a.size()) sum += a[i];
        if (i < b.size()) sum += b[i];
        r.push_back(sum % 10);
        carry = sum / 10;
    }
    return trim(r);
}

// Requires a >= b (guaranteed by the karatsuba split below: z1 = sumProduct
// - z2 - z0 is always non-negative for non-negative operands).
Digits subDigits(const Digits& a, const Digits& b) {
    Digits r;
    r.reserve(a.size());
    int borrow = 0;
    for (std::size_t i = 0; i < a.size(); ++i) {
        int diff = a[i] - borrow - (i < b.size() ? b[i] : 0);
        if (diff < 0) {
            diff += 10;
            borrow = 1;
        } else {
            borrow = 0;
        }
        r.push_back(diff);
    }
    return trim(r);
}

Digits shiftDigits(const Digits& a, std::size_t shift) {
    if (a.size() == 1 && a[0] == 0) return a;
    Digits r(shift, 0);
    r.insert(r.end(), a.begin(), a.end());
    return r;
}

Digits schoolbookMultiply(const Digits& a, const Digits& b) {
    Digits r(a.size() + b.size(), 0);
    for (std::size_t i = 0; i < a.size(); ++i) {
        int carry = 0;
        std::size_t j = 0;
        for (; j < b.size() || carry != 0; ++j) {
            const long long term = (j < b.size()) ? static_cast<long long>(a[i]) * b[j] : 0;
            const long long cur = r[i + j] + carry + term;
            r[i + j] = static_cast<int>(cur % 10);
            carry = static_cast<int>(cur / 10);
        }
    }
    return trim(r);
}

constexpr std::size_t kKaratsubaThreshold = 32;

Digits karatsubaMultiply(const Digits& x, const Digits& y) {
    if (x.size() <= kKaratsubaThreshold || y.size() <= kKaratsubaThreshold) {
        return schoolbookMultiply(x, y);
    }
    const std::size_t m = std::min(x.size(), y.size()) / 2;

    Digits xLow(x.begin(), x.begin() + static_cast<std::ptrdiff_t>(m));
    Digits xHigh(x.begin() + static_cast<std::ptrdiff_t>(m), x.end());
    Digits yLow(y.begin(), y.begin() + static_cast<std::ptrdiff_t>(m));
    Digits yHigh(y.begin() + static_cast<std::ptrdiff_t>(m), y.end());
    xLow = trim(xLow);
    xHigh = trim(xHigh);
    yLow = trim(yLow);
    yHigh = trim(yHigh);

    const Digits z0 = karatsubaMultiply(xLow, yLow);
    const Digits z2 = karatsubaMultiply(xHigh, yHigh);
    const Digits xSum = addDigits(xLow, xHigh);
    const Digits ySum = addDigits(yLow, yHigh);
    const Digits crossSum = karatsubaMultiply(xSum, ySum);
    const Digits z1 = subDigits(subDigits(crossSum, z2), z0);

    return addDigits(addDigits(shiftDigits(z2, 2 * m), shiftDigits(z1, m)), z0);
}

struct KaratsubaInput {
    std::string x;
    std::string y;
};

struct KaratsubaResult {
    Digits product;
};

KaratsubaInput parseKaratsubaInput(const json::Value& input) {
    KaratsubaInput in;
    in.x = input.at("x").asString();
    in.y = input.at("y").asString();
    return in;
}

// Timed region: string -> digit array conversion through the multiply, per
// SCHEMAS.md ("문자열 → 자리수 배열 변환부터 결과 문자열 생성 직전까지"). The
// digits -> string conversion happens afterwards in serialize, untimed.
KaratsubaResult karatsubaBody(const KaratsubaInput& in) {
    const Digits x = digitsFromString(in.x);
    const Digits y = digitsFromString(in.y);
    KaratsubaResult r;
    r.product = karatsubaMultiply(x, y);
    return r;
}

json::Value serializeKaratsubaResult(const KaratsubaResult& r) {
    json::Value out = json::Value::object();
    out.set("product", json::Value::string(digitsToString(r.product)));
    return out;
}

struct PowInput {
    Int base;
    Int exp;
    Int mod;
};

struct PowResult {
    Int result = 0;
};

PowInput parsePowInput(const json::Value& input) {
    PowInput in;
    in.base = input.at("base").asInt();
    in.exp = input.at("exp").asInt();
    in.mod = input.at("mod").asInt();
    if (in.mod < 2) throw json::SchemaError("fast-exponentiation requires mod >= 2");
    if (in.exp < 0) throw json::SchemaError("fast-exponentiation requires exp >= 0");
    return in;
}

PowResult powBody(const PowInput& in) {
    PowResult r;
    r.result = powmod(in.base, in.exp, in.mod);
    return r;
}

json::Value serializePowResult(const PowResult& r) {
    json::Value out = json::Value::object();
    out.set("result", json::Value::integer(r.result));
    return out;
}

}  // namespace

json::Value run_karatsuba(const json::Value& input, int repeat, int warmup, std::vector<Int>& ns) {
    return runTimed<KaratsubaInput, KaratsubaResult>(input, repeat, warmup, ns, parseKaratsubaInput,
                                                      karatsubaBody, serializeKaratsubaResult);
}

json::Value run_fast_exponentiation(const json::Value& input, int repeat, int warmup,
                                     std::vector<Int>& ns) {
    return runTimed<PowInput, PowResult>(input, repeat, warmup, ns, parsePowInput, powBody,
                                          serializePowResult);
}

}  // namespace algo
