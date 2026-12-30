#include "StageField.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>
#include <numbers>

#include "base/Logger.h"
#include "engine/base/PathManager.h"
#include "gameobject/base/GameObject.h"
#include "gameobject/manager/GameObjectManager.h"
#include "graphics/3d/IRenderable3d.h"
#include "graphics/3d/Object3d.h"
#include "manager/graphics/LineManager.h"
#include "manager/graphics/ModelManager.h"
#include "manager/scene/LightManager.h"
#include "sequencer/editor/SequencerEditor.h"
#include "ui/LoadPump.h"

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
// 床の線の明るさが、目標へ寄る速さ（毎秒）
constexpr float kLineBrightnessRate = 3.0f;
// 床の高さ。石畳の上面 < 魔法陣の線 < 攻撃範囲の塗り（AttackCue の 0.03）の順に重ねる。
// 石畳を赤い塗りより上げると、攻撃の範囲が床に埋まって見えなくなる
constexpr float kTileTop = 0.008f;
constexpr float kLineHeight = 0.02f;
// 元の床（上面 y = 0）を下げる量。目地の底（-0.07）より下にして隠す
constexpr float kBaseFloorDrop = 0.12f;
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
// 岩
constexpr float kRockMinSize = 1.2f;
constexpr float kRockMaxSize = 3.0f;
constexpr float kRockSinkRatio = 0.3f;
constexpr float kRockBodyHeightRatio = 0.6f;
constexpr float kRockBodyDepthRatio = 0.8f;
constexpr float kMossHalfHeight = 0.1f;
constexpr float kMossSizeRatio = 0.8f;
// 門
constexpr int kMaxArches = 4;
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
// 門の近くには柱を置かない（通り道の半幅）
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
// 光の粒は、カメラからこの距離で消え、この距離で元の大きさになる（m）
constexpr float kMoteHideDistance = 4.0f;
constexpr float kMoteFullDistance = 8.0f;
// 光の立ち上り
constexpr float kRiserHalfWidth = 0.05f;
constexpr float kRiserHalfLength = 0.45f;
constexpr float kRiserHiddenY = -100.0f;
// 点光源
constexpr float kRuneLightHeight = 2.5f;
constexpr float kPointLightDecay = 1.5f;

// モデル。並びは StageField::ModelKind と同じ。models/<名前>/<末尾の名前>.obj を読む
constexpr const char* kModelNames[] = {
	"pillar", "pillar_broken", "arch", "rock_a", "rock_b", "rock_c", "tree",
	"crystal", "torch", "flame", "floor_a", "floor_b", "ground", "island",
};
constexpr char kModelExtension[] = ".obj";
// モデルの元の寸法（tools/blender/stage1_models.py と合わせる。m）
constexpr float kModelPlazaRadius = 32.32f;
constexpr float kModelPillarHeight = 8.5f;
constexpr float kModelPillarWidth = 1.6f;
constexpr float kTorchBowlHeight = 1.8f;
// 石畳のモデルは広場を 16 等分した扇形
constexpr int kFloorSectors = 16;
// 折れた柱の高さのばらつき
constexpr float kBrokenScaleMin = 0.8f;
constexpr float kBrokenScaleMax = 1.15f;
// 岩の大きさの倍率と、縦のばらつき。地面が波打つので少し沈める
constexpr float kRockModelScale = 0.9f;
constexpr float kRockHeightMin = 0.8f;
constexpr float kRockHeightMax = 1.3f;
constexpr int kRockVariations = 3;
constexpr float kGroundSink = 0.2f;
// 枯れ木
constexpr float kTreeMinScale = 0.9f;
constexpr float kTreeMaxScale = 1.5f;
constexpr float kTreeBoxHalfWidth = 0.2f;
constexpr float kTreeBoxHalfHeight = 2.4f;
// 木の色づき。色が変わり始める向き（+Z との cos）と、ばらつきの幅・刻み（黄金比）
constexpr float kFoliageStart = 0.1f;
constexpr float kFoliageScatter = 0.7f;
constexpr float kFoliageScatterStep = 0.618034f;
constexpr float kFoliageMinLength = 0.001f;
// 大樹の幅（高さに対する割合）。横に張り出した形にする
constexpr float kLandmarkWidthRatio = 1.9f;
// 燭台。戦える範囲の縁から外への距離と、辺に沿った位置（半幅に対する割合）
constexpr float kTorchOutside = 2.0f;
constexpr float kTorchAlongRatio = 0.5f;
constexpr float kTorchLightHeight = 2.7f;
constexpr float kTorchBoxHalfWidth = 0.2f;
constexpr float kFlameBoxHalfWidth = 0.18f;
constexpr float kFlameBoxHalfHeight = 0.35f;
// 炎のゆらぎ。割り切れない 2 つの速さを掛けて、繰り返しに見えないようにする
constexpr float kFlickerSpeedA = 9.0f;
constexpr float kFlickerSpeedB = 5.3f;
constexpr float kFlickerPhaseB = 1.7f;
// 水晶。広場の縁から外への距離
constexpr float kCrystalOutside = 1.8f;
constexpr float kCrystalMinScale = 0.8f;
constexpr float kCrystalMaxScale = 1.25f;
constexpr float kCrystalLightHeight = 1.6f;
constexpr float kCrystalBoxHalfWidth = 0.3f;
constexpr float kCrystalBoxHalfHeight = 0.9f;
constexpr float kDegToRad = kPi / 180.0f;
// クリア演出で戻ってくる物のモデル（tools/blender/awaken_models.py）
constexpr const char* kFlowerModels[] = { "awaken/flower_a", "awaken/flower_b" };
constexpr char kBlossomModel[] = "awaken/blossom";
constexpr char kPetalModel[] = "awaken/petal";
// 波の先頭の半径（m）。直り具合 p（0〜1）の、1次と2次の係数。1 でいちばん遠い物まで届く
constexpr float kAwakenRadiusLinear = 18.0f;
constexpr float kAwakenRadiusSquare = 78.0f;
// 波が通り過ぎてから変わりきるまでの幅。遠いほど広い（距離に対する割合と、範囲 m）
constexpr float kAwakenWidthRatio = 0.6f;
constexpr float kAwakenWidthMin = 1.0f;
constexpr float kAwakenWidthMax = 8.0f;
// 光と空が変わりきるときの直り具合
constexpr float kAwakenLightEnd = 0.7f;
// 床と地面は1枚が大きいので、まとめてこの距離で変える（m）
constexpr float kAwakenTileDistance = 8.0f;
constexpr float kAwakenGroundDistance = 26.0f;
// 波の先頭の光の輪。本数・間隔・床からの高さ・消えきる半径（m）と明るさ
constexpr int kAwakenRingCount = 10;
constexpr float kAwakenRingGap = 0.14f;
constexpr float kAwakenRingHeight = 0.06f;
constexpr float kAwakenRingFadeRadius = 70.0f;
constexpr float kAwakenRingGain = 3.0f;
// 波の先頭に立つ光の幕。色、高さ（m）、1区切りに立てる本数、外へ倒す量（m）
constexpr Vector3 kAwakenWallColor = { 1.1f, 3.4f, 2.6f };
constexpr float kAwakenWallHeight = 1.1f;
constexpr int kAwakenWallSteps = 5;
constexpr float kAwakenWallLean = 0.5f;
// 切り分けた床と地面（モデルの大きさ基準）。床は内側からの輪の中ほどの半径と扇の中ほどの角度、地面は区画の数と半径
constexpr float kFloorSplitRadius[] = { 3.0f, 9.0f, 15.0f, 21.5f, 29.0f };
constexpr float kFloorSplitAngle = -0.37f;
constexpr int kGroundSplit = 12;
constexpr float kGroundSplitRadius = 45.0f;
// 立ち直る柱が、欠けた柱と入れ替わるときの伸び具合
constexpr float kPillarSwapAmount = 0.35f;
// 草花。足元を空ける半径、散らす半径、足元に寄せる強さ（1 で均等）、大きさ
constexpr float kFlowerInnerRadius = 1.0f;
constexpr float kFlowerOuterRadius = 31.0f;
constexpr float kFlowerSpread = 1.25f;
constexpr float kFlowerMinScale = 0.9f;
constexpr float kFlowerMaxScale = 1.6f;
// 遠い花を大きくする割合（散らす端で 1 + この値 倍）
constexpr float kFlowerFarGrow = 1.8f;
// 咲くときに一度ふくらむ量
constexpr float kBloomOvershoot = 0.35f;
// 花びら。大きさ、舞う半径、回る速さ、昇る速さ、上限の高さ、カメラの前で消す距離
constexpr float kPetalSize = 0.13f;
constexpr float kPetalMinRadius = 1.2f;
constexpr float kPetalMaxRadius = 15.0f;
constexpr float kPetalOrbitSpeed = 2.6f;
constexpr float kPetalRiseSpeed = 1.1f;
constexpr float kPetalMaxHeight = 8.0f;
constexpr float kPetalSpinSpeed = 3.0f;
constexpr float kPetalHideDistance = 1.0f;
// 浮島。昇る高さ、巡る速さ（rad/s）、揺れの幅と速さ
constexpr float kIslandLift = 5.0f;
constexpr float kIslandOrbitSpeed = 0.05f;
constexpr float kIslandBobMeters = 1.6f;
constexpr float kIslandBobSpeed = 1.3f;
// 光の粒は、明るい空の下で大きいと四角く見えるので、小さくする割合
constexpr float kAwakenMoteShrink = 0.45f;

