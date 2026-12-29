#include "RiftPassage.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <numbers>

#include "scene/manager/SceneManager.h"

bool RiftPassage::carried_ = false;
float RiftPassage::carriedFlow_ = 0.0f;

namespace
{
using KCE::Vector2;
using KCE::Vector4;

constexpr float kTwoPi = std::numbers::pi_v<float> * 2.0f;

// 覆う秒と、開く秒
constexpr float kLeaveSec = 0.3f;
constexpr float kArriveSec = 0.65f;
// 読み込み直後の長いコマで、開く動きを飛ばさない
constexpr float kMaxStepSec = 0.033f;
// 読み込みの合間は間隔が広いので、こっちは長めまで通す
constexpr float kMaxDriftSec = 0.1f;
// 中を進む速さ（1 で輪が1周分）
constexpr float kFlowSpeed = 0.55f;

// 裂け目の輪。縦長で、縁がぎざぎざ
constexpr int kRings = 13;
constexpr int kRingPoints = 22;
constexpr float kRingNear = 36.0f;
constexpr float kRingGrow = 36.0f;
constexpr float kRingAspect = 0.66f;
constexpr float kRingJag = 0.16f;
// 出口の裂け目。上から下まで段に分けて、左右の縁を1段ずつずらす
constexpr int kTearSteps = 14;
constexpr float kTearHalfWidth = 150.0f;
constexpr float kTearHalfHeight = 420.0f;
constexpr float kTearJag = 0.34f;
// 縁の色ずれ（px）
constexpr float kTearShift = 9.0f;
// 飛んでくる破片
constexpr int kShards = 46;
constexpr float kShardFar = 1150.0f;
// 止まっている間に固まったと思われないように、右下に出す文
constexpr float kNoteMargin = 64.0f;
constexpr float kNoteFontSize = 26.0f;
// 向こうの景色。空は上が濃く、地平が明るい
constexpr Vector4 kBeyond = { 0.3f, 0.42f, 0.85f, 1.0f };
constexpr Vector4 kBeyondGlow = { 1.0f, 0.93f, 0.82f, 0.9f };
constexpr Vector4 kBeyondFar = { 0.34f, 0.36f, 0.68f, 0.95f };
constexpr Vector4 kBeyondNear = { 0.09f, 0.09f, 0.24f, 1.0f };
constexpr Vector4 kBeyondFloor = { 0.2f, 0.2f, 0.42f, 1.0f };
constexpr Vector4 kBeyondLine = { 0.45f, 0.85f, 1.0f, 0.6f };
// 地平の高さ（裂け目の半分の高さに対する比）
constexpr float kHorizon = 0.2f;
constexpr Vector4 kNoteInk = { 0.82f, 0.9f, 1.0f, 0.85f };
constexpr float kRingTwist = 0.9f;
// 外へ流れる光の筋
constexpr int kStreaks = 96;
constexpr float kStreakNear = 70.0f;
constexpr float kStreakFar = 1250.0f;
// 開くとき、絵がこれだけ外へ広がる
constexpr float kBurstScale = 5.0f;

constexpr Vector4 kDeep = { 0.012f, 0.012f, 0.05f, 1.0f };
constexpr Vector4 kBlue = { 0.05f, 0.22f, 0.75f, 0.55f };
constexpr Vector4 kViolet = { 0.55f, 0.08f, 0.85f, 0.75f };
constexpr Vector4 kCyan = { 0.1f, 0.75f, 1.0f, 0.85f };
constexpr Vector4 kWhite = { 0.85f, 0.95f, 1.0f, 1.0f };

/** @brief 番号から決まる 0〜1 のばらつき */
float Hash01(int index, float salt)
{
	const float v = std::sin(static_cast<float>(index) * 12.9898f + salt * 78.233f) * 43758.547f;
	return v - std::floor(v);
}

Vector4 Faded(const Vector4& color, float alpha)
{
	return { color.x, color.y, color.z, color.w * alpha };
}
} // namespace

