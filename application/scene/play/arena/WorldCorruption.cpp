#include "WorldCorruption.h"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "effects/postprocess/BloomEffect.h"
#include "gameobject/base/GameObject.h"
#include "gameobject/manager/GameObjectManager.h"
#include "graphics/3d/IRenderable3d.h"
#include "graphics/3d/Model.h"
#include "graphics/3d/Object3d.h"
#include "manager/effect/PostProcessManager.h"
#include "manager/graphics/LineManager.h"
#include "manager/scene/LightManager.h"
#include "ui/LoadPump.h"

#ifdef USE_IMGUI
#include "externals/imgui/imgui.h"
#endif

namespace
{
using KCE::Vector3;
using KCE::Vector4;

constexpr float kTwoPi = 2.0f * std::numbers::pi_v<float>;
constexpr char kTuningPath[] = "json/arena/stage/corruption.json";
// ライトの名前。毎フレーム文字列を作らないように持っておく
const std::string kGuideLightName = "Corruption_GuideLight";
constexpr float kGuideLightDecay = 1.2f;
// 敵を照らす光を、敵からプレイヤー側へ離す距離と高さ（m）
constexpr float kEnemyLightForward = 1.8f;
constexpr float kEnemyLightHeight = 2.2f;
constexpr uint32_t kSeed = 90210u;
// これより小さければ、壊れていないとみなす
constexpr float kMinAmount = 0.001f;

// 床のひび。石畳の上面（0.01）より上、魔法陣の線（0.02）より下
constexpr float kFloorVeinHeight = 0.015f;
constexpr int kInsideVeins = 9;
constexpr int kOutsideVeins = 22;
constexpr int kInsideSegments = 9;
constexpr int kOutsideSegments = 13;
constexpr int kVeinBranches = 3;
constexpr int kBranchSegments = 4;
constexpr float kSegmentMin = 0.35f;
constexpr float kSegmentMax = 1.1f;
constexpr float kVeinBend = 0.95f;
constexpr float kBranchAngle = 0.9f;
// 外側のひびを置く範囲（戦える範囲の半幅に対する割合）
constexpr float kOutsideMinRatio = 1.02f;
constexpr float kOutsideMaxRatio = 1.4f;
constexpr float kInsideMinRatio = 0.35f;
constexpr float kInsideMaxRatio = 0.85f;
// 1本を太く見せるために並べる線の数と間隔（m）。先へ行くほど細くする
constexpr int kVeinLanes = 3;
constexpr float kVeinLaneGap = 0.018f;
// 光の流れ。点の間隔ぶんの位相と、山の鋭さ
constexpr float kFlowPerPoint = 0.55f;

// 柱や木のひび
constexpr size_t kMaxBrokenBackdrops = 26;
constexpr int kPillarVeinPoints = 16;
constexpr float kPillarVeinTopRatio = 0.75f;
constexpr float kPillarVeinSway = 0.35f;
constexpr float kPillarVeinSpread = 0.7f;
constexpr int kPillarVeins = 2;
// 面から浮かせる量（m）。面に埋まって途切れるのを防ぐ
constexpr float kSurfaceLift = 0.03f;
constexpr float kRayStart = 40.0f;
// 欠けた粒を付ける高さの範囲（景色の高さに対する割合）と、1か所の数・散らばり
constexpr float kBlockMinRatio = 0.12f;
constexpr float kBlockMaxRatio = 0.6f;
constexpr int kHolesPerBackdrop = 5;
constexpr int kFloatsPerBackdrop = 4;
constexpr float kBlockSpread = 0.5f;
constexpr float kBlockGrid = 0.22f;
constexpr float kGlowRatio = 0.25f;
constexpr float kHoleSizeMin = 0.14f;
constexpr float kHoleSizeMax = 0.34f;
constexpr float kFloatSizeMin = 0.08f;
constexpr float kFloatSizeMax = 0.24f;
// 浮いた粒が面から離れる距離と、最初から離れている距離（m）
constexpr float kFloatStart = 0.25f;
constexpr float kFloatDrift = 1.1f;
// 粒の出始めをずらす幅。残りで 0 から全部の大きさになる
constexpr float kOrderRange = 0.75f;
// 広場の縁の、床が欠けた所
constexpr int kFloorBreaks = 14;
constexpr int kFloorBreakBlocks = 5;
constexpr float kFloorBreakSpread = 0.9f;

// 空の乱れ。集まりの数・1つの板の数・距離・高さ・大きさ（半分の長さ。m）
constexpr int kSkyGroups = 4;
constexpr int kSkyPlates = 10;
constexpr float kSkyDistance = 72.0f;
constexpr float kSkyMinHeight = 9.0f;
constexpr float kSkyMaxHeight = 24.0f;
constexpr float kSkyRow = 1.5f;
constexpr float kSkySlope = 1.6f;
constexpr float kSkyPlateMin = 0.6f;
constexpr float kSkyPlateMax = 3.2f;
constexpr float kSkyPlateHalfHeight = 0.55f;
constexpr float kSkyPlateDepth = 0.05f;
constexpr float kSkyJump = 2.4f;
constexpr float kSkyStart = 0.5f;
constexpr int kSkyBrightEvery = 3;

// ずれの横線。景色の高さに沿って、この数だけ引く
constexpr int kShiftBars = 5;
constexpr float kShiftBarHalf = 1.3f;
constexpr float kShiftBarHeight = 1.3f;
constexpr float kShiftBarBrightness = 0.6f;
// ずれは2段で戻す（コマ落ちのように見せる）
constexpr float kShiftHalf = 0.5f;

float LerpF(float a, float b, float t)
{
	return a + (b - a) * t;
}

Vector3 LerpV(const Vector3& a, const Vector3& b, float t)
{
	return a + (b - a) * t;
}

Vector4 ToColor(const Vector3& c)
{
	return { c.x, c.y, c.z, 1.0f };
}

/** @brief 線が丸ごと画面の外か（左・右・カメラの後ろだけ見る） */
bool IsLineOffScreen(const Vector3& a, const Vector3& b, const KCE::Matrix4x4& viewProjection)
{
	const auto& m = viewProjection.m;
	const auto clipX = [&m](const Vector3& p) { return p.x * m[0][0] + p.y * m[1][0] + p.z * m[2][0] + m[3][0]; };
	const auto clipW = [&m](const Vector3& p) { return p.x * m[0][3] + p.y * m[1][3] + p.z * m[2][3] + m[3][3]; };
	const float ax = clipX(a);
	const float aw = clipW(a);
	const float bx = clipX(b);
	const float bw = clipW(b);
	return (aw <= 0.0f && bw <= 0.0f) || (ax < -aw && bx < -bw) || (ax > aw && bx > bw);
}

float Hash01(int seed)
{
	// よくある sin の乱数。係数に意味はない
	const float value = std::sin(static_cast<float>(seed) * 12.9898f) * 43758.5453f;
	return value - std::floor(value);
}

Vector3 Cross(const Vector3& a, const Vector3& b)
{
	return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x };
}