// 照明のプリセット。中身は JSON（光と霧の項目だけ）
struct LightingPreset
{
	const char* label;
	const char* path;
};
constexpr LightingPreset kLightingPresets[] = {
	{ "夕暮れ", "json/arena/stage/lighting/dusk.json" },
	{ "月夜", "json/arena/stage/lighting/moonlit.json" },
	{ "明るめ", "json/arena/stage/lighting/bright.json" },
};
constexpr int kJsonIndent = 2;

/** @brief 門の向き。中心から見た外向き（XZ）。 */
struct GateDirection
{
	float x;
	float z;
};
// 奥、左、右、手前の順
constexpr GateDirection kGateDirections[kMaxArches] = { { 0.0f, 1.0f }, { -1.0f, 0.0f }, { 1.0f, 0.0f }, { 0.0f, -1.0f } };

/** @brief 0〜1 の線形補間 */
float LerpF(float a, float b, float t)
{
	return a + (b - a) * t;
}

/** @brief 3成分の線形補間 */
Vector3 LerpV(const Vector3& a, const Vector3& b, float t)
{
	return a + (b - a) * t;
}

/** @brief 始めと終わりをゆっくりにした 0〜1 */
float Smooth01(float t)
{
	const float u = std::clamp(t, 0.0f, 1.0f);
	return u * u * (3.0f - 2.0f * u);
}

/** @brief 直り具合（0〜1）から、波の先頭の半径（m）を出す */
float AwakenRadius(float progress)
{
	return (kAwakenRadiusLinear + kAwakenRadiusSquare * progress) * progress;
}

/** @brief 炎のゆらぎ。1 - amount 〜 1 の倍率。 */
float FlickerScale(float time, float phase, float amount)
{
	const float wave = std::sin(time * kFlickerSpeedA + phase) * std::sin(time * kFlickerSpeedB + phase * kFlickerPhaseB);
	return 1.0f - amount * (0.5f + 0.5f * wave);
}

/** @brief 色に、倍率を weight の分だけ掛ける。weight 0 で元のまま */
Vector4 ScaleColor(const Vector4& c, const Vector3& scale, float weight)
{
	return { c.x * LerpF(1.0f, scale.x, weight), c.y * LerpF(1.0f, scale.y, weight), c.z * LerpF(1.0f, scale.z, weight), c.w };
}

Vector4 ToColor(const Vector3& c)
{
	return { c.x, c.y, c.z, 1.0f };
}
} // namespace

StageFieldTuning::StageFieldTuning()
{
	Register("enabled", &enabled);
	Register("useModels", &useModels);
	Register("modelFolder", &modelFolder);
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
	Register("rockCount", &rockCount);
	Register("rockDistanceMin", &rockDistanceMin);
	Register("rockDistanceMax", &rockDistanceMax);
	Register("archEnabled", &archEnabled);
	Register("archDistance", &archDistance);
	Register("archCount", &archCount);
	Register("treeCount", &treeCount);
	Register("torchCount", &torchCount);
	Register("crystalCount", &crystalCount);
	Register("landmarkScale", &landmarkScale);
	Register("landmarkDistance", &landmarkDistance);
	Register("foliageBlend", &foliageBlend);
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
	Register("woodColor", &woodColor);
	Register("landmarkColor", &landmarkColor);
	Register("foliageColor", &foliageColor);
	Register("islandColor", &islandColor);
	Register("runeColor", &runeColor);
	Register("crackColor", &crackColor);
	Register("edgeColor", &edgeColor);
	Register("starColor", &starColor);
	Register("fireflyColor", &fireflyColor);
	Register("riserColor", &riserColor);
	Register("flameColor", &flameColor);
	Register("crystalColor", &crystalColor);
	Register("ambientColor", &ambientColor);
	Register("sunColor", &sunColor);
	Register("sunIntensity", &sunIntensity);
	Register("sunAzimuthDeg", &sunAzimuthDeg);
	Register("sunElevationDeg", &sunElevationDeg);
	Register("runeLightColor", &runeLightColor);
	Register("runeLightIntensity", &runeLightIntensity);
	Register("runeLightRadius", &runeLightRadius);
	Register("torchLightColor", &torchLightColor);
	Register("torchLightIntensity", &torchLightIntensity);
	Register("torchLightRadius", &torchLightRadius);
	Register("torchFlicker", &torchFlicker);
	Register("crystalLightColor", &crystalLightColor);
	Register("crystalLightIntensity", &crystalLightIntensity);
	Register("crystalLightRadius", &crystalLightRadius);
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
	Register("awakenFogColor", &awakenFogColor);
	Register("awakenFogDensity", &awakenFogDensity);
	Register("awakenAmbientColor", &awakenAmbientColor);
	Register("awakenSunColor", &awakenSunColor);
	Register("awakenSunIntensity", &awakenSunIntensity);
	Register("awakenGroundColor", &awakenGroundColor);
	Register("awakenTileColor", &awakenTileColor);
	Register("awakenPillarColor", &awakenPillarColor);
	Register("awakenWoodColor", &awakenWoodColor);
	Register("awakenFoliageColor", &awakenFoliageColor);
	Register("awakenIslandColor", &awakenIslandColor);
	Register("awakenLandmarkColor", &awakenLandmarkColor);
	Register("awakenMoteColor", &awakenMoteColor);
	Register("blossomColor", &blossomColor);
	Register("flowerColor", &flowerColor);
	Register("petalColor", &petalColor);
	Register("blossomEnabled", &blossomEnabled);
	Register("flowerCount", &flowerCount);
	Register("petalCount", &petalCount);
}

bool StageFieldTuning::ApplyPreset(const std::string& relativePath)
{
	std::ifstream input(KCE::PathManager::ResolveApplicationResource(relativePath));
	const nlohmann::json json = input ? nlohmann::json::parse(input, nullptr, false) : nlohmann::json();
	if (!json.is_object())
	{
		KCE::Logger::Log("StageField: プリセット " + relativePath + " を読めません（今の値のまま）\n", KCE::Logger::LogLevel::Warning);
		return false;
	}
	Deserialize(json);
	return true;
}

bool StageFieldTuning::SavePreset(const std::string& relativePath) const
{
	const auto fullPath = KCE::PathManager::ResolveApplicationResource(relativePath);
	nlohmann::json json;
	{
		std::ifstream input(fullPath);
		json = input ? nlohmann::json::parse(input, nullptr, false) : nlohmann::json();
	}
	if (!json.is_object())
	{
		KCE::Logger::Log("StageField: プリセット " + relativePath + " を読めないので、保存をやめた\n", KCE::Logger::LogLevel::Error);
		return false;
	}
	// 元からある項目だけ差し替える。数や形まで混ざらないように
	const nlohmann::json current = Serialize();
	for (auto& [key, value] : json.items())
	{
		if (current.contains(key))
		{
			value = current.at(key);
		}
	}
	std::ofstream output(fullPath);
	output << json.dump(kJsonIndent) << '\n';
	output.close();
	if (!output)
	{
		KCE::Logger::Log("StageField: プリセット " + relativePath + " を書き出せません\n", KCE::Logger::LogLevel::Error);
		return false;
	}
	return true;
}

