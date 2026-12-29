#include "EffectLayers.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <numbers>
#include <string>

#include "DirectXTex/d3dx12.h"
#include "base/Camera.h"
#include "base/DirectXCommon.h"
#include "base/Logger.h"
#include "base/RenderTexture.h"
#include "graphics/RenderFormats.h"
#include "graphics/deferred/GBuffer.h"
#include "graphics/view/RenderView.h"
#include "manager/system/SrvManager.h"
#include "math/Vector4.h"
#include "manager/scene/CameraManager.h"

namespace
{
using KCE::Vector2;
using KCE::Vector3;

constexpr wchar_t kVertexShaderPath[] = L"application/Resources/shaders/EffectLayers.VS.hlsl";
constexpr wchar_t kPixelShaderPath[] = L"application/Resources/shaders/EffectLayers.PS.hlsl";
constexpr KCE::Vector4 kClearColor = { 0.0f, 0.0f, 0.0f, 1.0f };
constexpr float kTwoPi = std::numbers::pi_v<float> * 2.0f;
constexpr float kEpsilon = 1e-4f;
constexpr Vector3 kUp = { 0.0f, 1.0f, 0.0f };

// 色。1 を大きく超えると白く飛んで形が消えるので、強いのは芯だけにする
constexpr Vector3 kCyan = { 0.10f, 1.25f, 1.75f };
constexpr Vector3 kSmokeCyan = { 0.03f, 0.10f, 0.15f };
constexpr Vector3 kSmokeViolet = { 0.055f, 0.020f, 0.120f };
constexpr Vector3 kMagenta = { 1.7f, 0.18f, 1.3f };

// 当たった瞬間: 斬り口の長さ（m）と細さ、秒。軽い段 → 締め
constexpr float kCutLength[2] = { 1.0f, 2.1f };
constexpr float kCutRatio = 0.40f;
constexpr float kCutSec[2] = { 0.16f, 0.30f };
constexpr float kFlashSize[2] = { 0.30f, 0.62f };
constexpr float kFlashSec = 0.09f;
constexpr float kHitShards[2] = { 5.0f, 22.0f };
constexpr float kHitMotes[2] = { 5.0f, 22.0f };
constexpr float kHitSmoke[2] = { 1.0f, 7.0f };
// これより重い斬りだけ、床の跡とゆがみを足す
constexpr float kHeavyWeight = 0.6f;
constexpr float kFloorY = 0.045f;
// 体に埋もれないよう、カメラ側へずらす距離（m）
constexpr float kLift = 0.55f;

// 床の石と土ぼこり
constexpr Vector3 kStone = { 0.30f, 0.27f, 0.36f };
constexpr Vector3 kDust = { 0.27f, 0.26f, 0.33f };
// 金はパリィだけ、若草はお供だけの色
constexpr Vector3 kGold = { 1.70f, 1.05f, 0.28f };
constexpr Vector3 kLeaf = { 0.55f, 1.55f, 0.75f };
// 細長い傷の細さ
constexpr float kScarRatio = 0.13f;

// 敵の叩きつけ。数は半径 1m あたり
constexpr float kSlamDustPerMeter = 5.0f;
constexpr float kSlamStonesPerMeter = 6.0f;
constexpr int kSlamMaxDust = 26;
constexpr int kSlamMaxStones = 34;

// 抜刀突進
constexpr int kDashMotes = 34;
constexpr int kDashSmoke = 9;
constexpr float kDashCutSec = 0.34f;

// 必殺技の締め
constexpr float kUltimateScar = 5.2f;
constexpr float kUltimateShock = 8.5f;
constexpr int kUltimateSmoke = 30;
constexpr int kUltimateDebris = 60;
constexpr int kUltimateMotes = 90;
// 裂け目に沿って噴き出す所の数
constexpr int kUltimateVents = 5;

// 合体攻撃
constexpr float kUnionScar = 3.4f;
constexpr float kUnionShock = 6.0f;
constexpr int kUnionMotes = 110;

// パリィと回避
constexpr float kParryShock = 5.5f;
constexpr int kParryMotes = 46;
constexpr int kParryDust = 10;
constexpr int kDodgeMotes = 30;
constexpr int kDodgeSmoke = 6;

// 撃破
constexpr float kDeathSec = 0.27f;
constexpr int kGatherMotes = 26;
constexpr float kGatherSec = 0.24f;
constexpr int kDeathBigShards = 7;
constexpr int kDeathMidShards = 18;
constexpr int kDeathSmallShards = 34;
constexpr int kDeathSmoke = 13;
constexpr int kDeathMotes = 30;

// --- 重なりの決まり ---
// 強い演出の下になった時の濃さ。まわりを埋める層は大きく引く
// 回避の後に自機の周りを空ける半径（m）と、そこに残す濃さ
constexpr float kClearRadius = 1.8f;
constexpr float kClearWeak = 0.2f;
constexpr float kWeakFiller = 0.22f;
constexpr float kWeakCore = 0.45f;
// 範囲の外へ、ここまでの割合で元の濃さに戻す
constexpr float kFocusEdge = 1.4f;
// 覚えていた場所が切れる時に、元の濃さへ戻す秒
constexpr float kFocusReleaseSec = 0.2f;
constexpr float kCounterHitSec = 0.1f;
constexpr float kUltimateFocusSec = 1.6f;
constexpr float kUltimateFocusRadius = 12.0f;
constexpr float kUnionFocusSec = 0.9f;
constexpr float kUnionFocusRadius = 7.0f;
// 床の跡は、この数まで。超えたら古いものから、この秒で消す
constexpr int kMaxGround = 4;
constexpr float kGroundQuitSec = 0.3f;
// 新しい跡がこの割合の距離まで重なった古い跡も消す
constexpr float kGroundCover = 0.7f;

struct Constants
{
	KCE::Matrix4x4 viewProjection;
	float depthA;
	float depthB;
	Vector2 invSize;
};
constexpr size_t kConstantAlign = 256;
constexpr size_t kConstantBytes = (sizeof(Constants) + kConstantAlign - 1) / kConstantAlign * kConstantAlign;

enum RootParam
{
	kRootConstants,
	kRootFrame,
	kRootDepth,
	kRootCount,
};

float Lerp(float a, float b, float t)
{
	return a + (b - a) * t;
}

float Pick(const float (&range)[2], float weight)
{
	return Lerp(range[0], range[1], weight);
}

float Dot(const Vector3& a, const Vector3& b)
{
	return a.x * b.x + a.y * b.y + a.z * b.z;
}

Vector3 Cross(const Vector3& a, const Vector3& b)
{
	return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x };
}

Vector3 Unit(const Vector3& v)
{
	return v / (std::max)(std::sqrt(Dot(v, v)), kEpsilon);
}

/** @brief axis（単位）のまわりに回す */
Vector3 Rotate(const Vector3& v, const Vector3& axis, float radians)
{
	const float c = std::cos(radians);
	return v * c + Cross(axis, v) * std::sin(radians) + axis * (Dot(axis, v) * (1.0f - c));
}
} // namespace

// ------------------------------------------------------------
// 状態
// ------------------------------------------------------------
EffectLayers& EffectLayers::GetInstance()
{
	static EffectLayers instance;
	return instance;
}

