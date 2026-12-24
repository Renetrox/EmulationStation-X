// Exercise the real TextureLoader with an isolated TextureData test double.
// No SDL, GL context, or real image decoder is required for this queue test.
#include "resources/TextureDataManager.h"
#include "resources/TextureData.h"
#include <atomic>
#include <cassert>
#include <chrono>
#include <condition_variable>
#include <iostream>
#include <map>

namespace
{
    std::mutex gate;
    std::condition_variable progress;
    TextureData* blocked = nullptr;
    bool unblock = false;
    std::map<TextureData*, int> loads;
    std::atomic<int> dimensionReads(0);

    bool waitForLoads(TextureData* texture)
    {
        std::unique_lock<std::mutex> lock(gate);
        return progress.wait_for(lock, std::chrono::seconds(3),
            [=] { return loads[texture] > 0; });
    }
}

// Test double for the decode/upload layer; production TextureLoader is linked
// directly from TextureDataManager.cpp.
TextureData::TextureData(bool tile) : mTile(tile), mTextureID(0),
    mDataRGBA(nullptr), mWidth(tile ? 17 : 0), mHeight(tile ? 11 : 0),
    mSourceWidth(0), mSourceHeight(0), mScalable(false),
    mPendingRasterization(false), mReloadable(false), mBaseSize(0, 0),
    mPackedSize(0, 0) {}
TextureData::~TextureData() {}
bool TextureData::isLoaded()
{
    std::lock_guard<std::mutex> lock(mMutex);
    return mTextureID != 0;
}
bool TextureData::load()
{
    {
        std::unique_lock<std::mutex> lock(gate);
        ++loads[this];
        progress.notify_all();
        if (this == blocked)
            progress.wait(lock, [] { return unblock; });
    }
    std::lock_guard<std::mutex> lock(mMutex);
    mTextureID = 1;
    return true;
}
size_t TextureData::getKnownSizeBytes() { return mWidth * mHeight * 4; }
size_t TextureData::width() { ++dimensionReads; return mWidth; }
size_t TextureData::height() { ++dimensionReads; return mHeight; }

int main()
{
    // Stop immediately after starting the worker, repeatedly. The previous
    // unconditional wait could miss the stop notification.
    for (int i = 0; i < 200; ++i)
    {
        TextureLoader loader;
    }

    const auto first = std::make_shared<TextureData>(false);
    const auto canceled = std::make_shared<TextureData>(true);
    const auto unknown = std::make_shared<TextureData>(false);
    const auto wanted = std::make_shared<TextureData>(true);
    blocked = first.get();
    {
        TextureLoader loader;
        loader.load(first);
        assert(waitForLoads(first.get()));
        loader.load(canceled);
        loader.load(unknown);
        loader.load(wanted);
        loader.load(wanted);  // a duplicated queued request remains single
        assert(loader.getQueueSize() == 2 * 17 * 11 * 4);
        assert(dimensionReads == 0);
        loader.remove(canceled);
        assert(loader.getQueueSize() == 17 * 11 * 4);
        {
            std::lock_guard<std::mutex> lock(gate);
            unblock = true;
        }
        progress.notify_all();
        assert(waitForLoads(wanted.get()));
        assert(waitForLoads(unknown.get()));
    }
    assert(loads[first.get()] == 1 && loads[wanted.get()] == 1 &&
        loads[unknown.get()] == 1 && loads[canceled.get()] == 0);
    std::cout << "TextureLoader start/stop, deduplication, cancellation, size checks passed\n";
}
