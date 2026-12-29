#include "WaveTelegraph.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <numbers>

#include "base/Camera.h"
#include "graphics/3d/Object3d.h"
#include "manager/graphics/LineManager.h"
#include "manager/graphics/ModelManager.h"
#include "ui/LoadPump.h"

namespace
{
using KCE::Matrix4x4;
using KCE::Vector2;
using KCE::Vector3;
using KCE::Vector4;

constexpr float kTwoPi = std::numbers::pi_v<float> * 2.0f;

// 並びは Layer と同じ。作りは出口の裂け目（SpaceRift）にそろえる
constexpr const char* kModels[] = { "cue/cue_ring", "rift/rift_fill", "rift/rift_fill", "rift/rift_crack", "rift/rift_edge", "rift/rift_edge", "rift/rift_edge" };
// 敵はサイバー。金と赤は使わない
constexpr Vector4 kRingColor = { 1.6f, 0.3f, 2.6f, 0.9f };
// 面ごとの色と、大きさの比。色ずれは横にずらす量（m）
constexpr Vector4 kLayerColors[] = { kRingColor, { 0.7f, 0.15f, 1.6f, 0.16f }, { 0.012f, 0.0f, 0.045f, 0.96f }, { 1.6f, 2.0f, 3.2f, 0.75f },
	{ 0.1f, 1.8f, 3.4f, 0.85f }, { 2.6f, 0.2f, 3.0f, 0.85f }, { 3.2f, 3.0f, 4.2f, 1.0f } };
constexpr float kLayerScales[] = { 1.0f, 1.4f, 1.0f, 1.0f, 1.04f, 1.04f, 1.0f };
constexpr float kLayerShifts[] = { 0.0f, 0.0f, 0.0f, 0.0f, -1.0f, 1.0f, 0.0f };
constexpr float kShift = 0.06f;
constexpr float kShiftHz = 9.0f;
constexpr Vector4 kLineColor = { 0.6f, 2.2f, 3.4f, 1.0f };
constexpr float kOpenSec = 0.35f;
constexpr float kCloseSec = 0.25f;
constexpr float kRingRadius = 1.3f;
constexpr float kRingLift = 0.04f;
constexpr float kHalfWidth = 0.72f;
constexpr float kHalfHeight = 1.5f;
// 立ちのぼる光の筋
constexpr int kRisers = 10;
constexpr float kRiserHeight = 4.0f;
constexpr float kRiserLength = 0.7f;

// 台詞
constexpr float kLineSec = 3.0f;
constexpr float kLineFadeSec = 0.25f;
constexpr float kLineY = 812.0f;
constexpr float kLineFontSize = 34.0f;
constexpr float kLinePad = 36.0f;
constexpr float kLineBandHeight = 62.0f;
constexpr Vector4 kLineBack = { 0.0f, 0.0f, 0.02f, 0.62f };
constexpr Vector4 kLineInk = { 0.93f, 0.95f, 1.0f, 1.0f };
// 画面の外を指す矢じり
constexpr float kArrowMargin = 70.0f;
constexpr float kArrowLength = 34.0f;
constexpr float kArrowHalf = 22.0f;
constexpr Vector4 kArrowColor = { 0.75f, 0.35f, 1.0f, 0.95f };

float Smooth(float t)
{
	t = std::clamp(t, 0.0f, 1.0f);
	return t * t * (3.0f - 2.0f * t);
}

/** @brief 右・上・前の軸（長さが大きさ）と位置から行列を作る */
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

WaveTelegraph::WaveTelegraph() = default;
WaveTelegraph::~WaveTelegraph() = default;

void WaveTelegraph::Initialize(KCE::Object3dCommon* common, KCE::SceneManager* sceneManager)
{
	static_assert(std::size(kModels) == LayerCount && std::size(kLayerColors) == LayerCount, "面の表と Layer の数が違う");
	KCE::ModelManager* models = KCE::ModelManager::GetInstance();
	for (size_t i = 0; i < std::size(kModels); ++i)
	{
		models->LoadModel(kModels[i], ".obj");
		for (Mark& mark : marks_)
		{
			mark.layers[i].reset();
			if (!common || !models->FindModel(kModels[i]))
			{
				continue;
			}
			mark.layers[i] = std::make_unique<KCE::Object3d>();
			mark.layers[i]->Initialize(common);
			LoadPump::Tick();
			mark.layers[i]->SetModel(std::string(kModels[i]));
			mark.layers[i]->SetEnableLighting(false);
			mark.layers[i]->SetRenderQueue(KCE::RenderQueue::Transparent);
		}
	}
	canvas_.Initialize(sceneManager);
	canvas_.EnableShapes();
	Clear();
}

void WaveTelegraph::BeginPlan()
{
	for (Mark& mark : marks_)
	{
		mark.used = false;
	}
	count_ = 0;
	taken_ = 0;
	planned_ = true;
}

void WaveTelegraph::Add(const Vector3& position)
{
	if (count_ >= marks_.size())
	{
		return;
	}
	Mark& mark = marks_[count_++];
	mark.position = position;
	mark.age = 0.0f;
	mark.closing = -1.0f;
	mark.used = true;
}

bool WaveTelegraph::TakePosition(Vector3& outPosition)
{
	if (!planned_ || taken_ >= count_)
	{
		return false;
	}
	Mark& mark = marks_[taken_++];
	mark.closing = 0.0f;
	outPosition = mark.position;
	planned_ = taken_ < count_;
	return true;
}

void WaveTelegraph::Say(const char* line)
{
	line_ = line;
	lineAge_ = 0.0f;
}

void WaveTelegraph::Clear()
{
	BeginPlan();
	planned_ = false;
	line_ = nullptr;
	arrowCount_ = 0;
}

void WaveTelegraph::Update(float dt, const KCE::Camera* camera)
{
	time_ += dt;
	lineAge_ += dt;
	arrowCount_ = 0;
	if (!camera)
	{
		return;
	}
	const Matrix4x4& viewProjection = camera->GetViewProjectionMatrix();
	const Vector3 eye = camera->GetTranslate();
	for (Mark& mark : marks_)
	{
		if (!mark.used)
		{
			continue;
		}
		mark.age += dt;
		if (mark.closing >= 0.0f)
		{
			mark.closing += dt;
			if (mark.closing >= kCloseSec)
			{
				mark.used = false;
				continue;
			}
		}
		const float shut = mark.closing >= 0.0f ? Smooth(mark.closing / kCloseSec) : 0.0f;
		const float open = Smooth(mark.age / kOpenSec) * (1.0f - shut);
		// 裂け目はいつもカメラの方を向く
		const float yaw = std::atan2(eye.x - mark.position.x, eye.z - mark.position.z);
		const Vector3 front = { std::sin(yaw), 0.0f, std::cos(yaw) };
		const Vector3 right = { -front.z, 0.0f, front.x };
		const Vector3 ground = { mark.position.x, 0.0f, mark.position.z };
		const Vector3 center = ground + Vector3{ 0.0f, kHalfHeight, 0.0f };
		const float pulse = 1.0f + std::sin(time_ * kTwoPi * 3.0f) * 0.07f;
		const float radius = kRingRadius * open * pulse;
		if (mark.layers[LayerRing])
		{
			mark.layers[LayerRing]->UpdateMatrixWithWorld(MakeWorld({ radius, 0.0f, 0.0f }, { 0.0f, 1.0f, 0.0f }, { 0.0f, 0.0f, radius }, ground + Vector3{ 0.0f, kRingLift, 0.0f }));
			mark.layers[LayerRing]->SetColor(kLayerColors[LayerRing]);
		}
		// 縁の色ずれは、細かく震わせる
		const float shift = kShift * (1.0f + std::sin(time_ * kTwoPi * kShiftHz) * 0.6f);
		for (size_t i = LayerGlow; i < LayerCount; ++i)
		{
			if (mark.layers[i])
			{
				const Vector3 x = right * (kHalfWidth * open * pulse * kLayerScales[i]);
				const Vector3 y = { 0.0f, kHalfHeight * open * kLayerScales[i], 0.0f };
				mark.layers[i]->UpdateMatrixWithWorld(MakeWorld(x, y, front, center + right * (shift * kLayerShifts[i])));
				mark.layers[i]->SetColor(kLayerColors[i]);
			}
		}

		// 画面の外なら、端に矢じりを出す
		const float cx = center.x * viewProjection.m[0][0] + center.y * viewProjection.m[1][0] + center.z * viewProjection.m[2][0] + viewProjection.m[3][0];
		const float cy = center.x * viewProjection.m[0][1] + center.y * viewProjection.m[1][1] + center.z * viewProjection.m[2][1] + viewProjection.m[3][1];
		const float cw = center.x * viewProjection.m[0][3] + center.y * viewProjection.m[1][3] + center.z * viewProjection.m[2][3] + viewProjection.m[3][3];
		const bool inside = cw > 0.0f && std::fabs(cx) < cw && std::fabs(cy) < cw;
		if (inside || mark.closing >= 0.0f)
		{
			continue;
		}
		const float halfW = HudCanvas::kScreenWidth * 0.5f;
		const float halfH = HudCanvas::kScreenHeight * 0.5f;
		// 後ろにある相手も、左右の向きはそのまま。下の端へ寄せる
		Vector2 direction = { cx * halfW, cw > 0.0f ? -cy * halfH : std::fabs(cy) * halfH + halfH };
		const float length = std::sqrt(direction.x * direction.x + direction.y * direction.y);
		if (length <= 0.001f)
		{
			continue;
		}
		direction = { direction.x / length, direction.y / length };
		const float toSide = (halfW - kArrowMargin) / (std::max)(std::fabs(direction.x), 0.001f);
		const float toTop = (halfH - kArrowMargin) / (std::max)(std::fabs(direction.y), 0.001f);
		const float reach = (std::min)(toSide, toTop);
		arrows_[arrowCount_++] = { { halfW + direction.x * reach, halfH + direction.y * reach }, direction };
	}
}

void WaveTelegraph::DrawSurfaces() const
{
	for (const Mark& mark : marks_)
	{
		if (!mark.used)
		{
			continue;
		}
		for (const std::unique_ptr<KCE::Object3d>& layer : mark.layers)
		{
			if (layer)
			{
				layer->Draw();
			}
		}
	}
}

void WaveTelegraph::DrawLines() const
{
	KCE::LineManager* lines = KCE::LineManager::GetInstance();
	for (const Mark& mark : marks_)
	{
		if (!mark.used || mark.closing >= 0.0f)
		{
			continue;
		}
		const float open = Smooth(mark.age / kOpenSec);
		for (int i = 0; i < kRisers; ++i)
		{
			const float angle = kTwoPi * static_cast<float>(i) / static_cast<float>(kRisers) + time_;
			const float raw = time_ * 1.3f + static_cast<float>(i) * 0.37f;
			const float rise = raw - std::floor(raw);
			const float radius = kRingRadius * (1.0f - rise * 0.6f) * open;
			const Vector3 base = { mark.position.x + std::cos(angle) * radius, kRingLift + rise * kRiserHeight, mark.position.z + std::sin(angle) * radius };
			const float fade = (1.0f - rise) * open;
			lines->DrawLine(base, base + Vector3{ 0.0f, kRiserLength, 0.0f }, { kLineColor.x * fade, kLineColor.y * fade, kLineColor.z * fade, 1.0f });
		}
	}
}

void WaveTelegraph::Draw2D()
{
	const bool speaking = line_ && lineAge_ < kLineSec;
	if (!speaking && arrowCount_ == 0)
	{
		return;
	}
	canvas_.Begin();
	HudShapeBatch& shapes = canvas_.Shapes();
	for (size_t i = 0; i < arrowCount_; ++i)
	{
		const Vector2& p = arrows_[i].position;
		const Vector2& d = arrows_[i].direction;
		const Vector2 side = { -d.y * kArrowHalf, d.x * kArrowHalf };
		const Vector2 points[] = { { p.x + d.x * kArrowLength, p.y + d.y * kArrowLength }, { p.x + side.x, p.y + side.y }, { p.x - side.x, p.y - side.y } };
		shapes.Glow(points, static_cast<int>(std::size(points)), kArrowColor, 14.0f);
		shapes.Polygon(points, static_cast<int>(std::size(points)), kArrowColor);
	}
	if (speaking)
	{
		canvas_.SetAlpha((std::min)(1.0f, (std::min)(lineAge_, kLineSec - lineAge_) / kLineFadeSec));
		const float half = canvas_.MeasureText(line_, kLineFontSize) * 0.5f + kLinePad;
		const float center = HudCanvas::kScreenWidth * 0.5f;
		canvas_.Rect(center - half, kLineY - (kLineBandHeight - kLineFontSize * 1.2f) * 0.5f, half * 2.0f, kLineBandHeight, kLineBack);
		canvas_.Text(line_, center, kLineY, kLineFontSize, kLineInk, KCE::TextAlign::Center);
		canvas_.SetAlpha(1.0f);
	}
	canvas_.Draw();
}