float Dot(const Vector3& a, const Vector3& b)
{
	return a.x * b.x + a.y * b.y + a.z * b.z;
}

/** @brief 景色のモデルの三角形をワールドに直して並べる（Y 回転だけ） */
void CollectTriangles(const KCE::GameObject& object, std::vector<Vector3>& out)
{
	out.clear();
	KCE::Model* model = object.GetModel();
	if (!model)
	{
		return;
	}
	const Vector3& position = object.GetPosition();
	const Vector3& scale = object.GetScale();
	const float c = std::cos(object.GetRotation().y);
	const float s = std::sin(object.GetRotation().y);
	for (const KCE::MeshData& mesh : model->GetModelData().meshes)
	{
		for (const uint32_t index : mesh.indices)
		{
			const Vector4& v = mesh.vertices[index].position;
			const Vector3 p = { v.x * scale.x, v.y * scale.y, v.z * scale.z };
			out.push_back({ position.x + p.x * c + p.z * s, position.y + p.y, position.z - p.x * s + p.z * c });
		}
	}
}

/** @brief 線と三角形の並びの、いちばん手前の交点までの距離。無ければ負 */
float CastRay(const std::vector<Vector3>& triangles, const Vector3& origin, const Vector3& direction)
{
	constexpr float kParallel = 1e-6f;
	float nearest = -1.0f;
	for (size_t i = 0; i + 2 < triangles.size(); i += 3)
	{
		const Vector3 e1 = triangles[i + 1] - triangles[i];
		const Vector3 e2 = triangles[i + 2] - triangles[i];
		const Vector3 p = Cross(direction, e2);
		const float det = Dot(e1, p);
		if (std::fabs(det) < kParallel)
		{
			continue;
		}
		const Vector3 t = origin - triangles[i];
		const float u = Dot(t, p) / det;
		const Vector3 q = Cross(t, e1);
		const float v = Dot(direction, q) / det;
		const float distance = Dot(e2, q) / det;
		if (u >= 0.0f && v >= 0.0f && u + v <= 1.0f && distance > 0.0f && (nearest < 0.0f || distance < nearest))
		{
			nearest = distance;
		}
	}
	return nearest;
}
} // namespace

