#pragma once
// Who the player spoke to without pressing anything. The program next to the game already threw away what named nobody.
#include <algorithm>
#include <cctype>
#include <string>
#include <string_view>
#include <vector>

namespace called
{
	inline std::string Plain(std::string_view a_s)
	{
		std::string r;
		for (const char c : a_s) {
			const auto u = static_cast<unsigned char>(c);
			r += u >= 0x80 || std::isalnum(u) ? static_cast<char>(std::tolower(u)) : u == '\'' ? '\0' : ' ';
		}
		std::erase(r, '\0');
		std::string t = " ";
		for (const char c : r) {
			if (c != ' ' || t.back() != ' ') {
				t += c;
			}
		}
		return t.back() == ' ' ? t : t + ' ';
	}
	// The first name said wins. -1 = none of them.
	inline int Who(std::string_view a_said, const std::vector<std::string>& a_names)
	{
		const auto t = Plain(a_said);
		int who = -1;
		auto first = t.npos;
		for (std::size_t i = 0; i < a_names.size(); ++i) {
			auto n = Plain(a_names[i]);
			if (n.size() < 3) {
				continue;
			}
			n.pop_back();  // "Tessas" counts too
			for (auto at = t.find(n); at != t.npos; at = t.find(n, at + 1)) {
				const auto rest = std::string_view(t).substr(at + n.size());
				if (rest.starts_with(' ') || rest.starts_with("s ")) {
					if (at < first) {
						first = at;
						who = static_cast<int>(i);
					}
					break;
				}
			}
		}
		return who;
	}
	// Only the name, or a greeting and the name: the player is waiting to be heard.
	inline bool OnlyTheName(std::string_view a_said, const std::string& a_name)
	{
		auto t = Plain(a_said);
		const auto n = Plain(a_name);
		if (const auto at = t.find(n); at != t.npos) {
			t.erase(at, n.size() - 1);
		} else {
			return false;
		}
		for (const std::string_view w : { " hey ", " hi ", " hello ", " oh ", " ok ", " okay ", " yo ", " listen ", " um ", " uh " }) {
			for (auto at = t.find(w); at != t.npos; at = t.find(w)) {
				t.erase(at, w.size() - 1);
			}
		}
		return t.find_first_not_of(' ') == t.npos;
	}
	inline bool OnlyTheName(std::string_view a_said, const std::vector<std::string>& a_names)
	{
		return std::any_of(a_names.begin(), a_names.end(), [&](const std::string& n) { return OnlyTheName(a_said, n); });
	}
}
