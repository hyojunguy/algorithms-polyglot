"""karatsuba, fast-exponentiation — spec/SCHEMAS.md '## arithmetic'."""

from __future__ import annotations

import re
from typing import Any

from .common import as_dict, as_int, as_str, require

_DECIMAL_RE = re.compile(r"^(0|[1-9][0-9]*)$")

# Below this many digits, schoolbook (O(n*m)) beats the recursion overhead of
# splitting further; this is the Karatsuba base case.
_SCHOOLBOOK_THRESHOLD = 24


def _parse_digits(s: str) -> list[int]:
    """Decimal string -> little-endian base-10 digit array (index 0 = ones place)."""
    require(bool(_DECIMAL_RE.match(s)), "karatsuba input must be an unsigned decimal "
                                          "with no leading zero")
    return [int(ch) for ch in reversed(s)]


def _trim(a: list[int]) -> list[int]:
    i = len(a)
    while i > 1 and a[i - 1] == 0:
        i -= 1
    return a[:i]


def _add(a: list[int], b: list[int]) -> list[int]:
    n = max(len(a), len(b))
    out = [0] * (n + 1)
    carry = 0
    for i in range(n):
        s = carry + (a[i] if i < len(a) else 0) + (b[i] if i < len(b) else 0)
        out[i] = s % 10
        carry = s // 10
    out[n] = carry
    return _trim(out)


def _sub(a: list[int], b: list[int]) -> list[int]:
    """a - b, assuming a >= b as integers (always true for our Karatsuba call sites)."""
    out = [0] * len(a)
    borrow = 0
    for i in range(len(a)):
        d = a[i] - borrow - (b[i] if i < len(b) else 0)
        if d < 0:
            d += 10
            borrow = 1
        else:
            borrow = 0
        out[i] = d
    return _trim(out)


def _shift(a: list[int], k: int) -> list[int]:
    """a * 10^k."""
    if a == [0]:
        return a
    return [0] * k + a


def _schoolbook_mul(a: list[int], b: list[int]) -> list[int]:
    out = [0] * (len(a) + len(b))
    for i, da in enumerate(a):
        if da == 0:
            continue
        carry = 0
        for j, db in enumerate(b):
            pos = i + j
            s = out[pos] + da * db + carry
            out[pos] = s % 10
            carry = s // 10
        pos = i + len(b)
        while carry:
            s = out[pos] + carry
            out[pos] = s % 10
            carry = s // 10
            pos += 1
    return _trim(out)


def _karatsuba_mul(a: list[int], b: list[int]) -> list[int]:
    if len(a) <= _SCHOOLBOOK_THRESHOLD or len(b) <= _SCHOOLBOOK_THRESHOLD:
        return _schoolbook_mul(a, b)
    m = max(len(a), len(b)) // 2
    a0, a1 = a[:m], a[m:]
    b0, b1 = b[:m], b[m:]
    z0 = _karatsuba_mul(a0, b0)
    z2 = _karatsuba_mul(a1, b1)
    z1 = _karatsuba_mul(_add(a0, a1), _add(b0, b1))
    z1 = _sub(_sub(z1, z0), z2)
    return _add(_add(_shift(z2, 2 * m), _shift(z1, m)), z0)


def karatsuba(payload: dict[str, Any]) -> dict[str, Any]:
    d = as_dict(payload, "input must be an object")
    x_raw = as_str(d.get("x"), "input.x must be a string")
    y_raw = as_str(d.get("y"), "input.y must be a string")
    # Timed region per spec: string -> digit array through the product digit array,
    # not including turning the product back into a string.
    digits = _run_karatsuba(x_raw, y_raw)
    product = "".join(str(d) for d in reversed(digits))
    return {"product": product}


def _run_karatsuba(x_raw: str, y_raw: str) -> list[int]:
    x = _parse_digits(x_raw)
    y = _parse_digits(y_raw)
    return _karatsuba_mul(x, y)


def fast_exponentiation(payload: dict[str, Any]) -> dict[str, Any]:
    d = as_dict(payload, "input must be an object")
    base = as_int(d.get("base"), "input.base must be an int")
    exp = as_int(d.get("exp"), "input.exp must be an int")
    mod = as_int(d.get("mod"), "input.mod must be an int")
    require(mod >= 2, "input.mod must be >= 2")
    require(exp >= 0, "input.exp must be >= 0")
    result = 1
    b = base % mod
    e = exp
    while e > 0:
        if e & 1:
            result = (result * b) % mod
        b = (b * b) % mod
        e >>= 1
    return {"result": result}
