#include "StageField.h"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "gameobject/base/GameObject.h"
#include "gameobject/manager/GameObjectManager.h"
#include "graphics/3d/IRenderable3d.h"
#include "graphics/3d/Object3d.h"
#include "manager/graphics/LineManager.h"
#include "manager/scene/LightManager.h"
#include "sequencer/editor/SequencerEditor.h"

#ifdef USE_IMGUI
#include "externals/imgui/imgui.h"
#endif

namespace
{
using KCE::Vector3;
using KCE::Vector4;

constexpr float kPi = std::numbers::pi_v<float>;
constexpr float kTwoPi = kPi * 2.0f;

// 正方形の外接円にするための係数（√2）と、縁の余白（m）
constexpr float kSqrt2 = 1.41421356f;
constexpr float kPlazaMargin = 0.5f;
// 線の高さ（石畳の上面より少し上。Z ファイト防止）
constexpr float kLineLift = 0.03f;
// 魔法陣の半径（アリーナの半幅に対する割合）
constexpr float kRuneInnerRatio = 0.08f;
constexpr float kRuneMidRatio = 0.28f;
constexpr float kRuneOuterRatio = 0.5f;
constexpr int kRuneSegments = 64;
constexpr int kRuneSpokes = 12;
// 縁の線のうち、内側に引く細い線の間隔（m）。1 本だと細すぎて見えない
constexpr float kEdgeInset = 0.12f;
// 割れ目
constexpr int kCrackCount = 14;
constexpr int kCrackSegments = 3;
constexpr float kCrackSegmentMin = 1.2f;
constexpr float kCrackSegmentMax = 2.6f;
constexpr float kCrackBend = 0.9f;
// 石畳の色ムラ・高さのゆらぎ
constexpr float kTileHeightJitter = 0.012f;
// 柱の見た目
constexpr float kPillarBaseRatio = 1.3f;
constexpr float kPillarBaseHalfHeight = 0.35f;
constexpr float kPillarCapHalfHeight = 0.3f;
constexpr float kPillarOctagonScale = 0.88f;
constexpr float kBrokenMinHeight = 1.2f;
constexpr float kBrokenMaxHeight = 2.8f;
constexpr float kPillarLightHeightRatio = 0.85f;
// 岩
constexpr float kRockMinSize = 1.2f;
constexpr float kRockMaxSize = 3.0f;
constexpr float kRockSinkRatio = 0.3f;
constexpr float kRockBodyHeightRatio = 0.6f;
constexpr float kRockBodyDepthRatio = 0.8f;
constexpr float kMossHalfHeight = 0.1f;
constexpr float kMossSizeRatio = 0.8f;
// 門（+Z 側）
constexpr float kArchSideX = 5.5f;
constexpr float kArchSideHalfWidth = 1.1f;
constexpr float kArchSideHalfHeight = 5.5f;
constexpr float kArchLintelHalfLength = 7.5f;
constexpr float kArchLintelHalfHeight = 1.0f;
constexpr float kArchLintelHalfDepth = 1.4f;
constexpr float kArchGlowHalfLength = 4.5f;
constexpr float kArchGlowHalfThick = 0.1f;
constexpr float kArchBaseHalfHeight = 0.6f;
constexpr float kArchBaseRatio = 1.5f;
// 門の近くには柱を置かない（x の範囲）
constexpr float kArchClearHalfWidth = 9.0f;
// 遠景
constexpr float kIslandMinHeight = 16.0f;
constexpr float kIslandMaxHeight = 30.0f;
constexpr float kIslandMinHalfWidth = 5.0f;
constexpr float kIslandMaxHalfWidth = 10.0f;
constexpr float kIslandHalfThickness = 1.2f;
constexpr float kIslandUnderHalfHeight = 3.0f;
constexpr float kIslandUnderRatio = 0.45f;
constexpr float kIslandJitter = 0.35f;
constexpr float kStarMinDistance = 50.0f;
constexpr float kStarMaxDistance = 75.0f;
constexpr float kStarMinHeight = 18.0f;
constexpr float kStarMaxHeight = 50.0f;
constexpr float kStarMinSize = 0.12f;
constexpr float kStarMaxSize = 0.3f;
constexpr float kTwinkleSpeed = 1.5f;
constexpr float kTwinkleDepth = 0.4f;
// 蛍
constexpr float kFireflyAreaRatio = 1.1f;
constexpr float kFireflySwayRadius = 0.8f;
constexpr float kFireflySwaySpeed = 0.7f;
constexpr float kFireflySpeedJitter = 0.5f;
constexpr float kFireflyBaseHeight = 0.3f;
// 光の立ち上り
constexpr float kRiserHalfWidth = 0.05f;
constexpr float kRiserHalfLength = 0.45f;
constexpr float kRiserHiddenY = -100.0f;
// 点光源
constexpr float kRuneLightHeight = 2.5f;
constexpr float kPointLightDecay = 1.5f;
constexpr char kRuneLightName[] = "Stage_RuneLight";
constexpr char kPillarLightPrefix[] = "Stage_PillarLight_";

/** @brief 0〜1 の線形補間 */
float LerpF(float a, float b, float t)
{
	return a + (b - a) * t;
}

Vector4 ToColor(const Vector3& c)
{
	return { c.x, c.y, c.z, 1.0f };
}
} // namespace

