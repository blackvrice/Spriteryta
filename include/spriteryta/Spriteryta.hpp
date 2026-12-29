#pragma once
// Spriteryta 코어 전체. 파일 · JSON · 이미지는 io/*.hpp (Spriteryta::IO), 다른 SDK 연동은 adapters/*.hpp 를 따로 포함한다.

#include <spriteryta/animation/SpriteAnimationPlayer.hpp>
#include <spriteryta/animation/SpriteClip.hpp>
#include <spriteryta/atlas/AtlasBuilder.hpp>
#include <spriteryta/atlas/AtlasValidator.hpp>
#include <spriteryta/atlas/TextureAtlas.hpp>
#include <spriteryta/core/Base.hpp>
#include <spriteryta/core/Pixels.hpp>
#include <spriteryta/core/VersionInfo.hpp>
#include <spriteryta/direction/Direction.hpp>
#include <spriteryta/packing/Packer.hpp>
#include <spriteryta/runtime/DrawData.hpp>
#include <spriteryta/runtime/NineSlice.hpp>
#include <spriteryta/serialization/Binary.hpp>
#include <spriteryta/sheet/SpriteSheet.hpp>
#include <spriteryta/sprite/SpriteCollection.hpp>
#include <spriteryta/sprite/SpriteTypes.hpp>
#include <spriteryta/sprite/Trim.hpp>