WorldCorruptionTuning::WorldCorruptionTuning()
{
	Register("startAmount", &startAmount);
	Register("ambientScale", &ambientScale);
	Register("sunScale", &sunScale);
	Register("torchScale", &torchScale);
	Register("lineScale", &lineScale);
	Register("fogColor", &fogColor);
	Register("fogDensityScale", &fogDensityScale);
	Register("fogSkyAmount", &fogSkyAmount);
	Register("crystalColor", &crystalColor);
	Register("crystalLightColor", &crystalLightColor);
	Register("guideLightColor", &guideLightColor);
	Register("guideLightIntensity", &guideLightIntensity);
	Register("guideLightRadius", &guideLightRadius);
	Register("guideLightHeight", &guideLightHeight);
	Register("enemyLightColor", &enemyLightColor);
	Register("enemyLightIntensity", &enemyLightIntensity);
	Register("enemyLightRadius", &enemyLightRadius);
	Register("phase2LightTint", &phase2LightTint);
	Register("phase2FogColor", &phase2FogColor);
	Register("phase2Boost", &phase2Boost);
	Register("crackColor", &crackColor);
	Register("crackInside", &crackInside);
	Register("crackOutside", &crackOutside);
	Register("crackPillar", &crackPillar);
	Register("crackFlowSpeed", &crackFlowSpeed);
	Register("crackRest", &crackRest);
	Register("holeColor", &holeColor);
	Register("glowBlockColor", &glowBlockColor);
	Register("blockRiseHeight", &blockRiseHeight);
	Register("blockCycleSec", &blockCycleSec);
	Register("shiftIntervalSec", &shiftIntervalSec);
	Register("shiftSec", &shiftSec);
	Register("shiftDistance", &shiftDistance);
	Register("skyColor", &skyColor);
	Register("skyDarkColor", &skyDarkColor);
	Register("skyStepSec", &skyStepSec);
	Register("bloomIntensity", &bloomIntensity);
	Register("bloomThreshold", &bloomThreshold);
	Register("bloomRadius", &bloomRadius);
}

float WorldCorruption::Rand01()
{
	// xorshift32。毎回同じ並びになればいい
	seed_ ^= seed_ << 13;
	seed_ ^= seed_ >> 17;
	seed_ ^= seed_ << 5;
	return static_cast<float>(seed_ & 0xFFFFFFu) / static_cast<float>(0x1000000u);
}

void WorldCorruption::Initialize(KCE::GameObjectManager* manager, KCE::LightManager* lightManager, KCE::PostProcessManager* postProcess, const StageField& stage, float arenaHalfSize)
{
	manager_ = manager;
	lightManager_ = lightManager;
	postProcess_ = postProcess;
	tuning_.Load(kTuningPath);
	seed_ = kSeed;
	time_ = 0.0f;
	phase2_ = 0.0f;
	shiftTimer_ = 0.0f;
	shifts_ = {};
	points_.clear();
	veins_.clear();
	blocks_.clear();
	backdrops_.clear();
	sky_.clear();

	BuildFloorVeins(arenaHalfSize);
	BuildBackdrop(stage);
	if (skyPlatesEnabled_)
	{
		BuildSky();
	}

	if (lightManager_)
	{
		lightManager_->AddPointLight(kGuideLightName);
		lightManager_->SetPointLightDecay(kGuideLightName, kGuideLightDecay);
		lightManager_->SetPointLightIntensity(kGuideLightName, 0.0f);
		for (size_t i = 0; i < enemyLightNames_.size(); ++i)
		{
			enemyLightNames_[i] = "Corruption_EnemyLight_" + std::to_string(i);
			lightManager_->AddPointLight(enemyLightNames_[i]);
			lightManager_->SetPointLightDecay(enemyLightNames_[i], kGuideLightDecay);
			lightManager_->SetPointLightIntensity(enemyLightNames_[i], 0.0f);
		}
	}
	if (postProcess_)
	{
		prevBloomIntensity_ = postProcess_->bloomEffect_->GetIntensity();
		prevBloomThreshold_ = postProcess_->bloomEffect_->GetThreshold();
		prevBloomRadius_ = postProcess_->bloomEffect_->GetRadius();
		hasPrevBloom_ = true;
	}
	ready_ = true;
	shown_ = true;
	SetAmount(tuning_.startAmount);
}

void WorldCorruption::Finalize()
{
	if (!ready_)
	{
		return;
	}
	if (hasPrevBloom_)
	{
		postProcess_->bloomEffect_->SetIntensity(prevBloomIntensity_);
		postProcess_->bloomEffect_->SetThreshold(prevBloomThreshold_);
		postProcess_->bloomEffect_->SetRadius(prevBloomRadius_);
		hasPrevBloom_ = false;
	}
	if (lightManager_)
	{
		lightManager_->RemovePointLight(kGuideLightName);
		for (const std::string& name : enemyLightNames_)
		{
			lightManager_->RemovePointLight(name);
		}
	}
	// ゲームオブジェクトは SceneManager が片付ける
	blocks_.clear();
	backdrops_.clear();
	sky_.clear();
	manager_ = nullptr;
	lightManager_ = nullptr;
	postProcess_ = nullptr;
	ready_ = false;
}

void WorldCorruption::SetAmount(float amount)
{
	amount_ = std::clamp(amount, 0.0f, 1.0f);
}

void WorldCorruption::ApplyPhase2(float weight, Vector3& lightTint, Vector3& fogColor)
{
	phase2_ = weight;
	lightTint = LerpV(lightTint, tuning_.phase2LightTint, amount_);
	fogColor = LerpV(fogColor, tuning_.phase2FogColor, amount_);
}

