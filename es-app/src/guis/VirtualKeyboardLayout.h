#pragma once

#include <array>
#include <cstddef>
#include <vector>

namespace VirtualKeyboard
{
	enum class Action { Character, Backspace, Accept, Shift, Symbols, Space, Newline, Clear, Cancel };

	struct Key
	{
		Action action;
		int x, y, width, height;
		std::array<const char*, 4> labels; // lower, upper, special, special upper
	};

	constexpr int Columns = 11;
	constexpr int Rows = 5;

	inline std::vector<Key> layout(bool multiline)
	{
		// Keep the existing QWERTY positions and use a separate Unicode/symbol layer.
		static const char* characters[4][10][4] = {
			{{"1","!","~","]"},{"2","@","`","<"},{"3","#","^",">"},{"4","$","*","\""},{"5","%","+","'"},
			 {"6","&","\\","?"},{"7","/","|","€"},{"8","(","{","£"},{"9",")","}","°"},{"0","=","[","§"}},
			{{"q","Q","á","Á"},{"w","W","é","É"},{"e","E","í","Í"},{"r","R","ó","Ó"},{"t","T","ú","Ú"},
			 {"y","Y","ü","Ü"},{"u","U","ä","Ä"},{"i","I","ë","Ë"},{"o","O","ï","Ï"},{"p","P","ö","Ö"}},
			{{"a","A","ã","Ã"},{"s","S","ẽ","Ẽ"},{"d","D","ĩ","Ĩ"},{"f","F","õ","Õ"},{"g","G","ũ","Ũ"},
			 {"h","H","ỹ","Ỹ"},{"j","J","g̃","G̃"},{"k","K","ç","Ç"},{"l","L","à","À"},{"ñ","Ñ","è","È"}},
			{{"z","Z","ì","Ì"},{"x","X","ò","Ò"},{"c","C","ù","Ù"},{"v","V","â","Â"},{"b","B","ê","Ê"},
			 {"n","N","î","Î"},{"m","M","ô","Ô"},{",",";","û","Û"},{".",":","¿","?"},{"-","_","¡","!"}}
		};
		std::vector<Key> keys;
		for (int y = 0; y < 4; ++y)
			for (int x = 0; x < 10; ++x)
			{
				const auto& c = characters[y][x];
				keys.push_back({Action::Character, x, y, 1, 1, {{c[0], c[1], c[2], c[3]}}});
			}
		auto add = [&keys](Action action, int x, int y, int w, int h, const char* label) {
			keys.push_back({action, x, y, w, h, {{label, label, label, label}}});
		};
		add(Action::Backspace, 10, 0, 1, 1, "⌫");
		add(Action::Accept, 10, 1, 1, 3, "✓");
		add(Action::Shift, 0, 4, 1, 1, "⇧");
		add(Action::Symbols, 1, 4, 2, 1, "áé");
		add(Action::Space, 3, 4, multiline ? 3 : 4, 1, "␣");
		if (multiline)
			add(Action::Newline, 6, 4, 1, 1, "↵");
		add(Action::Clear, 7, 4, 2, 1, "clr");
		add(Action::Cancel, 9, 4, 2, 1, "✖");
		return keys;
	}

	inline int keyAt(const std::vector<Key>& keys, int x, int y)
	{
		for (std::size_t i = 0; i < keys.size(); ++i)
		{
			const auto& k = keys[i];
			if (x >= k.x && x < k.x + k.width && y >= k.y && y < k.y + k.height)
				return static_cast<int>(i);
		}
		return -1;
	}

	// Preserve the cell the user entered a spanning key from. Horizontal navigation
	// wraps within the row; vertical navigation stops at the top/bottom.
	inline bool move(const std::vector<Key>& keys, int& x, int& y, int dx, int dy)
	{
		const int current = keyAt(keys, x, y);
		int nx = x, ny = y;
		for (int i = 0; i < (dx ? Columns : Rows); ++i)
		{
			nx = (nx + dx + Columns) % Columns;
			ny += dy;
			if (ny < 0 || ny >= Rows)
				return false;
			const int next = keyAt(keys, nx, ny);
			if (next >= 0 && next != current)
			{
				x = nx;
				y = ny;
				return true;
			}
		}
		return false;
	}
}
