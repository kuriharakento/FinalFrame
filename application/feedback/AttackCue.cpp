#include "AttackCue.h"

#include <algorithm>
#include <filesystem>

#include "base/Camera.h"
#include "effects/particle/ParticleManager.h"
#include "engine/base/PathManager.h"
#include "graphics/3d/Object3d.h"
#include "manager/graphics/ModelManager.h"
#include "ui/LoadPump.h"

namespace
{
using KCE::Matrix4x4;
using KCE::Vector3;
using KCE::Vector4;

// 床から浮かせる高さ（m）。床や、下地・塗り・縁どうしが重なってちらつくのを防ぐ
constexpr float kBaseLift = 0.03f;
constexpr float kFillLift = 0.036f;
constexpr float kOutlineLift = 0.05f;
// 形ごとのモデルと、枠の数（同時に出る最大の目安。波は帯3本で18枚使う）
constexpr const char* kShapeModels[] = { "cue/cue_disc", "cue/cue_ring", "cue/cue_lane", "cue/cue_star" };
constexpr size_t kShapeCapacity[] = { 24, 24, 64, 24 };
// パーティクル定義の置き場（application/Resources からの相対）と拡張子
constexpr char kParticleDirectory[] = "json/arena/effects/";
constexpr char kParticleExtension[] = ".json";
// 初めて使うときに先に作っておくエフェクトの数
constexpr size_t kParticleWarmupCount = 4;
// 光が開き切るまでの割合（signalSec に対して）と、出始めの大きさ
constexpr float kFlashOpenRatio = 0.18f;
constexpr float kFlashStartScale = 0.35f;
// 光が消えるときに、縦と横が細る割合
constexpr float kFlashShrink = 0.55f;
// 金の「＋」は縦を短くして、横に走る光にする
constexpr float kPlusVertical = 0.62f;
// 白い芯の大きさ
constexpr float kFlashCoreScale = 0.5f;
// 「×」の傾き（45度の cos と sin）
constexpr float kDiagonal = 0.70710678f;
// 輪が縮み切る手前から、色が白に寄る
constexpr float kRingWhiteStart = 0.5f;
// 輪の透明度の下限（遠いとき）
constexpr float kRingMinAlpha = 0.35f;
// 数値がほぼ 0 とみなす値
constexpr float kEpsilon = 1e-4f;

Vector4 Color(const Vector3& rgb, float alpha)
{
	return { rgb.x, rgb.y, rgb.z, alpha };
}

Vector3 Lerp3(const Vector3& a, const Vector3& b, float t)
{
	return { a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t };
}

/** @brief 3つの軸と位置から、ワールド行列（行ベクトル）を組む */
Matrix4x4 MakeWorld(const Vector3& x, const Vector3& y, const Vector3& z, const Vector3& position)
{
	Matrix4x4 m{};
	const Vector3 rows[] = { x, y, z, position };
	for (int i = 0; i < 4; ++i)
	{
		m.m[i][0] = rows[i].x;
		m.m[i][1] = rows[i].y;
		m.m[i][2] = rows[i].z;
	}
	m.m[3][3] = 1.0f;
	return m;
}
} // namespace

AttackCueTuning::AttackCueTuning()
{
	Register("enabled", &enabled);
	Register("signalEnabled", &signalEnabled);
	Register("ringEnabled", &ringEnabled);
	Register("areaEnabled", &areaEnabled);
	Register("signalSec", &signalSec);
	Register("flashSize", &flashSize);
	Register("flashPull", &flashPull);
	Register("glowEnabled", &glowEnabled);
	Register("glowParticle", &glowParticle);
	Register("glowHeight", &glowHeight);
	Register("signalRise", &signalRise);
	Register("markColor", &markColor);
	Register("dangerColor", &dangerColor);
	Register("parryColor", &parryColor);
	Register("glowParticleParry", &glowParticleParry);
	Register("ringSec", &ringSec);
	Register("ringStartExtra", &ringStartExtra);
	Register("areaBrightness", &areaBrightness);
	Register("areaBaseAlpha", &areaBaseAlpha);
	Register("areaEdgeWidth", &areaEdgeWidth);
	Register("areaFillAlpha", &areaFillAlpha);
	Register("areaOutlineBrightness", &areaOutlineBrightness);
	Register("areaOutlineAlpha", &areaOutlineAlpha);
}

AttackCue::AttackCue() = default;
AttackCue::~AttackCue() = default;

void AttackCue::Initialize(KCE::Object3dCommon* common)
{
	KCE::ModelManager* models = KCE::ModelManager::GetInstance();
	for (size_t i = 0; i < kShapeCount; ++i)
	{
		Pool& pool = pools_[i];
		pool.objects.clear();
		pool.used = 0;
		models->LoadModel(kShapeModels[i], ".obj");
		if (!common || !models->FindModel(kShapeModels[i]))
		{
			continue;
		}
		pool.objects.reserve(kShapeCapacity[i]);
		for (size_t k = 0; k < kShapeCapacity[i]; ++k)
		{
			auto object = std::make_unique<KCE::Object3d>();
			object->Initialize(common);
			LoadPump::Tick();
			object->SetModel(std::string(kShapeModels[i]));
			object->SetEnableLighting(false);
			object->SetRenderQueue(KCE::RenderQueue::Transparent);
			pool.objects.push_back(std::move(object));
		}
	}
}

