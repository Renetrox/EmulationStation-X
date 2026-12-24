// Standalone regression test for ImageIO using the actual FreeImage library.
#include "ImageIO.h"
#include "Log.h"
#include <FreeImage.h>
#include <cassert>
#include <chrono>
#include <iostream>
#include <memory>
#include <vector>

// The decoder logs errors; the standalone test has no ES-X application.
Log::~Log() {}
std::ostringstream& Log::get(LogLevel) { return os; }
LogLevel Log::getReportingLevel() { return LogWarning; }

#ifdef ESX_COMPARE_BASELINE
// The baseline translation unit is compiled with -DImageIO=BaselineImageIO.
class BaselineImageIO
{
public:
    static std::vector<unsigned char> loadFromMemoryRGBA32(
        const unsigned char*, size_t, size_t&, size_t&);
    static std::vector<unsigned char> loadFromMemoryRGBA32Ex(
        const unsigned char*, size_t, size_t&, size_t&, int, int, bool,
        Vector2i&, Vector2i&);
};
#endif

static std::vector<unsigned char> makeImage(FREE_IMAGE_FORMAT format, int w, int h, int bpp)
{
    std::unique_ptr<FIBITMAP, decltype(&FreeImage_Unload)> image(
        FreeImage_Allocate(w, h, bpp), FreeImage_Unload);
    assert(image);
    for (int y = 0; y < h; ++y)
    {
        BYTE* p = FreeImage_GetScanLine(image.get(), y);
        for (int x = 0; x < w; ++x, p += bpp / 8)
        {
            p[FI_RGBA_RED] = (x * 71 + y * 13) % 256;
            p[FI_RGBA_GREEN] = (x * 17 + y * 43) % 256;
            p[FI_RGBA_BLUE] = (x * 3 + y * 89) % 256;
            if (bpp == 32)
                p[FI_RGBA_ALPHA] = (x * 37 + y * 97 + 33) % 256;
        }
    }
    std::unique_ptr<FIMEMORY, decltype(&FreeImage_CloseMemory)> output(
        FreeImage_OpenMemory(), FreeImage_CloseMemory);
    assert(output && FreeImage_SaveToMemory(format, image.get(), output.get()));
    BYTE* data = nullptr;
    DWORD len = 0;
    assert(FreeImage_AcquireMemory(output.get(), &data, &len));
    return std::vector<unsigned char>(data, data + len);
}

int main()
{
    FreeImage_Initialise();
    for (auto format : {FIF_PNG, FIF_BMP, FIF_JPEG})
    {
        for (int bpp : {24, 32})
        {
            if (format == FIF_JPEG && bpp == 32)
                continue;
            // Odd widths detect row-stride issues; asymmetry detects flips.
            const auto bytes = makeImage(format, 13, 7, bpp);
            size_t w = 0, h = 0;
            auto decoded = ImageIO::loadFromMemoryRGBA32(bytes.data(), bytes.size(), w, h);
            assert(w == 13 && h == 7 && decoded.size() == w * h * 4);
            if (format == FIF_PNG || format == FIF_BMP)
            {
                for (size_t y = 0; y < h; ++y)
                    for (size_t x = 0; x < w; ++x)
                    {
                        const auto* p = decoded.data() + (y * w + x) * 4;
                        assert(p[0] == (x * 71 + y * 13) % 256);
                        assert(p[1] == (x * 17 + y * 43) % 256);
                        assert(p[2] == (x * 3 + y * 89) % 256);
                        // PNG preserves alpha; BMP's alpha handling is codec-dependent.
                        if (format == FIF_PNG && bpp == 32)
                            assert(p[3] == (x * 37 + y * 97 + 33) % 256);
                        if (bpp == 24)
                            assert(p[3] == 255);
                    }
            }
#ifdef ESX_COMPARE_BASELINE
            size_t oldW, oldH;
            assert(decoded == BaselineImageIO::loadFromMemoryRGBA32(
                bytes.data(), bytes.size(), oldW, oldH));
            assert(w == oldW && h == oldH);
#endif
            for (bool cover : {false, true})
            {
                Vector2i base, packed;
                auto resized = ImageIO::loadFromMemoryRGBA32Ex(bytes.data(), bytes.size(),
                    w, h, 5, 4, cover, base, packed);
                assert(base == Vector2i(13, 7));
                assert(packed == (cover ? Vector2i(7, 4) : Vector2i(5, 2)));
                assert(w == static_cast<size_t>(packed.x()) &&
                    h == static_cast<size_t>(packed.y()) && resized.size() == w * h * 4);
#ifdef ESX_COMPARE_BASELINE
                Vector2i oldBase, oldPacked;
                assert(resized == BaselineImageIO::loadFromMemoryRGBA32Ex(
                    bytes.data(), bytes.size(), oldW, oldH, 5, 4, cover, oldBase, oldPacked));
                assert(oldBase == base && oldPacked == packed && oldW == w && oldH == h);
#endif
            }
        }
    }

    size_t w = 99, h = 99;
    const unsigned char invalid[] = {0x12, 0x34, 0x56};
    assert(ImageIO::loadFromMemoryRGBA32(invalid, sizeof(invalid), w, h).empty());
    assert(w == 0 && h == 0);
    assert(ImageIO::loadFromMemoryRGBA32(nullptr, 0, w, h).empty());

#ifdef ESX_COMPARE_BASELINE
    // Not a frontend benchmark: identical source BMP loads, no disk I/O.
    const auto large = makeImage(FIF_BMP, 1920, 1080, 24);
    auto measure = [&](bool old) {
        const auto start = std::chrono::steady_clock::now();
        for (int i = 0; i < 40; ++i)
        {
            auto result = old ? BaselineImageIO::loadFromMemoryRGBA32(
                large.data(), large.size(), w, h) : ImageIO::loadFromMemoryRGBA32(
                large.data(), large.size(), w, h);
            assert(result.size() == 1920u * 1080u * 4u);
        }
        return std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now() - start).count();
    };
    std::cout << "40 x 1080p BMP, baseline/new (ms): " << measure(true)
              << " / " << measure(false) << '\n';
#endif
    FreeImage_DeInitialise();
    std::cout << "ImageIO pixel/size/alpha/order checks passed\n";
}