void RiftPassage::Initialize(KCE::SceneManager* sceneManager)
{
	sceneManager_ = sceneManager;
	canvas_.Initialize(sceneManager);
	canvas_.EnableShapes();
	state_ = carried_ ? State::Arriving : State::Idle;
	flow_ = carriedFlow_;
	age_ = 0.0f;
	cover_ = 0.0f;
	next_ = nullptr;
	carried_ = false;
}

void RiftPassage::Leave(const char* sceneName)
{
	if (IsLeaving())
	{
		return;
	}
	next_ = sceneName;
	state_ = State::Leaving;
	age_ = 0.0f;
}

void RiftPassage::SetCover(float cover)
{
	cover_ = std::clamp(cover, 0.0f, 1.0f);
}

void RiftPassage::Go(const char* sceneName)
{
	if (state_ == State::Gone || !sceneManager_)
	{
		return;
	}
	state_ = State::Gone;
	carried_ = true;
	carriedFlow_ = flow_;
	// 切り替わるのは次のコマの頭。このコマの絵が、読み込みの間ずっと残る
	sceneManager_->ChangeScene(sceneName);
}

void RiftPassage::Drift(float dt)
{
	flow_ += (std::min)(dt, kMaxDriftSec) * kFlowSpeed;
	if (state_ == State::Gone)
	{
		carriedFlow_ = flow_;
	}
}

void RiftPassage::Update(float dt)
{
	const float step = (std::min)(dt, kMaxStepSec);
	flow_ += step * kFlowSpeed;
	age_ += step;
	if (state_ == State::Leaving && age_ >= kLeaveSec)
	{
		Go(next_);
	}
	else if (state_ == State::Arriving && age_ >= kArriveSec)
	{
		state_ = State::Idle;
	}
}

void RiftPassage::Draw()
{
	float cover = cover_;
	float burst = 0.0f;
	if (state_ == State::Leaving)
	{
		cover = (std::max)(cover, std::clamp(age_ / kLeaveSec, 0.0f, 1.0f));
	}
	else if (state_ == State::Gone)
	{
		cover = 1.0f;
	}
	else if (state_ == State::Arriving)
	{
		const float t = std::clamp(age_ / kArriveSec, 0.0f, 1.0f);
		burst = t * t;
		cover = 1.0f - t * t * t;
	}
	if (cover <= 0.0f)
	{
		return;
	}
	canvas_.Begin();
	Submit(cover, burst);
	canvas_.Draw();
}