void AttackCue::BeginDraw()
{
	for (Pool& pool : pools_)
	{
		pool.used = 0;
	}
}

void AttackCue::DrawSurfaces() const
{
	for (const Pool& pool : pools_)
	{
		for (size_t i = 0; i < pool.used; ++i)
		{
			pool.objects[i]->Draw();
		}
	}
}

void AttackCue::Push(Shape shape, const Matrix4x4& world, const Vector4& color) const
{
	Pool& pool = pools_[static_cast<size_t>(shape)];
	if (pool.used >= pool.objects.size())
	{
		return;
	}
	KCE::Object3d& object = *pool.objects[pool.used++];
	object.UpdateMatrixWithWorld(world);
	object.SetColor(color);
}

void AttackCue::PushFloor(Shape shape, const Vector3& center, float radius, float lift, const Vector4& color) const
{
	if (radius > kEpsilon)
	{
		Push(shape, MakeWorld({ radius, 0.0f, 0.0f }, { 0.0f, 1.0f, 0.0f }, { 0.0f, 0.0f, radius }, { center.x, lift, center.z }), color);
	}
}

Vector4 AttackCue::AreaColor(bool parryable, float alpha) const
{
	return Color(KindColor(parryable) * tuning_.areaBrightness, alpha);
}

void AttackCue::DrawSignal(const void* owner, const Vector3& markBase, const Vector3& ringCenter, float ringEndRadius, float timeToHit, bool parryable, float bodyScale, bool reachable) const
{
	if (!tuning_.enabled || timeToHit <= 0.0f)
	{
		return;
	}

	const float leadSec = lead_.Get(parryable);

	// 縮む輪。当たる瞬間に、打撃の位置（ringEndRadius）へ縮み切る
	if (reachable && tuning_.ringEnabled && timeToHit <= tuning_.ringSec)
	{
		const float k = std::clamp(timeToHit / (std::max)(tuning_.ringSec, kEpsilon), 0.0f, 1.0f);
		const float radius = ringEndRadius + tuning_.ringStartExtra * k;
		// 縮み切るほど濃く、白に寄る
		const float alpha = 1.0f - (1.0f - kRingMinAlpha) * k;
		const float white = std::clamp((kRingWhiteStart - k) / kRingWhiteStart, 0.0f, 1.0f);
		const Vector3 rgb = Lerp3(KindColor(parryable), tuning_.markColor, white);
		PushFloor(Shape::Ring, ringCenter, radius, kOutlineLift, Color(rgb, alpha));
	}

	// 窓の前に戻ったら、光を出し済みの目印を外す（次の窓でまた出すため）
	if (timeToHit > leadSec)
	{
		for (const void*& key : fired_)
		{
			if (key == owner)
			{
				key = nullptr;
			}
		}
		return;
	}
	if (!reachable)
	{
		return;
	}

	// 画面に向いた右・上・前。カメラが無ければワールドの軸
	Vector3 right = { 1.0f, 0.0f, 0.0f };
	Vector3 up = { 0.0f, 1.0f, 0.0f };
	Vector3 front = { 0.0f, 0.0f, 1.0f };
	Vector3 center = { markBase.x, markBase.y + tuning_.glowHeight, markBase.z };
	if (camera_)
	{
		const auto& world = camera_->GetWorldMatrix();
		right = { world.m[0][0], world.m[0][1], world.m[0][2] };
		up = { world.m[1][0], world.m[1][1], world.m[1][2] };
		front = { world.m[2][0], world.m[2][1], world.m[2][2] };
		// カメラのほうへ出して、敵の体の手前で光らせる
		const Vector3 toCamera = Vector3{ world.m[3][0], world.m[3][1], world.m[3][2] } - center;
		const float distance = toCamera.Length();
		if (distance > kEpsilon)
		{
			center = center + toCamera * ((std::min)(tuning_.flashPull * bodyScale, distance * 0.5f) / distance);
		}
	}

	// ザコの光は頭の上へ逃がす。密着すると、体の芯に出した光が自機に重なる
	if (bodyScale <= 1.0f)
	{
		center = center + up * tuning_.signalRise;
	}

	// 火花（パーティクル）。窓の始まりに、敵ごとに1回だけ
	const std::string& particle = parryable ? tuning_.glowParticleParry : tuning_.glowParticle;
	if (tuning_.glowEnabled && !particle.empty() && owner)
	{
		const void** freeSlot = nullptr;
		bool already = false;
		for (const void*& key : fired_)
		{
			if (key == owner)
			{
				already = true;
				break;
			}
			if (!key && !freeSlot)
			{
				freeSlot = &key;
			}
		}
		if (!already && freeSlot)
		{
			*freeSlot = owner;
			KCE::ParticleManager& particles = *KCE::ParticleManager::GetInstance();
			if (!particles.HasEffectDefinition(particle))
			{
				const std::filesystem::path file = KCE::PathManager::ResolveApplicationResource(std::string(kParticleDirectory) + particle + kParticleExtension);
				std::error_code error;
				if (std::filesystem::exists(file, error))
				{
					particles.LoadEffectDefinition(particle, file.string());
					particles.Warmup(particle, kParticleWarmupCount);
				}
			}
			if (particles.HasEffectDefinition(particle))
			{
				particles.Play(particle, center);
			}
		}
	}

	// 十字の光は、合図の時刻（leadSec）から signalSec のあいだだけ。一気に開いて、細りながら消える
	const float u = (leadSec - timeToHit) / (std::max)(tuning_.signalSec, kEpsilon);
	if (!tuning_.signalEnabled || u >= 1.0f)
	{
		return;
	}
	const float open = (std::min)(u / kFlashOpenRatio, 1.0f);
	const float fade = std::clamp((u - kFlashOpenRatio) / (1.0f - kFlashOpenRatio), 0.0f, 1.0f);
	const float size = tuning_.flashSize * bodyScale * (kFlashStartScale + (1.0f - kFlashStartScale) * open);
	const float thin = 1.0f - kFlashShrink * fade;
	const float alpha = 1.0f - fade * fade;
	// 色が見分けにくくても分かるように、金は「＋」、赤は「×」
	const Vector3 axisX = parryable ? right : (right + up) * kDiagonal;
	const Vector3 axisY = parryable ? up * kPlusVertical : (up - right) * kDiagonal;
	const auto star = [&](float scale, const Vector3& rgb)
	{
		Push(Shape::Star, MakeWorld(axisX * (size * scale), axisY * (size * scale * thin), front, center), Color(rgb, alpha));
	};
	star(1.0f, KindColor(parryable));
	star(kFlashCoreScale, tuning_.markColor);
}