StageFieldTuning::StageFieldTuning()
{
	Register("enabled", &enabled);
	Register("ringCount", &ringCount);
	Register("tileLength", &tileLength);
	Register("tileGap", &tileGap);
	Register("tileHeight", &tileHeight);
	Register("pillarCount", &pillarCount);
	Register("pillarDistance", &pillarDistance);
	Register("pillarWidth", &pillarWidth);
	Register("pillarMinHeight", &pillarMinHeight);
	Register("pillarMaxHeight", &pillarMaxHeight);
	Register("brokenRatio", &brokenRatio);
	Register("pillarLightCount", &pillarLightCount);
	Register("rockCount", &rockCount);
	Register("rockDistanceMin", &rockDistanceMin);
	Register("rockDistanceMax", &rockDistanceMax);
	Register("archEnabled", &archEnabled);
	Register("archDistance", &archDistance);
	Register("islandCount", &islandCount);
	Register("islandDistance", &islandDistance);
	Register("starCount", &starCount);
	Register("fireflyCount", &fireflyCount);
	Register("riserCount", &riserCount);
	Register("groundColor", &groundColor);
	Register("tileColorA", &tileColorA);
	Register("tileColorB", &tileColorB);
	Register("pillarColor", &pillarColor);
	Register("mossColor", &mossColor);
	Register("rockColor", &rockColor);
	Register("islandColor", &islandColor);
	Register("runeColor", &runeColor);
	Register("crackColor", &crackColor);
	Register("edgeColor", &edgeColor);
	Register("starColor", &starColor);
	Register("fireflyColor", &fireflyColor);
	Register("riserColor", &riserColor);
	Register("ambientColor", &ambientColor);
	Register("sunColor", &sunColor);
	Register("sunIntensity", &sunIntensity);
	Register("runeLightColor", &runeLightColor);
	Register("runeLightIntensity", &runeLightIntensity);
	Register("runeLightRadius", &runeLightRadius);
	Register("pillarLightColor", &pillarLightColor);
	Register("pillarLightIntensity", &pillarLightIntensity);
	Register("pillarLightRadius", &pillarLightRadius);
	Register("fogEnabled", &fogEnabled);
	Register("fogColor", &fogColor);
	Register("fogDensity", &fogDensity);
	Register("fogSkyAmount", &fogSkyAmount);
	Register("fogMaxOpacity", &fogMaxOpacity);
	Register("runeIntensity", &runeIntensity);
	Register("runePulseAmount", &runePulseAmount);
	Register("runePulseSpeed", &runePulseSpeed);
	Register("fireflySize", &fireflySize);
	Register("fireflyRiseSpeed", &fireflyRiseSpeed);
	Register("fireflyMaxHeight", &fireflyMaxHeight);
	Register("riserIntervalSec", &riserIntervalSec);
	Register("riserRiseSpeed", &riserRiseSpeed);
	Register("riserHeight", &riserHeight);
}

float StageField::Rand01()
{
	// xorshift32。作る位置が毎回同じになればいいので、品質は問わない
	seed_ ^= seed_ << 13;
	seed_ ^= seed_ >> 17;
	seed_ ^= seed_ << 5;
	return static_cast<float>(seed_ & 0xFFFFFFu) / static_cast<float>(0x1000000u);
}

KCE::GameObject* StageField::MakeBox(const std::string& name, const Vector3& position, const Vector3& halfScale, float yaw, int colorKind, bool emissive, float shade)
{
	if (pieces_.size() >= kMaxPieces || !manager_)
	{
		return nullptr;
	}
	KCE::GameObject* object = manager_->CreateGameObject(name);
	if (!object)
	{
		return nullptr;
	}
	object->SetPosition(position);
	object->SetScale(halfScale);
	object->SetRotation({ 0.0f, yaw, 0.0f });
	if (emissive)
	{
		// ライト無しの Forward で HDR の色をそのまま出す（ブルームで光る）
		if (KCE::IRenderable3d* renderable = object->GetRenderable3d())
		{
			renderable->SetRenderingType(KCE::RenderingType::Forward);
			renderable->SetEnableLighting(false);
		}
	}
	if (KCE::Object3d* obj3d = object->GetObject3d())
	{
		// 飾りは影を落とさない（影のパスを軽く保つ）
		obj3d->SetCastShadow(false);
	}
	object->SetUpdateEnabled(false);

	Piece piece;
	piece.object = object;
	piece.colorKind = colorKind;
	piece.shade = shade;
	pieces_.push_back(piece);
	object->SetColor(ToColor(ColorOf(piece)));
	return object;
}

