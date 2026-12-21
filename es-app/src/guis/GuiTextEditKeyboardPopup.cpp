#include "guis/GuiTextEditKeyboardPopup.h"

#include "Window.h"
#include "Settings.h"
#include "LocaleES.h"
#include "guis/GuiMsgBox.h"
#include "renderers/Renderer.h"
#include "resources/Font.h"

#include <algorithm>
#include <SDL.h>

namespace
{
	const int REPEAT_DELAY = 500;
	const int REPEAT_INTERVAL = 90;

	bool isMenuDark() { return Settings::getInstance()->getBool("MenuDark"); }
	unsigned int getPanelColor() { return isMenuDark() ? 0x101010F2 : 0xF4F4F4F2; }
	unsigned int getPanelBorderColor() { return isMenuDark() ? 0x909090FF : 0x707070FF; }
	unsigned int getTitleColor() { return isMenuDark() ? 0xFFFFFFFF : 0x222222FF; }
	unsigned int getCaseIndicatorColor() { return isMenuDark() ? 0xB0B0B0FF : 0x555555FF; }
}

GuiTextEditKeyboardPopup::GuiTextEditKeyboardPopup(Window* window, const std::string& title,
	const std::string& initValue, const std::function<void(const std::string&)>& okCallback,
	bool multiLine)
	: GuiComponent(window), mGrid(window, Vector2i(1, 3)), mKeys(VirtualKeyboard::layout(multiLine)),
	  mOkCallback(okCallback), mMultiLine(multiLine), mInitValue(initValue)
{
	addChild(&mGrid);
	mTitle = std::make_shared<TextComponent>(window, title, Font::get(FONT_SIZE_MEDIUM), getTitleColor(), ALIGN_CENTER);
	mText = std::make_shared<TextEditComponent>(window);
	mText->setValue(initValue);
	mText->setCursorBlink(true);
	mCaseIndicator = std::make_shared<TextComponent>(window, "abc",
		Font::get(FONT_SIZE_SMALL), getCaseIndicatorColor(), ALIGN_CENTER);

	mGrid.setEntry(mTitle, Vector2i(0, 0), false, true);
	mGrid.setEntry(mText, Vector2i(0, 1), false, false);
	addChild(mCaseIndicator.get());

	mKeyboardGrid = std::make_shared<ComponentGrid>(window,
		Vector2i(VirtualKeyboard::Columns, VirtualKeyboard::Rows));
	for (size_t i = 0; i < mKeys.size(); ++i)
	{
		const auto& key = mKeys[i];
		auto button = std::make_shared<KeyboardKeyComponent>(window, key.labels[0], [this, i] { activateKey(i); });
		mButtons.push_back(button);
		mKeyboardGrid->setEntry(button, Vector2i(key.x, key.y), true, true, Vector2i(key.width, key.height));
	}
	mGrid.setEntry(mKeyboardGrid, Vector2i(0, 2), true, true);
	mGrid.setCursorTo(mKeyboardGrid);
	refreshKeys();

	const float width = Renderer::getScreenWidth() * 0.78f;
	const float height = Renderer::getScreenHeight() * (mMultiLine ? 0.72f : 0.52f);
	setSize(width, height);
	setPosition((Renderer::getScreenWidth() - width) / 2.0f,
		(Renderer::getScreenHeight() - height) / 2.0f, 0.0f);

	mText->setCursor(std::string::npos);
	mText->startEditing();
}

GuiTextEditKeyboardPopup::~GuiTextEditKeyboardPopup()
{
	if (mText && mText->isEditing())
		mText->stopEditing();
}

void GuiTextEditKeyboardPopup::topWindow(bool isTop)
{
	stopRepeat();
	if (isTop)
		mText->startEditing();
	else if (mText->isEditing())
		mText->stopEditing();
	GuiComponent::topWindow(isTop);
}

void GuiTextEditKeyboardPopup::acceptAndClose()
{
	stopRepeat();
	mText->stopEditing();
	const auto value = mText->getValue();
	// Callbacks such as custom collection creation expect this popup to remain
	// on the GUI stack until the callback runs.
	if (mOkCallback)
		mOkCallback(value);
	delete this;
}

void GuiTextEditKeyboardPopup::closeWithoutSaving()
{
	stopRepeat();
	mText->stopEditing();
	delete this;
}

void GuiTextEditKeyboardPopup::requestClose()
{
	stopRepeat();
	if (mText->getValue() == mInitValue)
	{
		closeWithoutSaving();
		return;
	}
	// GuiMsgBox handles translation and returns focus before invoking its callback.
	mWindow->pushGui(new GuiMsgBox(mWindow, "SAVE CHANGES?", "YES",
		[this] { acceptAndClose(); }, "NO", [this] { closeWithoutSaving(); }));
}

