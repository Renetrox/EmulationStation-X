#include "components/TextComponent.h"

#include "utils/StringUtil.h"
#include "Log.h"
#include "Settings.h"
#include <algorithm>
#include <cmath>

TextComponent::TextComponent(Window* window) : GuiComponent(window),
    mFont(Font::get(FONT_SIZE_MEDIUM)), mUppercase(false),
    mColor(0xFFFFFFFF), mBgColor(0x00000000),
    mStrokeColor(0x000000FF), mColorOpacity(0xFF),
    mBgColorOpacity(0x00), mStrokeColorOpacity(0xFF),
    mRenderBackground(false),
    mStrokeSize(0.0f),   // *** SIN BORDE POR DEFECTO ***
    mAutoCalcExtent(true, true),
    mHorizontalAlignment(ALIGN_LEFT),
    mVerticalAlignment(ALIGN_CENTER),
    mLineSpacing(1.5f)
{
}

TextComponent::TextComponent(Window* window, const std::string& text, const std::shared_ptr<Font>& font,
    unsigned int color, Alignment align, Vector3f pos, Vector2f size, unsigned int bgcolor)
    : GuiComponent(window),
    mFont(nullptr), mUppercase(false), mColor(color), mBgColor(bgcolor),
    mStrokeColor(0x000000FF), mColorOpacity(color & 0xFF),
    mBgColorOpacity(bgcolor & 0xFF), mStrokeColorOpacity(0xFF),
    mRenderBackground(bgcolor != 0), // activar si hay fondo
    mAutoCalcExtent(true, true),
    mHorizontalAlignment(align), mVerticalAlignment(ALIGN_CENTER),
    mLineSpacing(1.5f),
    mStrokeSize(0.0f) // sin borde
{
    setFont(font);
    setText(text);
    setPosition(pos);
    setSize(size);
}

void TextComponent::onSizeChanged()
{
    mAutoCalcExtent = Vector2i((getSize().x() == 0), (getSize().y() == 0));
    onTextChanged();
}

void TextComponent::setFont(const std::shared_ptr<Font>& font)
{
    mFont = font;
    onTextChanged();
}

void TextComponent::setColor(unsigned int color)
{
    mColor = color;
    mColorOpacity = (color & 0xFF);
    onColorChanged();
}

void TextComponent::setBackgroundColor(unsigned int color)
{
    mBgColor = color;
    mBgColorOpacity = (color & 0xFF);

    // activar fondo automáticamente si el color no es transparente
    mRenderBackground = (mBgColorOpacity > 0);
}

void TextComponent::setRenderBackground(bool render)
{
    mRenderBackground = render;
}

void TextComponent::setTextStrokeColor(unsigned int color)
{
    mStrokeColor = color;
    mStrokeColorOpacity = (color & 0xFF);
}

void TextComponent::setTextStrokeSize(float size)
{
    mStrokeSize = size;
}

void TextComponent::setOpacity(unsigned char opacity)
{
    unsigned char o = (unsigned char)((float)opacity / 255.f * (float)mColorOpacity);
    mColor = (mColor & 0xFFFFFF00) | o;

    unsigned char bgo = (unsigned char)((float)opacity / 255.f * (float)mBgColorOpacity);
    mBgColor = (mBgColor & 0xFFFFFF00) | bgo;

    unsigned char so = (unsigned char)((float)opacity / 255.f * (float)mStrokeColorOpacity);
    mStrokeColor = (mStrokeColor & 0xFFFFFF00) | so;

    onColorChanged();

    GuiComponent::setOpacity(opacity);
}

unsigned char TextComponent::getOpacity() const
{
    return (mColor & 0xFF);
}

void TextComponent::setText(const std::string& text)
{
    if (mText == text)
        return;
    mText = text;
    onTextChanged();
}

void TextComponent::setUppercase(bool uppercase)
{
    mUppercase = uppercase;
    onTextChanged();
}

void TextComponent::setHorizontalAlignment(Alignment align)
{
    mHorizontalAlignment = align;
    onTextChanged();
}

void TextComponent::setVerticalAlignment(Alignment align)
{
    mVerticalAlignment = align;
}

void TextComponent::setLineSpacing(float spacing)
{
    mLineSpacing = spacing;
    onTextChanged();
}

void TextComponent::setValue(const std::string& value)
{
    setText(value);
}

