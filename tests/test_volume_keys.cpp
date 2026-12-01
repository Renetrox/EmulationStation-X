#include "VolumeKeyHandler.h"
#include <cassert>
#include <iostream>

static SDL_Event key(SDL_Keycode code, SDL_Scancode scan = SDL_SCANCODE_UNKNOWN,
	Uint32 type = SDL_KEYDOWN, bool repeat = false)
{
	SDL_Event event = {};
	event.type = type;
	event.key.keysym.sym = code;
	event.key.keysym.scancode = scan;
	event.key.repeat = repeat;
	return event;
}

int main()
{
	int volume = 50, reads = 0, writes = 0;
	auto read = [&] { ++reads; return volume; };
	auto write = [&](int value) { ++writes; volume = value; };
	VolumeKeyHandler tty("kmsdrm");
	assert(tty.enabled());
	assert(tty.handle(key(SDLK_VOLUMEUP), read, write) && volume == 55);
	assert(tty.handle(key(SDLK_VOLUMEDOWN), read, write) && volume == 50);
	assert(tty.handle(key(SDLK_VOLUMEUP, SDL_SCANCODE_UNKNOWN, SDL_KEYDOWN, true), read, write));
	assert(volume == 55); // Holding a volume key must keep adjusting it.
	volume = 98;
	tty.handle(key(SDLK_VOLUMEUP), read, write);
	assert(volume == 100);
	volume = 2;
	tty.handle(key(SDLK_VOLUMEDOWN), read, write);
	assert(volume == 0);

	volume = 65;
	tty.handle(key(SDLK_MUTE), read, write);
	assert(volume == 0);
	const int mutedWrites = writes;
	tty.handle(key(SDLK_MUTE, SDL_SCANCODE_UNKNOWN, SDL_KEYDOWN, true), read, write);
	assert(volume == 0 && writes == mutedWrites);
	tty.handle(key(SDLK_AUDIOMUTE), read, write);
	assert(volume == 65);
	tty.handle(key(SDLK_MUTE), read, write);
	tty.handle(key(SDLK_VOLUMEUP), read, write);
	assert(volume == 5);
	tty.handle(key(SDLK_MUTE), read, write);
	tty.handle(key(SDLK_MUTE), read, write);
	assert(volume == 5); // Explicit adjustment replaces the earlier restore level.

	const int beforeRelease = writes;
	assert(tty.handle(key(SDLK_VOLUMEUP, SDL_SCANCODE_UNKNOWN, SDL_KEYUP), read, write));
	assert(writes == beforeRelease);
	assert(tty.handle(key(SDLK_UNKNOWN, SDL_SCANCODE_VOLUMEUP), read, write));
	assert(volume == 10); // A usable scancode is enough even without a keysym.
	tty.handle(key(SDLK_UNKNOWN, SDL_SCANCODE_MUTE), read, write);
	assert(volume == 0);
	tty.handle(key(SDLK_UNKNOWN, SDL_SCANCODE_AUDIOMUTE), read, write);
	assert(volume == 10);

	const int beforeOther = reads;
	assert(!tty.handle(key(SDLK_a), read, write));
	SDL_Event quit = {};
	quit.type = SDL_QUIT;
	assert(!tty.handle(quit, read, write));
	assert(reads == beforeOther);

	for (const char* driver : {"x11", "wayland", "dummy", "offscreen", static_cast<const char*>(nullptr)})
	{
		VolumeKeyHandler desktop(driver);
		assert(!desktop.enabled());
		assert(!desktop.handle(key(SDLK_VOLUMEUP), read, write));
		assert(!desktop.handle(key(SDLK_MUTE, SDL_SCANCODE_MUTE, SDL_KEYUP), read, write));
	}
	assert(reads == beforeOther); // Desktop ownership never even reads ALSA.
	const int beforeUnavailable = writes;
	assert(tty.handle(key(SDLK_VOLUMEUP), [] { return -1; }, write));
	assert(writes == beforeUnavailable);
	VolumeKeyHandler silent("kmsdrm");
	volume = 0;
	silent.handle(key(SDLK_MUTE), read, write);
	assert(volume == 0); // Never invent a loud restore level at startup.
	std::cout << "Volume key tests passed\n";
}