void RiftPassage::DrawBeyond(const KCE::Vector2& center, float halfW, float halfH, float alpha)
{
	HudShapeBatch& shapes = canvas_.Shapes();
	// 裂け目の中の点。x と y は、横と縦の半分の大きさに対する比
	const auto at = [&](float x, float y) { return Vector2{ center.x + halfW * x, center.y + halfH * y }; };
	const auto quad = [&](const Vector2& a, const Vector2& b, const Vector2& c, const Vector2& d, const Vector4& color)
	{
		const Vector2 points[] = { a, b, c, d };
		shapes.Polygon(points, static_cast<int>(std::size(points)), Faded(color, alpha));
	};
	shapes.DiscGlow(at(0.0f, kHorizon), 0.0f, halfW * 0.85f, Faded(kBeyondGlow, alpha));
	// 遠くの稜線
	constexpr float kRidge[] = { 0.06f, 0.13f, 0.08f, 0.17f, 0.05f, 0.11f, 0.15f, 0.07f, 0.1f };
	for (size_t i = 0; i + 1 < std::size(kRidge); ++i)
	{
		const float x0 = -0.8f + 1.6f * static_cast<float>(i) / static_cast<float>(std::size(kRidge) - 1);
		const float x1 = -0.8f + 1.6f * static_cast<float>(i + 1) / static_cast<float>(std::size(kRidge) - 1);
		quad(at(x0, kHorizon - kRidge[i]), at(x1, kHorizon - kRidge[i + 1]), at(x1, kHorizon), at(x0, kHorizon), kBeyondFar);
	}
	quad(at(-0.93f, kHorizon), at(0.93f, kHorizon), at(0.38f, 0.76f), at(-0.38f, 0.76f), kBeyondFloor);
	for (int i = -3; i <= 3; ++i)
	{
		shapes.Line(at(0.04f * static_cast<float>(i), kHorizon), at(0.14f * static_cast<float>(i), 0.66f), 1.6f, Faded(kBeyondLine, alpha * 0.6f));
	}
	for (const float y : { 0.27f, 0.37f, 0.52f })
	{
		shapes.Line(at(-0.55f, y), at(0.55f, y), 1.6f, Faded(kBeyondLine, alpha * 0.5f));
	}
	// 門。丸い上がりを、短い石を並べて作る
	constexpr int kArchStones = 9;
	constexpr float kArchHalf = 0.3f;
	constexpr float kArchSpring = -0.12f;
	for (const float side : { -1.0f, 1.0f })
	{
		quad(at(side * kArchHalf - 0.055f, kArchSpring), at(side * kArchHalf + 0.055f, kArchSpring),
			at(side * kArchHalf + 0.07f, kHorizon + 0.04f), at(side * kArchHalf - 0.07f, kHorizon + 0.04f), kBeyondNear);
	}
	for (int i = 0; i < kArchStones; ++i)
	{
		// 1つは欠けて落ちている
		if (i == 6)
		{
			continue;
		}
		const float a0 = std::numbers::pi_v<float> * (1.0f + static_cast<float>(i) / static_cast<float>(kArchStones));
		const float a1 = std::numbers::pi_v<float> * (1.0f + (static_cast<float>(i) + 0.9f) / static_cast<float>(kArchStones));
		const auto arch = [&](float angle, float grow) { return at(std::cos(angle) * (kArchHalf + grow), kArchSpring + std::sin(angle) * (kArchHalf + grow) * 0.55f); };
		quad(arch(a0, 0.06f), arch(a1, 0.06f), arch(a1, -0.06f), arch(a0, -0.06f), kBeyondNear);
	}
	// 折れた柱（x, 高さ, 太さ, 折れ口の傾き）
	constexpr float kColumns[][4] = { { -0.62f, 0.27f, 0.11f, 0.05f }, { -0.5f, 0.13f, 0.08f, -0.03f }, { 0.55f, 0.4f, 0.1f, -0.07f } };
	for (const float(&column)[4] : kColumns)
	{
		const float x = column[0];
		const float top = kHorizon - column[1];
		quad(at(x, top), at(x + column[2], top + column[3]), at(x + column[2], kHorizon + 0.06f), at(x, kHorizon + 0.06f), kBeyondNear);
	}
}