void EffectLayers::SetEnabled(bool enabled)
{
	enabled_ = enabled;
	Clear();
}

float EffectLayers::GetDeathSec(float original) const
{
	return enabled_ ? (std::min)(original, kDeathSec) : original;
}

void EffectLayers::Clear()
{
	for (Item& item : items_)
	{
		item.active = false;
	}
	hasArc_ = false;
	focuses_ = {};
	counterHit_ = 0.0f;
	clearAmount_ = 0.0f;
}

void EffectLayers::Hold(const Vector3& center, float radius, Tier tier, float sec)
{
	if (tier == Tier::Counter)
	{
		counterHit_ = kCounterHitSec;
	}
	Focus* slot = &focuses_[0];
	for (Focus& focus : focuses_)
	{
		if (focus.left < slot->left)
		{
			slot = &focus;
		}
	}
	*slot = { center, radius, tier, sec };
}

float EffectLayers::GetStrength(const Vector3& position, Tier tier, bool filler) const
{
	float strength = 1.0f;
	for (const Focus& focus : focuses_)
	{
		// 芯まで引くのは予告の段（敵の攻撃）だけ。反撃に続けて出す斬りの手応えは残す
		if (!enabled_ || focus.left <= 0.0f || focus.tier <= tier || (!filler && tier != Tier::Warning))
		{
			continue;
		}
		const float x = position.x - focus.center.x;
		const float z = position.z - focus.center.z;
		const float outside = std::clamp((std::sqrt(x * x + z * z) / focus.radius - 1.0f) / (kFocusEdge - 1.0f), 0.0f, 1.0f);
		const float inside = (1.0f - outside) * (std::min)(focus.left / kFocusReleaseSec, 1.0f);
		strength = (std::min)(strength, Lerp(1.0f, filler ? kWeakFiller : kWeakCore, inside));
	}
	return strength;
}

float EffectLayers::GetClear(const Vector3& position) const
{
	const float x = position.x - clearFeet_.x;
	const float z = position.z - clearFeet_.z;
	const float outside = std::clamp((std::sqrt(x * x + z * z) - kClearRadius) / kClearRadius, 0.0f, 1.0f);
	return 1.0f - (1.0f - kClearWeak) * clearAmount_ * (1.0f - outside);
}

float EffectLayers::GetItemStrength(const Item& item) const
{
	const bool filler = item.kind == Kind::Smoke || item.kind == Kind::Shard || item.kind == Kind::Ground || item.kind == Kind::Mote;
	return (std::min)(item.dim, GetStrength(item.position, item.tier, filler));
}

void EffectLayers::LimitGround(const Item& latest)
{
	int count = 0;
	Item* oldest = nullptr;
	for (Item& item : items_)
	{
		if (!item.active || item.kind != Kind::Ground || item.quit >= 0.0f || &item == &latest)
		{
			continue;
		}
		const float x = item.position.x - latest.position.x;
		const float z = item.position.z - latest.position.z;
		const float cover = (std::min)(item.sizeTo, latest.sizeTo) * kGroundCover;
		// 同時に出した跡（十字の裂け目など）は、重なっていても残す
		if (item.age > kGroundQuitSec && x * x + z * z < cover * cover)
		{
			item.quit = 0.0f;
			continue;
		}
		++count;
		if (!oldest || item.age > oldest->age)
		{
			oldest = &item;
		}
	}
	if (count >= kMaxGround && oldest)
	{
		oldest->quit = 0.0f;
	}
}

void EffectLayers::SetArc(const Arc& arc)
{
	arc_ = arc;
	hasArc_ = true;
}

EffectLayers::Item& EffectLayers::Add(const Item& item)
{
	Item* slot = &items_[0];
	for (Item& candidate : items_)
	{
		if (!candidate.active)
		{
			slot = &candidate;
			break;
		}
		if (candidate.age > slot->age)
		{
			slot = &candidate;
		}
	}
	*slot = item;
	slot->seed = Random(0.0f, 1.0f);
	slot->active = true;
	slot->tier = tier_;
	if (slot->kind == Kind::Ground)
	{
		LimitGround(*slot);
	}
	return *slot;
}

float EffectLayers::Random(float low, float high)
{
	seed_ = seed_ * 1664525u + 1013904223u;
	return Lerp(low, high, static_cast<float>(seed_ >> 8) / 16777215.0f);
}

Vector3 EffectLayers::RandomDirection()
{
	return Unit({ Random(-1.0f, 1.0f), Random(-1.0f, 1.0f), Random(-1.0f, 1.0f) });
}

