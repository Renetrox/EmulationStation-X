#pragma once

#include <SDL_events.h>
#include <algorithm>
#include <cstring>

// Desktop sessions keep their existing media-key owner. Direct video backends
// need ES to turn the SDL key events into mixer changes itself.
class VolumeKeyHandler
{
public:
	explicit VolumeKeyHandler(const char* videoDriver)
		: mEnabled(videoDriver && std::strcmp(videoDriver, "x11") != 0 &&
			std::strcmp(videoDriver, "wayland") != 0 &&
			std::strcmp(videoDriver, "dummy") != 0 &&
			std::strcmp(videoDriver, "offscreen") != 0), mRestoreVolume(-1)
	{
	}

	bool enabled() const { return mEnabled; }

	// getVolume returns -1 when no usable mixer is available. Consume both edges
	// so volume keys never become navigation or controller-configuration input.
	template<typename ReadVolume, typename WriteVolume>
	bool handle(const SDL_Event& event, ReadVolume getVolume, WriteVolume setVolume)
	{
		if (!mEnabled || (event.type != SDL_KEYDOWN && event.type != SDL_KEYUP))
			return false;

		const SDL_Keycode key = event.key.keysym.sym;
		const SDL_Scancode scan = event.key.keysym.scancode;
		const bool up = key == SDLK_VOLUMEUP || scan == SDL_SCANCODE_VOLUMEUP;
		const bool down = key == SDLK_VOLUMEDOWN || scan == SDL_SCANCODE_VOLUMEDOWN;
		const bool mute = key == SDLK_MUTE || key == SDLK_AUDIOMUTE ||
			scan == SDL_SCANCODE_MUTE || scan == SDL_SCANCODE_AUDIOMUTE;
		if (!up && !down && !mute)
			return false;
		if (event.type == SDL_KEYUP || (mute && event.key.repeat))
			return true;

		const int current = getVolume();
		if (current < 0)
			return true;

		if (mute)
		{
			if (current > 0)
			{
				mRestoreVolume = current;
				setVolume(0);
			}
			else if (mRestoreVolume > 0)
			{
				setVolume(mRestoreVolume);
				mRestoreVolume = -1;
			}
		}
		else
		{
			mRestoreVolume = -1;
			setVolume(std::max(0, std::min(100, current + (up ? 5 : -5))));
		}
		return true;
	}

private:
	bool mEnabled;
	int mRestoreVolume;
};