void RiftPassage::Submit(float cover, float burst)
{
	HudShapeBatch& shapes = canvas_.Shapes();
	const float width = HudCanvas::kScreenWidth;
	const float height = HudCanvas::kScreenHeight;
	const Vector2 center = { width * 0.5f, height * 0.5f };
	const float zoom = 1.0f + burst * kBurstScale;
	canvas_.SetAlpha(cover);

	const Vector2 screen[] = { { 0.0f, 0.0f }, { width, 0.0f }, { width, height }, { 0.0f, height } };
	shapes.Polygon(screen, static_cast<int>(std::size(screen)), kDeep);
	shapes.DiscGlow(center, 0.0f, height * 0.95f * zoom, kBlue);
	shapes.DiscGlow(center, 0.0f, height * 0.45f * zoom, Faded(kViolet, 0.7f));

	// 手前へ来る裂け目の輪
	for (int i = 0; i < kRings; ++i)
	{
		const float raw = static_cast<float>(i) / static_cast<float>(kRings) + flow_;
		const float depth = raw - std::floor(raw);
		// 何周目でも、輪ごとに同じ形になる
		const int seed = i * 17 + 3;
		const float radius = kRingNear * std::pow(kRingGrow, depth) * zoom;
		const float fade = (std::min)(depth * 4.0f, 1.0f) * (std::min)((1.0f - depth) * 3.0f, 1.0f);
		const Vector4 color = i % 3 == 0 ? kCyan : (i % 3 == 1 ? kViolet : Faded(kBlue, 1.6f));
		Vector2 points[kRingPoints];
		for (int p = 0; p < kRingPoints; ++p)
		{
			const float angle = kTwoPi * static_cast<float>(p) / static_cast<float>(kRingPoints) + depth * kRingTwist + Hash01(seed, 1.0f) * kTwoPi;
			const float jag = 1.0f + (Hash01(seed * kRingPoints + p, 2.0f) - 0.5f) * 2.0f * kRingJag;
			points[p] = { center.x + std::cos(angle) * radius * jag * kRingAspect, center.y + std::sin(angle) * radius * jag };
		}
		for (int p = 0; p < kRingPoints; ++p)
		{
			// ところどころ欠けた、割れた縁
			if (Hash01(seed * kRingPoints + p, 3.0f) < 0.22f)
			{
				continue;
			}
			const Vector2& a = points[p];
			const Vector2& b = points[(p + 1) % kRingPoints];
			shapes.Line(a, b, 6.0f + depth * 30.0f, Faded(color, fade * 0.22f));
			shapes.Line(a, b, 2.0f + depth * 6.0f, Faded(color, fade));
		}
	}

	// 光の筋
	for (int i = 0; i < kStreaks; ++i)
	{
		const float raw = Hash01(i, 4.0f) + flow_ * (1.4f + Hash01(i, 5.0f));
		const float depth = raw - std::floor(raw);
		const float angle = kTwoPi * Hash01(i, 6.0f);
		const float from = (kStreakNear + kStreakFar * depth * depth) * zoom;
		const float length = (20.0f + 230.0f * depth * depth) * zoom;
		const Vector2 direction = { std::cos(angle), std::sin(angle) };
		const Vector4 color = i % 4 == 0 ? kWhite : (i % 4 == 1 ? kViolet : kCyan);
		shapes.Line({ center.x + direction.x * from, center.y + direction.y * from },
			{ center.x + direction.x * (from + length), center.y + direction.y * (from + length) }, 1.5f + depth * 3.5f, Faded(color, depth));
	}

	// 手前へ飛んでくる破片
	for (int i = 0; i < kShards; ++i)
	{
		const float raw = Hash01(i, 7.0f) + flow_ * (0.6f + Hash01(i, 8.0f) * 0.7f);
		const float depth = raw - std::floor(raw);
		const float angle = kTwoPi * Hash01(i, 9.0f);
		const float distance = (110.0f + kShardFar * depth * depth) * zoom;
		const float size = (4.0f + 46.0f * depth * depth * Hash01(i, 10.0f)) * zoom;
		const float spin = angle + depth * 3.0f;
		const Vector2 at = { center.x + std::cos(angle) * distance, center.y + std::sin(angle) * distance };
		const Vector2 shard[] = {
			{ at.x + std::cos(spin) * size, at.y + std::sin(spin) * size },
			{ at.x + std::cos(spin + 2.5f) * size * 0.5f, at.y + std::sin(spin + 2.5f) * size * 0.5f },
			{ at.x + std::cos(spin + 4.1f) * size * 0.8f, at.y + std::sin(spin + 4.1f) * size * 0.8f },
		};
		shapes.Glow(shard, 3, Faded(i % 2 == 0 ? kCyan : kViolet, depth * 0.7f), 10.0f * depth * zoom);
		shapes.Polygon(shard, 3, Faded(i % 3 == 0 ? kWhite : (i % 2 == 0 ? kBlue : kViolet), (std::min)(depth * 2.0f, 1.0f)));
	}

	// 出口の裂け目。縁がぎざぎざで、中に向こうの景色がのぞく
	const float pulse = 1.0f + std::sin(flow_ * kTwoPi * 2.0f) * 0.035f;
	const float halfW = kTearHalfWidth * pulse * zoom;
	const float halfH = kTearHalfHeight * pulse * zoom;
	Vector2 left[kTearSteps + 1];
	Vector2 right[kTearSteps + 1];
	for (int i = 0; i <= kTearSteps; ++i)
	{
		const float t = static_cast<float>(i) / static_cast<float>(kTearSteps);
		const float swell = std::sin(t * std::numbers::pi_v<float>);
		const float y = center.y - halfH + halfH * 2.0f * t;
		// 裂け目全体を少し傾けて、左右対称の形にしない
		const float lean = (0.5f - t) * halfW * 0.35f;
		left[i] = { center.x + lean - halfW * swell * (1.0f + (Hash01(i, 11.0f) - 0.5f) * 2.0f * kTearJag), y };
		right[i] = { center.x + lean + halfW * swell * (1.0f + (Hash01(i, 12.0f) - 0.5f) * 2.0f * kTearJag), y };
	}
	for (int i = 0; i < kTearSteps; ++i)
	{
		const Vector2 glowLeft[] = { left[i], left[i + 1], { center.x, left[i + 1].y }, { center.x, left[i].y } };
		shapes.Glow(glowLeft, 4, Faded(kViolet, 0.16f), 110.0f * zoom);
		// 開くにつれて中が抜けて、向こうが見える
		const Vector2 fill[] = { left[i], right[i], right[i + 1], left[i + 1] };
		shapes.Polygon(fill, 4, Faded(kBeyond, 1.0f - burst));
	}
	DrawBeyond(center, halfW, halfH, 1.0f - burst);
	// 縁。色のずれた線を重ねて、壊れた映像に見せる
	const auto edge = [&](float shift, float width, const Vector4& color)
	{
		for (int i = 0; i < kTearSteps; ++i)
		{
			shapes.Line({ left[i].x + shift, left[i].y }, { left[i + 1].x + shift, left[i + 1].y }, width, color);
			shapes.Line({ right[i].x + shift, right[i].y }, { right[i + 1].x + shift, right[i + 1].y }, width, color);
		}
	};
	edge(0.0f, 30.0f * zoom, Faded(kCyan, 0.22f));
	edge(-kTearShift * zoom, 5.0f * zoom, kCyan);
	edge(kTearShift * zoom, 5.0f * zoom, kViolet);
	edge(0.0f, 7.0f * zoom, kWhite);
	// 縁から走るひび
	for (int i = 1; i < kTearSteps; i += 2)
	{
		for (int side = 0; side < 2; ++side)
		{
			const Vector2 from = side == 0 ? left[i] : right[i];
			const float sign = side == 0 ? -1.0f : 1.0f;
			const Vector2 knee = { from.x + sign * (30.0f + 90.0f * Hash01(i * 2 + side, 13.0f)) * zoom, from.y + (Hash01(i * 2 + side, 14.0f) - 0.5f) * 90.0f * zoom };
			shapes.Line(from, knee, 3.0f * zoom, Faded(kWhite, 0.8f));
			shapes.Line(knee, { knee.x + sign * 60.0f * zoom, knee.y + (Hash01(i * 2 + side, 15.0f) - 0.5f) * 120.0f * zoom }, 1.6f * zoom, Faded(kCyan, 0.7f));
		}
	}
	// 新しい場面の準備中は、まだ開き始めていない（age_ が 0）ので出したままにする
	if ((state_ != State::Arriving || age_ <= 0.0f) && cover >= 1.0f)
	{
		canvas_.Text("ゆがみを通り抜け中……", width - kNoteMargin, height - kNoteMargin - kNoteFontSize, kNoteFontSize, kNoteInk, KCE::TextAlign::Right);
	}
	canvas_.SetAlpha(1.0f);
}