void EffectLayers::PlayHit(const Vector3& position, const Vector3& push, const Vector3& slash, float weight, float scale)
{
	tier_ = counterHit_ > 0.0f ? Tier::Counter : Tier::Hit;
	counterHit_ = 0.0f;
	const Vector3 way = Unit(slash);
	const bool heavy = weight >= kHeavyWeight;
	// 芯。2〜3コマだけ
	Item flash;
	flash.kind = Kind::Flash;
	flash.position = position;
	flash.axis = way;
	flash.color = kCyan;
	flash.sizeFrom = Pick(kFlashSize, weight) * scale;
	flash.lift = kLift * scale;
	flash.sizeTo = flash.sizeFrom * 1.5f;
	flash.life = kFlashSec;
	Add(flash);
	// 斬り口。少し遅れて縁が欠けながら消える
	Item cut;
	cut.kind = Kind::Cut;
	cut.position = position;
	cut.axis = way;
	cut.color = kCyan;
	cut.sizeFrom = Pick(kCutLength, weight) * scale;
	cut.lift = kLift * scale;
	cut.sizeTo = cut.sizeFrom * 1.15f;
	cut.ratio = kCutRatio;
	cut.life = Pick(kCutSec, weight);
	Add(cut);

	// 破片。刃の抜けた向きへ扇形に飛ぶ
	const int shards = static_cast<int>(Pick(kHitShards, weight));
	for (int i = 0; i < shards; ++i)
	{
		Item shard;
		shard.kind = Kind::Shard;
		shard.position = position + RandomDirection() * 0.12f;
		shard.velocity = (way * Random(0.5f, 1.4f) + push * Random(0.2f, 1.0f) + kUp * Random(0.0f, 0.7f) + RandomDirection() * 0.35f) * (Random(2.5f, 7.5f) * Lerp(0.7f, 1.0f, weight));
		shard.axis = RandomDirection();
		shard.color = { 0.42f, 0.12f, 0.62f };
		// 大きいのは少しだけ。大きさに差を付けると、砕けた物に見える
		const float roll = Random(0.0f, 1.0f);
		shard.sizeFrom = (roll > 0.85f ? Random(0.10f, 0.16f) : Random(0.025f, 0.07f)) * Lerp(0.8f, 1.0f, weight) * scale;
		shard.spin = Random(-16.0f, 16.0f);
		shard.gravity = 13.0f;
		shard.drag = 1.4f;
		shard.life = Random(0.35f, 0.8f);
		Add(shard);
	}
	// 細かい光の粒。速さに合わせて伸びる
	const int motes = static_cast<int>(Pick(kHitMotes, weight));
	for (int i = 0; i < motes; ++i)
	{
		Item mote;
		mote.kind = Kind::Mote;
		mote.position = position;
		mote.velocity = (way * Random(0.4f, 1.5f) + RandomDirection() * 0.6f) * Random(3.0f, 12.0f);
		mote.color = i % 5 == 0 ? kMagenta : kCyan;
		mote.sizeFrom = Random(0.012f, 0.036f);
		mote.gravity = 6.0f;
		mote.drag = 5.0f;
		mote.life = Random(0.18f, 0.5f);
		Add(mote);
	}
	// もや。最後まで残って、重さを出す
	const int smokes = static_cast<int>(Pick(kHitSmoke, weight));
	for (int i = 0; i < smokes; ++i)
	{
		Item smoke;
		smoke.kind = Kind::Smoke;
		smoke.position = position + way * Random(-0.4f, 0.9f) * weight + RandomDirection() * 0.15f;
		smoke.velocity = way * Random(0.8f, 3.2f) + push * Random(0.2f, 1.4f) + kUp * Random(0.1f, 0.7f);
		smoke.color = i % 3 == 0 ? kSmokeViolet : kSmokeCyan;
		smoke.sizeFrom = Random(0.16f, 0.28f) * scale;
		smoke.sizeTo = smoke.sizeFrom * Random(2.2f, 3.2f) * Lerp(0.7f, 1.0f, weight);
		smoke.spin = Random(-0.9f, 0.9f);
		smoke.drag = 3.4f;
		smoke.gravity = -0.5f;
		smoke.age = -Random(0.0f, 0.04f);
		smoke.life = Random(0.35f, 0.75f);
		Add(smoke);
	}
	if (!heavy)
	{
		return;
	}
	Item shock;
	shock.kind = Kind::Shock;
	shock.position = position;
	shock.color = kCyan;
	shock.sizeFrom = 0.3f;
	shock.sizeTo = 2.6f * scale;
	shock.life = 0.28f;
	Add(shock);
	// 床の裂け目。刃の通った向きへ
	Item ground;
	ground.kind = Kind::Ground;
	ground.position = { position.x, kFloorY, position.z };
	ground.axis = Unit(Vector3{ way.x, 0.0f, way.z } + push * 0.3f);
	ground.color = kCyan;
	ground.sizeFrom = ground.sizeTo = 1.9f * scale;
	ground.ratio = 0.42f;
	ground.life = 1.5f;
	Add(ground);
	// 床を這う土ぼこり
	for (int i = 0; i < 8; ++i)
	{
		const float angle = kTwoPi * (static_cast<float>(i) + Random(0.0f, 0.7f)) / 8.0f;
		Item dust;
		dust.kind = Kind::Smoke;
		dust.position = { position.x + std::cos(angle) * 0.4f, 0.22f, position.z + std::sin(angle) * 0.4f };
		dust.velocity = Vector3{ std::cos(angle), 0.08f, std::sin(angle) } * Random(2.4f, 4.4f);
		dust.color = kDust;
		dust.sizeFrom = 0.18f;
		dust.sizeTo = Random(0.5f, 0.8f);
		dust.spin = Random(-0.8f, 0.8f);
		dust.drag = 4.2f;
		dust.age = -0.02f;
		dust.life = Random(0.5f, 0.85f);
		Add(dust);
	}
}

void EffectLayers::PlayGather(const Vector3& position, const Vector3& color)
{
	tier_ = Tier::Hit;
	for (int i = 0; enabled_ && i < kGatherMotes; ++i)
	{
		const Vector3 way = RandomDirection();
		const float distance = Random(0.9f, 1.7f);
		Item mote;
		mote.kind = Kind::Mote;
		mote.position = position + way * distance;
		mote.age = -Random(0.0f, kGatherSec * 0.4f);
		mote.life = kGatherSec + mote.age;
		mote.velocity = way * (-distance / mote.life);
		mote.color = i % 3 == 0 ? kCyan : color * 1.8f;
		mote.sizeFrom = Random(0.015f, 0.04f);
		Add(mote);
	}
}

void EffectLayers::PlayDeath(const Vector3& position, const Vector3& color, float scale)
{
	tier_ = Tier::Hit;
	// 大きい体ほど遠くへ飛ばす。重く見えるように、速さは大きさほど上げない
	const float fast = std::sqrt(scale);
	Item flash;
	flash.kind = Kind::Flash;
	flash.position = position;
	flash.axis = Unit({ 0.35f, 1.0f, 0.0f });
	flash.color = color * 1.6f;
	flash.sizeFrom = 0.85f * scale;
	flash.sizeTo = 1.3f * scale;
	flash.lift = kLift * scale;
	flash.life = 0.11f;
	Add(flash);
	Item shock;
	shock.kind = Kind::Shock;
	shock.position = position;
	shock.color = color * 1.5f;
	shock.sizeFrom = 0.4f;
	shock.sizeTo = 3.4f * scale;
	shock.life = 0.36f;
	Add(shock);
	Item ground;
	ground.kind = Kind::Ground;
	ground.position = { position.x, kFloorY, position.z };
	ground.axis = Unit({ Random(-1.0f, 1.0f), 0.0f, Random(-1.0f, 1.0f) });
	ground.color = color * 1.5f;
	ground.sizeFrom = 1.1f * scale;
	ground.sizeTo = 1.7f * scale;
	ground.life = 1.9f;
	Add(ground);

	// 破片は大・中・小。大きいほど遅く重い
	const int counts[3] = { kDeathBigShards, kDeathMidShards, kDeathSmallShards };
	constexpr float kSizeMin[3] = { 0.20f, 0.09f, 0.025f };
	constexpr float kSizeMax[3] = { 0.34f, 0.16f, 0.06f };
	constexpr float kSpeedMin[3] = { 2.0f, 3.0f, 4.5f };
	constexpr float kSpeedMax[3] = { 3.6f, 6.5f, 11.0f };
	for (int tier = 0; tier < 3; ++tier)
	{
		for (int i = 0; i < counts[tier]; ++i)
		{
			const Vector3 way = RandomDirection();
			Item shard;
			shard.kind = Kind::Shard;
			shard.position = position + way * (Random(0.1f, 0.45f) * scale);
			shard.velocity = (way + kUp * Random(0.2f, 0.9f)) * (Random(kSpeedMin[tier], kSpeedMax[tier]) * fast);
			shard.axis = RandomDirection();
			shard.color = color;
			shard.sizeFrom = Random(kSizeMin[tier], kSizeMax[tier]) * fast;
			shard.spin = Random(-9.0f, 9.0f) * static_cast<float>(tier + 1);
			shard.gravity = 14.0f;
			shard.drag = 1.2f;
			shard.life = Random(0.6f, 1.15f);
			Add(shard);
		}
	}
	// 黒いもやの塊。はじけた光のあとに膨らむ
	for (int i = 0; i < kDeathSmoke; ++i)
	{
		const Vector3 way = RandomDirection();
		Item smoke;
		smoke.kind = Kind::Smoke;
		smoke.position = position + way * (0.25f * scale);
		smoke.velocity = Vector3{ way.x, std::fabs(way.y) * 0.7f, way.z } * (Random(1.4f, 4.2f) * fast);
		smoke.color = i % 4 == 0 ? kSmokeCyan : color * 0.11f;
		smoke.sizeFrom = Random(0.24f, 0.42f) * scale;
		smoke.sizeTo = smoke.sizeFrom * Random(1.8f, 2.5f);
		smoke.spin = Random(-0.8f, 0.8f);
		smoke.drag = 3.6f;
		smoke.gravity = -0.7f;
		smoke.age = -Random(0.0f, 0.06f);
		smoke.life = Random(0.45f, 0.9f);
		Add(smoke);
	}
	// 余韻。浄化された粒が、ゆっくり空へ昇る
	for (int i = 0; i < kDeathMotes; ++i)
	{
		const float angle = Random(0.0f, kTwoPi);
		const float radius = Random(0.1f, 0.9f) * scale;
		Item mote;
		mote.kind = Kind::Mote;
		mote.position = position + Vector3{ std::cos(angle) * radius, Random(-0.6f, 0.5f), std::sin(angle) * radius };
		mote.velocity = { std::cos(angle) * Random(0.2f, 0.9f), Random(0.4f, 1.6f), std::sin(angle) * Random(0.2f, 0.9f) };
		mote.color = i % 4 == 0 ? color * 1.6f : kCyan;
		mote.sizeFrom = Random(0.014f, 0.034f);
		mote.gravity = -1.3f;
		mote.drag = 0.8f;
		mote.age = -Random(0.08f, 0.4f);
		mote.life = Random(0.7f, 1.3f);
		Add(mote);
	}
}