Vector3 StageField::ColorOf(const Piece& piece) const
{
	const StageFieldTuning& t = tuning_;
	switch (piece.colorKind)
	{
	case 0:
		return { LerpF(t.tileColorA.x, t.tileColorB.x, piece.shade), LerpF(t.tileColorA.y, t.tileColorB.y, piece.shade), LerpF(t.tileColorA.z, t.tileColorB.z, piece.shade) };
	case 1: return t.pillarColor;
	case 2: return t.mossColor;
	case 3: return t.rockColor;
	case 4: return t.islandColor;
	case 5: return t.starColor;
	case 6: return t.fireflyColor;
	case 7: return t.riserColor;
	default: return t.runeColor;
	}
}

void StageField::ApplyColors()
{
	for (const Piece& piece : pieces_)
	{
		if (piece.object)
		{
			piece.object->SetColor(ToColor(ColorOf(piece)));
		}
	}
	if (baseFloor_)
	{
		baseFloor_->SetColor(ToColor(active_ ? tuning_.groundColor : Vector3{ prevFloorColor_.x, prevFloorColor_.y, prevFloorColor_.z }));
	}
}

void StageField::Initialize(KCE::GameObjectManager* manager, KCE::LightManager* lightManager, KCE::GameObject* baseFloor, float arenaHalfSize, const std::string& tuningPath)
{
	manager_ = manager;
	lightManager_ = lightManager;
	baseFloor_ = baseFloor;
	arenaHalf_ = arenaHalfSize;
	plazaRadius_ = arenaHalfSize * kSqrt2 + kPlazaMargin;
	tuning_.Load(tuningPath);
	seed_ = 12345u;

	pieces_.clear();
	pieces_.reserve(kMaxPieces);
	skyOffsets_.clear();
	fireflies_.clear();
	risers_.clear();
	cracks_.clear();
	cracks_.reserve(static_cast<size_t>(kCrackCount * kCrackSegments));

	if (baseFloor_)
	{
		if (KCE::IRenderable3d* renderable = baseFloor_->GetRenderable3d())
		{
			prevFloorColor_ = renderable->GetColor();
		}
	}

	BuildFloor();
	BuildPillars();
	BuildRocks();
	BuildArch();
	BuildSky();
	BuildParticles();
	BuildCracks();
	SetupLights();

	active_ = tuning_.enabled;
	ApplyVisibility();
	ApplyColors();
	ApplyFogAndLights(active_);
}

void StageField::Finalize()
{
	// 共有のライトと霧を戻す。ゲームオブジェクトは SceneManager が片付ける
	active_ = false;
	ApplyFogAndLights(false);
	if (lightManager_)
	{
		for (const std::string& name : lightNames_)
		{
			lightManager_->RemovePointLight(name);
		}
	}
	lightNames_.clear();
	pieces_.clear();
	manager_ = nullptr;
	lightManager_ = nullptr;
	baseFloor_ = nullptr;
}

void StageField::BuildFloor()
{
	// 石畳。同心円のリングに、石を 1 枚ずつ並べる（リングごとに色味を変える）
	const int rings = (std::max)(1, tuning_.ringCount);
	const float ringWidth = plazaRadius_ / static_cast<float>(rings);
	for (int ring = 0; ring < rings; ++ring)
	{
		const float rMid = ringWidth * (static_cast<float>(ring) + 0.5f);
		const int tiles = (std::max)(4, static_cast<int>(std::ceil(kTwoPi * rMid / (std::max)(0.5f, tuning_.tileLength))));
		const float tangHalf = (kPi * rMid / static_cast<float>(tiles)) - tuning_.tileGap * 0.5f;
		const float radialHalf = ringWidth * 0.5f - tuning_.tileGap * 0.5f;
		// 外のリングほど B 寄りにして、同心円の違いを出す
		const float ringShade = rings > 1 ? static_cast<float>(ring) / static_cast<float>(rings - 1) : 0.0f;
		const float angleOffset = Rand01() * kTwoPi;
		for (int i = 0; i < tiles; ++i)
		{
			const float angle = angleOffset + kTwoPi * static_cast<float>(i) / static_cast<float>(tiles);
			const float jitter = Rand01();
			const float shade = std::clamp(ringShade * 0.7f + jitter * 0.3f, 0.0f, 1.0f);
			const float halfY = tuning_.tileHeight * 0.5f;
			const Vector3 position = { std::cos(angle) * rMid, halfY + (jitter - 0.5f) * kTileHeightJitter, std::sin(angle) * rMid };
			// 箱の X 軸を放射方向に向ける（Y 回転 θ で X 軸は (cosθ, 0, -sinθ)）
			MakeBox("Stage_Tile", position, { radialHalf, halfY, tangHalf }, -angle, 0, false, shade);
		}
	}
}