float StageField::Rand01()
{
	// xorshift32。作る位置が毎回同じになればいいので、品質は問わない
	seed_ ^= seed_ << 13;
	seed_ ^= seed_ >> 17;
	seed_ ^= seed_ << 5;
	return static_cast<float>(seed_ & 0xFFFFFFu) / static_cast<float>(0x1000000u);
}

void StageField::LoadModels()
{
	static_assert(std::size(kModelNames) == static_cast<size_t>(ModelKind::Count), "kModelNames と ModelKind の数が違う");
	KCE::ModelManager* models = KCE::ModelManager::GetInstance();
	for (size_t i = 0; i < modelReady_.size(); ++i)
	{
		modelReady_[i] = false;
		if (tuning_.useModels)
		{
			// 読めなければ登録されず nullptr が返る（原因はエンジンがログに出す）
			models->LoadModel((tuning_.modelFolder + "/" + kModelNames[i]), kModelExtension);
			modelReady_[i] = models->FindModel((tuning_.modelFolder + "/" + kModelNames[i])) != nullptr;
		}
	}
}

KCE::GameObject* StageField::MakePiece(const std::string& name, const std::string& modelName, const Vector3& position, const Vector3& scale, float yaw, Paint paint, bool emissive, float shade)
{
	if (pieces_.size() >= kMaxPieces || !manager_)
	{
		return nullptr;
	}
	KCE::GameObject* object = manager_->CreateGameObject(name);
	LoadPump::Tick();
	if (!object)
	{
		return nullptr;
	}
	if (!modelName.empty())
	{
		// 素材の設定はモデルごとに持つので、色やライトより先に差し替える
		object->SetModel(modelName);
	}
	object->SetPosition(position);
	object->SetScale(scale);
	object->SetRotation({ 0.0f, yaw, 0.0f });
	if (emissive)
	{
		// ライト無しの Forward で HDR の色をそのまま出す
		if (KCE::IRenderable3d* renderable = object->GetRenderable3d())
		{
			renderable->SetRenderingType(KCE::RenderingType::Forward);
			renderable->SetEnableLighting(false);
		}
	}
	if (KCE::Object3d* obj3d = object->GetObject3d())
	{
		// 影は、立っている物だけが落とす。床・遠景・光る物は落とさない（影のパスを軽く保つ）
		const bool standing = paint == Paint::Pillar || paint == Paint::Moss || paint == Paint::Rock || paint == Paint::Wood;
		obj3d->SetCastShadow(standing && !emissive);
	}
	object->SetUpdateEnabled(false);

	Piece piece;
	piece.object = object;
	piece.paint = paint;
	piece.shade = shade;
	pieces_.push_back(piece);
	object->SetColor(ToColor(ColorOf(piece)));
	return object;
}

KCE::GameObject* StageField::MakeBox(const std::string& name, const Vector3& position, const Vector3& halfScale, float yaw, Paint paint, bool emissive, float shade)
{
	return MakePiece(name, {}, position, halfScale, yaw, paint, emissive, shade);
}

KCE::GameObject* StageField::MakeModel(ModelKind kind, const std::string& name, const Vector3& position, const Vector3& scale, float yaw, Paint paint, bool emissive, float shade)
{
	return MakePiece(name, (tuning_.modelFolder + "/" + kModelNames[static_cast<size_t>(kind)]), position, scale, yaw, paint, emissive, shade);
}

bool StageField::IsInGate(float x, float z) const
{
	const int count = tuning_.archEnabled ? std::clamp(tuning_.archCount, 0, kMaxArches) : 0;
	for (int i = 0; i < count; ++i)
	{
		const GateDirection& d = kGateDirections[i];
		const float outward = x * d.x + z * d.z;
		const float sideways = x * d.z - z * d.x;
		if (outward > 0.0f && std::fabs(sideways) < kArchClearHalfWidth)
		{
			return true;
		}
	}
	return false;
}

Vector3 StageField::ColorOf(const Piece& piece) const
{
	const StageFieldTuning& t = tuning_;
	switch (piece.paint)
	{
	case Paint::Tile:
		return { LerpF(t.tileColorA.x, t.tileColorB.x, piece.shade), LerpF(t.tileColorA.y, t.tileColorB.y, piece.shade), LerpF(t.tileColorA.z, t.tileColorB.z, piece.shade) };
	case Paint::Pillar: return t.pillarColor + (t.foliageColor - t.pillarColor) * piece.shade;
	case Paint::Moss: return t.mossColor;
	case Paint::Rock: return t.rockColor;
	case Paint::Island: return t.islandColor;
	case Paint::Star: return t.starColor;
	case Paint::Firefly: return t.fireflyColor;
	case Paint::Riser: return t.riserColor;
	case Paint::Ground: return t.groundColor;
	case Paint::Wood: return t.woodColor + (t.foliageColor - t.woodColor) * piece.shade;
	case Paint::Landmark: return t.landmarkColor;
	case Paint::Flame: return t.flameColor;
	case Paint::Crystal: return LerpV(t.crystalColor, grade_.crystalColor, grade_.weight);
	case Paint::Flower: return t.flowerColor;
	case Paint::Blossom: return t.blossomColor;
	case Paint::Petal: return t.petalColor;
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
	ApplyBaseFloor();
}

void StageField::CollectBackdrop(std::vector<KCE::GameObject*>& out) const
{
	for (const Piece& piece : pieces_)
	{
		if (!piece.object || (piece.paint != Paint::Pillar && piece.paint != Paint::Wood && piece.paint != Paint::Landmark))
		{
			continue;
		}
		// 燭台も柱と同じ色だが、広場の中にあるので外す
		const Vector3& position = piece.object->GetPosition();
		if (position.x * position.x + position.z * position.z >= plazaRadius_ * plazaRadius_)
		{
			out.push_back(piece.object);
		}
	}
}

void StageField::ApplyBaseFloor()
{
	if (!baseFloor_)
	{
		return;
	}
	baseFloor_->SetColor(ToColor(active_ ? tuning_.groundColor : Vector3{ prevFloorColor_.x, prevFloorColor_.y, prevFloorColor_.z }));
	// 石畳の目地が見えるように、元の床を下へどける
	baseFloor_->SetPosition({ prevFloorPosition_.x, prevFloorPosition_.y - (active_ ? kBaseFloorDrop : 0.0f), prevFloorPosition_.z });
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
	lights_.clear();
	lights_.reserve(1 + kMaxTorches + kMaxCrystals);
	blooms_.clear();
	petalBegin_ = 0;
	petalEnd_ = 0;
	awakenSec_ = -1.0f;
	restore_ = 0.0f;
	awakenLight_ = 0.0f;
	awakenPainted_ = false;

	if (baseFloor_)
	{
		prevFloorPosition_ = baseFloor_->GetPosition();
		if (KCE::IRenderable3d* renderable = baseFloor_->GetRenderable3d())
		{
			prevFloorColor_ = renderable->GetColor();
		}
	}

	LoadModels();
	BuildFloor();
	BuildPillars();
	BuildRocks();
	BuildArch();
	BuildTrees();
	BuildLandmark();
	AddLight("Stage_RuneLight", LightKind::Rune, { 0.0f, kRuneLightHeight, 0.0f }, 0.0f);
	BuildTorches();
	BuildCrystals();
	BuildSky();
	BuildParticles();
	BuildCracks();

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
		for (const StageLight& light : lights_)
		{
			lightManager_->RemovePointLight(light.name);
		}
	}
	lights_.clear();
	pieces_.clear();
	manager_ = nullptr;
	lightManager_ = nullptr;
	baseFloor_ = nullptr;
}

