#pragma once
// Reads the gesture sets (gestures/*.txt). Only text: nothing of the game here, so it can be tested outside it.
#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <istream>
#include <string>
#include <vector>

namespace gestures
{
	struct Piece  // an idle of the game, and how long to wait before the next one
	{
		std::uint32_t number{ 0 };
		std::string file;
		float waiting{ 0.0F };
	};
	struct Gesture
	{
		std::string name;
		std::vector<Piece> pieces;
	};
	struct SetOf
	{
		std::string name, body;   // body = piece of the skeleton's path, in lowercase
		std::vector<Piece> races;
		std::vector<Gesture> gestures;
	};

	inline std::string Cleaned(std::string a_s)
	{
		const auto a = a_s.find_first_not_of(" \t\r"), b = a_s.find_last_not_of(" \t\r");
		a_s = a == a_s.npos ? "" : a_s.substr(a, b - a + 1);
		std::transform(a_s.begin(), a_s.end(), a_s.begin(), [](char c) { return static_cast<char>(c >= 'A' && c <= 'Z' ? c + 32 : c); });
		return a_s;
	}
	inline bool ValidName(const std::string& a_n)
	{
		return !a_n.empty() && a_n.size() <= 24 && std::all_of(a_n.begin(), a_n.end(), [](char c) { return (c >= 'a' && c <= 'z') || c == ' '; });
	}

	// "1428E3@Fallout4.esm:4 0CAC77@Fallout4.esm". Plugin names may have spaces: the number is what marks the beginning of each one.
	inline std::vector<Piece> Pieces(const std::string& a_t)
	{
		std::vector<Piece> r;
		std::size_t i = 0;
		while (i < a_t.size()) {
			const auto atSign = a_t.find('@', i);
			if (atSign == a_t.npos) {
				break;
			}
			const auto nextUp = a_t.find('@', atSign + 1);
			auto finishAt = nextUp == a_t.npos ? a_t.size() : a_t.rfind(' ', nextUp);
			finishAt = finishAt == a_t.npos || finishAt < atSign ? a_t.size() : finishAt;
			Piece p;
			p.number = static_cast<std::uint32_t>(std::strtoul(Cleaned(a_t.substr(i, atSign - i)).c_str(), nullptr, 16));
			p.file = Cleaned(a_t.substr(atSign + 1, finishAt - atSign - 1));
			if (const auto d = p.file.rfind(':'); d != p.file.npos) {
				p.waiting = std::clamp(static_cast<float>(std::atof(p.file.c_str() + d + 1)), 0.0F, 15.0F);
				p.file.resize(d);
			}
			if (p.number && !p.file.empty()) {
				r.push_back(p);
			}
			i = finishAt + (finishAt < a_t.size());
		}
		return r;
	}

	inline void Read(std::istream& a_f, std::vector<SetOf>& a_everyone)
	{
		std::string l;
		SetOf* c = nullptr;
		while (std::getline(a_f, l)) {
			l = Cleaned(l);
			if (l.empty() || l[0] == ';') {
				continue;
			}
			if (l[0] == '[') {
				const auto n = l.substr(1, l.find(']') - 1);
				// The same name in another file adds to the set.
				const auto i = std::find_if(a_everyone.begin(), a_everyone.end(), [&](const SetOf& x) { return x.name == n; });
				c = i != a_everyone.end() ? &*i : &a_everyone.emplace_back();
				c->name = n;
				continue;
			}
			const auto same = l.find('=');
			if (!c || same == l.npos) {
				continue;
			}
			const auto k = Cleaned(l.substr(0, same)), v = Cleaned(l.substr(same + 1));
			if (k == "race") {
				const auto p = Pieces(v);
				c->races.insert(c->races.end(), p.begin(), p.end());
			} else if (k == "body") {
				c->body = v;
			} else if (auto p = Pieces(v); ValidName(k) && !p.empty()) {
				const auto g = std::find_if(c->gestures.begin(), c->gestures.end(), [&](const Gesture& x) { return x.name == k; });
				if (g != c->gestures.end()) {
					g->pieces = std::move(p);
				} else if (c->gestures.size() < 60) {
					c->gestures.push_back({ k, std::move(p) });
				}
			}
		}
	}
}