void StageField::BuildPillars()
{
	const int count = (std::max)(0, tuning_.pillarCount);
	const float radius = plazaRadius_ + tuning_.pillarDistance;
	const float w = tuning_.pillarWidth * 0.5f;
	for (int i = 0; i < count; ++i)
	{
		const float angle = kTwoPi * (static_cast<float>(i) + 0.5f) / static_cast<float>(count);
		const float x = std::cos(angle) * radius;
		const float z = std::sin(angle) * radius;
		// 門の前には置かない
		if (z > 0.0f && std::fabs(x) < kArchClearHalfWidth)
		{
			Rand01();
			Rand01();
			continue;
		}
		const bool broken = Rand01() < tuning_.brokenRatio;
		const float height = broken ? LerpF(kBrokenMinHeight, kBrokenMaxHeight, Rand01()) : LerpF(tuning_.pillarMinHeight, tuning_.pillarMaxHeight, Rand01());

		MakeBox("Stage_PillarBase", { x, kPillarBaseHalfHeight, z }, { w * kPillarBaseRatio, kPillarBaseHalfHeight, w * kPillarBaseRatio }, angle, 1, false);
		const float shaftBottom = kPillarBaseHalfHeight * 2.0f;
		const float shaftHalf = (height - shaftBottom) * 0.5f;
		const float shaftY = shaftBottom + shaftHalf;
		// 角を 45 度ずらした 2 本を重ねて、八角柱っぽくする
		MakeBox("Stage_PillarA", { x, shaftY, z }, { w, shaftHalf, w }, angle, 1, false);
		MakeBox("Stage_PillarB", { x, shaftY, z }, { w * kPillarOctagonScale, shaftHalf, w * kPillarOctagonScale }, angle + kPi * 0.25f, 1, false);
		if (broken)
		{
			// 欠けた柱。上に苔、足元に瓦礫
			MakeBox("Stage_PillarMoss", { x, height + kMossHalfHeight, z }, { w * kMossSizeRatio, kMossHalfHeight, w * kMossSizeRatio }, angle, 2, false);
			MakeBox("Stage_Rubble", { x + w * 1.6f, w * 0.5f, z - w }, { w * 0.6f, w * 0.5f, w * 0.8f }, angle + 0.6f, 1, false);
		}
		else
		{
			MakeBox("Stage_PillarCap", { x, height + kPillarCapHalfHeight, z }, { w * kPillarBaseRatio, kPillarCapHalfHeight, w * kPillarBaseRatio }, angle, 1, false);
		}
	}
}

void StageField::BuildRocks()
{
	const int count = (std::max)(0, tuning_.rockCount);
	for (int i = 0; i < count; ++i)
	{
		const float angle = Rand01() * kTwoPi;
		const float distance = plazaRadius_ + LerpF(tuning_.rockDistanceMin, tuning_.rockDistanceMax, Rand01());
		const float size = LerpF(kRockMinSize, kRockMaxSize, Rand01());
		const float yaw = Rand01() * kTwoPi;
		const float x = std::cos(angle) * distance;
		const float z = std::sin(angle) * distance;
		// 門の前は空ける
		if (z > 0.0f && std::fabs(x) < kArchClearHalfWidth)
		{
			continue;
		}
		const float bodyY = size * kRockSinkRatio;
		const float bodyHalfY = size * kRockBodyHeightRatio;
		MakeBox("Stage_Rock", { x, bodyY, z }, { size, bodyHalfY, size * kRockBodyDepthRatio }, yaw, 3, false);
		MakeBox("Stage_RockMoss", { x, bodyY + bodyHalfY + kMossHalfHeight * 0.5f, z }, { size * kMossSizeRatio, kMossHalfHeight, size * kMossSizeRatio * kRockBodyDepthRatio }, yaw, 2, false);
	}
}

