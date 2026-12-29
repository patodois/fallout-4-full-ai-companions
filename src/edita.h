#pragma once
// Linha de texto com cursor. Guarda letras inteiras (nao bytes): acento e apagado de uma vez. Testada em teste.cpp.
#include <cstdint>
#include <string>

class Edicao
{
public:
	static constexpr std::size_t MAXIMO = 240;

	bool Letra(char32_t a_c)
	{
		if (a_c < 0x20 || a_c == 0x7F || (a_c >= 0xD800 && a_c < 0xE000) || a_c > 0x10FFFF || t.size() >= MAXIMO) {
			return false;
		}
		t.insert(t.begin() + static_cast<std::ptrdiff_t>(p++), a_c);
		return true;
	}
	void Cola(const wchar_t* a_t)
	{
		for (; *a_t; ++a_t) {
			Letra(*a_t == L'\n' || *a_t == L'\t' ? U' ' : static_cast<char32_t>(*a_t));
		}
	}
	// Texto que veio do microfone: separado por um espaco do que ja estava escrito.
	void Dita(const wchar_t* a_t)
	{
		if (p && t[p - 1] != U' ') {
			Letra(U' ');
		}
		Cola(a_t);
	}
	void Volta()
	{
		if (p) {
			t.erase(--p, 1);
		}
	}
	void Apaga()
	{
		if (p < t.size()) {
			t.erase(p, 1);
		}
	}
	void Anda(int a_n)
	{
		if (a_n < 0 ? p > 0 : p < t.size()) {
			p += static_cast<std::size_t>(a_n);
		}
	}
	void Inicio() { p = 0; }
	void Final() { p = t.size(); }

	std::string Texto() const
	{
		const auto a = t.find_first_not_of(U' ');
		return a == t.npos ? std::string{} : Utf8(t.substr(a, t.find_last_not_of(U' ') - a + 1));
	}
	// O cursor ocupa sempre o mesmo lugar, aceso ou apagado, para a linha nao pular.
	std::string ComCursor(bool a_aceso) const { return Utf8(t.substr(0, p)) + (a_aceso ? "|" : " ") + Utf8(t.substr(p)); }

private:
	std::u32string t;
	std::size_t p{ 0 };

	static std::string Utf8(const std::u32string& a_t)
	{
		std::string s;
		for (const auto c : a_t) {
			if (c < 0x80) {
				s += static_cast<char>(c);
			} else if (c < 0x800) {
				s += static_cast<char>(0xC0 | (c >> 6));
				s += static_cast<char>(0x80 | (c & 63));
			} else if (c < 0x10000) {
				s += static_cast<char>(0xE0 | (c >> 12));
				s += static_cast<char>(0x80 | ((c >> 6) & 63));
				s += static_cast<char>(0x80 | (c & 63));
			} else {
				s += static_cast<char>(0xF0 | (c >> 18));
				s += static_cast<char>(0x80 | ((c >> 12) & 63));
				s += static_cast<char>(0x80 | ((c >> 6) & 63));
				s += static_cast<char>(0x80 | (c & 63));
			}
		}
		return s;
	}
};