void WorldCorruption::SetEnemies(const LitEnemy* enemies, size_t count)
{
	enemyCount_ = (std::min)(count, kMaxEnemyLights);
	std::copy_n(enemies, enemyCount_, enemies_.begin());
}

StageGrade WorldCorruption::GetGrade() const
{
	StageGrade grade;
	grade.weight = amount_;
	grade.ambientScale = tuning_.ambientScale;
	grade.sunScale = tuning_.sunScale;
	grade.torchScale = tuning_.torchScale;
	grade.lineScale = tuning_.lineScale;
	grade.fogColor = tuning_.fogColor;
	grade.fogDensityScale = tuning_.fogDensityScale;
	grade.fogSkyAmount = tuning_.fogSkyAmount;
	grade.crystalColor = tuning_.crystalColor;
	grade.crystalLightColor = tuning_.crystalLightColor;
	return grade;
}

float WorldCorruption::VisibleRatio(float order) const
{
	return std::clamp((amount_ - order * kOrderRange) / (1.0f - kOrderRange), 0.0f, 1.0f);
}

float WorldCorruption::Boost() const
{
	return LerpF(1.0f, tuning_.phase2Boost, phase2_);
}

KCE::GameObject* WorldCorruption::MakeBox(const std::string& name, const Vector4& color, bool emissive)
{
	KCE::GameObject* object = manager_ ? manager_->CreateGameObject(name) : nullptr;
	LoadPump::Tick();
	if (!object)
	{
		return nullptr;
	}
	if (emissive)
	{
		if (KCE::IRenderable3d* renderable = object->GetRenderable3d())
		{
			renderable->SetRenderingType(KCE::RenderingType::Forward);
			renderable->SetEnableLighting(false);
		}
	}
	if (KCE::Object3d* object3d = object->GetObject3d())
	{
		object3d->SetCastShadow(false);
	}
	object->SetColor(color);
	object->SetUpdateEnabled(false);
	return object;
}

void WorldCorruption::AddVein(VeinKind kind, const Vector3& start, float heading, int segments, int branches)
{
	Vein vein;
	vein.begin = points_.size();
	vein.kind = kind;
	vein.phase = Rand01() * kTwoPi;
	Vector3 p = start;
	float angle = heading;
	for (int i = 0; i <= segments; ++i)
	{
		points_.push_back({ p, { -std::sin(angle), 0.0f, std::cos(angle) } });
		angle += RandRange(-kVeinBend, kVeinBend);
		// 向きがぐるぐる回らないように、元の向きへ戻す
		angle = LerpF(angle, heading, 0.3f);
		const float length = RandRange(kSegmentMin, kSegmentMax);
		p = { p.x + std::cos(angle) * length, p.y, p.z + std::sin(angle) * length };
	}
	vein.count = points_.size() - vein.begin;
	veins_.push_back(vein);
	for (int i = 0; i < branches; ++i)
	{
		// 途中の点から枝を出す
		const size_t from = vein.begin + 1 + static_cast<size_t>(Rand01() * static_cast<float>(vein.count - 2));
		const Vector3 origin = points_[from].position;
		AddVein(kind, origin, heading + (i % 2 == 0 ? kBranchAngle : -kBranchAngle), kBranchSegments, 0);
	}
}

void WorldCorruption::BuildFloorVeins(float arenaHalfSize)
{
	for (int i = 0; i < kInsideVeins + kOutsideVeins; ++i)
	{
		const bool inside = i < kInsideVeins;
		const int count = inside ? kInsideVeins : kOutsideVeins;
		const float angle = kTwoPi * (static_cast<float>(i) + Rand01()) / static_cast<float>(count);
		const float distance = arenaHalfSize * (inside ? RandRange(kInsideMinRatio, kInsideMaxRatio) : RandRange(kOutsideMinRatio, kOutsideMaxRatio));
		const Vector3 start = { std::cos(angle) * distance, kFloorVeinHeight, std::sin(angle) * distance };
		// 外側のひびは縁に沿わせる。中へ伸びると、足元の合図と混ざる
		const float heading = inside ? Rand01() * kTwoPi : angle + kTwoPi * 0.25f;
		AddVein(inside ? VeinKind::Inside : VeinKind::Outside, start, heading, inside ? kInsideSegments : kOutsideSegments, kVeinBranches);
	}

	// 縁の外で、石畳が粒になって浮いている所
	const Vector4 stone = { 0.2f, 0.2f, 0.23f, 1.0f };
	for (int i = 0; i < kFloorBreaks; ++i)
	{
		const float angle = kTwoPi * (static_cast<float>(i) + Rand01()) / static_cast<float>(kFloorBreaks);
		// 正方形の外に置く。角の向きでも戦う場所へ入らないように、縁までの距離で決める
		const float edge = arenaHalfSize / (std::max)(std::fabs(std::cos(angle)), std::fabs(std::sin(angle)));
		const float distance = edge * RandRange(kOutsideMinRatio, 1.15f);
		const Vector3 center = { std::cos(angle) * distance, 0.0f, std::sin(angle) * distance };
		for (int k = 0; k < kFloorBreakBlocks; ++k)
		{
			const Vector3 anchor = { center.x + RandRange(-kFloorBreakSpread, kFloorBreakSpread), 0.0f, center.z + RandRange(-kFloorBreakSpread, kFloorBreakSpread) };
			const bool glow = Rand01() < kGlowRatio;
			AddBlock(BlockKind::Hole, anchor, { 0.0f, 0.0f, 0.0f }, RandRange(kHoleSizeMin, kHoleSizeMax), ToColor(tuning_.holeColor));
			AddBlock(glow ? BlockKind::Glow : BlockKind::Float, anchor, { 0.0f, 0.0f, 0.0f }, RandRange(kFloatSizeMin, kFloatSizeMax), glow ? ToColor(tuning_.glowBlockColor) : stone);
		}
	}
}