void StageField::BuildArch()
{
	if (!tuning_.archEnabled)
	{
		return;
	}
	const float z = plazaRadius_ + tuning_.archDistance;
	for (int side = -1; side <= 1; side += 2)
	{
		const float x = kArchSideX * static_cast<float>(side);
		MakeBox("Stage_ArchBase", { x, kArchBaseHalfHeight, z }, { kArchSideHalfWidth * kArchBaseRatio, kArchBaseHalfHeight, kArchSideHalfWidth * kArchBaseRatio }, 0.0f, 1, false);
		MakeBox("Stage_ArchPillar", { x, kArchBaseHalfHeight * 2.0f + kArchSideHalfHeight, z }, { kArchSideHalfWidth, kArchSideHalfHeight, kArchSideHalfWidth }, 0.0f, 1, false);
	}
	const float lintelY = kArchBaseHalfHeight * 2.0f + kArchSideHalfHeight * 2.0f + kArchLintelHalfHeight;
	MakeBox("Stage_ArchLintel", { 0.0f, lintelY, z }, { kArchLintelHalfLength, kArchLintelHalfHeight, kArchLintelHalfDepth }, 0.0f, 1, false);
	MakeBox("Stage_ArchMoss", { 0.0f, lintelY + kArchLintelHalfHeight + kMossHalfHeight, z }, { kArchLintelHalfLength * kMossSizeRatio, kMossHalfHeight, kArchLintelHalfDepth * kMossSizeRatio }, 0.0f, 2, false);
	// まぐさの下に、門の奥から漏れる光の帯
	MakeBox("Stage_ArchGlow", { 0.0f, lintelY - kArchLintelHalfHeight - kArchGlowHalfThick, z }, { kArchGlowHalfLength, kArchGlowHalfThick, kArchGlowHalfThick }, 0.0f, 8, true);
}

void StageField::BuildSky()
{
	skyBegin_ = pieces_.size();
	// 浮島。薄い平らな石の下に、細い岩を逆さに付ける（プレイヤーの XZ に付いてくる）
	const int islands = (std::max)(0, tuning_.islandCount);
	for (int i = 0; i < islands; ++i)
	{
		const float angle = kTwoPi * (static_cast<float>(i) + (Rand01() - 0.5f) * kIslandJitter) / static_cast<float>(islands);
		const float height = LerpF(kIslandMinHeight, kIslandMaxHeight, Rand01());
		const float halfWidth = LerpF(kIslandMinHalfWidth, kIslandMaxHalfWidth, Rand01());
		const Vector3 offset = { std::cos(angle) * tuning_.islandDistance, height, std::sin(angle) * tuning_.islandDistance };
		const float yaw = Rand01() * kTwoPi;
		if (MakeBox("Stage_Island", offset, { halfWidth, kIslandHalfThickness, halfWidth * 0.7f }, yaw, 4, false))
		{
			skyOffsets_.push_back({ offset, 0.0f });
		}
		const Vector3 under = { offset.x, offset.y - kIslandHalfThickness - kIslandUnderHalfHeight, offset.z };
		if (MakeBox("Stage_IslandUnder", under, { halfWidth * kIslandUnderRatio, kIslandUnderHalfHeight, halfWidth * kIslandUnderRatio * 0.7f }, yaw + kPi * 0.25f, 4, false))
		{
			skyOffsets_.push_back({ under, 0.0f });
		}
	}
	// 星・光の欠片
	const int stars = (std::max)(0, tuning_.starCount);
	for (int i = 0; i < stars; ++i)
	{
		const float angle = Rand01() * kTwoPi;
		const float distance = LerpF(kStarMinDistance, kStarMaxDistance, Rand01());
		const float size = LerpF(kStarMinSize, kStarMaxSize, Rand01());
		const Vector3 offset = { std::cos(angle) * distance, LerpF(kStarMinHeight, kStarMaxHeight, Rand01()), std::sin(angle) * distance };
		if (MakeBox("Stage_Star", offset, { size, size, size }, Rand01() * kTwoPi, 5, true))
		{
			skyOffsets_.push_back({ offset, Rand01() * kTwoPi });
		}
	}
	skyEnd_ = pieces_.size();
}

void StageField::BuildParticles()
{
	const float areaRadius = plazaRadius_ * kFireflyAreaRatio;
	fireflyBegin_ = pieces_.size();
	const int fireflies = (std::max)(0, tuning_.fireflyCount);
	for (int i = 0; i < fireflies; ++i)
	{
		const float angle = Rand01() * kTwoPi;
		const float distance = std::sqrt(Rand01()) * areaRadius;
		Mote mote;
		mote.anchor = { std::cos(angle) * distance, 0.0f, std::sin(angle) * distance };
		mote.phase = Rand01();
		mote.speed = 1.0f + (Rand01() - 0.5f) * kFireflySpeedJitter;
		if (MakeBox("Stage_Firefly", { mote.anchor.x, kRiserHiddenY, mote.anchor.z }, { tuning_.fireflySize, tuning_.fireflySize, tuning_.fireflySize }, 0.0f, 6, true))
		{
			fireflies_.push_back(mote);
		}
	}
	fireflyEnd_ = pieces_.size();

	riserBegin_ = pieces_.size();
	const int risers = (std::max)(0, tuning_.riserCount);
	for (int i = 0; i < risers; ++i)
	{
		if (MakeBox("Stage_Riser", { 0.0f, kRiserHiddenY, 0.0f }, { kRiserHalfWidth, kRiserHalfLength, kRiserHalfWidth }, 0.0f, 7, true))
		{
			// life <= 0 は空き枠
			risers_.push_back(Mote{});
		}
	}
	riserEnd_ = pieces_.size();
}