void StageField::BuildFloor()
{
	const float plazaScale = plazaRadius_ / kModelPlazaRadius;
	if (HasModel(ModelKind::Ground))
	{
		// 広場の外の地面。縁が崩れた浮島の形
		MakeModel(ModelKind::Ground, "Stage_Ground", { 0.0f, 0.0f, 0.0f }, { plazaScale, 1.0f, plazaScale }, 0.0f, Paint::Ground, false);
	}
	if (HasModel(ModelKind::FloorA) && HasModel(ModelKind::FloorB))
	{
		// 扇形を 2 種類、交互に回して並べる。継ぎ目の石の並びは 2 種類でそろえてある
		for (int i = 0; i < kFloorSectors; ++i)
		{
			const float yaw = kTwoPi * static_cast<float>(i) / static_cast<float>(kFloorSectors);
			MakeModel(i % 2 == 0 ? ModelKind::FloorA : ModelKind::FloorB, "Stage_Floor", { 0.0f, 0.0f, 0.0f }, { plazaScale, 1.0f, plazaScale }, yaw, Paint::Tile, false);
		}
		return;
	}

	// モデルが無いときの石畳。同心円のリングに、石を 1 枚ずつ並べる（リングごとに色味を変える）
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
			const Vector3 position = { std::cos(angle) * rMid, kTileTop - halfY - jitter * kTileHeightJitter, std::sin(angle) * rMid };
			// 箱の X 軸を放射方向に向ける（Y 回転 θ で X 軸は (cosθ, 0, -sinθ)）
			MakeBox("Stage_Tile", position, { radialHalf, halfY, tangHalf }, -angle, Paint::Tile, false, shade);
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
		if (IsInGate(x, z))
		{
			Rand01();
			Rand01();
			continue;
		}
		const bool broken = Rand01() < tuning_.brokenRatio;
		const float heightRatio = Rand01();
		const float height = broken ? LerpF(kBrokenMinHeight, kBrokenMaxHeight, heightRatio) : LerpF(tuning_.pillarMinHeight, tuning_.pillarMaxHeight, heightRatio);

		if (HasModel(broken ? ModelKind::PillarBroken : ModelKind::Pillar))
		{
			// 同じモデルに見えないように、1 本ずつ向きを変える
			const float widthScale = tuning_.pillarWidth / kModelPillarWidth;
			const float heightScale = broken ? widthScale * LerpF(kBrokenScaleMin, kBrokenScaleMax, heightRatio) : height / kModelPillarHeight;
			MakeModel(broken ? ModelKind::PillarBroken : ModelKind::Pillar, "Stage_Pillar", { x, 0.0f, z }, { widthScale, heightScale, widthScale }, Rand01() * kTwoPi, Paint::Pillar, false, FoliageShade(x, z, i));
			continue;
		}

		MakeBox("Stage_PillarBase", { x, kPillarBaseHalfHeight, z }, { w * kPillarBaseRatio, kPillarBaseHalfHeight, w * kPillarBaseRatio }, angle, Paint::Pillar, false);
		const float shaftBottom = kPillarBaseHalfHeight * 2.0f;
		const float shaftHalf = (height - shaftBottom) * 0.5f;
		const float shaftY = shaftBottom + shaftHalf;
		// 角を 45 度ずらした 2 本を重ねて、八角柱っぽくする
		MakeBox("Stage_PillarA", { x, shaftY, z }, { w, shaftHalf, w }, angle, Paint::Pillar, false);
		MakeBox("Stage_PillarB", { x, shaftY, z }, { w * kPillarOctagonScale, shaftHalf, w * kPillarOctagonScale }, angle + kPi * 0.25f, Paint::Pillar, false);
		if (broken)
		{
			// 欠けた柱。上に苔、足元に瓦礫
			MakeBox("Stage_PillarMoss", { x, height + kMossHalfHeight, z }, { w * kMossSizeRatio, kMossHalfHeight, w * kMossSizeRatio }, angle, Paint::Moss, false);
			MakeBox("Stage_Rubble", { x + w * 1.6f, w * 0.5f, z - w }, { w * 0.6f, w * 0.5f, w * 0.8f }, angle + 0.6f, Paint::Pillar, false);
		}
		else
		{
			MakeBox("Stage_PillarCap", { x, height + kPillarCapHalfHeight, z }, { w * kPillarBaseRatio, kPillarCapHalfHeight, w * kPillarBaseRatio }, angle, Paint::Pillar, false);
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
		if (IsInGate(x, z))
		{
			continue;
		}
		const ModelKind kind = static_cast<ModelKind>(static_cast<int>(ModelKind::RockA) + i % kRockVariations);
		if (HasModel(kind))
		{
			const float scale = size * kRockModelScale;
			MakeModel(kind, "Stage_Rock", { x, -kGroundSink, z }, { scale, scale * LerpF(kRockHeightMin, kRockHeightMax, Rand01()), scale }, yaw, Paint::Rock, false);
			continue;
		}
		const float bodyY = size * kRockSinkRatio;
		const float bodyHalfY = size * kRockBodyHeightRatio;
		MakeBox("Stage_Rock", { x, bodyY, z }, { size, bodyHalfY, size * kRockBodyDepthRatio }, yaw, Paint::Rock, false);
		MakeBox("Stage_RockMoss", { x, bodyY + bodyHalfY + kMossHalfHeight * 0.5f, z }, { size * kMossSizeRatio, kMossHalfHeight, size * kMossSizeRatio * kRockBodyDepthRatio }, yaw, Paint::Moss, false);
	}
}

void StageField::BuildArch()
{
	if (!tuning_.archEnabled)
	{
		return;
	}
	const float distance = plazaRadius_ + tuning_.archDistance;
	const int count = std::clamp(tuning_.archCount, 0, kMaxArches);
	for (int i = 0; i < count; ++i)
	{
		// 門の正面が中心を向くように回す（Y 回転 θ で Z 軸は (sinθ, 0, cosθ)）
		const GateDirection& d = kGateDirections[i];
		const float yaw = std::atan2(d.x, d.z);
		const Vector3 center = { d.x * distance, 0.0f, d.z * distance };
		if (HasModel(ModelKind::Arch))
		{
			MakeModel(ModelKind::Arch, "Stage_Arch", center, { 1.0f, 1.0f, 1.0f }, yaw, Paint::Pillar, false);
			continue;
		}
		for (int side = -1; side <= 1; side += 2)
		{
			const float along = kArchSideX * static_cast<float>(side);
			const float x = center.x + d.z * along;
			const float z = center.z - d.x * along;
			MakeBox("Stage_ArchBase", { x, kArchBaseHalfHeight, z }, { kArchSideHalfWidth * kArchBaseRatio, kArchBaseHalfHeight, kArchSideHalfWidth * kArchBaseRatio }, yaw, Paint::Pillar, false);
			MakeBox("Stage_ArchPillar", { x, kArchBaseHalfHeight * 2.0f + kArchSideHalfHeight, z }, { kArchSideHalfWidth, kArchSideHalfHeight, kArchSideHalfWidth }, yaw, Paint::Pillar, false);
		}
		const float lintelY = kArchBaseHalfHeight * 2.0f + kArchSideHalfHeight * 2.0f + kArchLintelHalfHeight;
		MakeBox("Stage_ArchLintel", { center.x, lintelY, center.z }, { kArchLintelHalfLength, kArchLintelHalfHeight, kArchLintelHalfDepth }, yaw, Paint::Pillar, false);
		MakeBox("Stage_ArchMoss", { center.x, lintelY + kArchLintelHalfHeight + kMossHalfHeight, center.z }, { kArchLintelHalfLength * kMossSizeRatio, kMossHalfHeight, kArchLintelHalfDepth * kMossSizeRatio }, yaw, Paint::Moss, false);
		// まぐさの下に、門の奥から漏れる光の帯
		MakeBox("Stage_ArchGlow", { center.x, lintelY - kArchLintelHalfHeight - kArchGlowHalfThick, center.z }, { kArchGlowHalfLength, kArchGlowHalfThick, kArchGlowHalfThick }, yaw, Paint::Rune, true);
	}
}

void StageField::BuildTrees()
{
	const int count = (std::max)(0, tuning_.treeCount);
	for (int i = 0; i < count; ++i)
	{
		// 等間隔から少しずらす。完全な乱数だと固まって生える
		const float angle = kTwoPi * (static_cast<float>(i) + Rand01()) / static_cast<float>(count);
		const float distance = plazaRadius_ + LerpF(tuning_.rockDistanceMin, tuning_.rockDistanceMax, Rand01());
		const float scale = LerpF(kTreeMinScale, kTreeMaxScale, Rand01());
		const float yaw = Rand01() * kTwoPi;
		const float x = std::cos(angle) * distance;
		const float z = std::sin(angle) * distance;
		if (IsInGate(x, z))
		{
			continue;
		}
		if (HasModel(ModelKind::Tree))
		{
			MakeModel(ModelKind::Tree, "Stage_Tree", { x, -kGroundSink, z }, { scale, scale, scale }, yaw, Paint::Wood, false, FoliageShade(x, z, i));
		}
		else
		{
			MakeBox("Stage_Tree", { x, kTreeBoxHalfHeight * scale, z }, { kTreeBoxHalfWidth * scale, kTreeBoxHalfHeight * scale, kTreeBoxHalfWidth * scale }, yaw, Paint::Wood, false);
		}
	}
}