void AttackCue::DrawCircleArea(const Vector3& center, float radius, float progress, bool parryable) const
{
	if (!IsAreaVisible() || radius <= kEpsilon)
	{
		return;
	}
	// 下地で範囲の全体を見せて、中心からの塗りが縁に届いたら当たる
	const float t = std::clamp(progress, 0.0f, 1.0f);
	PushFloor(Shape::Disc, center, radius, kBaseLift, AreaColor(parryable, tuning_.areaBaseAlpha));
	PushFloor(Shape::Disc, center, radius * t, kFillLift, AreaColor(parryable, tuning_.areaFillAlpha));
	PushFloor(Shape::Ring, center, radius, kOutlineLift, Color(KindColor(parryable) * tuning_.areaOutlineBrightness, tuning_.areaOutlineAlpha));
}

void AttackCue::DrawLaneArea(const Vector3& start, const Vector3& direction, float length, float halfWidth, float progress, bool parryable) const
{
	if (!IsAreaVisible() || length <= kEpsilon || halfWidth <= kEpsilon)
	{
		return;
	}
	const float t = std::clamp(progress, 0.0f, 1.0f);
	const Vector3 side = { direction.z, 0.0f, -direction.x };
	// along は始点からの距離、offset は横へのずれ。どちらも四角の中心
	const auto lane = [&](float along, float offset, float halfLength, float half, float lift, const Vector4& color)
	{
		if (halfLength > kEpsilon)
		{
			const Vector3 center = { start.x + direction.x * along + side.x * offset, lift, start.z + direction.z * along + side.z * offset };
			Push(Shape::Lane, MakeWorld(side * half, { 0.0f, 1.0f, 0.0f }, direction * halfLength, center), color);
		}
	};
	const float half = length * 0.5f;
	const float edge = tuning_.areaEdgeWidth * 0.5f;
	const Vector4 outline = Color(KindColor(parryable) * tuning_.areaOutlineBrightness, tuning_.areaOutlineAlpha);
	// 下地で範囲の全体を見せて、始点からの塗りが端に届いたら当たる
	lane(half, 0.0f, half, halfWidth, kBaseLift, AreaColor(parryable, tuning_.areaBaseAlpha));
	lane(half * t, 0.0f, half * t, halfWidth, kFillLift, AreaColor(parryable, tuning_.areaFillAlpha));
	lane(length * t, 0.0f, edge, halfWidth, kOutlineLift, outline);
	lane(half, halfWidth, half, edge, kOutlineLift, outline);
	lane(half, -halfWidth, half, edge, kOutlineLift, outline);
	lane(length, 0.0f, edge, halfWidth, kOutlineLift, outline);
}
