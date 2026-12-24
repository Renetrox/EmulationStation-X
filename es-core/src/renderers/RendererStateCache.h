#pragma once
#ifndef ES_CORE_RENDERER_STATE_CACHE_H
#define ES_CORE_RENDERER_STATE_CACHE_H

#include "math/Transform4x4f.h"

#include <cstdlib>
#include <cstring>
#include <utility>

namespace Renderer
{
	// The GL21 and GLES20 backends own their context and all drawing state.
	// Cache only values that they set themselves; never reorder draws.
	class StateCache
	{
	public:
		static bool enabledFromEnvironment()
		{
			const char* disabled = std::getenv("ESX_DISABLE_RENDER_STATE_CACHE");
			return !disabled || std::strcmp(disabled, "1") != 0;
		}

		void reset(bool enabled)
		{
			mEnabled = enabled;
			mTexture.valid = mBlend.valid = false;
			mProjection.valid = mModel.valid = false;
			mVertexLayoutValid = false;
		}

		bool enabled() const { return mEnabled; }

		bool textureChanged(unsigned int name)
		{
			return update(mTexture, name);
		}

		void textureDeleted(unsigned int name)
		{
			// GL unbinds a deleted bound texture. The same name can be reused.
			if (mTexture.valid && mTexture.value == name)
				mTexture.valid = false;
		}

		bool blendChanged(unsigned int src, unsigned int dst)
		{
			return update(mBlend, std::make_pair(src, dst));
		}

		bool projectionChanged(const Transform4x4f& value)
		{
			return updateMatrix(mProjection, value);
		}

		bool modelChanged(const Transform4x4f& value)
		{
			return updateMatrix(mModel, value);
		}

		bool vertexLayoutChanged()
		{
			if (mEnabled && mVertexLayoutValid)
				return false;
			mVertexLayoutValid = mEnabled;
			return true;
		}

	private:
		template<typename T>
		struct Value
		{
			T value{};
			bool valid = false;
		};

		struct Matrix
		{
			Transform4x4f value = Transform4x4f::Identity();
			bool valid = false;
		};

		template<typename T>
		bool update(Value<T>& entry, const T& value)
		{
			if (!mEnabled)
				return true;
			if (entry.valid && entry.value == value)
				return false;
			entry.value = value;
			entry.valid = true;
			return true;
		}

		bool updateMatrix(Matrix& entry, const Transform4x4f& value)
		{
			if (!mEnabled)
				return true;
			// Compare the actual rows, not object storage or an epsilon.
			const auto& old = entry.value;
			if (entry.valid && old.r0() == value.r0() && old.r1() == value.r1() &&
				old.r2() == value.r2() && old.r3() == value.r3())
				return false;
			entry.value = value;
			entry.valid = true;
			return true;
		}

		bool mEnabled = false;
		bool mVertexLayoutValid = false;
		Value<unsigned int> mTexture;
		Value<std::pair<unsigned int, unsigned int>> mBlend;
		Matrix mProjection;
		Matrix mModel;
	};
}

#endif // ES_CORE_RENDERER_STATE_CACHE_H
