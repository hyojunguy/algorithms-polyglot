package main

import (
	"encoding/json"
	"fmt"
	"time"
)

// -- karatsuba ---------------------------------------------------------
//
// digit arrays are little-endian ([]int8, index 0 = least significant digit,
// values 0-9). SCHEMAS.md fixes the timed window as "string -> digit array
// conversion through just before generating the result string", so decoding
// x/y into digit arrays happens INSIDE the closure (unlike every other
// algorithm here, where JSON-adjacent conversion is untimed setup) and the
// clock stops before the final digits-to-string call.

type karatsubaInput struct {
	X string `json:"x"`
	Y string `json:"y"`
}

func prepareKaratsuba(raw json.RawMessage) (preparedRun, error) {
	if err := requireFields(raw, "x", "y"); err != nil {
		return nil, err
	}
	var in karatsubaInput
	if err := json.Unmarshal(raw, &in); err != nil {
		return nil, fmt.Errorf("expected {\"x\":string,\"y\":string}: %w", err)
	}
	if err := validateDigitString(in.X); err != nil {
		return nil, fmt.Errorf("x: %w", err)
	}
	if err := validateDigitString(in.Y); err != nil {
		return nil, fmt.Errorf("y: %w", err)
	}
	return func() (int64, any) {
		start := time.Now()
		x := digitsFromString(in.X)
		y := digitsFromString(in.Y)
		product := karatsubaMultiply(x, y)
		ns := time.Since(start).Nanoseconds()
		return ns, map[string]any{"product": digitsToString(product)}
	}, nil
}

func validateDigitString(s string) error {
	if s == "" {
		return fmt.Errorf("empty")
	}
	if len(s) > 1 && s[0] == '0' {
		return fmt.Errorf("leading zero not allowed: %q", s)
	}
	for _, c := range s {
		if c < '0' || c > '9' {
			return fmt.Errorf("non-digit character %q", c)
		}
	}
	return nil
}

func digitsFromString(s string) []int8 {
	d := make([]int8, len(s))
	for i := 0; i < len(s); i++ {
		d[i] = int8(s[len(s)-1-i] - '0')
	}
	return trimHigh(d)
}

func digitsToString(d []int8) string {
	d = trimHigh(d)
	if len(d) == 0 {
		return "0"
	}
	buf := make([]byte, len(d))
	for i, v := range d {
		buf[len(d)-1-i] = byte('0' + v)
	}
	return string(buf)
}

// trimHigh drops trailing (i.e. most-significant) zero digits. The empty
// slice is itself a valid representation of zero throughout this file.
func trimHigh(d []int8) []int8 {
	n := len(d)
	for n > 0 && d[n-1] == 0 {
		n--
	}
	return d[:n]
}

// karatsubaSchoolbookThreshold: below this digit count, plain O(n*m)
// multiplication beats karatsuba's recursion+allocation overhead.
const karatsubaSchoolbookThreshold = 32

func karatsubaMultiply(x, y []int8) []int8 {
	if len(x) == 0 || len(y) == 0 {
		return nil
	}
	n := maxInt(len(x), len(y))
	if n <= karatsubaSchoolbookThreshold {
		return schoolbookMultiply(x, y)
	}
	half := n / 2
	xlo, xhi := splitDigits(x, half)
	ylo, yhi := splitDigits(y, half)

	z0 := karatsubaMultiply(xlo, ylo)
	z2 := karatsubaMultiply(xhi, yhi)
	sumX := addDigits(xlo, xhi)
	sumY := addDigits(ylo, yhi)
	z1 := karatsubaMultiply(sumX, sumY)
	z1 = subDigits(z1, z0)
	z1 = subDigits(z1, z2)

	result := addDigits(shiftDigits(z2, 2*half), shiftDigits(z1, half))
	result = addDigits(result, z0)
	return result
}

func splitDigits(d []int8, half int) (lo, hi []int8) {
	if half >= len(d) {
		return trimHigh(d), nil
	}
	return trimHigh(d[:half]), trimHigh(d[half:])
}

func shiftDigits(d []int8, k int) []int8 {
	if len(d) == 0 || k == 0 {
		return d
	}
	out := make([]int8, k+len(d))
	copy(out[k:], d)
	return out
}

// schoolbookMultiply accumulates raw cross-products (each <= 9*9=81, summed
// over at most len(x)+len(y) terms per position) into a wide int buffer,
// then normalizes with a single carry pass -- cheaper than carrying inside
// the O(n*m) double loop.
func schoolbookMultiply(x, y []int8) []int8 {
	acc := make([]int32, len(x)+len(y))
	for i, xd := range x {
		if xd == 0 {
			continue
		}
		for j, yd := range y {
			acc[i+j] += int32(xd) * int32(yd)
		}
	}
	out := make([]int8, len(acc))
	var carry int32
	for i, v := range acc {
		v += carry
		out[i] = int8(v % 10)
		carry = v / 10
	}
	for carry > 0 {
		out = append(out, int8(carry%10))
		carry /= 10
	}
	return trimHigh(out)
}

func addDigits(a, b []int8) []int8 {
	if len(a) < len(b) {
		a, b = b, a
	}
	out := make([]int8, len(a)+1)
	var carry int8
	for i := range a {
		v := a[i] + carry
		if i < len(b) {
			v += b[i]
		}
		out[i] = v % 10
		carry = v / 10
	}
	out[len(a)] = carry
	return trimHigh(out)
}

// subDigits computes a-b, assuming a >= b as unsigned decimal values (always
// true for every call site in karatsubaMultiply: it only ever subtracts z0
// and z2 from (xlo+xhi)*(ylo+yhi), and ad+bc = that product - z0 - z2 >= 0).
func subDigits(a, b []int8) []int8 {
	out := make([]int8, len(a))
	var borrow int8
	for i := range a {
		v := a[i] - borrow
		if i < len(b) {
			v -= b[i]
		}
		if v < 0 {
			v += 10
			borrow = 1
		} else {
			borrow = 0
		}
		out[i] = v
	}
	return trimHigh(out)
}

// -- fast-exponentiation -------------------------------------------------

type fastExpInput struct {
	Base int64 `json:"base"`
	Exp  int64 `json:"exp"`
	Mod  int64 `json:"mod"`
}

func prepareFastExponentiation(raw json.RawMessage) (preparedRun, error) {
	if err := requireFields(raw, "base", "exp", "mod"); err != nil {
		return nil, err
	}
	var in fastExpInput
	if err := json.Unmarshal(raw, &in); err != nil {
		return nil, fmt.Errorf("expected {\"base\":int,\"exp\":int,\"mod\":int}: %w", err)
	}
	if in.Mod < 2 {
		return nil, fmt.Errorf("mod must be >= 2, got %d", in.Mod)
	}
	if in.Exp < 0 {
		return nil, fmt.Errorf("exp must be >= 0, got %d", in.Exp)
	}
	return func() (int64, any) {
		start := time.Now()
		result := modPow(in.Base, in.Exp, in.Mod)
		ns := time.Since(start).Nanoseconds()
		return ns, map[string]any{"result": result}
	}, nil
}

// modPow: mod < 2^31 per CONTRACT.md, so any two reduced operands multiply
// within int64 (< 2^62) without needing 128-bit intermediates.
func modPow(base, exp, mod int64) int64 {
	base %= mod
	if base < 0 {
		base += mod
	}
	result := int64(1) % mod
	for exp > 0 {
		if exp&1 == 1 {
			result = (result * base) % mod
		}
		base = (base * base) % mod
		exp >>= 1
	}
	return result
}