std::string TextComponent::getValue() const
{
    return mText;
}

void TextComponent::update(int deltaTime)
{
    GuiComponent::update(deltaTime);
    if (mScrollOverflow > 0.0f && isVisible())
    {
        const float speed = std::max(0.001f, mFont->sizeText("ABCDEFGHIJKLMNOPQRSTUVWXYZ").x() * 0.000247f);
        const float travel = mScrollOverflow / speed;
        const float cycle = 4500.0f + 2.0f * travel;
        mScrollElapsed = std::fmod(mScrollElapsed + std::max(0, deltaTime), cycle);
    }
}

void TextComponent::render(const Transform4x4f& parentTrans)
{
    if (!isVisible() || !mFont)
        return;

    Transform4x4f trans = parentTrans * getTransform();
    Renderer::setMatrix(trans);

    // ===============================
    //  FONDO DEL TEXTO SI CORRESPONDE
    // ===============================
    if (mRenderBackground && (mBgColorOpacity > 0))
    {
        Renderer::drawRect(0, 0, mSize.x(), mSize.y(), mBgColor, mBgColor);
    }

    if (!mTextCache)
        return;

    const Vector2f& size = mTextCache->metrics.size;

    float yOff = 0.0f;
    switch (mVerticalAlignment)
    {
    case ALIGN_TOP:    yOff = 0; break;
    case ALIGN_BOTTOM: yOff = (getSize().y() - size.y()); break;
    case ALIGN_CENTER: yOff = (getSize().y() - size.y()) / 2.0f; break;
    }

    float xOff = 0.0f;
    const bool scrolling = mScrollOverflow > 0.0f;
    if (scrolling)
    {
        const float speed = std::max(0.001f, mFont->sizeText("ABCDEFGHIJKLMNOPQRSTUVWXYZ").x() * 0.000247f);
        const float travel = mScrollOverflow / speed;
        const float t = mScrollElapsed;
        xOff = -std::max(0.0f, std::min(mScrollOverflow,
            (t < 4500.0f + travel)
                ? (t - 3000.0f) * speed
                : (4500.0f + 2.0f * travel - t) * speed));
        const Vector3f pos = trans.translation();
        const Vector3f end = trans * Vector3f(mSize.x(), mSize.y(), 0);
        Renderer::pushClipRect(Vector2i((int)pos.x(), (int)pos.y()),
            Vector2i(std::max(1, (int)(end.x() - pos.x())),
                     std::max(1, (int)(end.y() - pos.y()))));
    }

    Transform4x4f baseTrans = trans;
    baseTrans.translate(Vector3f(xOff, yOff, 0.0f));

    // ===============================
    //       STROKE / BORDE
    // ===============================
    if (mStrokeSize > 0.0f && (mStrokeColorOpacity > 0))
    {
        unsigned int originalColor = mColor;

        mTextCache->setColor(mStrokeColor);

        const float s = mStrokeSize;

        const Vector2f offsets[4] = {
            Vector2f(-s, 0),
            Vector2f( s, 0),
            Vector2f(0, -s),
            Vector2f(0,  s)
        };

        for (int i = 0; i < 4; i++)
        {
            Transform4x4f strokeTrans = baseTrans;
            strokeTrans.translate(Vector3f(offsets[i].x(), offsets[i].y(), 0));
            Renderer::setMatrix(strokeTrans);
            mFont->renderTextCache(mTextCache.get());
        }

        mTextCache->setColor(originalColor);
    }

    // ===============================
    //        TEXTO PRINCIPAL
    // ===============================
    Renderer::setMatrix(baseTrans);
    mFont->renderTextCache(mTextCache.get());
    if (scrolling)
        Renderer::popClipRect();
}

std::string TextComponent::calculateExtent(bool allow_wrapping)
{
    std::string text = mUppercase ? Utils::String::toUpper(mText) : mText;

    if (mAutoCalcExtent.x())
    {
        mSize = mFont->sizeText(text, mLineSpacing);
    }
    else if (mAutoCalcExtent.y() || allow_wrapping)
    {
        text = mFont->wrapText(text, getSize().x());
        if (mAutoCalcExtent.y())
            mSize.y() = mFont->sizeText(text, mLineSpacing).y();
    }

    return text;
}

