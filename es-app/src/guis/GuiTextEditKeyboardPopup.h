#pragma once

#include "GuiComponent.h"
#include "components/ComponentGrid.h"
#include "components/TextComponent.h"
#include "components/TextEditComponent.h"
#include "components/KeyboardKeyComponent.h"
#include "guis/VirtualKeyboardLayout.h"

#include <functional>
#include <memory>
#include <string>
#include <vector>

class GuiTextEditKeyboardPopup : public GuiComponent
{
public:
	GuiTextEditKeyboardPopup(Window* window, const std::string& title,
		const std::string& initValue, const std::function<void(const std::string&)>& okCallback,
		bool multiLine = false);
	~GuiTextEditKeyboardPopup() override;

	bool input(InputConfig* config, Input input) override;
	void textInput(const char* text) override;
	void update(int deltaTime) override;
	void render(const Transform4x4f& parentTrans) override;
	void topWindow(bool isTop) override;
	std::vector<HelpPrompt> getHelpPrompts() override;

private:
	enum class Repeat { None, Navigation, Backspace, DeleteForward, Cursor };

	void onSizeChanged() override;
	void refreshKeys();
	void activateKey(size_t index);
	void moveSelection(int dx, int dy);
	void beginRepeat(Repeat action, Input input, int dx = 0, int dy = 0);
	void stopRepeat();
	void performRepeat();
	void acceptAndClose();
	void requestClose();
	void closeWithoutSaving();

	ComponentGrid mGrid;
	std::shared_ptr<ComponentGrid> mKeyboardGrid;
	std::shared_ptr<TextComponent> mTitle;
	std::shared_ptr<TextEditComponent> mText;
	std::shared_ptr<TextComponent> mCaseIndicator;
	std::vector<VirtualKeyboard::Key> mKeys;
	std::vector<std::shared_ptr<KeyboardKeyComponent>> mButtons;

	std::function<void(const std::string&)> mOkCallback;
	bool mMultiLine;
	bool mShift = false;
	bool mSymbols = false;
	int mKeyX = 0;
	int mKeyY = 0;
	Repeat mRepeat = Repeat::None;
	Input mRepeatInput;
	int mRepeatTimer = 0;
	int mRepeatX = 0;
	int mRepeatY = 0;
	std::string mInitValue;
};
