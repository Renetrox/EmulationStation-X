#include "ImageIO.h"

#include "Log.h"
#include <FreeImage.h>
#include <algorithm>
#include <limits>
#include <memory>
#include <string.h>

namespace
{
	// Write directly into the returned vector. Preserve FreeImage's scanline
	// order (bottom-up) and straight alpha, without a second pixel buffer.
	bool copyBitmapRGBA(FIBITMAP* bitmap, size_t width, size_t height,
		std::vector<unsigned char>& pixels)
	{
		if (!bitmap || FreeImage_GetImageType(bitmap) != FIT_BITMAP ||
			FreeImage_GetBPP(bitmap) != 32 || !width || !height ||
			width > pixels.max_size() / 4 / height)
			return false;

		pixels.resize(width * height * 4);
		for (size_t y = 0; y < height; ++y)
		{
			const BYTE* src = FreeImage_GetScanLine(bitmap, static_cast<int>(y));
			if (!src)
			{
				pixels.clear();
				return false;
			}
			unsigned char* dst = pixels.data() + y * width * 4;
			for (size_t x = 0; x < width; ++x, src += 4, dst += 4)
			{
				dst[0] = src[FI_RGBA_RED];
				dst[1] = src[FI_RGBA_GREEN];
				dst[2] = src[FI_RGBA_BLUE];
				dst[3] = src[FI_RGBA_ALPHA];
			}
		}
		return true;
	}
}

std::vector<unsigned char> ImageIO::loadFromMemoryRGBA32(const unsigned char* data,
	const size_t size, size_t& width, size_t& height)
{
	Vector2i baseSize, packedSize;
	return loadFromMemoryRGBA32Ex(data, size, width, height, 0, 0, false,
		baseSize, packedSize);
}

Vector2i ImageIO::adjustPictureSize(Vector2i imageSize, Vector2i maxSize, bool externalZoom)
{
	if (imageSize.x() <= 0 || imageSize.y() <= 0 ||
		maxSize.x() <= 0 || maxSize.y() <= 0)
	{
		return imageSize;
	}

	double scaleX = (double)maxSize.x() / (double)imageSize.x();
	double scaleY = (double)maxSize.y() / (double)imageSize.y();

	// contain uses the smaller scale.
	// cover/externalZoom uses the larger scale so the image fills the box.
	double scale = externalZoom ? std::max(scaleX, scaleY) : std::min(scaleX, scaleY);

	// OptimizeVRAM should never upscale small images.
	if (scale >= 1.0)
		return imageSize;

	int targetW = (int)((double)imageSize.x() * scale);
	int targetH = (int)((double)imageSize.y() * scale);

	if (targetW < 1)
		targetW = 1;
	if (targetH < 1)
		targetH = 1;

	return Vector2i(targetW, targetH);
}

std::vector<unsigned char> ImageIO::loadFromMemoryRGBA32Ex(
	const unsigned char* data,
	const size_t size,
	size_t& width,
	size_t& height,
	int maxWidth,
	int maxHeight,
	bool externalZoom,
	Vector2i& baseSize,
	Vector2i& packedSize)
{
	std::vector<unsigned char> rawData;

	width = 0;
	height = 0;
	baseSize = Vector2i::Zero();
	packedSize = Vector2i::Zero();

	if (!data || !size || size > (std::numeric_limits<DWORD>::max)())
		return rawData;

	std::unique_ptr<FIMEMORY, decltype(&FreeImage_CloseMemory)> memory(
		FreeImage_OpenMemory(const_cast<BYTE*>(data), static_cast<DWORD>(size)),
		FreeImage_CloseMemory);
	if (!memory)
		return rawData;

	const FREE_IMAGE_FORMAT format = FreeImage_GetFileTypeFromMemory(memory.get());
	if (format == FIF_UNKNOWN || !FreeImage_FIFSupportsReading(format))
	{
		LOG(LogError) << "Error - File type " << (format == FIF_UNKNOWN ? "unknown" : "unsupported") << "!";
		return rawData;
	}

	std::unique_ptr<FIBITMAP, decltype(&FreeImage_Unload)> bitmap(
		FreeImage_LoadFromMemory(format, memory.get()), FreeImage_Unload);
	if (!bitmap)
	{
		LOG(LogError) << "Error - Failed to load image from memory!";
		return rawData;
	}

	if (FreeImage_GetImageType(bitmap.get()) != FIT_BITMAP ||
		FreeImage_GetBPP(bitmap.get()) != 32)
	{
		FIBITMAP* converted = FreeImage_ConvertTo32Bits(bitmap.get());
		if (!converted)
			return rawData;
		bitmap.reset(converted);
	}

	const size_t sourceWidth = FreeImage_GetWidth(bitmap.get());
	const size_t sourceHeight = FreeImage_GetHeight(bitmap.get());
	if (!sourceWidth || !sourceHeight ||
		sourceWidth > static_cast<size_t>((std::numeric_limits<int>::max)()) ||
		sourceHeight > static_cast<size_t>((std::numeric_limits<int>::max)()))
		return rawData;

	baseSize = Vector2i(static_cast<int>(sourceWidth), static_cast<int>(sourceHeight));

	if (maxWidth > 1 && maxHeight > 1 &&
		(baseSize.x() > maxWidth || baseSize.y() > maxHeight))
	{
		const Vector2i newSize = adjustPictureSize(baseSize,
			Vector2i(maxWidth, maxHeight), externalZoom);
		if (newSize.x() > 0 && newSize.y() > 0 && newSize != baseSize)
		{
			FIBITMAP* resized = FreeImage_Rescale(bitmap.get(), newSize.x(),
				newSize.y(), FILTER_BOX);
			if (resized)
			{
				bitmap.reset(resized);
				packedSize = Vector2i(FreeImage_GetWidth(bitmap.get()),
					FreeImage_GetHeight(bitmap.get()));
			}
		}
	}

	const size_t resultWidth = FreeImage_GetWidth(bitmap.get());
	const size_t resultHeight = FreeImage_GetHeight(bitmap.get());
	if (!copyBitmapRGBA(bitmap.get(), resultWidth, resultHeight, rawData))
		return rawData;

	width = resultWidth;
	height = resultHeight;

	return rawData;
}

void ImageIO::flipPixelsVert(unsigned char* imagePx, const size_t& width, const size_t& height)
{
	unsigned int temp;
	unsigned int* arr = (unsigned int*)imagePx;
	for(size_t y = 0; y < height / 2; y++)
	{
		for(size_t x = 0; x < width; x++)
		{
			temp = arr[x + (y * width)];
			arr[x + (y * width)] = arr[x + (height * width) - ((y + 1) * width)];
			arr[x + (height * width) - ((y + 1) * width)] = temp;
		}
	}
}
