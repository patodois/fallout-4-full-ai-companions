#pragma once
// A question on the player's screen: the game's own message box. It pauses the game and works with the controller, the keyboard and any skin of the menus.
// Addresses: Fallout 4 1.10.163. The callback has the shape the game expects: virtual table, counter, then what is ours.
#include "world.h"

#include <functional>
#include <utility>

namespace question
{
	class Callback
	{
	public:
		explicit Callback(std::function<void(std::uint32_t)> a_f) : answer(std::move(a_f)) {}
		virtual ~Callback() = default;  // 0: the game lets go of it by itself
		virtual void Pressed(std::uint32_t a_button)  // 1: the number of the button, from 0
		{
			if (answer) {
				std::exchange(answer, nullptr)(a_button & 0xFF);
			}
		}
		// The game frees it, so it comes from the game's memory.
		static void* operator new(std::size_t a_n) { return RE::malloc(a_n); }
		static void operator delete(void* a_p) { RE::free(a_p); }

	private:
		std::uint32_t references{ 0 };  // 0x08
		std::uint32_t padding{ 0 };
		std::function<void(std::uint32_t)> answer;
	};

	// Main thread. The answer comes on the thread of the menus.
	inline bool Ask(const std::string& a_text, const char* a_first, const char* a_second, std::function<void(std::uint32_t)> a_answer)
	{
		const auto manager = *reinterpret_cast<void**>(world::Rva(0x58D0AE8));
		if (!manager) {
			return false;
		}
		using create_t = void(void*, const char*, const char*, Callback*, std::uint32_t, const char*, const char*, const char*, const char*, bool);
		reinterpret_cast<create_t*>(world::Rva(0x12AD190))(manager, "", a_text.c_str(), new Callback(std::move(a_answer)), 0x1A, a_first, a_second, nullptr, nullptr, false);
		return true;
	}
}