void WorldCorruption::BuildBackdrop(const StageField& stage)
{
	std::vector<KCE::GameObject*> objects;
	stage.CollectBackdrop(objects);
	// 近い順に壊す。遠い木まで付けても見えない
	std::sort(objects.begin(), objects.end(), [](const KCE::GameObject* a, const KCE::GameObject* b)
	{
		const Vector3& pa = a->GetPosition();
		const Vector3& pb = b->GetPosition();
		return pa.x * pa.x + pa.z * pa.z < pb.x * pb.x + pb.z * pb.z;
	});
	backdrops_.reserve(objects.size());
	std::vector<Vector3> triangles;
	for (size_t index = 0; index < objects.size(); ++index)
	{
		KCE::GameObject* object = objects[index];
		const Vector3 home = object->GetPosition();
		backdrops_.push_back({ object, home });
		if (index >= kMaxBrokenBackdrops)
		{
			continue;
		}
		CollectTriangles(*object, triangles);
		float top = 0.0f;
		for (const Vector3& v : triangles)
		{
			top = (std::max)(top, v.y);
		}
		if (top <= 0.0f)
		{
			continue;
		}

		// 広場から見える側の面に、外から光線を当てて表面の点を拾う
		const float facing = std::atan2(-home.z, -home.x);
		const auto surface = [&](float height, float angle, Vector3& outPoint, Vector3& outOutward)
		{
			const Vector3 outward = { std::cos(angle), 0.0f, std::sin(angle) };
			const Vector3 origin = { home.x + outward.x * kRayStart, height, home.z + outward.z * kRayStart };
			const float hit = CastRay(triangles, origin, { -outward.x, 0.0f, -outward.z });
			// 枝の先に当たると線が飛ぶので、軸に遠い点は捨てる
			if (hit < 0.0f || hit > kRayStart)
			{
				return false;
			}
			outOutward = outward;
			outPoint = { origin.x - outward.x * (hit - kSurfaceLift), height, origin.z - outward.z * (hit - kSurfaceLift) };
			return true;
		};

		for (int k = 0; k < kPillarVeins; ++k)
		{
			Vein vein;
			vein.begin = points_.size();
			vein.kind = VeinKind::Pillar;
			vein.phase = Rand01() * kTwoPi;
			float angle = facing + RandRange(-kPillarVeinSpread, kPillarVeinSpread);
			Vector3 last;
			for (int i = 0; i < kPillarVeinPoints; ++i)
			{
				const float height = top * kPillarVeinTopRatio * static_cast<float>(i) / static_cast<float>(kPillarVeinPoints - 1);
				angle += RandRange(-kPillarVeinSway, kPillarVeinSway);
				Vector3 point;
				Vector3 outward;
				// 面が無いか、前の点から大きく飛んだら、そこで終わる
				if (!surface(height, angle, point, outward) || (i > 0 && (point - last).Length() > top * kPillarVeinSway * 0.5f + 0.5f))
				{
					break;
				}
				points_.push_back({ point, { -outward.z, 0.0f, outward.x } });
				last = point;
			}
			vein.count = points_.size() - vein.begin;
			if (vein.count > 1)
			{
				veins_.push_back(vein);
			}
		}

		// 欠けた所。粒のマス目にそろえて、四角く抜けたように見せる
		const float baseAngle = facing + RandRange(-kPillarVeinSpread, kPillarVeinSpread);
		const float baseHeight = top * RandRange(kBlockMinRatio, kBlockMaxRatio);
		for (int k = 0; k < kHolesPerBackdrop + kFloatsPerBackdrop; ++k)
		{
			const float height = baseHeight + std::round(RandRange(-kBlockSpread, kBlockSpread) / kBlockGrid) * kBlockGrid * 2.0f;
			Vector3 point;
			Vector3 outward;
			if (!surface((std::max)(height, kBlockGrid), baseAngle + RandRange(-kBlockSpread, kBlockSpread), point, outward))
			{
				continue;
			}
			if (k < kHolesPerBackdrop)
			{
				AddBlock(BlockKind::Hole, point, outward, RandRange(kHoleSizeMin, kHoleSizeMax), ToColor(tuning_.holeColor));
				continue;
			}
			const bool glow = Rand01() < kGlowRatio;
			AddBlock(glow ? BlockKind::Glow : BlockKind::Float, point, outward, RandRange(kFloatSizeMin, kFloatSizeMax), glow ? ToColor(tuning_.glowBlockColor) : object->GetColor());
		}
	}
}