// ------------------------------------------------------------
// 部品
// ------------------------------------------------------------
void EffectLayers::AddShock(const Vector3& position, const Vector3& color, float sizeTo, float life)
{
	Item shock;
	shock.kind = Kind::Shock;
	shock.position = position;
	shock.color = color;
	shock.sizeFrom = sizeTo * 0.12f;
	shock.sizeTo = sizeTo;
	shock.life = life;
	Add(shock);
}

void EffectLayers::AddGround(const Vector3& position, const Vector3& axis, const Vector3& color, float size, float ratio, float life)
{
	Item ground;
	ground.kind = Kind::Ground;
	ground.position = { position.x, kFloorY, position.z };
	ground.axis = Unit({ axis.x, 0.0f, axis.z });
	ground.color = color;
	ground.sizeFrom = size * 0.7f;
	ground.sizeTo = size;
	ground.ratio = ratio;
	ground.life = life;
	Add(ground);
}

void EffectLayers::AddDustRing(const Vector3& center, float reach, int count, const Vector3& color)
{
	constexpr float kDrag = 4.0f;
	for (int i = 0; i < count; ++i)
	{
		const float angle = kTwoPi * (static_cast<float>(i) + Random(0.0f, 0.8f)) / static_cast<float>(count);
		const float start = Random(0.25f, 0.5f);
		Item dust;
		dust.kind = Kind::Smoke;
		dust.position = { center.x + std::cos(angle) * reach * start, 0.25f, center.z + std::sin(angle) * reach * start };
		// 抵抗で止まるまでに進む距離が、残りの距離になる速さ
		dust.velocity = Vector3{ std::cos(angle), Random(0.05f, 0.25f), std::sin(angle) } * (reach * (0.9f - start) * kDrag * Random(0.7f, 1.0f));
		dust.color = color;
		dust.sizeFrom = 0.10f * reach + 0.06f;
		dust.sizeTo = (std::min)(0.24f * reach + 0.2f, 1.3f) * Random(0.7f, 1.1f);
		dust.spin = Random(-0.8f, 0.8f);
		dust.drag = kDrag;
		dust.gravity = -0.25f;
		dust.life = Random(0.6f, 1.1f);
		Add(dust);
	}
}

void EffectLayers::AddPlume(const Vector3& position, float radius, float speed, float size, int count, const Vector3& color, const Vector3& accent)
{
	for (int i = 0; i < count; ++i)
	{
		const Vector3 way = RandomDirection();
		Item smoke;
		smoke.kind = Kind::Smoke;
		smoke.position = position + way * (radius * Random(0.2f, 1.0f));
		smoke.position.y = (std::max)(smoke.position.y, 0.2f);
		smoke.velocity = (Vector3{ way.x, 0.0f, way.z } * 0.7f + kUp * Random(0.2f, 1.0f)) * (speed * Random(0.5f, 1.0f));
		smoke.color = i % 3 == 0 ? accent : color;
		smoke.sizeFrom = size * Random(0.35f, 0.55f);
		smoke.sizeTo = size * Random(0.8f, 1.25f);
		smoke.spin = Random(-0.8f, 0.8f);
		smoke.drag = 3.4f;
		smoke.gravity = -0.6f;
		smoke.age = -Random(0.0f, 0.07f);
		smoke.life = Random(0.6f, 1.2f);
		Add(smoke);
	}
}

void EffectLayers::AddDebris(const Vector3& position, float radius, float speed, float size, int count, const Vector3& color, const Vector3& push)
{
	for (int i = 0; i < count; ++i)
	{
		const Vector3 way = RandomDirection();
		// 大きいのは少しだけ。大きいほど遅い
		const float roll = Random(0.0f, 1.0f);
		const float ratio = roll > 0.82f ? Random(0.7f, 1.0f) : Random(0.18f, 0.45f);
		Item shard;
		shard.kind = Kind::Shard;
		shard.position = position + Vector3{ way.x, std::fabs(way.y) * 0.2f, way.z } * radius;
		shard.velocity = (Vector3{ way.x * 0.6f, 0.0f, way.z * 0.6f } + kUp * Random(0.35f, 1.0f)) * (speed * Lerp(1.15f, 0.65f, ratio)) + push * Random(0.5f, 1.0f);
		shard.axis = RandomDirection();
		shard.color = color;
		shard.sizeFrom = size * ratio;
		shard.spin = Random(-14.0f, 14.0f);
		shard.gravity = 15.0f;
		shard.drag = 0.9f;
		shard.life = Random(0.7f, 1.3f);
		Add(shard);
	}
}

void EffectLayers::AddRising(const Vector3& position, float radius, int count, const Vector3& color, const Vector3& accent)
{
	for (int i = 0; i < count; ++i)
	{
		const float angle = Random(0.0f, kTwoPi);
		const float reach = radius * std::sqrt(Random(0.02f, 1.0f));
		Item mote;
		mote.kind = Kind::Mote;
		mote.position = position + Vector3{ std::cos(angle) * reach, Random(-0.8f, 0.6f), std::sin(angle) * reach };
		mote.position.y = (std::max)(mote.position.y, 0.1f);
		mote.velocity = { std::cos(angle) * Random(0.2f, 1.1f), Random(0.3f, 1.8f), std::sin(angle) * Random(0.2f, 1.1f) };
		mote.color = i % 4 == 0 ? accent : color;
		mote.sizeFrom = Random(0.014f, 0.042f);
		mote.gravity = -1.1f;
		mote.drag = 0.9f;
		mote.age = -Random(0.0f, 0.5f);
		mote.life = Random(0.8f, 1.7f);
		Add(mote);
	}
}