void GuiTextEditKeyboardPopup::onSizeChanged()
{
	if (!mKeyboardGrid || mSize.y() <= 0)
		return;
	const float paddingX = Renderer::getScreenWidth() * 0.02f;
	const float paddingY = Renderer::getScreenHeight() * 0.012f;
	const float fontHeight = mText->getFont()->getHeight();
	const float textHeight = mMultiLine ? std::min(fontHeight * 3.0f, mSize.y() * 0.34f) : fontHeight;
	const float textWidth = mSize.x() * 0.75f;
	const float titleHeight = std::min(mTitle->getFont()->getHeight() + paddingY, mSize.y() * 0.20f);
	const float textRowHeight = std::min(textHeight + paddingY, mSize.y() * 0.40f);
	mText->setSize(textWidth, textHeight);
	mGrid.setRowHeightPerc(0, titleHeight / mSize.y(), false);
	mGrid.setRowHeightPerc(1, textRowHeight / mSize.y(), false);
	mGrid.setRowHeightPerc(2, 1.0f - (titleHeight + textRowHeight) / mSize.y(), false);
	mGrid.setSize(mSize);

	const Vector3f pos = mKeyboardGrid->getPosition();
	mKeyboardGrid->setSize(mSize.x() - 2.0f * paddingX, mKeyboardGrid->getSize().y() - paddingY);
	mKeyboardGrid->setPosition(paddingX, pos.y(), 0.0f);

	const float indicatorWidth = mSize.x() * 0.11f;
	const float indicatorHeight = Font::get(FONT_SIZE_SMALL)->getHeight();
	const Vector3f textPos = mText->getPosition();
	mCaseIndicator->setSize(indicatorWidth, indicatorHeight);
	mCaseIndicator->setPosition(textPos.x() + textWidth, textPos.y() + (textHeight - indicatorHeight) / 2.0f, 0.0f);
}

void GuiTextEditKeyboardPopup::render(const Transform4x4f& parentTrans)
{
	Transform4x4f trans = parentTrans * getTransform();
	Renderer::setMatrix(trans);
	const unsigned int panelColor = getPanelColor();
	const unsigned int borderColor = getPanelBorderColor();
	Renderer::drawRect(0.0f, 0.0f, mSize.x(), mSize.y(), panelColor, panelColor);
	Renderer::drawRect(0.0f, 0.0f, mSize.x(), 3.0f, borderColor, borderColor);
	Renderer::drawRect(0.0f, mSize.y() - 3.0f, mSize.x(), 3.0f, borderColor, borderColor);
	Renderer::drawRect(0.0f, 0.0f, 3.0f, mSize.y(), borderColor, borderColor);
	Renderer::drawRect(mSize.x() - 3.0f, 0.0f, 3.0f, mSize.y(), borderColor, borderColor);
	renderChildren(trans);
}

void GuiTextEditKeyboardPopup::refreshKeys()
{
	const int layer = (mSymbols ? 2 : 0) + (mShift ? 1 : 0);
	mCaseIndicator->setText(mSymbols ? (mShift ? "ÁÉ" : "áé") : (mShift ? "ABC" : "abc"));
	for (size_t i = 0; i < mKeys.size(); ++i)
	{
		const auto& key = mKeys[i];
		if (key.action == VirtualKeyboard::Action::Symbols)
			mButtons[i]->setDisplayedText(mSymbols ? "abc" : "áé");
		else if (key.action == VirtualKeyboard::Action::Clear)
			mButtons[i]->setDisplayedText(es_translate("KEYBOARD CLR"));
		else
			mButtons[i]->setDisplayedText(key.labels[layer]);
	}
}

void GuiTextEditKeyboardPopup::activateKey(size_t index)
{
	stopRepeat();
	using VirtualKeyboard::Action;
	const auto& key = mKeys[index];
	switch (key.action)
	{
		case Action::Accept: acceptAndClose(); return;
		case Action::Cancel: requestClose(); return;
		case Action::Shift: mShift = !mShift; refreshKeys(); return;
		case Action::Symbols: mSymbols = !mSymbols; refreshKeys(); return;
		case Action::Backspace: mText->textInput("\b"); return;
		case Action::Space: mText->textInput(" "); return;
		case Action::Newline: mText->textInput("\n"); return;
		case Action::Clear: mText->setValue(""); mText->setCursor(0); return;
		case Action::Character:
			mText->textInput(key.labels[(mSymbols ? 2 : 0) + (mShift ? 1 : 0)]);
			return;
	}
}

void GuiTextEditKeyboardPopup::moveSelection(int dx, int dy)
{
	if (VirtualKeyboard::move(mKeys, mKeyX, mKeyY, dx, dy))
		mKeyboardGrid->setCursorTo(mButtons[VirtualKeyboard::keyAt(mKeys, mKeyX, mKeyY)]);
}

void GuiTextEditKeyboardPopup::beginRepeat(Repeat action, Input input, int dx, int dy)
{
	mRepeat = action;
	mRepeatInput = input;
	mRepeatX = dx;
	mRepeatY = dy;
	mRepeatTimer = REPEAT_DELAY;
	performRepeat();
}

