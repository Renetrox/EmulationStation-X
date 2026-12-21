#include "../es-app/src/guis/VirtualKeyboardLayout.h"

#include <cassert>
#include <cstring>
#include <iostream>
#include <string>

using namespace VirtualKeyboard;

static void testLayout(bool multiline)
{
	const auto keys = layout(multiline);
	// Every cell is covered by exactly one key, even on a spanning control.
	for (int y = 0; y < Rows; ++y)
		for (int x = 0; x < Columns; ++x)
		{
			int count = 0;
			for (const auto& k : keys)
				if (x >= k.x && x < k.x + k.width && y >= k.y && y < k.y + k.height)
					++count;
			assert(count == 1);
			assert(keyAt(keys, x, y) >= 0);
		}
	assert(keys[keyAt(keys, 10, 1)].action == Action::Accept);
	assert(keyAt(keys, 10, 1) == keyAt(keys, 10, 3));
	assert(keys[keyAt(keys, 6, 4)].action == (multiline ? Action::Newline : Action::Space));

	// All four layers have real text on each character key, including Guarani.
	bool accents = false, guarani = false, uppercase = false;
	for (const auto& k : keys)
	{
		for (const auto* label : k.labels)
			assert(label && *label);
		if (k.action == Action::Character)
		{
			accents |= std::string(k.labels[2]) == "á";
			guarani |= std::string(k.labels[2]) == "g̃";
			uppercase |= std::string(k.labels[3]) == "G̃";
		}
	}
	assert(accents && guarani && uppercase);

	// Check cyclic horizontal navigation and multi-cell skipping for every cell.
	for (int y = 0; y < Rows; ++y)
		for (int x = 0; x < Columns; ++x)
			for (int dx : {-1, 1})
			{
				int nx = x, ny = y;
				assert(move(keys, nx, ny, dx, 0));
				assert(ny == y);
				assert(keyAt(keys, nx, ny) != keyAt(keys, x, y));
			}

	int x = 0, y = 0;
	assert(move(keys, x, y, -1, 0) && x == 10 && y == 0);
	assert(move(keys, x, y, 1, 0) && x == 0 && y == 0);
	assert(!move(keys, x, y, 0, -1));
	x = 10; y = 1;
	assert(move(keys, x, y, 0, 1) && x == 10 && y == 4);
	assert(!move(keys, x, y, 0, 1));
	assert(move(keys, x, y, 0, -1) && x == 10 && y == 3);
	assert(move(keys, x, y, -1, 0) && x == 9 && y == 3);
	x = 4; y = 4;
	assert(move(keys, x, y, -1, 0) && x == 2 && y == 4);
}

int main()
{
	testLayout(false);
	testLayout(true);
	std::cout << "Virtual keyboard layout and navigation tests passed.\n";
}