void WorldCorruption::AddBlock(BlockKind kind, const Vector3& anchor, const Vector3& outward, float size, const Vector4& color)
{
	Block block;
	block.object = MakeBox("Corruption_Block", color, kind == BlockKind::Glow);
	if (!block.object)
	{
		return;
	}
	block.kind = kind;
	block.anchor = anchor;
	block.outward = outward;
	block.size = size;
	block.order = Rand01();
	block.phase = Rand01();
	block.object->SetRotation({ 0.0f, std::atan2(outward.x, outward.z), 0.0f });
	block.object->SetPosition(anchor);
	blocks_.push_back(block);
}

void WorldCorruption::BuildSky()
{
	for (int group = 0; group < kSkyGroups; ++group)
	{
		const float angle = kSkyStart + kTwoPi * static_cast<float>(group) / static_cast<float>(kSkyGroups);
		const Vector3 along = { -std::sin(angle), 0.0f, std::cos(angle) };
		const float height = RandRange(kSkyMinHeight, kSkyMaxHeight);
		for (int i = 0; i < kSkyPlates; ++i)
		{
			SkyPlate plate;
			const bool bright = i % kSkyBrightEvery == 0;
			plate.object = MakeBox("Corruption_Sky", ToColor(bright ? tuning_.skyColor : tuning_.skyDarkColor), true);
			if (!plate.object)
			{
				return;
			}
			const float row = static_cast<float>(i) - static_cast<float>(kSkyPlates) * 0.5f;
			// 斜めに裂けたように、段ごとに横へずらす
			const float side = row * kSkySlope + RandRange(-kSkyJump, kSkyJump);
			plate.offset = { std::cos(angle) * kSkyDistance + along.x * side, height + row * kSkyRow, std::sin(angle) * kSkyDistance + along.z * side };
			plate.along = along;
			// 明るい板は細く、暗い板は太く
			plate.scale = { RandRange(kSkyPlateMin, kSkyPlateMax), kSkyPlateHalfHeight * (bright ? 0.35f : 1.0f), kSkyPlateDepth };
			plate.order = Rand01();
			plate.seed = group * kSkyPlates + i;
			plate.object->SetRotation({ 0.0f, std::atan2(-std::cos(angle), -std::sin(angle)), 0.0f });
			sky_.push_back(plate);
		}
	}
}

void WorldCorruption::Update(const Vector3& playerPosition, float dt)
{
	if (!ready_)
	{
		return;
	}
	time_ += dt;
	UpdateBloom();
	if (lightManager_)
	{
		lightManager_->SetPointLightPosition(kGuideLightName, { playerPosition.x, tuning_.guideLightHeight, playerPosition.z });
		lightManager_->SetPointLightColor(kGuideLightName, ToColor(tuning_.guideLightColor));
		lightManager_->SetPointLightIntensity(kGuideLightName, tuning_.guideLightIntensity * amount_);
		lightManager_->SetPointLightRadius(kGuideLightName, tuning_.guideLightRadius);
		for (size_t i = 0; i < kMaxEnemyLights; ++i)
		{
			const std::string& name = enemyLightNames_[i];
			if (i >= enemyCount_)
			{
				lightManager_->SetPointLightIntensity(name, 0.0f);
				continue;
			}
			// カメラはプレイヤーの後ろにいるので、プレイヤー側から当てる
			const LitEnemy& enemy = enemies_[i];
			const float dx = playerPosition.x - enemy.position.x;
			const float dz = playerPosition.z - enemy.position.z;
			const float forward = kEnemyLightForward * enemy.size / (std::max)(std::sqrt(dx * dx + dz * dz), 1.0f);
			lightManager_->SetPointLightPosition(name, { enemy.position.x + dx * forward, kEnemyLightHeight * enemy.size, enemy.position.z + dz * forward });
			lightManager_->SetPointLightColor(name, ToColor(tuning_.enemyLightColor));
			lightManager_->SetPointLightIntensity(name, tuning_.enemyLightIntensity * amount_);
			lightManager_->SetPointLightRadius(name, tuning_.enemyLightRadius * enemy.size);
		}
	}

	const bool show = amount_ > kMinAmount;
	if (show != shown_)
	{
		for (const Block& block : blocks_)
		{
			block.object->SetVisible(show);
		}
		for (const SkyPlate& plate : sky_)
		{
			plate.object->SetVisible(show);
		}
		shown_ = show;
	}
	UpdateShifts(dt);
	if (show)
	{
		UpdateBlocks();
		UpdateSky(playerPosition);
	}
}