void TextComponent::onTextChanged()
{
    mScrollElapsed = 0.0f;
    mScrollOverflow = 0.0f;
    if (!mFont || mText.empty())
    {
        mTextCache.reset();
        return;
    }

    std::string text = calculateExtent(mSize.y() > mFont->getHeight(mLineSpacing));
    const bool oneLine = (mSize.y() > 0 && mSize.y() <= mFont->getHeight(mLineSpacing));

    if (mNameScroll && oneLine && !mAutoCalcExtent.x() &&
        !mAutoCalcExtent.y() && mSize.x() > 0 && text.find('\n') == std::string::npos)
    {
        const float width = mFont->sizeText(text).x();
        if (width > mSize.x())
            mScrollOverflow = width - mSize.x();
    }

    if (oneLine && mScrollOverflow <= 0.0f)
    {
        bool shorten = false;
        size_t newline = text.find('\n');
        text = text.substr(0, newline);
        Vector2f ts = mFont->sizeText(text);
        shorten = newline != std::string::npos || ts.x() > mSize.x();

        if (shorten)
        {
            const std::string dots = "...";
            Vector2f dotsSize = mFont->sizeText(dots);

            while (text.size() && (ts.x() + dotsSize.x() > mSize.x()))
            {
                size_t newSize = Utils::String::prevCursor(text, text.size());
                text.erase(newSize);
                ts = mFont->sizeText(text);
            }
            text.append(dots);
        }
    }

    mTextCache = std::shared_ptr<TextCache>(
        mFont->buildTextCache(
            text,
            Vector2f(0, 0),
            (mColor >> 8 << 8) | mOpacity,
            mScrollOverflow > 0.0f ? 0.0f : mSize.x(),
            mScrollOverflow > 0.0f ? ALIGN_LEFT : mHorizontalAlignment,
            mLineSpacing
        ));
}

void TextComponent::onColorChanged()
{
    if (mTextCache)
        mTextCache->setColor(mColor);
}

void TextComponent::applyTheme(const std::shared_ptr<ThemeData>& theme,
    const std::string& view, const std::string& element, unsigned int properties)
{
    GuiComponent::applyTheme(theme, view, element, properties);

    using namespace ThemeFlags;
    const ThemeData::ThemeElement* elem = theme->getElement(view, element, "text");
    if (!elem)
        return;

    // Scope legacy autoScroll to name elements; other text stays unchanged.
    mNameScroll = element == "md_name" || element == "systemName" ||
                  element == "systemname" || element == "system-name";
    if (mNameScroll && elem->has("autoScroll"))
        mNameScroll = elem->get<bool>("autoScroll");

    if (properties & COLOR && elem->has("color"))
        setColor(elem->get<unsigned int>("color"));

    if (elem->has("backgroundColor"))
        setBackgroundColor(elem->get<unsigned int>("backgroundColor"));

    if (properties & ALIGNMENT && elem->has("alignment"))
    {
        std::string a = elem->get<std::string>("alignment");
        if (a == "left")   setHorizontalAlignment(ALIGN_LEFT);
        else if (a == "center") setHorizontalAlignment(ALIGN_CENTER);
        else if (a == "right")  setHorizontalAlignment(ALIGN_RIGHT);
    }

    if (properties & ALIGNMENT && elem->has("verticalAlignment"))
    {
        std::string a = elem->get<std::string>("verticalAlignment");
        if (a == "top") setVerticalAlignment(ALIGN_TOP);
        else if (a == "center") setVerticalAlignment(ALIGN_CENTER);
        else if (a == "bottom") setVerticalAlignment(ALIGN_BOTTOM);
    }

    if (properties & TEXT && elem->has("text"))
        setText(elem->get<std::string>("text"));

    if (properties & FORCE_UPPERCASE && elem->has("forceUppercase"))
        setUppercase(elem->get<bool>("forceUppercase"));

    if (properties & LINE_SPACING && elem->has("lineSpacing"))
        setLineSpacing(elem->get<float>("lineSpacing"));

    // STROKE (borde de texto)
    if (elem->has("textStrokeColor"))
        setTextStrokeColor(elem->get<unsigned int>("textStrokeColor"));

    if (elem->has("textStrokeSize"))
        setTextStrokeSize(elem->get<float>("textStrokeSize"));

    setFont(Font::getFromTheme(elem, properties, mFont));
}