void StageField::BuildCracks()
{
	// 石畳の上に、折れ線の割れ目をばらまく
	const float areaRadius = plazaRadius_ * 0.9f;
	for (int i = 0; i < kCrackCount; ++i)
	{
		const float angle = Rand01() * kTwoPi;
		const float distance = std::sqrt(Rand01()) * areaRadius;
		Vector3 p = { std::cos(angle) * distance, tuning_.tileHeight + kLineLift, std::sin(angle) * distance };
		float heading = Rand01() * kTwoPi;
		for (int s = 0; s < kCrackSegments; ++s)
		{
			const float length = LerpF(kCrackSegmentMin, kCrackSegmentMax, Rand01());
			Vector3 next = { p.x + std::cos(heading) * length, p.y, p.z + std::sin(heading) * length };
			if (cracks_.size() < kMaxCracks * kCrackSegments)
			{
				cracks_.push_back({ p, next });
			}
			p = next;
			heading += (Rand01() - 0.5f) * kCrackBend * 2.0f;
		}
	}
}

void StageField::SetupLights()
{
	if (!lightManager_)
	{
		return;
	}
	lightNames_.clear();
	lightNames_.reserve(kMaxLights + 1);
	lightNames_.emplace_back(kRuneLightName);
	lightManager_->AddPointLight(kRuneLightName);
	lightManager_->SetPointLightPosition(kRuneLightName, { 0.0f, kRuneLightHeight, 0.0f });
	lightManager_->SetPointLightDecay(kRuneLightName, kPointLightDecay);

	// 縁の柱のうち、等間隔に選んだものの上に置く（門の前は除く）
	const int pillars = (std::max)(1, tuning_.pillarCount);
	const int lights = std::clamp(tuning_.pillarLightCount, 0, static_cast<int>(kMaxLights));
	const float radius = plazaRadius_ + tuning_.pillarDistance;
	for (int i = 0; i < lights; ++i)
	{
		const int pillarIndex = (i * pillars) / lights;
		const float angle = kTwoPi * (static_cast<float>(pillarIndex) + 0.5f) / static_cast<float>(pillars);
		const std::string name = std::string(kPillarLightPrefix) + std::to_string(i);
		lightNames_.push_back(name);
		lightManager_->AddPointLight(name);
		lightManager_->SetPointLightPosition(name, { std::cos(angle) * radius, tuning_.pillarMinHeight * kPillarLightHeightRatio, std::sin(angle) * radius });
		lightManager_->SetPointLightDecay(name, kPointLightDecay);
	}
}

void StageField::ApplyFogAndLights(bool on)
{
	if (!lightManager_)
	{
		return;
	}
	KCE::FogRenderer* fog = nullptr;
	if (KCE::SequencerEditor::HasInstance())
	{
		fog = KCE::SequencerEditor::GetInstance()->GetPlayer().GetBindingContext().GetFogRenderer();
	}

	if (on)
	{
		// 触る前の状態を 1 度だけ覚える
		if (!lightsApplied_)
		{
			prevDirectional_ = lightManager_->GetDirectionalLight();
			hasPrevDirectional_ = true;
			if (fog)
			{
				prevFog_ = fog->GetSettings();
				hasPrevFog_ = true;
			}
			lightsApplied_ = true;
		}
		KCE::DirectionalLight sun = prevDirectional_;
		sun.color = ToColor(tuning_.sunColor);
		sun.intensity = tuning_.sunIntensity;
		sun.ambient = ToColor(tuning_.ambientColor);
		lightManager_->SetDirectionalLight(sun);

		for (size_t i = 0; i < lightNames_.size(); ++i)
		{
			const std::string& name = lightNames_[i];
			const bool isRune = (i == 0);
			lightManager_->SetPointLightColor(name, ToColor(isRune ? tuning_.runeLightColor : tuning_.pillarLightColor));
			lightManager_->SetPointLightIntensity(name, isRune ? tuning_.runeLightIntensity : tuning_.pillarLightIntensity);
			lightManager_->SetPointLightRadius(name, isRune ? tuning_.runeLightRadius : tuning_.pillarLightRadius);
		}
		if (fog && tuning_.fogEnabled)
		{
			KCE::FogRenderer::Settings& s = fog->GetSettings();
			s.enabled = true;
			s.color = tuning_.fogColor;
			s.density = tuning_.fogDensity;
			s.skyAmount = tuning_.fogSkyAmount;
			s.maxOpacity = tuning_.fogMaxOpacity;
		}
		else if (fog && hasPrevFog_)
		{
			fog->GetSettings() = prevFog_;
		}
	}
	else if (lightsApplied_)
	{
		// 戻す。点光源は消せないので強さ 0 にする（Finalize では外す）
		if (hasPrevDirectional_)
		{
			lightManager_->SetDirectionalLight(prevDirectional_);
		}
		for (const std::string& name : lightNames_)
		{
			lightManager_->SetPointLightIntensity(name, 0.0f);
		}
		if (fog && hasPrevFog_)
		{
			fog->GetSettings() = prevFog_;
		}
		lightsApplied_ = false;
	}
}