void WorldCorruption::UpdateBloom()
{
	if (!hasPrevBloom_)
	{
		return;
	}
	KCE::BloomEffect& bloom = *postProcess_->bloomEffect_;
	bloom.SetIntensity(LerpF(prevBloomIntensity_, tuning_.bloomIntensity, amount_));
	bloom.SetThreshold(LerpF(prevBloomThreshold_, tuning_.bloomThreshold, amount_));
	bloom.SetRadius(LerpF(prevBloomRadius_, tuning_.bloomRadius, amount_));
}

void WorldCorruption::UpdateBlocks()
{
	const float cycle = (std::max)(tuning_.blockCycleSec, 0.1f);
	for (const Block& block : blocks_)
	{
		const float ratio = VisibleRatio(block.order);
		if (block.kind == BlockKind::Hole)
		{
			const float size = block.size * ratio;
			block.object->SetScale({ size, size, size });
			continue;
		}
		// 面から離れて昇り、上で小さくなって消える。壊れ具合が下がるほど、面の近くに戻る
		const float t = std::fmod(time_ / cycle + block.phase, 1.0f);
		const float away = (kFloatStart + kFloatDrift * t) * amount_;
		const float rise = tuning_.blockRiseHeight * Boost() * t * amount_;
		block.object->SetPosition({ block.anchor.x + block.outward.x * away, block.anchor.y + rise, block.anchor.z + block.outward.z * away });
		const float fade = (std::min)(1.0f, (1.0f - t) * 2.0f) * (std::min)(1.0f, t * 8.0f);
		const float size = block.size * ratio * fade;
		block.object->SetScale({ size, size, size });
	}
}

void WorldCorruption::UpdateShifts(float dt)
{
	for (Shift& shift : shifts_)
	{
		if (shift.target < 0)
		{
			continue;
		}
		const Backdrop& backdrop = backdrops_[static_cast<size_t>(shift.target)];
		shift.age += dt;
		if (shift.age >= tuning_.shiftSec || amount_ <= kMinAmount)
		{
			backdrop.object->SetPosition(backdrop.home);
			shift.target = -1;
			continue;
		}
		// 大きくずれて、反対へ小さく戻る
		const float step = shift.age < tuning_.shiftSec * kShiftHalf ? 1.0f : -kShiftHalf;
		backdrop.object->SetPosition(backdrop.home + shift.side * (tuning_.shiftDistance * amount_ * step));
	}

	if (amount_ <= kMinAmount || backdrops_.empty())
	{
		return;
	}
	shiftTimer_ += dt * amount_ * Boost();
	if (shiftTimer_ < tuning_.shiftIntervalSec)
	{
		return;
	}
	shiftTimer_ = 0.0f;
	const int target = static_cast<int>(Rand01() * static_cast<float>(backdrops_.size()));
	for (Shift& shift : shifts_)
	{
		if (shift.target == target)
		{
			return;
		}
	}
	for (Shift& shift : shifts_)
	{
		if (shift.target < 0)
		{
			// 広場から見て横へずらす
			const Vector3& home = backdrops_[static_cast<size_t>(target)].home;
			const float length = (std::max)(std::sqrt(home.x * home.x + home.z * home.z), kMinAmount);
			const float sign = Rand01() < 0.5f ? -1.0f : 1.0f;
			shift = { target, 0.0f, { -home.z / length * sign, 0.0f, home.x / length * sign } };
			return;
		}
	}
}

void WorldCorruption::UpdateSky(const Vector3& playerPosition)
{
	const float clock = time_ / (std::max)(tuning_.skyStepSec, 0.05f);
	for (const SkyPlate& plate : sky_)
	{
		// 板ごとに違うコマで横へ飛ぶ。全部が一度に動くと点滅に見える
		const float local = clock + Hash01(plate.seed);
		const int step = static_cast<int>(local);
		const float jump = (Hash01(plate.seed + step * 31) - 0.5f) * kSkyJump * Boost();
		const float ratio = VisibleRatio(plate.order);
		plate.object->SetPosition({ playerPosition.x + plate.offset.x + plate.along.x * jump, plate.offset.y, playerPosition.z + plate.offset.z + plate.along.z * jump });
		plate.object->SetScale({ plate.scale.x * ratio * Boost(), plate.scale.y * ratio, plate.scale.z });
	}
}