void GuiTextEditKeyboardPopup::stopRepeat()
{
	mRepeat = Repeat::None;
	mRepeatTimer = 0;
}

void GuiTextEditKeyboardPopup::performRepeat()
{
	switch (mRepeat)
	{
		case Repeat::Navigation: moveSelection(mRepeatX, mRepeatY); break;
		case Repeat::Backspace: mText->textInput("\b"); break;
		case Repeat::DeleteForward: mText->deleteForward(); break;
		case Repeat::Cursor: mText->moveCursor(mRepeatX); break;
		case Repeat::None: break;
	}
}

bool GuiTextEditKeyboardPopup::input(InputConfig* config, Input input)
{
	if (mRepeat != Repeat::None && input.device == mRepeatInput.device &&
		input.type == mRepeatInput.type && input.id == mRepeatInput.id)
	{
		if (!input.value || input.value != mRepeatInput.value)
			stopRepeat();
		else
			return true; // Repeated hardware events must not restart our timer.
	}
	if (!input.value)
		return true;
	stopRepeat();

	if (config->getDeviceId() == DEVICE_KEYBOARD)
	{
		// SDL_TEXTINPUT is the single path for printable characters, including UTF-8.
		switch (input.id)
		{
			case SDLK_RETURN: case SDLK_KP_ENTER:
				if (mMultiLine && !(SDL_GetModState() & KMOD_CTRL))
					mText->textInput("\n");
				else
					acceptAndClose();
				return true;
			case SDLK_ESCAPE: requestClose(); return true;
			case SDLK_BACKSPACE: beginRepeat(Repeat::Backspace, input); return true;
			case SDLK_DELETE: beginRepeat(Repeat::DeleteForward, input); return true;
			case SDLK_LEFT: beginRepeat(Repeat::Cursor, input, -1); return true;
			case SDLK_RIGHT: beginRepeat(Repeat::Cursor, input, 1); return true;
			case SDLK_HOME: mText->setCursor(0); return true;
			case SDLK_END: mText->setCursor(std::string::npos); return true;
			default: return true;
		}
	}

	if (config->isMappedTo("start", input)) { acceptAndClose(); return true; }
	if (config->isMappedTo("b", input)) { requestClose(); return true; }
	if (config->isMappedTo("x", input)) { beginRepeat(Repeat::Backspace, input); return true; }
	if (config->isMappedTo("y", input)) { mText->textInput(" "); return true; }
	if (config->isMappedLike("leftshoulder", input)) { beginRepeat(Repeat::Cursor, input, -1); return true; }
	if (config->isMappedLike("rightshoulder", input)) { beginRepeat(Repeat::Cursor, input, 1); return true; }

	if (config->isMappedLike("left", input)) { beginRepeat(Repeat::Navigation, input, -1, 0); return true; }
	if (config->isMappedLike("right", input)) { beginRepeat(Repeat::Navigation, input, 1, 0); return true; }
	if (config->isMappedLike("up", input)) { beginRepeat(Repeat::Navigation, input, 0, -1); return true; }
	if (config->isMappedLike("down", input)) { beginRepeat(Repeat::Navigation, input, 0, 1); return true; }

	if (config->isMappedTo("a", input))
	{
		activateKey(VirtualKeyboard::keyAt(mKeys, mKeyX, mKeyY));
		return true;
	}
	return true;
}

void GuiTextEditKeyboardPopup::textInput(const char* text)
{
	if (!text || !*text || !mText->isEditing())
		return;
	if (mMultiLine)
		mText->textInput(text);
	else
	{
		std::string singleLine(text);
		singleLine.erase(std::remove_if(singleLine.begin(), singleLine.end(),
			[](char c) { return c == '\r' || c == '\n'; }), singleLine.end());
		if (!singleLine.empty())
			mText->textInput(singleLine.c_str());
	}
}

void GuiTextEditKeyboardPopup::update(int deltaTime)
{
	GuiComponent::update(deltaTime);
	if (mRepeat != Repeat::None && mRepeatInput.device >= 0 &&
		!SDL_JoystickFromInstanceID(mRepeatInput.device))
		stopRepeat();
	if (mRepeat != Repeat::None)
	{
		mRepeatTimer -= std::min(deltaTime, REPEAT_INTERVAL);
		if (mRepeatTimer <= 0)
		{
			performRepeat();
			mRepeatTimer += REPEAT_INTERVAL;
		}
	}
}

std::vector<HelpPrompt> GuiTextEditKeyboardPopup::getHelpPrompts()
{
	return {
		HelpPrompt("up/down/left/right", es_translate("CHOOSE")),
		HelpPrompt("a", es_translate("SELECT")),
		HelpPrompt("b", es_translate("BACK")),
		HelpPrompt("x", es_translate("KEYBOARD DELETE")),
		HelpPrompt("y", es_translate("KEYBOARD SPACE")),
		HelpPrompt("lr", es_translate("KEYBOARD MOVE CURSOR")),
		HelpPrompt("start", es_translate("KEYBOARD APPLY"))
	};
}