float StageField::FoliageShade(float x, float z, int index) const
{
	if (tuning_.foliageBlend <= 0.0f)
	{
		return 0.0f;
	}
	// 奥（+Z）の大樹に近いほど色づく。並びで少し散らして、境目をぼかす
	const float length = (std::max)(std::sqrt(x * x + z * z), kFoliageMinLength);
	const float scatter = std::fmod(static_cast<float>(index) * kFoliageScatterStep, 1.0f) - 0.5f;
	const float toward = (z / length - kFoliageStart) / (1.0f - kFoliageStart);
	return std::clamp(toward + scatter * kFoliageScatter, 0.0f, 1.0f) * tuning_.foliageBlend;
}

void StageField::BuildLandmark()
{
	if (tuning_.landmarkScale <= 0.0f || !HasModel(ModelKind::Pillar))
	{
		return;
	}
	// 奥の門の向こうに立つ大樹。どこにいても方角の目印になる
	const float scale = tuning_.landmarkScale;
	MakeModel(ModelKind::Pillar, "Stage_Landmark", { 0.0f, -kGroundSink, plazaRadius_ + tuning_.landmarkDistance }, { scale * kLandmarkWidthRatio, scale, scale * kLandmarkWidthRatio }, 0.0f, Paint::Landmark, false);
}

void StageField::BuildTorches()
{
	const int count = std::clamp(tuning_.torchCount, 0, static_cast<int>(kMaxTorches));
	const float outside = arenaHalf_ + kTorchOutside;
	const float along = arenaHalf_ * kTorchAlongRatio;
	const auto position = [&](int i)
	{
		// 4 辺を順に回って、2 周目は反対側へ置く
		const GateDirection& d = kGateDirections[i % kMaxArches];
		const float side = i < kMaxArches ? along : -along;
		return Vector3{ d.x * outside + d.z * side, 0.0f, d.z * outside - d.x * side };
	};
	for (int i = 0; i < count; ++i)
	{
		const Vector3 p = position(i);
		if (HasModel(ModelKind::Torch))
		{
			MakeModel(ModelKind::Torch, "Stage_Torch", p, { 1.0f, 1.0f, 1.0f }, Rand01() * kTwoPi, Paint::Pillar, false);
		}
		else
		{
			MakeBox("Stage_Torch", { p.x, kTorchBowlHeight * 0.5f, p.z }, { kTorchBoxHalfWidth, kTorchBowlHeight * 0.5f, kTorchBoxHalfWidth }, 0.0f, Paint::Pillar, false);
		}
		AddLight("Stage_TorchLight_" + std::to_string(i), LightKind::Torch, { p.x, kTorchLightHeight, p.z }, Rand01() * kTwoPi);
	}
	// 炎は毎フレーム揺らすので、続き番号でまとめて置く
	flameBegin_ = pieces_.size();
	for (int i = 0; i < count; ++i)
	{
		const Vector3 p = position(i);
		if (HasModel(ModelKind::Flame))
		{
			MakeModel(ModelKind::Flame, "Stage_Flame", { p.x, kTorchBowlHeight, p.z }, { 1.0f, 1.0f, 1.0f }, Rand01() * kTwoPi, Paint::Flame, true);
		}
		else
		{
			MakeBox("Stage_Flame", { p.x, kTorchBowlHeight + kFlameBoxHalfHeight, p.z }, { kFlameBoxHalfWidth, kFlameBoxHalfHeight, kFlameBoxHalfWidth }, 0.0f, Paint::Flame, true);
		}
	}
	flameEnd_ = pieces_.size();
}

void StageField::BuildCrystals()
{
	const int count = std::clamp(tuning_.crystalCount, 0, static_cast<int>(kMaxCrystals));
	const int slots = (std::max)(1, tuning_.pillarCount);
	const float radius = plazaRadius_ + kCrystalOutside;
	for (int i = 0; i < count; ++i)
	{
		// 柱と柱の間に置く（柱は半分ずらした角度に立っている）
		const float angle = kTwoPi * static_cast<float>((i * slots) / count + 1) / static_cast<float>(slots);
		const float scale = LerpF(kCrystalMinScale, kCrystalMaxScale, Rand01());
		const float yaw = Rand01() * kTwoPi;
		const float x = std::cos(angle) * radius;
		const float z = std::sin(angle) * radius;
		if (IsInGate(x, z))
		{
			continue;
		}
		if (HasModel(ModelKind::Crystal))
		{
			MakeModel(ModelKind::Crystal, "Stage_Crystal", { x, 0.0f, z }, { scale, scale, scale }, yaw, Paint::Crystal, true);
		}
		else
		{
			MakeBox("Stage_Crystal", { x, kCrystalBoxHalfHeight, z }, { kCrystalBoxHalfWidth, kCrystalBoxHalfHeight, kCrystalBoxHalfWidth }, yaw, Paint::Crystal, true);
		}
		// 光は水晶より内側へ寄せる。石畳に光だまりを作るため
		const float lightRadius = radius - kCrystalOutside;
		AddLight("Stage_CrystalLight_" + std::to_string(i), LightKind::Crystal, { std::cos(angle) * lightRadius, kCrystalLightHeight, std::sin(angle) * lightRadius }, 0.0f);
	}
}