void StageField::ApplyVisibility()
{
	for (const Piece& piece : pieces_)
	{
		if (piece.object)
		{
			piece.object->SetVisible(active_);
		}
	}
	if (baseFloor_)
	{
		baseFloor_->SetColor(ToColor(active_ ? tuning_.groundColor : Vector3{ prevFloorColor_.x, prevFloorColor_.y, prevFloorColor_.z }));
	}
}

void StageField::Update(const Vector3& playerPosition, float dt)
{
	if (active_ != tuning_.enabled)
	{
		active_ = tuning_.enabled;
		ApplyVisibility();
	}
	// ライトと霧の値は、ImGui で変えたらすぐ効くように毎フレーム渡す（数個の setter だけ）
	ApplyFogAndLights(active_);
	if (!active_)
	{
		return;
	}
	time_ += dt;

	// 遠景。プレイヤーの XZ に付いてくる（空のように動かない）。星は瞬く
	const float twinkleBase = 1.0f - kTwinkleDepth;
	for (size_t i = 0; i < skyOffsets_.size(); ++i)
	{
		KCE::GameObject* object = pieces_[skyBegin_ + i].object;
		if (!object)
		{
			continue;
		}
		const SkyOffset& s = skyOffsets_[i];
		object->SetPosition({ playerPosition.x + s.offset.x, s.offset.y, playerPosition.z + s.offset.z });
		if (pieces_[skyBegin_ + i].colorKind == 5)
		{
			const float twinkle = twinkleBase + kTwinkleDepth * (0.5f + 0.5f * std::sin(time_ * kTwinkleSpeed + s.twinklePhase));
			object->SetScale({ twinkle * kStarMaxSize, twinkle * kStarMaxSize, twinkle * kStarMaxSize });
		}
	}

	// 蛍。ゆっくり上へ漂って、上と下では小さくなって消える
	const int fireflyLive = (std::min)(tuning_.fireflyCount, static_cast<int>(fireflies_.size()));
	const float maxHeight = (std::max)(0.5f, tuning_.fireflyMaxHeight);
	for (size_t i = 0; i < fireflies_.size(); ++i)
	{
		KCE::GameObject* object = pieces_[fireflyBegin_ + i].object;
		if (!object)
		{
			continue;
		}
		if (static_cast<int>(i) >= fireflyLive)
		{
			object->SetPosition({ 0.0f, kRiserHiddenY, 0.0f });
			continue;
		}
		const Mote& m = fireflies_[i];
		const float rise = std::fmod(m.phase * maxHeight + time_ * tuning_.fireflyRiseSpeed * m.speed, maxHeight);
		const float fade = std::sin(kPi * rise / maxHeight);
		const float swayAngle = time_ * kFireflySwaySpeed * m.speed + m.phase * kTwoPi;
		object->SetPosition({ m.anchor.x + std::sin(swayAngle) * kFireflySwayRadius, kFireflyBaseHeight + rise, m.anchor.z + std::cos(swayAngle) * kFireflySwayRadius });
		const float size = tuning_.fireflySize * fade;
		object->SetScale({ size, size, size });
	}

	// 魔法陣の縁から、ときどき光が立ち上る
	riserTimer_ += dt;
	const float interval = (std::max)(0.02f, tuning_.riserIntervalSec);
	const float lifeRate = tuning_.riserRiseSpeed / (std::max)(0.5f, tuning_.riserHeight);
	const int riserLive = (std::min)(tuning_.riserCount, static_cast<int>(risers_.size()));
	if (riserTimer_ >= interval)
	{
		riserTimer_ = 0.0f;
		for (int i = 0; i < riserLive; ++i)
		{
			Mote& m = risers_[static_cast<size_t>(i)];
			if (m.life <= 0.0f)
			{
				const float angle = Rand01() * kTwoPi;
				const float r = arenaHalf_ * kRuneOuterRatio;
				m.anchor = { std::cos(angle) * r, 0.0f, std::sin(angle) * r };
				m.life = 1.0f;
				m.speed = 0.8f + Rand01() * 0.4f;
				break;
			}
		}
	}
	for (size_t i = 0; i < risers_.size(); ++i)
	{
		KCE::GameObject* object = pieces_[riserBegin_ + i].object;
		if (!object)
		{
			continue;
		}
		Mote& m = risers_[i];
		if (m.life <= 0.0f)
		{
			object->SetPosition({ 0.0f, kRiserHiddenY, 0.0f });
			continue;
		}
		m.life -= dt * lifeRate * m.speed;
		const float t = 1.0f - (std::max)(0.0f, m.life);
		const float fade = std::sin(kPi * std::clamp(t, 0.0f, 1.0f));
		object->SetPosition({ m.anchor.x, tuning_.tileHeight + t * tuning_.riserHeight, m.anchor.z });
		object->SetScale({ kRiserHalfWidth * fade, kRiserHalfLength * fade, kRiserHalfWidth * fade });
	}
}