// ------------------------------------------------------------
// 技ごとの重ね方
// ------------------------------------------------------------
void EffectLayers::PlaySlam(const Vector3& center, float radius, const Vector3& color)
{
	if (!enabled_)
	{
		return;
	}
	tier_ = Tier::Warning;
	const Vector3 floor = { center.x, 0.2f, center.z };
	AddShock({ center.x, 0.6f, center.z }, color * 0.4f, radius * 1.2f, 0.32f);
	AddGround(floor, RandomDirection() + Vector3{ 0.01f, 0.0f, 0.0f }, color * 0.5f, radius, 1.0f, 2.2f);
	AddDustRing(floor, radius, (std::min)(static_cast<int>(radius * kSlamDustPerMeter), kSlamMaxDust), kDust);
	AddDebris(floor, radius * 0.6f, 4.0f + radius, 0.11f + 0.035f * radius, (std::min)(static_cast<int>(radius * kSlamStonesPerMeter), kSlamMaxStones), kStone, {});
}

void EffectLayers::PlayScar(const Vector3& center, const Vector3& direction, float length, const Vector3& color)
{
	if (enabled_)
	{
		tier_ = Tier::Warning;
		AddGround(center, direction, color * 0.6f, length * 0.5f, kScarRatio, 1.8f);
	}
}

void EffectLayers::PlaySkid(const Vector3& position, const Vector3& direction, float halfWidth, int count)
{
	tier_ = Tier::Warning;
	const Vector3 side = { direction.z, 0.0f, -direction.x };
	for (int i = 0; enabled_ && i < count; ++i)
	{
		Item dust;
		dust.kind = Kind::Smoke;
		dust.position = Vector3{ position.x, 0.25f, position.z } + side * (halfWidth * Random(-0.8f, 0.8f));
		dust.velocity = direction * Random(0.5f, 2.6f) + side * Random(-1.2f, 1.2f) + kUp * Random(0.2f, 1.1f);
		dust.color = kDust;
		dust.sizeFrom = 0.18f + 0.12f * halfWidth;
		dust.sizeTo = dust.sizeFrom * Random(2.0f, 3.0f);
		dust.spin = Random(-0.9f, 0.9f);
		dust.drag = 3.2f;
		dust.gravity = -0.3f;
		dust.life = Random(0.5f, 0.95f);
		Add(dust);
	}
}

void EffectLayers::PlayDash(const Vector3& origin, const Vector3& direction, float distance, float sec)
{
	if (!enabled_)
	{
		return;
	}
	const Vector3 middle = origin + direction * (distance * 0.5f);
	tier_ = Tier::Hit;
	// 踏み切り。空気を押して、土を蹴る
	AddShock(origin, kCyan, 2.0f, 0.24f);
	PlaySkid(origin, direction * -1.0f, 0.6f, 5);
	tier_ = Tier::Hit;
	// 通り道の刃。走り抜けてから欠けて消える
	Item cut;
	cut.kind = Kind::Cut;
	cut.position = middle;
	cut.axis = direction;
	cut.color = kCyan;
	cut.sizeFrom = cut.sizeTo = distance * 0.55f;
	cut.ratio = kScarRatio;
	cut.life = kDashCutSec;
	cut.lift = kLift;
	Add(cut);
	AddGround(middle, direction, kCyan, distance * 0.55f, kScarRatio, 1.2f);
	// 走った順に、粒ともやを置いていく
	const Vector3 side = { direction.z, 0.0f, -direction.x };
	for (int i = 0; i < kDashMotes; ++i)
	{
		const float t = Random(0.0f, 1.0f);
		Item mote;
		mote.kind = Kind::Mote;
		mote.position = origin + direction * (distance * t) + side * Random(-0.35f, 0.35f) + kUp * Random(-0.7f, 0.6f);
		mote.velocity = direction * Random(1.5f, 8.0f) + RandomDirection() * 0.8f;
		mote.color = i % 6 == 0 ? kMagenta : kCyan;
		mote.sizeFrom = Random(0.012f, 0.034f);
		mote.drag = 4.0f;
		mote.age = -sec * t;
		mote.life = Random(0.25f, 0.6f);
		Add(mote);
	}
	for (int i = 0; i < kDashSmoke; ++i)
	{
		const float t = (static_cast<float>(i) + 0.5f) / static_cast<float>(kDashSmoke);
		Item smoke;
		smoke.kind = Kind::Smoke;
		smoke.position = origin + direction * (distance * t) + kUp * Random(-0.6f, 0.1f);
		smoke.velocity = direction * Random(0.5f, 2.0f) + kUp * Random(0.1f, 0.5f);
		smoke.color = i % 3 == 0 ? kSmokeCyan : kSmokeViolet;
		smoke.sizeFrom = 0.2f;
		smoke.sizeTo = Random(0.45f, 0.7f);
		smoke.spin = Random(-0.8f, 0.8f);
		smoke.drag = 3.0f;
		smoke.age = -sec * t;
		smoke.life = Random(0.4f, 0.75f);
		Add(smoke);
	}
}

void EffectLayers::PlayUltimate(const Vector3& target, const Vector3& forward)
{
	if (!enabled_)
	{
		return;
	}
	const Vector3 way = Unit({ forward.x, 0.0f, forward.z });
	const Vector3 floor = { target.x, 0.2f, target.z };
	const Vector3 body = { target.x, (std::max)(target.y, 1.0f), target.z };
	tier_ = Tier::Final;
	Hold(floor, kUltimateFocusRadius, Tier::Final, kUltimateFocusSec);
	// 押し出す圧を2回。遅れて来る方を大きくする
	AddShock(body, kCyan, kUltimateShock * 0.55f, 0.26f);
	AddShock(body, kCyan, kUltimateShock, 0.55f);
	// 斬った向きに床が裂ける。まわりは浅く割れる
	AddGround(floor, way, kCyan * 1.3f, kUltimateScar, kScarRatio * 1.3f, 2.8f);
	AddGround(floor, way, kCyan * 0.5f, kUltimateScar * 0.55f, 0.8f, 2.4f);
	// 裂け目に沿って噴き出す
	for (int i = 0; i < kUltimateVents; ++i)
	{
		const float t = static_cast<float>(i) / static_cast<float>(kUltimateVents - 1) * 2.0f - 1.0f;
		const Vector3 vent = floor + way * (kUltimateScar * 0.8f * t);
		const float power = 1.0f - 0.5f * std::fabs(t);
		AddPlume(vent, 0.4f, 11.0f * power, 1.7f * power, kUltimateSmoke / kUltimateVents, kSmokeViolet, kSmokeCyan);
		AddDebris(vent, 0.4f, 9.0f * power, 0.26f * power, kUltimateDebris / kUltimateVents, kStone, {});
	}
	AddDustRing(floor, 5.0f, 22, kDust);
	AddRising(body, 3.2f, kUltimateMotes, kCyan, kMagenta);
}

