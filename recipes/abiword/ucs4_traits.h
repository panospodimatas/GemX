/* ucs4_traits.h - std::char_traits<unsigned int> for AbiWord's UCS-4 strings (GemX, X11b2)
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * AbiWord's UT_StringImpl<UT_UCS4Char> names std::basic_string<unsigned int>, and the compiler instantiates it
 * while resolving the class's constructors.  libstdc++ (the NetBSD edition's) has a generic char_traits template; libc++ 19
 * and later have traits for the standard character types alone.  This gives unsigned int the same traits as
 * char32_t, forced into every C++ file of AbiWord's (tools/abiword.py: -include).
 */
#ifndef GEMX_UCS4_TRAITS_H
#define GEMX_UCS4_TRAITS_H
#ifdef __cplusplus
#include <cstddef>
#include <cstring>
#include <cwchar>
#include <ios>
#include <string>

namespace std {
template <> struct char_traits<unsigned int> {
	typedef unsigned int char_type;
	typedef unsigned int int_type;
	typedef streamoff off_type;
	typedef u32streampos pos_type;
	typedef mbstate_t state_type;

	static constexpr void assign(char_type &a, const char_type &b) noexcept { a = b; }
	static constexpr bool eq(char_type a, char_type b) noexcept { return a == b; }
	static constexpr bool lt(char_type a, char_type b) noexcept { return a < b; }
	static constexpr int compare(const char_type *a, const char_type *b, size_t n) {
		for (; n; --n, ++a, ++b) {
			if (*a < *b)
				return -1;
			if (*b < *a)
				return 1;
		}
		return 0;
	}
	static constexpr size_t length(const char_type *s) {
		size_t n = 0;
		while (s[n])
			++n;
		return n;
	}
	static constexpr const char_type *find(const char_type *s, size_t n, const char_type &c) {
		for (; n; --n, ++s)
			if (*s == c)
				return s;
		return nullptr;
	}
	static char_type *move(char_type *d, const char_type *s, size_t n) {
		return n ? (char_type *)memmove(d, s, n * sizeof(char_type)) : d;
	}
	static char_type *copy(char_type *d, const char_type *s, size_t n) {
		return n ? (char_type *)memcpy(d, s, n * sizeof(char_type)) : d;
	}
	static char_type *assign(char_type *d, size_t n, char_type c) {
		for (size_t i = 0; i < n; ++i)
			d[i] = c;
		return d;
	}
	static constexpr int_type not_eof(int_type c) noexcept { return c == eof() ? 0 : c; }
	static constexpr char_type to_char_type(int_type c) noexcept { return c; }
	static constexpr int_type to_int_type(char_type c) noexcept { return c; }
	static constexpr bool eq_int_type(int_type a, int_type b) noexcept { return a == b; }
	static constexpr int_type eof() noexcept { return 0xFFFFFFFFu; }
};
}
#endif
#endif