void StageField::AddLight(const std::string& name, LightKind kind, const Vector3& position, float phase)
{
	if (!lightManager_)
	{
		return;
	}
	lightManager_->AddPointLight(name);
	lightManager_->SetPointLightPosition(name, position);
	lightManager_->SetPointLightDecay(name, kPointLightDecay);
	lights_.push_back({ name, kind, phase });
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
		if (HasModel(ModelKind::Island))
		{
			if (MakeModel(ModelKind::Island, "Stage_Island", offset, { halfWidth, halfWidth, halfWidth }, yaw, Paint::Island, false))
			{
				skyOffsets_.push_back({ offset, 0.0f });
			}
			continue;
		}
		if (MakeBox("Stage_Island", offset, { halfWidth, kIslandHalfThickness, halfWidth * 0.7f }, yaw, Paint::Island, false))
		{
			skyOffsets_.push_back({ offset, 0.0f });
		}
		const Vector3 under = { offset.x, offset.y - kIslandHalfThickness - kIslandUnderHalfHeight, offset.z };
		if (MakeBox("Stage_IslandUnder", under, { halfWidth * kIslandUnderRatio, kIslandUnderHalfHeight, halfWidth * kIslandUnderRatio * 0.7f }, yaw + kPi * 0.25f, Paint::Island, false))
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
		if (MakeBox("Stage_Star", offset, { size, size, size }, Rand01() * kTwoPi, Paint::Star, true))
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
		if (MakeBox("Stage_Firefly", { mote.anchor.x, kRiserHiddenY, mote.anchor.z }, { tuning_.fireflySize, tuning_.fireflySize, tuning_.fireflySize }, 0.0f, Paint::Firefly, true))
		{
			fireflies_.push_back(mote);
		}
	}
	fireflyEnd_ = pieces_.size();

	riserBegin_ = pieces_.size();
	const int risers = (std::max)(0, tuning_.riserCount);
	for (int i = 0; i < risers; ++i)
	{
		if (MakeBox("Stage_Riser", { 0.0f, kRiserHiddenY, 0.0f }, { kRiserHalfWidth, kRiserHalfLength, kRiserHalfWidth }, 0.0f, Paint::Riser, true))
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
		Vector3 p = { std::cos(angle) * distance, kLineHeight, std::sin(angle) * distance };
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
		const float azimuth = tuning_.sunAzimuthDeg * kDegToRad;
		const float elevation = tuning_.sunElevationDeg * kDegToRad;
		KCE::DirectionalLight sun = prevDirectional_;
		sun.color = ToColor(tuning_.sunColor);
		sun.intensity = muteSun_ ? 0.0f : tuning_.sunIntensity;
		// 来る方角と高さから、光の進む向き（逆向き）を作る
		sun.direction = { -std::sin(azimuth) * std::cos(elevation), -std::sin(elevation), -std::cos(azimuth) * std::cos(elevation) };
		sun.ambient = ToColor(muteAmbient_ ? Vector3{ 0.0f, 0.0f, 0.0f } : tuning_.ambientColor);
		// 動きだした世界の明るい光へ
		sun.color = ToColor(LerpV(tuning_.sunColor, tuning_.awakenSunColor, awakenLight_));
		if (!muteSun_)
		{
			sun.intensity = LerpF(tuning_.sunIntensity, tuning_.awakenSunIntensity, awakenLight_);
		}
		if (!muteAmbient_)
		{
			sun.ambient = ToColor(LerpV(tuning_.ambientColor, tuning_.awakenAmbientColor, awakenLight_));
		}
		// 世界の壊れ具合
		sun.color = ScaleColor(sun.color, grade_.sunScale, grade_.weight);
		sun.ambient = ScaleColor(sun.ambient, grade_.ambientScale, grade_.weight);
		// ボスのフェーズ2の色味
		const Vector3 tint = Vector3{ 1.0f, 1.0f, 1.0f } + (moodLightTint_ - Vector3{ 1.0f, 1.0f, 1.0f }) * moodWeight_;
		sun.color.x *= tint.x;
		sun.color.y *= tint.y;
		sun.color.z *= tint.z;
		sun.ambient.x *= tint.x;
		sun.ambient.y *= tint.y;
		sun.ambient.z *= tint.z;
		lightManager_->SetDirectionalLight(sun);

		for (const StageLight& light : lights_)
		{
			Vector3 color = tuning_.runeLightColor;
			float intensity = tuning_.runeLightIntensity;
			float radius = tuning_.runeLightRadius;
			if (light.kind == LightKind::Torch)
			{
				color = tuning_.torchLightColor;
				intensity = tuning_.torchLightIntensity * FlickerScale(time_, light.phase, tuning_.torchFlicker) * LerpF(1.0f, grade_.torchScale, grade_.weight);
				radius = tuning_.torchLightRadius;
			}
			else if (light.kind == LightKind::Crystal)
			{
				color = LerpV(tuning_.crystalLightColor, grade_.crystalLightColor, grade_.weight);
				intensity = tuning_.crystalLightIntensity;
				radius = tuning_.crystalLightRadius;
			}
			lightManager_->SetPointLightColor(light.name, ToColor(color));
			lightManager_->SetPointLightIntensity(light.name, muteAccent_ ? 0.0f : intensity);
			lightManager_->SetPointLightRadius(light.name, radius);
		}
		if (fog && tuning_.fogEnabled)
		{
			KCE::FogRenderer::Settings& s = fog->GetSettings();
			s.enabled = true;
			// 元の色 → 壊れた色 → 直った色の順に混ぜる
			const Vector3 fogColor = LerpV(LerpV(tuning_.fogColor, grade_.fogColor, grade_.weight), tuning_.awakenFogColor, awakenLight_);
			s.color = LerpV(fogColor, moodFogColor_, moodWeight_);
			s.density = LerpF(tuning_.fogDensity * LerpF(1.0f, grade_.fogDensityScale, grade_.weight), tuning_.awakenFogDensity, awakenLight_);
			s.skyAmount = LerpF(tuning_.fogSkyAmount, grade_.fogSkyAmount, grade_.weight);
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
		for (const StageLight& light : lights_)
		{
			lightManager_->SetPointLightIntensity(light.name, 0.0f);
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
	ApplyBaseFloor();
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
	if (paintedGradeWeight_ != grade_.weight)
	{
		// 水晶だけは物の色も変わるので、重みが動いたときに塗り直す
		paintedGradeWeight_ = grade_.weight;
		for (const Piece& piece : pieces_)
		{
			if (piece.paint == Paint::Crystal && piece.object)
			{
				piece.object->SetColor(ToColor(ColorOf(piece)));
			}
		}
	}
	time_ += dt;
	UpdateAwakening(dt);
	lineBrightness_ += (lineBrightnessTarget_ - lineBrightness_) * std::clamp(dt * kLineBrightnessRate, 0.0f, 1.0f);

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
		// 動きだしたら、浮島は昇りながらゆっくり巡る
		const float awake = (std::max)(0.0f, awakenSec_);
		const float orbit = awake * kIslandOrbitSpeed;
		const float lift = kIslandLift * awakenLight_ + kIslandBobMeters * awakenLight_ * std::sin(awake * kIslandBobSpeed + static_cast<float>(i));
		const float orbitCos = std::cos(orbit);
		const float orbitSin = std::sin(orbit);
		object->SetPosition({ playerPosition.x + s.offset.x * orbitCos - s.offset.z * orbitSin, s.offset.y + lift, playerPosition.z + s.offset.x * orbitSin + s.offset.z * orbitCos });
		if (pieces_[skyBegin_ + i].paint == Paint::Star)
		{
			const float twinkle = twinkleBase + kTwinkleDepth * (0.5f + 0.5f * std::sin(time_ * kTwinkleSpeed + s.twinklePhase));
			object->SetScale({ twinkle * kStarMaxSize, twinkle * kStarMaxSize, twinkle * kStarMaxSize });
		}
	}

	// 炎。光の強さと同じゆらぎで伸び縮みさせる
	for (size_t i = flameBegin_, lightIndex = 0; i < flameEnd_; ++i)
	{
		while (lightIndex < lights_.size() && lights_[lightIndex].kind != LightKind::Torch)
		{
			++lightIndex;
		}
		if (lightIndex >= lights_.size())
		{
			break;
		}
		const float flicker = FlickerScale(time_, lights_[lightIndex++].phase, tuning_.torchFlicker);
		if (HasModel(ModelKind::Flame))
		{
			pieces_[i].object->SetScale({ 1.0f, flicker, 1.0f });
		}
		else
		{
			pieces_[i].object->SetScale({ kFlameBoxHalfWidth, kFlameBoxHalfHeight * flicker, kFlameBoxHalfWidth });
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
		const float size = tuning_.fireflySize * fade * (1.0f - kAwakenMoteShrink * awakenLight_);
		object->SetScale({ size, size, size });
	}

	// カメラに近い粒ほど小さくする。近すぎれば 0
	const auto nearScale = [this](const Vector3& position)
	{
		if (!hasViewPosition_)
		{
			return 1.0f;
		}
		return std::clamp(((position - viewPosition_).Length() - kMoteHideDistance) / (kMoteFullDistance - kMoteHideDistance), 0.0f, 1.0f);
	};
	for (size_t i = 0; i < fireflies_.size(); ++i)
	{
		if (KCE::GameObject* object = pieces_[fireflyBegin_ + i].object)
		{
			object->SetScale(object->GetScale() * nearScale(object->GetPosition()));
		}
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
		const Vector3 position = { m.anchor.x, t * tuning_.riserHeight, m.anchor.z };
		const float size = fade * nearScale(position);
		object->SetPosition(position);
		object->SetScale({ kRiserHalfWidth * size, kRiserHalfLength * size, kRiserHalfWidth * size });
	}
}

void StageField::PrepareAwakening()
{
	KCE::ModelManager* models = KCE::ModelManager::GetInstance();
	const auto load = [models](const std::string& name)
	{
		models->LoadModel(name, kModelExtension);
		return models->FindModel(name) != nullptr;
	};
	// 咲くまでは見せない
	const auto add = [this](const std::string& name, const std::string& model, const Vector3& position, const Vector3& scale, float yaw, Paint paint, bool emissive)
	{
		KCE::GameObject* object = MakePiece(name, model, position, scale, yaw, paint, emissive, 0.0f);
		if (object)
		{
			object->SetVisible(false);
		}
		return object != nullptr;
	};

	const size_t builtCount = pieces_.size();
	PrepareSplitFloor(builtCount);
	if (tuning_.blossomEnabled && load(kBlossomModel))
	{
		for (size_t i = 0; i < builtCount; ++i)
		{
			if (pieces_[i].paint != Paint::Wood || !pieces_[i].object)
			{
				continue;
			}
			const KCE::GameObject* tree = pieces_[i].object;
			const Vector3 scale = tree->GetScale();
			if (add("Stage_Blossom", kBlossomModel, tree->GetPosition(), scale, tree->GetRotation().y, Paint::Blossom, false))
			{
				blooms_.push_back({ pieces_.size() - 1, scale, 0.0f });
			}
		}
	}
	// 欠けた柱（森では切り株）は、同じ場所に元の姿を生やす
	const std::string brokenName = tuning_.modelFolder + "/pillar_broken";
	const std::string wholeName = tuning_.modelFolder + "/pillar";
	for (size_t i = 0; HasModel(ModelKind::Pillar) && i < builtCount; ++i)
	{
		const KCE::GameObject* broken = pieces_[i].object;
		if (pieces_[i].paint != Paint::Pillar || !broken || !broken->GetObject3d() || broken->GetObject3d()->GetModelName() != brokenName)
		{
			continue;
		}
		const float width = broken->GetScale().x;
		const Vector3 scale = { width, LerpF(tuning_.pillarMinHeight, tuning_.pillarMaxHeight, Rand01()) / kModelPillarHeight, width };
		const float shade = pieces_[i].shade;
		if (add("Stage_PillarWhole", wholeName, broken->GetPosition(), scale, broken->GetRotation().y, Paint::Pillar, false))
		{
			pieces_.back().shade = shade;
			blooms_.push_back({ pieces_.size() - 1, scale, 0.0f, static_cast<int>(i) });
		}
	}
	const bool flowerReady[] = { load(kFlowerModels[0]), load(kFlowerModels[1]) };
	for (int i = 0; i < tuning_.flowerCount; ++i)
	{
		const size_t kind = static_cast<size_t>(i) % std::size(kFlowerModels);
		const float size = LerpF(kFlowerMinScale, kFlowerMaxScale, Rand01());
		const float yaw = Rand01() * kTwoPi;
		if (flowerReady[kind] && add("Stage_Flower", kFlowerModels[kind], { 0.0f, 0.0f, 0.0f }, { size, size, size }, yaw, Paint::Flower, false))
		{
			blooms_.push_back({ pieces_.size() - 1, { size, size, size }, 0.0f });
		}
	}
	petalBegin_ = pieces_.size();
	const bool petalReady = load(kPetalModel);
	for (int i = 0; petalReady && i < tuning_.petalCount; ++i)
	{
		add("Stage_Petal", kPetalModel, { 0.0f, kRiserHiddenY, 0.0f }, { kPetalSize, kPetalSize, kPetalSize }, 0.0f, Paint::Petal, true);
	}
	petalEnd_ = pieces_.size();
}

void StageField::PrepareSplitFloor(size_t builtCount)
{
	// 切り分けたモデルは tools/make_awaken_floor.py。区切りの数と半径はそちらに合わせる
	const std::string folder = std::string("awaken/") + tuning_.modelFolder + "_";
	KCE::ModelManager* models = KCE::ModelManager::GetInstance();
	for (size_t i = 0; i < builtCount; ++i)
	{
		const KCE::GameObject* whole = pieces_[i].object;
		if (!whole || !whole->GetObject3d() || (pieces_[i].paint != Paint::Tile && pieces_[i].paint != Paint::Ground))
		{
			continue;
		}
		const std::string model = whole->GetObject3d()->GetModelName();
		const size_t slash = model.find_last_of('/');
		if (slash == std::string::npos)
		{
			continue;
		}
		const bool ground = pieces_[i].paint == Paint::Ground;
		const int count = ground ? kGroundSplit : static_cast<int>(std::size(kFloorSplitRadius));
		const Vector3 scale = whole->GetScale();
		const float yaw = whole->GetRotation().y;
		const Paint paint = pieces_[i].paint;
		const size_t before = splitFloor_.size();
		for (int k = 0; k < count; ++k)
		{
			const std::string name = folder + model.substr(slash + 1) + "_" + std::to_string(k);
			models->LoadModel(name, kModelExtension);
			if (!models->FindModel(name))
			{
				break;
			}
			KCE::GameObject* object = MakePiece("Stage_Split", name, whole->GetPosition(), scale, yaw, paint, false, pieces_[i].shade);
			if (!object)
			{
				break;
			}
			object->SetVisible(false);
			// 読み込みで X が反転するので、元の座標の角度を裏返して置く
			const float angle = ground ? -kPi + kTwoPi * (static_cast<float>(k) + 0.5f) / static_cast<float>(kGroundSplit) : kFloorSplitAngle;
			const float radius = ground ? kGroundSplitRadius : kFloorSplitRadius[k];
			const float x = -std::cos(angle) * radius * scale.x;
			const float z = std::sin(angle) * radius * scale.z;
			pieces_.back().anchor = { x * std::cos(yaw) + z * std::sin(yaw), 0.0f, -x * std::sin(yaw) + z * std::cos(yaw) };
			pieces_.back().anchored = true;
			splitFloor_.push_back(pieces_.size() - 1);
		}
		if (splitFloor_.size() - before == static_cast<size_t>(count))
		{
			wholeFloor_.push_back(i);
		}
		else
		{
			// 全部そろわないなら、切り分けは使わない
			splitFloor_.resize(before);
		}
	}
}

void StageField::StartAwakening(const Vector3& center)
{
	// 見た目が同じ切り分けた床に入れ替える
	for (size_t index : wholeFloor_)
	{
		pieces_[index].object->SetVisible(false);
	}
	for (size_t index : splitFloor_)
	{
		pieces_[index].object->SetVisible(true);
	}
	awakenSec_ = 0.0f;
	restore_ = 0.0f;
	awakenLight_ = 0.0f;
	awakenPainted_ = false;
	awakenCenter_ = { center.x, 0.0f, center.z };
	size_t flowerIndex = 0;
	for (Bloom& bloom : blooms_)
	{
		KCE::GameObject* object = pieces_[bloom.piece].object;
		if (pieces_[bloom.piece].paint == Paint::Flower)
		{
			// 黄金角で足元からすき間なく散らす。広場の外は地面が波打つので置かない
			const float t = (static_cast<float>(flowerIndex) + 0.5f) / static_cast<float>((std::max)(1, tuning_.flowerCount));
			const float radius = LerpF(kFlowerInnerRadius, kFlowerOuterRadius, std::pow(t, 1.0f / kFlowerSpread));
			const float angle = static_cast<float>(flowerIndex) * kFoliageScatterStep * kTwoPi;
			++flowerIndex;
			const Vector3 position = { awakenCenter_.x + std::cos(angle) * radius, 0.0f, awakenCenter_.z + std::sin(angle) * radius };
			const bool inside = position.Length() < plazaRadius_;
			object->SetPosition({ position.x, inside ? 0.0f : kRiserHiddenY, position.z });
		}
		bloom.distance = (object->GetPosition() - awakenCenter_).Length();
		if (pieces_[bloom.piece].paint == Paint::Flower)
		{
			// 全景で花が点にならないように、遠いほど大きい株にする
			const float grow = 1.0f + kFlowerFarGrow * (std::min)(1.0f, bloom.distance / kFlowerOuterRadius);
			object->SetScale(bloom.scale * grow);
			bloom.scale = bloom.scale * grow;
		}
	}
}

void StageField::SetRestoreProgress(float progress)
{
	const float next = std::clamp(progress, 0.0f, 1.0f);
	if (awakenSec_ < 0.0f || next <= restore_)
	{
		return;
	}
	restore_ = next;
	if (restore_ >= 1.0f)
	{
		// この後に更新が止まっても（結果画面など）、直りきった姿で残るように
		UpdateAwakening(0.0f);
		ApplyFogAndLights(active_);
	}
}

float StageField::AwakenAmount(float distance) const
{
	return Smooth01((AwakenRadius(restore_) - distance) / std::clamp(distance * kAwakenWidthRatio, kAwakenWidthMin, kAwakenWidthMax));
}

Vector3 StageField::AwakenColorOf(const Piece& piece) const
{
	const StageFieldTuning& t = tuning_;
	switch (piece.paint)
	{
	case Paint::Tile: return t.awakenTileColor;
	case Paint::Ground:
	case Paint::Moss: return t.awakenGroundColor;
	case Paint::Pillar:
	case Paint::Rock: return LerpV(t.awakenPillarColor, t.awakenFoliageColor, piece.shade);
	case Paint::Wood: return LerpV(t.awakenWoodColor, t.awakenFoliageColor, piece.shade);
	case Paint::Island: return t.awakenIslandColor;
	case Paint::Landmark: return t.awakenLandmarkColor;
	case Paint::Firefly:
	case Paint::Riser: return t.awakenMoteColor;
	default: return ColorOf(piece);
	}
}

void StageField::UpdateAwakening(float dt)
{
	// 直り始めるまでは、島も花びらも止めておく
	if (awakenSec_ < 0.0f || restore_ <= 0.0f)
	{
		return;
	}
	awakenSec_ += dt;
	awakenLight_ = Smooth01(restore_ / kAwakenLightEnd);

	// 波が通った物から色を変える。変わりきったら塗るのをやめる
	if (!awakenPainted_)
	{
		awakenPainted_ = restore_ >= 1.0f;
		for (const Piece& piece : pieces_)
		{
			const bool standing = piece.paint == Paint::Pillar || piece.paint == Paint::Rock || piece.paint == Paint::Wood || piece.paint == Paint::Moss;
			const bool wide = piece.paint == Paint::Tile || piece.paint == Paint::Ground || piece.paint == Paint::Island || piece.paint == Paint::Landmark;
			const bool mote = piece.paint == Paint::Firefly || piece.paint == Paint::Riser;
			if (!piece.object || (!standing && !wide && !mote))
			{
				continue;
			}
			float distance = piece.paint == Paint::Tile ? kAwakenTileDistance : kAwakenGroundDistance;
			if (piece.anchored)
			{
				distance = (piece.anchor - awakenCenter_).Length();
			}
			else if (standing || piece.paint == Paint::Island || piece.paint == Paint::Landmark)
			{
				distance = (Vector3{ piece.object->GetPosition().x, 0.0f, piece.object->GetPosition().z } - awakenCenter_).Length();
			}
			const float amount = awakenPainted_ ? 1.0f : (mote ? awakenLight_ : AwakenAmount(distance));
			piece.object->SetColor(ToColor(LerpV(ColorOf(piece), AwakenColorOf(piece), amount)));
		}
		for (const Bloom& bloom : blooms_)
		{
			const float amount = awakenPainted_ ? 1.0f : AwakenAmount(bloom.distance);
			// 少し大きくなってから落ち着くと、咲いたように見える
			const float grow = amount * (1.0f + kBloomOvershoot * std::sin(amount * kPi));
			KCE::GameObject* object = pieces_[bloom.piece].object;
			object->SetVisible(amount > 0.0f);
			if (bloom.replaced < 0)
			{
				object->SetScale(bloom.scale * grow);
				continue;
			}
			// 柱は太さを変えずに、下から伸ばす
			object->SetScale({ bloom.scale.x, bloom.scale.y * amount, bloom.scale.z });
			pieces_[bloom.replaced].object->SetVisible(amount < kPillarSwapAmount);
		}
	}

	// 花びら。足元を中心に、風に乗って巻き上がる
	const size_t petalCount = petalEnd_ - petalBegin_;
	for (size_t i = 0; i < petalCount; ++i)
	{
		const float order = (static_cast<float>(i) + 0.5f) / static_cast<float>(petalCount);
		const float scatter = std::fmod(static_cast<float>(i) * kFoliageScatterStep, 1.0f);
		const float radius = LerpF(kPetalMinRadius, kPetalMaxRadius, order);
		// 外側ほどゆっくり回る
		const float angle = scatter * kTwoPi + awakenSec_ * kPetalOrbitSpeed / std::sqrt(radius);
		const float height = std::fmod(scatter * kPetalMaxHeight * 0.5f + order * kPetalMaxHeight * 0.5f + awakenSec_ * kPetalRiseSpeed, kPetalMaxHeight);
		const Vector3 position = { awakenCenter_.x + std::cos(angle) * radius, height, awakenCenter_.z + std::sin(angle) * radius };
		const float edge = std::sin(kPi * height / kPetalMaxHeight);
		const bool tooClose = hasViewPosition_ && (position - viewPosition_).Length() < kPetalHideDistance;
		const float size = tooClose ? 0.0f : kPetalSize * (std::min)(1.0f, edge * 2.0f) * AwakenAmount(radius);
		KCE::GameObject* object = pieces_[petalBegin_ + i].object;
		object->SetVisible(size > 0.0f);
		object->SetPosition(position);
		object->SetScale({ size, size, size });
		const float spin = awakenSec_ * kPetalSpinSpeed + scatter * kTwoPi;
		object->SetRotation({ spin, angle, spin * kFoliageScatterStep });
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
	const float y = kLineHeight;
	// 縁の線は、暗い中でも場所が分かるように下げない
	const float lineBrightness = lineBrightness_ * LerpF(1.0f, grade_.lineScale, grade_.weight);

	// 広がる波の先頭
	if (restore_ > 0.0f)
	{
		const float radius = AwakenRadius(restore_);
		const float fade = std::clamp(1.0f - radius / kAwakenRingFadeRadius, 0.0f, 1.0f);
		for (int ring = 0; fade > 0.0f && ring < kAwakenRingCount; ++ring)
		{
			const float r = radius - kAwakenRingGap * static_cast<float>(ring);
			const float k = kAwakenRingGain * fade * (1.0f - static_cast<float>(ring) / static_cast<float>(kAwakenRingCount));
			const Vector4 color = ToColor(kAwakenWallColor * k);
			for (int i = 0; r > 0.0f && i < kRuneSegments; ++i)
			{
				const float a0 = kTwoPi * static_cast<float>(i) / static_cast<float>(kRuneSegments);
				const float a1 = kTwoPi * static_cast<float>(i + 1) / static_cast<float>(kRuneSegments);
				for (int step = 0; ring == 0 && step < kAwakenWallSteps; ++step)
				{
					// 高さをばらけさせて、立ちのぼる光に見せる
					const float a = LerpF(a0, a1, static_cast<float>(step) / static_cast<float>(kAwakenWallSteps));
					const float height = kAwakenWallHeight * std::fmod(static_cast<float>(i * kAwakenWallSteps + step) * kFoliageScatterStep, 1.0f);
					const Vector3 out = { std::cos(a), 0.0f, std::sin(a) };
					lines->DrawLine(awakenCenter_ + out * r, awakenCenter_ + out * (r - kAwakenWallLean) + Vector3{ 0.0f, height, 0.0f }, color);
				}
				lines->DrawLine({ awakenCenter_.x + std::cos(a0) * r, kAwakenRingHeight, awakenCenter_.z + std::sin(a0) * r },
					{ awakenCenter_.x + std::cos(a1) * r, kAwakenRingHeight, awakenCenter_.z + std::sin(a1) * r }, color);
			}
		}
	}

	// 割れ目
	const Vector4 crack = ToColor(tuning_.crackColor * (lineBrightness * (1.0f - awakenLight_)));
	for (const Crack& c : cracks_)
	{
		lines->DrawLine(c.a, c.b, crack);
	}

	// 魔法陣。ゆっくり脈打つ
	const float pulse = 1.0f + tuning_.runePulseAmount * std::sin(time_ * tuning_.runePulseSpeed * kTwoPi);
	const float k = tuning_.runeIntensity * pulse * lineBrightness;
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
	const Vector4 edge = ToColor(tuning_.edgeColor * lineBrightness_);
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
	ImGui::SeparatorText("照明のプリセット");
	for (int i = 0; i < static_cast<int>(std::size(kLightingPresets)); ++i)
	{
		if (i > 0)
		{
			ImGui::SameLine();
		}
		if (ImGui::RadioButton(kLightingPresets[i].label, presetIndex_ == i) && tuning_.ApplyPreset(kLightingPresets[i].path))
		{
			presetIndex_ = i;
		}
	}
	if (presetIndex_ >= 0)
	{
		if (ImGui::Button("今の光をこのプリセットに上書き保存"))
		{
			tuning_.SavePreset(kLightingPresets[presetIndex_].path);
		}
	}
	ImGui::TextDisabled("次の起動でも使うなら、下の Save で stage1.json に保存する");
	ImGui::TextUnformatted("役割を見比べる（一時的に消す。保存しない）");
	ImGui::Checkbox("主光を消す", &muteSun_);
	ImGui::SameLine();
	ImGui::Checkbox("環境光を消す", &muteAmbient_);
	ImGui::SameLine();
	ImGui::Checkbox("差し色を消す", &muteAccent_);
	ImGui::Separator();
	if (ImGui::Button("色を反映（石・柱・星など）"))
	{
		ApplyColors();
	}
	ImGui::TextDisabled("数・形の項目は Save してシーンを開き直すと反映。色・光・霧・粒は即時");
	ImGui::Text("飾り %d 個 / 最大 %d", static_cast<int>(pieces_.size()), static_cast<int>(kMaxPieces));
	tuning_.DrawTuningImGui();
#endif
}