void EffectLayers::PlayUnion(const Vector3& center, const Vector3& forward)
{
	if (!enabled_)
	{
		return;
	}
	const Vector3 way = Unit({ forward.x, 0.0f, forward.z });
	const Vector3 floor = { center.x, 0.2f, center.z };
	const Vector3 body = { center.x, 1.4f, center.z };
	tier_ = Tier::Counter;
	Hold(floor, kUnionFocusRadius, Tier::Counter, kUnionFocusSec);
	AddShock(body, kLeaf, kUnionShock, 0.42f);
	// 2人の刃が交差した跡
	constexpr float kCrossRadians = 0.55f;
	AddGround(floor, Rotate(way, kUp, kCrossRadians), kLeaf, kUnionScar, kScarRatio, 2.0f);
	AddGround(floor, Rotate(way, kUp, -kCrossRadians), kCyan, kUnionScar, kScarRatio, 2.0f);
	AddDebris(body, 0.8f, 6.5f, 0.22f, 24, { 0.42f, 0.12f, 0.62f }, {});
	AddRising(body, 2.6f, kUnionMotes, kLeaf, { 1.4f, 1.5f, 1.3f });
}

void EffectLayers::PlayParry(const Vector3& contact, const Vector3& feet, float size)
{
	if (!enabled_)
	{
		return;
	}
	tier_ = Tier::Success;
	AddShock(contact, kGold * 0.8f, kParryShock * size, 0.34f);
	AddDustRing(feet, 0.6f + 3.4f * size, static_cast<int>(static_cast<float>(kParryDust) * size), kDust);
	AddRising(contact, 0.6f + 2.8f * size, static_cast<int>(static_cast<float>(kParryMotes) * size), kGold, { 1.6f, 1.5f, 1.2f });
}

void EffectLayers::PlayDodge(const Vector3& from, const Vector3& toward)
{
	if (!enabled_)
	{
		return;
	}
	const Vector3 way = Unit({ toward.x, 0.0f, toward.z });
	tier_ = Tier::Success;
	AddShock(from, kCyan, 2.8f, 0.3f);
	// 抜けた体の形に、データがほどけて残る
	for (int i = 0; i < kDodgeMotes; ++i)
	{
		Item mote;
		mote.kind = Kind::Mote;
		mote.position = from + Vector3{ Random(-0.3f, 0.3f), Random(-0.8f, 0.8f), Random(-0.3f, 0.3f) };
		mote.velocity = way * Random(-3.0f, 0.5f) + RandomDirection() * 1.2f;
		mote.color = i % 5 == 0 ? kMagenta : kCyan;
		mote.sizeFrom = Random(0.014f, 0.045f);
		mote.gravity = -0.6f;
		mote.drag = 2.6f;
		mote.life = Random(0.4f, 1.0f);
		Add(mote);
	}
	AddPlume(from, 0.3f, 1.6f, 0.55f, kDodgeSmoke, kSmokeCyan, kSmokeViolet);
}

void EffectLayers::Update(float realDt, float enemyDt)
{
	for (Focus& focus : focuses_)
	{
		focus.left = (std::max)(focus.left - realDt, 0.0f);
	}
	counterHit_ = (std::max)(counterHit_ - realDt, 0.0f);
	for (Item& item : items_)
	{
		if (!item.active)
		{
			continue;
		}
		const bool real = item.kind == Kind::Flash || item.kind == Kind::Cut || item.kind == Kind::Shock;
		const float dt = real ? realDt : enemyDt;
		item.age += dt;
		if (item.quit >= 0.0f)
		{
			item.quit += realDt;
		}
		if (item.age >= item.life || item.quit >= kGroundQuitSec)
		{
			item.active = false;
			continue;
		}
		if (item.age < 0.0f)
		{
			continue;
		}
		item.dim = GetItemStrength(item);
		item.velocity = item.velocity * std::exp(-item.drag * dt);
		item.velocity.y -= item.gravity * dt;
		item.position = item.position + item.velocity * dt;
		if (item.kind == Kind::Shard && item.position.y < item.sizeFrom * 0.4f)
		{
			// 床で跳ねて、滑って止まる
			item.position.y = item.sizeFrom * 0.4f;
			item.velocity = { item.velocity.x * 0.55f, std::fabs(item.velocity.y) * 0.32f, item.velocity.z * 0.55f };
			item.spin *= 0.55f;
		}
	}
}

// ------------------------------------------------------------
// 描画
// ------------------------------------------------------------
EffectLayersPass::~EffectLayersPass() = default;

bool EffectLayersPass::ShouldExecute(const KCE::RenderPassContext& ctx) const
{
	const EffectLayers& layers = EffectLayers::GetInstance();
	const bool shows = layers.hasArc_ || std::any_of(layers.items_.begin(), layers.items_.end(), [](const EffectLayers::Item& item) { return item.active; });
	// 最初の1回は、斬った瞬間に引っかからないように先に作っておく
	return enabled_ && ctx.view && ctx.view->IsValid() && (!created_ || shows);
}