void StageField::DrawCircle(float radius, float y, const Vector3& color, int segments) const
{
	KCE::LineManager* lines = KCE::LineManager::GetInstance();
	const Vector4 c = ToColor(color);
	const float step = kTwoPi / static_cast<float>(segments);
	for (int i = 0; i < segments; ++i)
	{
		const float a0 = step * static_cast<float>(i);
		const float a1 = step * static_cast<float>(i + 1);
		lines->DrawLine({ std::cos(a0) * radius, y, std::sin(a0) * radius }, { std::cos(a1) * radius, y, std::sin(a1) * radius }, c);
	}
}

void StageField::DrawLines() const
{
	if (!active_)
	{
		return;
	}
	KCE::LineManager* lines = KCE::LineManager::GetInstance();
	const float y = tuning_.tileHeight + kLineLift;

	// 割れ目
	const Vector4 crack = ToColor(tuning_.crackColor);
	for (const Crack& c : cracks_)
	{
		lines->DrawLine(c.a, c.b, crack);
	}

	// 魔法陣。ゆっくり脈打つ
	const float pulse = 1.0f + tuning_.runePulseAmount * std::sin(time_ * tuning_.runePulseSpeed * kTwoPi);
	const float k = tuning_.runeIntensity * pulse;
	const Vector3 rune = { tuning_.runeColor.x * k, tuning_.runeColor.y * k, tuning_.runeColor.z * k };
	const float rInner = arenaHalf_ * kRuneInnerRatio;
	const float rMid = arenaHalf_ * kRuneMidRatio;
	const float rOuter = arenaHalf_ * kRuneOuterRatio;
	DrawCircle(rInner, y, rune, kRuneSegments);
	DrawCircle(rMid, y, rune, kRuneSegments);
	DrawCircle(rOuter, y, rune, kRuneSegments);
	DrawCircle(rOuter + kEdgeInset, y, rune, kRuneSegments);
	// 六芒星（中の円に内接）
	const Vector4 runeC = ToColor(rune);
	constexpr int kStarPoints = 6;
	for (int i = 0; i < kStarPoints; ++i)
	{
		const float a0 = kTwoPi * static_cast<float>(i) / static_cast<float>(kStarPoints);
		const float a1 = kTwoPi * static_cast<float>(i + 2) / static_cast<float>(kStarPoints);
		lines->DrawLine({ std::cos(a0) * rMid, y, std::sin(a0) * rMid }, { std::cos(a1) * rMid, y, std::sin(a1) * rMid }, runeC);
	}
	// 外の円と中の円をつなぐ放射線
	for (int i = 0; i < kRuneSpokes; ++i)
	{
		const float a = kTwoPi * static_cast<float>(i) / static_cast<float>(kRuneSpokes);
		lines->DrawLine({ std::cos(a) * rMid, y, std::sin(a) * rMid }, { std::cos(a) * rOuter, y, std::sin(a) * rOuter }, runeC);
	}

	// 戦える範囲の縁（見えない壁の位置が分かるように、細い線を 2 本）
	const Vector4 edge = ToColor(tuning_.edgeColor);
	const float h = arenaHalf_;
	const Vector3 corners[4] = { { -h, y, -h }, { h, y, -h }, { h, y, h }, { -h, y, h } };
	for (int i = 0; i < 4; ++i)
	{
		const Vector3& a = corners[i];
		const Vector3& b = corners[(i + 1) % 4];
		lines->DrawLine(a, b, edge);
		const float inset = kEdgeInset;
		const Vector3 ia = { a.x - std::copysign(inset, a.x), y, a.z - std::copysign(inset, a.z) };
		const Vector3 ib = { b.x - std::copysign(inset, b.x), y, b.z - std::copysign(inset, b.z) };
		lines->DrawLine(ia, ib, edge);
	}
}

void StageField::DrawImGui()
{
#ifdef USE_IMGUI
	if (ImGui::Checkbox("ステージの飾りを出す（オフで旧グリッド）", &tuning_.enabled))
	{
		// 反映は次の Update
	}
	if (ImGui::Button("色を反映（石・柱・星など）"))
	{
		ApplyColors();
	}
	ImGui::TextDisabled("数・形の項目は Save してシーンを開き直すと反映。色・光・霧・粒は即時");
	ImGui::Text("飾り %d 個 / 最大 %d", static_cast<int>(pieces_.size()), static_cast<int>(kMaxPieces));
	tuning_.DrawTuningImGui();
#endif
}