void WorldCorruption::DrawLines(const KCE::Matrix4x4& viewProjection) const
{
	if (!ready_ || amount_ <= kMinAmount)
	{
		return;
	}
	KCE::LineManager* lines = KCE::LineManager::GetInstance();
	const auto drawLine = [&](const Vector3& from, const Vector3& to, const Vector4& color)
	{
		if (!IsLineOffScreen(from, to, viewProjection))
		{
			lines->DrawLine(from, to, color);
		}
	};
	const float boost = Boost();

	for (const Vein& vein : veins_)
	{
		const float place = vein.kind == VeinKind::Inside ? tuning_.crackInside : (vein.kind == VeinKind::Outside ? tuning_.crackOutside : tuning_.crackPillar);
		// 壊れ具合の分だけ根元から伸びる
		const float reach = amount_ * static_cast<float>(vein.count - 1);
		const size_t shownSegments = (std::min)(vein.count - 1, static_cast<size_t>(std::ceil(reach)));
		for (size_t i = 0; i < shownSegments; ++i)
		{
			const VeinPoint& a = points_[vein.begin + i];
			const VeinPoint& b = points_[vein.begin + i + 1];
			// 先の1区間は、伸びている途中の長さまで
			const float part = (std::min)(1.0f, reach - static_cast<float>(i));
			const Vector3 end = LerpV(a.position, b.position, part);
			const float taper = 1.0f - static_cast<float>(i) / static_cast<float>(vein.count);
			const float wave = 0.5f + 0.5f * std::sin(static_cast<float>(i) * kFlowPerPoint - time_ * tuning_.crackFlowSpeed * boost + vein.phase);
			const float brightness = place * boost * amount_ * LerpF(tuning_.crackRest, 1.0f, wave * wave * wave) * (0.4f + 0.6f * taper);
			const Vector4 color = ToColor(tuning_.crackColor * brightness);
			for (int lane = 0; lane < kVeinLanes; ++lane)
			{
				const float offset = (static_cast<float>(lane) - static_cast<float>(kVeinLanes - 1) * 0.5f) * kVeinLaneGap;
				const float nextTaper = 1.0f - static_cast<float>(i + 1) / static_cast<float>(vein.count);
				drawLine(a.position + a.side * (offset * taper), end + b.side * (offset * nextTaper), color);
			}
		}
	}

	// 欠けた跡の縁。四角く抜けた所が分かるように囲う
	const Vector4 edge = ToColor(tuning_.crackColor * (tuning_.crackPillar * tuning_.crackRest * amount_ * boost));
	for (const Block& block : blocks_)
	{
		const float size = block.size * VisibleRatio(block.order);
		if (block.kind != BlockKind::Hole || size <= 0.0f)
		{
			continue;
		}
		const bool onFloor = block.outward.x == 0.0f && block.outward.z == 0.0f;
		// 手前の面だけ囲う。床の粒は上の面
		const Vector3 right = onFloor ? Vector3{ size, 0.0f, 0.0f } : Vector3{ -block.outward.z * size, 0.0f, block.outward.x * size };
		const Vector3 up = onFloor ? Vector3{ 0.0f, 0.0f, size } : Vector3{ 0.0f, size, 0.0f };
		const Vector3 front = block.anchor + (onFloor ? Vector3{ 0.0f, size, 0.0f } : block.outward * size) * 1.02f;
		drawLine(front - right - up, front + right - up, edge);
		drawLine(front + right - up, front + right + up, edge);
		drawLine(front + right + up, front - right + up, edge);
		drawLine(front - right + up, front - right - up, edge);
	}

	// ずれている景色に、横の走査線を重ねる
	for (const Shift& shift : shifts_)
	{
		if (shift.target < 0)
		{
			continue;
		}
		const Vector3& home = backdrops_[static_cast<size_t>(shift.target)].home;
		const Vector4 color = ToColor(tuning_.crackColor * (kShiftBarBrightness * amount_));
		for (int i = 0; i < kShiftBars; ++i)
		{
			const int seed = shift.target * kShiftBars + i;
			const Vector3 center = home + shift.side * (Hash01(seed) - 0.5f) + Vector3{ 0.0f, kShiftBarHeight * (static_cast<float>(i) + Hash01(seed + 1)), 0.0f };
			const Vector3 half = shift.side * (kShiftBarHalf * (0.4f + Hash01(seed + 2)));
			drawLine(center - half, center + half, color);
		}
	}
}

void WorldCorruption::ApplyColors()
{
	for (const Block& block : blocks_)
	{
		if (block.kind != BlockKind::Float)
		{
			block.object->SetColor(ToColor(block.kind == BlockKind::Hole ? tuning_.holeColor : tuning_.glowBlockColor));
		}
	}
	for (size_t i = 0; i < sky_.size(); ++i)
	{
		const bool bright = i % static_cast<size_t>(kSkyPlates) % static_cast<size_t>(kSkyBrightEvery) == 0;
		sky_[i].object->SetColor(ToColor(bright ? tuning_.skyColor : tuning_.skyDarkColor));
	}
}

void WorldCorruption::DrawImGui()
{
#ifdef USE_IMGUI
	float amount = amount_;
	if (ImGui::SliderFloat("今の壊れ具合（1=壊れた世界 / 0=直った世界）", &amount, 0.0f, 1.0f))
	{
		SetAmount(amount);
	}
	if (ImGui::Button("色を反映（粒・空）"))
	{
		ApplyColors();
	}
	ImGui::TextDisabled("明かり・霧・ひび・ブルームは即時。startAmount は次に始めたときの値");
	ImGui::Text("ひび %d 本 / 粒 %d 個 / 空 %d 枚", static_cast<int>(veins_.size()), static_cast<int>(blocks_.size()), static_cast<int>(sky_.size()));
	tuning_.DrawTuningImGui();
#endif
}