bool EffectLayersPass::Create(const KCE::RenderPassContext& ctx)
{
	created_ = true;
	dxCommon_ = ctx.dxCommon;
	width_ = ctx.view->GetWidth();
	height_ = ctx.view->GetHeight();
	frame_ = std::make_unique<KCE::RenderTexture>();
	frame_->Initialize(dxCommon_, ctx.srvManager, width_, height_, KCE::kSceneColorFormat, kClearColor);
	vertexBuffer_ = dxCommon_->CreateBufferResource(sizeof(Vertex) * kMaxVertices);
	vertexBuffer_->Map(0, nullptr, reinterpret_cast<void**>(&vertices_));
	constantBuffer_ = dxCommon_->CreateBufferResource(kConstantBytes);
	constantBuffer_->Map(0, nullptr, &mappedConstants_);

	CD3DX12_DESCRIPTOR_RANGE frameRange;
	frameRange.Init(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, 0);
	CD3DX12_DESCRIPTOR_RANGE depthRange;
	depthRange.Init(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, 1);
	CD3DX12_ROOT_PARAMETER params[kRootCount]{};
	params[kRootConstants].InitAsConstantBufferView(0);
	params[kRootFrame].InitAsDescriptorTable(1, &frameRange, D3D12_SHADER_VISIBILITY_PIXEL);
	params[kRootDepth].InitAsDescriptorTable(1, &depthRange, D3D12_SHADER_VISIBILITY_PIXEL);
	const CD3DX12_STATIC_SAMPLER_DESC sampler(0, D3D12_FILTER_MIN_MAG_MIP_LINEAR,
		D3D12_TEXTURE_ADDRESS_MODE_CLAMP, D3D12_TEXTURE_ADDRESS_MODE_CLAMP, D3D12_TEXTURE_ADDRESS_MODE_CLAMP);
	CD3DX12_ROOT_SIGNATURE_DESC rootDesc{};
	rootDesc.Init(_countof(params), params, 1, &sampler, D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT);

	std::string error;
	Microsoft::WRL::ComPtr<ID3DBlob> signature;
	Microsoft::WRL::ComPtr<ID3DBlob> signatureError;
	const auto vs = dxCommon_->TryCompileShader(kVertexShaderPath, L"vs_6_0", &error);
	const auto ps = vs ? dxCommon_->TryCompileShader(kPixelShaderPath, L"ps_6_0", &error) : nullptr;
	if (!vs || !ps
		|| FAILED(D3D12SerializeRootSignature(&rootDesc, D3D_ROOT_SIGNATURE_VERSION_1, &signature, &signatureError))
		|| FAILED(dxCommon_->GetDevice()->CreateRootSignature(0, signature->GetBufferPointer(), signature->GetBufferSize(), IID_PPV_ARGS(&rootSignature_))))
	{
		KCE::Logger::Log("EffectLayersPass: 初期化に失敗\n" + error + "\n", KCE::Logger::LogLevel::Error);
		return false;
	}

	const D3D12_INPUT_ELEMENT_DESC layout[] = {
		{ "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(Vertex, position), D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
		{ "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, offsetof(Vertex, uv), D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
		{ "COLOR", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(Vertex, color), D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
		{ "TEXCOORD", 1, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, offsetof(Vertex, data), D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
		{ "TEXCOORD", 2, DXGI_FORMAT_R32_FLOAT, 0, offsetof(Vertex, fade), D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
	};
	D3D12_GRAPHICS_PIPELINE_STATE_DESC desc{};
	desc.pRootSignature = rootSignature_.Get();
	desc.VS = { vs->GetBufferPointer(), vs->GetBufferSize() };
	desc.PS = { ps->GetBufferPointer(), ps->GetBufferSize() };
	desc.InputLayout = { layout, _countof(layout) };
	desc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
	desc.NumRenderTargets = 1;
	desc.RTVFormats[0] = KCE::kSceneColorFormat;
	desc.SampleDesc.Count = 1;
	desc.SampleMask = UINT_MAX;
	desc.RasterizerState = CD3DX12_RASTERIZER_DESC(D3D12_DEFAULT);
	desc.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
	// 奥行きは読むだけなので、前後はシェーダーで比べる
	desc.DepthStencilState.DepthEnable = FALSE;
	desc.DepthStencilState.StencilEnable = FALSE;
	desc.DSVFormat = DXGI_FORMAT_D24_UNORM_S8_UINT;
	desc.BlendState = CD3DX12_BLEND_DESC(D3D12_DEFAULT);
	// 色に濃さを掛けておく混ぜ方。光る物と暗いもやを同じ設定で描ける
	D3D12_RENDER_TARGET_BLEND_DESC& blend = desc.BlendState.RenderTarget[0];
	blend.BlendEnable = TRUE;
	blend.SrcBlend = D3D12_BLEND_ONE;
	blend.DestBlend = D3D12_BLEND_INV_SRC_ALPHA;
	blend.BlendOp = D3D12_BLEND_OP_ADD;
	blend.SrcBlendAlpha = D3D12_BLEND_ZERO;
	blend.DestBlendAlpha = D3D12_BLEND_ONE;
	blend.BlendOpAlpha = D3D12_BLEND_OP_ADD;
	if (FAILED(dxCommon_->GetDevice()->CreateGraphicsPipelineState(&desc, IID_PPV_ARGS(&pipeline_))))
	{
		KCE::Logger::Log("EffectLayersPass: パイプラインを作れない\n", KCE::Logger::LogLevel::Error);
		return false;
	}
	return true;
}

void EffectLayersPass::Execute(const KCE::RenderPassContext& ctx)
{
	if (!created_)
	{
		Create(ctx);
	}
	EffectLayers& layers = EffectLayers::GetInstance();
	KCE::Camera* camera = ctx.cameraManager ? ctx.cameraManager->GetActiveCamera() : nullptr;
	KCE::GBuffer* gBuffer = ctx.view->GetGBuffer();
	if (!pipeline_ || !camera || !gBuffer)
	{
		return;
	}
	BuildVertices(layers, camera->GetWorldMatrix());
	layers.hasArc_ = false;
	if (vertexCount_ == 0)
	{
		return;
	}
	if (ctx.view->GetWidth() != width_ || ctx.view->GetHeight() != height_)
	{
		width_ = ctx.view->GetWidth();
		height_ = ctx.view->GetHeight();
		frame_->Resize(width_, height_);
	}
	KCE::RenderTexture* scene = ctx.view->GetSceneColor();
	frame_->CopyFrom(*scene);

	const KCE::Matrix4x4& projection = camera->GetProjectionMatrix();
	Constants constants{};
	constants.viewProjection = camera->GetViewProjectionMatrix();
	constants.depthA = projection.m[2][2];
	constants.depthB = projection.m[3][2];
	constants.invSize = { 1.0f / static_cast<float>(width_), 1.0f / static_cast<float>(height_) };
	std::memcpy(mappedConstants_, &constants, sizeof(constants));

	// 奥行きは、手前の被写界深度のパスでもう読める状態になっている（ここで切り替えると二重になる）
	scene->BeginRender(false);
	ID3D12GraphicsCommandList* commandList = dxCommon_->GetCommandList();
	commandList->SetGraphicsRootSignature(rootSignature_.Get());
	commandList->SetPipelineState(pipeline_.Get());
	commandList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
	const D3D12_VERTEX_BUFFER_VIEW view = { vertexBuffer_->GetGPUVirtualAddress(), static_cast<UINT>(sizeof(Vertex) * vertexCount_), sizeof(Vertex) };
	commandList->IASetVertexBuffers(0, 1, &view);
	commandList->SetGraphicsRootConstantBufferView(kRootConstants, constantBuffer_->GetGPUVirtualAddress());
	commandList->SetGraphicsRootDescriptorTable(kRootFrame, frame_->GetGPUHandle());
	commandList->SetGraphicsRootDescriptorTable(kRootDepth, ctx.srvManager->GetGPUDescriptorHandle(gBuffer->GetDepthSRVIndex()));
	commandList->DrawInstanced(static_cast<UINT>(vertexCount_), 1, 0, 0);
	scene->EndRender();
}

// ------------------------------------------------------------
// 形
// ------------------------------------------------------------
void EffectLayersPass::PushTriangle(const Vertex& a, const Vertex& b, const Vertex& c)
{
	if (vertexCount_ + 3 <= kMaxVertices)
	{
		vertices_[vertexCount_++] = a;
		vertices_[vertexCount_++] = b;
		vertices_[vertexCount_++] = c;
	}
}

void EffectLayersPass::PushQuad(const EffectLayers::Item& item, const Vector3& center, const Vector3& right, const Vector3& up, float extra)
{
	const float progress = item.age / item.life;
	const auto corner = [&](float x, float y)
	{
		return Vertex{ center + right * x + up * y, { x, y }, item.color, { static_cast<float>(item.kind), progress, item.seed, extra }, fade_ };
	};
	const Vertex a = corner(-1.0f, -1.0f);
	const Vertex b = corner(1.0f, -1.0f);
	const Vertex c = corner(1.0f, 1.0f);
	const Vertex d = corner(-1.0f, 1.0f);
	PushTriangle(a, b, c);
	PushTriangle(a, c, d);
}

void EffectLayersPass::PushSized(const EffectLayers::Item& item, float size, const Vector3& right, const Vector3& up, float extra)
{
	// 整数の所に大きさ（0.1m 単位）、小数の所に乱数を入れて渡す
	constexpr float kSizeSteps = 10.0f;
	constexpr float kMaxSeed = 0.99f;
	EffectLayers::Item sized = item;
	sized.seed = std::floor(size * kSizeSteps) + (std::min)(item.seed, kMaxSeed);
	PushQuad(sized, item.position, right * size, up * size, extra);
}

void EffectLayersPass::BuildVertices(const EffectLayers& layers, const KCE::Matrix4x4& cameraWorld)
{
	using Kind = EffectLayers::Kind;
	vertexCount_ = 0;
	const Vector3 right = { cameraWorld.m[0][0], cameraWorld.m[0][1], cameraWorld.m[0][2] };
	const Vector3 up = { cameraWorld.m[1][0], cameraWorld.m[1][1], cameraWorld.m[1][2] };
	const Vector3 camera = { cameraWorld.m[3][0], cameraWorld.m[3][1], cameraWorld.m[3][2] };
	// 奥の層から順に積む
	for (int kind = 0; kind <= static_cast<int>(Kind::Mote); ++kind)
	{
		if (kind == static_cast<int>(Kind::Arc))
		{
			if (layers.hasArc_)
			{
				PushArc(layers.arc_);
			}
			continue;
		}
		for (const EffectLayers::Item& item : layers.items_)
		{
			if (!item.active || item.age < 0.0f || static_cast<int>(item.kind) != kind)
			{
				continue;
			}
			const float quit = item.quit < 0.0f ? 1.0f : 1.0f - (std::min)(item.quit / kGroundQuitSec, 1.0f);
			// 剣の光と斬り口は残す。自機を隠すのは、煙・破片・粒・輪
			const bool hides = item.kind == Kind::Smoke || item.kind == Kind::Shard || item.kind == Kind::Mote || item.kind == Kind::Shock || item.kind == Kind::Flash || item.kind == Kind::Ground;
			fade_ = layers.GetItemStrength(item) * quit * (hides ? layers.GetClear(item.position) : 1.0f);
			const float progress = item.age / item.life;
			// 最初に一気に広がって、あとはゆっくり
			const float eased = 1.0f - (1.0f - progress) * (1.0f - progress) * (1.0f - progress);
			const float size = Lerp(item.sizeFrom, item.sizeTo, eased);
			const Vector3 toCamera = Unit(camera - item.position);
			switch (item.kind)
			{
			case Kind::Shard:
				PushShard(item, camera);
				break;
			case Kind::Ground:
				PushSized(item, size, item.axis, Cross(item.axis, kUp) * item.ratio, item.ratio);
				break;
			case Kind::Smoke:
			{
				const float angle = item.seed * kTwoPi + item.spin * item.age;
				PushQuad(item, item.position, (right * std::cos(angle) + up * std::sin(angle)) * size, (up * std::cos(angle) - right * std::sin(angle)) * size, 0.0f);
				break;
			}
			case Kind::Cut:
			case Kind::Flash:
			{
				const Vector3 side = Unit(Cross(item.axis, toCamera));
				const Vector3 along = Cross(toCamera, side);
				PushQuad(item, item.position + toCamera * item.lift, along * size, side * (size * item.ratio), 0.0f);
				break;
			}
			case Kind::Mote:
			{
				// 速いほど細長く。止まりかけは四角いデータの粒
				const float speed = std::sqrt(Dot(item.velocity, item.velocity));
				const Vector3 way = speed > kEpsilon ? item.velocity / speed : up;
				const Vector3 side = Unit(Cross(way, toCamera));
				const float shrink = item.sizeFrom * (1.0f - progress * progress);
				PushQuad(item, item.position, Cross(toCamera, side) * (shrink * (1.0f + speed * 0.9f)), side * shrink, 0.0f);
				break;
			}
			default:
				PushSized(item, size, right, up, 0.0f);
				break;
			}
		}
	}
}

void EffectLayersPass::PushArc(const EffectLayers::Arc& arc)
{
	const auto vertex = [&](size_t i, float across)
	{
		const Vector3& position = across > 0.5f ? arc.outer[i] : arc.inner[i];
		return Vertex{ position, { static_cast<float>(i) / static_cast<float>(EffectLayers::kArcSteps), across }, kCyan,
			{ static_cast<float>(EffectLayers::Kind::Arc), arc.dissolve, 0.37f, arc.weight }, 1.0f };
	};
	for (size_t i = 0; i < EffectLayers::kArcSteps; ++i)
	{
		PushTriangle(vertex(i, 0.0f), vertex(i + 1, 0.0f), vertex(i + 1, 1.0f));
		PushTriangle(vertex(i, 0.0f), vertex(i + 1, 1.0f), vertex(i, 1.0f));
	}
}

void EffectLayersPass::PushShard(const EffectLayers::Item& item, const Vector3& camera)
{
	const float progress = item.age / item.life;
	const float size = item.sizeFrom * (1.0f - std::pow(progress, 5.0f));
	// ゆがんだ三角の板。1つずつ形が違う
	const auto wobble = [&](float n) { const float v = std::sin(item.seed * 91.7f + n * 37.3f) * 43758.5453f; return v - std::floor(v); };
	const float angle = item.spin * item.age;
	const auto spin = [&](const Vector3& v) { return item.position + Rotate(v, item.axis, angle) * size; };
	constexpr int kCorners = 3;
	Vector3 front[kCorners];
	Vector3 back[kCorners];
	for (int i = 0; i < kCorners; ++i)
	{
		const float n = static_cast<float>(i);
		const float turn = kTwoPi * (n + 0.5f * wobble(n)) / static_cast<float>(kCorners);
		const float reach = 0.7f + 0.9f * wobble(n + 5.0f);
		const Vector3 point = { std::cos(turn) * reach, std::sin(turn) * reach, 0.22f };
		front[i] = spin(point);
		back[i] = spin({ point.x * 0.75f, point.y * 0.75f, -0.22f });
	}
	const auto face = [&](const Vector3& a, const Vector3& b, const Vector3& c, float edge)
	{
		Vector3 normal = Unit(Cross(b - a, c - a));
		const Vector3 middle = (a + b + c) / 3.0f;
		if (Dot(normal, middle - item.position) < 0.0f)
		{
			normal = normal * -1.0f;
		}
		if (Dot(normal, camera - middle) <= 0.0f)
		{
			return;
		}
		const float light = 0.25f + 0.75f * (std::max)(Dot(normal, Unit({ -0.4f, 0.8f, -0.45f })), 0.0f);
		const auto vertex = [&](const Vector3& p, float u, float v)
		{
			return Vertex{ p, { u, v }, item.color, { static_cast<float>(EffectLayers::Kind::Shard), progress, light, edge }, fade_ };
		};
		PushTriangle(vertex(a, 1.0f, 0.0f), vertex(b, 0.0f, 1.0f), vertex(c, 0.0f, 0.0f));
	};
	face(front[0], front[1], front[2], 1.0f);
	face(back[0], back[1], back[2], 0.0f);
	for (int i = 0; i < kCorners; ++i)
	{
		const int next = (i + 1) % kCorners;
		face(front[i], front[next], back[i], 0.0f);
		face(front[next], back[next], back[i], 0.0f);
	}
}
