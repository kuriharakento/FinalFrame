#include "ParryLookTrial.h"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "feedback/SuccessFeedback.h"
#include "input/Input.h"
#include "ui/HudCanvas.h"
#include "ui/UiTheme.h"

// PARRY_LOOK_TRIAL パリィの見た目の試作。切り替え・数値・案だけの形を、ここにまとめる
namespace
{
using KCE::Vector3;

constexpr char kTuningPath[] = "json/arena/parry_look_trial.json";
constexpr int kLookCyber = 1;
constexpr int kLookMagic = 2;
constexpr int kLookCount = 3;
constexpr const char* kLookLabels[kLookCount] = { "F6  演出：今", "F6  演出：案A", "F6  演出：案B" };
constexpr const char* kPracticeLabels[] = { "F7  相手：雑魚", "F7  相手：突進する敵", "F7  相手：ボスの突進", "F7  相手：ボスの連続攻撃" };
constexpr float kLabelX = 36.0f;
constexpr float kLabelY = 30.0f;
constexpr float kLabelPitch = 38.0f;
constexpr float kLabelSize = 26.0f;
constexpr float kLabelWidth = 330.0f;
constexpr float kLabelPad = 12.0f;
constexpr KCE::Vector4 kLabelBack = { 0.01f, 0.01f, 0.03f, 0.62f };

constexpr float kTwoPi = std::numbers::pi_v<float> * 2.0f;
constexpr float kEpsilon = 1e-4f;
// 床を割ってよい範囲（中心からの m）。歩ける範囲は 22.5、燭台は 24.5
constexpr float kStageLimit = 23.6f;
// 種を小さい範囲で回す。大きいとシェーダーの乱数が荒れる
constexpr float kSeedStep = 1.37f;
constexpr float kSeedWrap = 61.0f;

// surface.x。ParrySlabs.PS.hlsl と合わせる
constexpr float kKindTop = 0.0f;
constexpr float kKindPit = 2.0f;
constexpr float kKindTileSide = 5.0f;
constexpr float kKindData = 6.0f;
constexpr float kKindCrystal = 7.0f;

// 床の板。大きい升（m）と、2つか4つに割る割合、すき間と厚み（m）
constexpr float kCell = 2.7f;
constexpr float kSplitHalf = 0.3f;
constexpr float kSplitQuarter = 0.62f;
constexpr float kGap = 0.03f;
constexpr float kThickness = 0.62f;
// 自機の足元に残す床の半径（m）
constexpr float kFootRadius = 1.45f;
// 外へ伝わる速さ（秒/m）・上がる秒・行き過ぎ
constexpr float kWaveSecPerMeter = 0.018f;
constexpr float kRiseSec = 0.12f;
constexpr float kOvershoot = 2.1f;
constexpr float kLiftMin = 0.25f;
constexpr float kTilt = 0.2f;
constexpr float kPushOut = 0.3f;
constexpr float kRestLift = 0.035f;
constexpr float kPitLift = 0.025f;
constexpr float kPitOutSec = 0.22f;
// カメラの前と、敵が飛んでいく道は低くする
constexpr float kCameraDotIn = 0.35f;
constexpr float kCameraDotOut = 0.9f;
constexpr float kCameraLift = 0.4f;
constexpr float kLaneDotIn = 0.8f;
constexpr float kLaneDotOut = 0.97f;
constexpr float kLaneLift = 0.3f;

// データ片。出る広さ・飛ぶ速さ（m/秒）・減速・大きさ（m）・秒
constexpr float kDataSpread = 0.7f;
constexpr float kDataSpeedMin = 9.0f;
constexpr float kDataSpeedMax = 38.0f;
constexpr float kDataDrag = 3.6f;
constexpr float kDataGravity = 3.4f;
constexpr float kDataSizeMin = 0.045f;
constexpr float kDataSizeMax = 0.24f;
constexpr float kDataThin = 0.16f;
constexpr float kDataLifeMin = 0.45f;
constexpr float kDataLifeMax = 0.95f;
constexpr float kDataSpin = 9.0f;
constexpr int kCyanEvery = 9;

// 結晶。宙へ飛ぶ物と、床から生える物
constexpr float kCrystalSpeedMin = 7.0f;
constexpr float kCrystalSpeedMax = 26.0f;
constexpr float kCrystalSizeMin = 0.05f;
constexpr float kCrystalSizeMax = 0.19f;
constexpr float kCrystalLong = 2.6f;
constexpr int kCrystalSides = 4;
constexpr int kSpikes = 18;
constexpr float kSpikeRadiusMin = 3.4f;
constexpr float kSpikeRadiusMax = 6.4f;
constexpr float kSpikeHeightMin = 0.9f;
constexpr float kSpikeHeightMax = 2.6f;
constexpr float kSpikeWidth = 0.17f;
constexpr float kSpikeLean = 0.5f;

float Smooth(float t)
{
	const float x = std::clamp(t, 0.0f, 1.0f);
	return x * x * (3.0f - 2.0f * x);
}

float Lerp(float a, float b, float t)
{
	return a + (b - a) * t;
}

/** @brief 番号から決まる 0〜1 のばらつき。毎フレーム同じ値になる */
float Hash01(unsigned int seed, unsigned int index, unsigned int salt)
{
	unsigned int n = seed * 374761393u + index * 668265263u + salt * 2246822519u;
	n = (n ^ (n >> 13)) * 1274126177u;
	n ^= n >> 16;
	return static_cast<float>(n & 0xFFFFu) / 65535.0f;
}

/** @brief 0 → 行き過ぎて → 1 */
float EaseOutBack(float t)
{
	const float x = std::clamp(t, 0.0f, 1.0f) - 1.0f;
	return 1.0f + (kOvershoot + 1.0f) * x * x * x + kOvershoot * x * x;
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

/** @brief 弾いた向き。敵がいない練習用の呼び出しでは決まった向き */
Vector3 Forward(const Vector3& direction)
{
	const Vector3 flat = { direction.x, 0.0f, direction.z };
	return Dot(flat, flat) > kEpsilon ? Unit(flat) : Vector3{ 0.0f, 0.0f, 1.0f };
}
} // namespace

ParryLookTrialTuning::ParryLookTrialTuning()
{
	Register("chainSize", &chainSize);
	Register("earlySize", &earlySize);
	Register("outlineSec", &outlineSec);
	Register("bodyGlow", &bodyGlow);
	Register("traceReach", &traceReach);
	Register("traceSec", &traceSec);
	Register("tileLift", &tileLift);
	Register("dataPieces", &dataPieces);
	Register("circleRadius", &circleRadius);
	Register("circleSec", &circleSec);
	Register("slabLift", &slabLift);
	Register("crystals", &crystals);
	Register("chunks", &chunks);
}

ParryLookTrial::ParryLookTrial()
{
	tuning_.Load(kTuningPath);
}

ParryLookTrial& ParryLookTrial::GetInstance()
{
	static ParryLookTrial instance;
	return instance;
}

bool ParrySlabs::IsOnStage(const Vector3& position)
{
	return std::abs(position.x) < kStageLimit && std::abs(position.z) < kStageLimit;
}

void ParryLookTrial::Update()
{
	if (KCE::Input::GetInstance()->TriggerKey(DIK_F6))
	{
		look_ = (look_ + 1) % kLookCount;
	}
}

bool ParryLookTrial::UpdatePractice()
{
	if (!KCE::Input::GetInstance()->TriggerKey(DIK_F7))
	{
		return false;
	}
	practice_ = static_cast<Practice>((static_cast<int>(practice_) + 1) % static_cast<int>(Practice::Count));
	return true;
}

void ParryLookTrial::Start(bool perfect, bool finale, const Vector3& contact, const Vector3& direction, const Vector3& feet)
{
	playing_ = look_;
	perfect_ = perfect;
	finale_ = perfect && finale;
	piecesPending_ = playing_ != 0 && !finale_;
	contact_ = contact;
	direction_ = direction;
	feet_ = feet;
	seed_ = std::fmod(seed_ + kSeedStep, kSeedWrap);
}

void ParryLookTrial::ApplyShape(ParrySlabs::Shape& shape) const
{
	if (playing_ == 0)
	{
		return;
	}
	const float size = finale_ ? 1.0f : perfect_ ? tuning_.chainSize : tuning_.earlySize;
	shape.look = playing_;
	shape.plates = finale_;
	shape.size = size;
	shape.burst = contact_;
	shape.lift = playing_ == kLookCyber ? tuning_.tileLift : tuning_.slabLift;
	// 小さいパリィは、数も減らす
	shape.pieces = static_cast<int>(static_cast<float>(playing_ == kLookCyber ? tuning_.dataPieces : tuning_.crystals) * size);
	shape.chunks = finale_ ? tuning_.chunks : 0;
}

void ParryLookTrial::Apply(float age, bool cracked, const SuccessFeedbackTuning& tuning, SuccessLook::Look& look)
{
	if (playing_ == 0)
	{
		return;
	}
	const float inkEnd = finale_ ? tuning.inkSec + tuning.inkGoldSec : 0.0f;
	const float size = finale_ ? 1.0f : perfect_ ? tuning_.chainSize : tuning_.earlySize;
	const float longest = inkEnd + (std::max)({ tuning_.traceSec, tuning_.circleSec, tuning_.outlineSec });
	// 今の演出の影絵・稲妻・筋・亀裂は出さない。暗転と寄りはそのまま使う
	look.ink = 0.0f;
	look.blast = 0.0f;
	look.rays = 0.0f;
	look.bolt = 0.0f;
	look.burstFlash = 0.0f;
	look.crackFree = 0.0f;
	look.crackBody = 0.0f;
	if (piecesPending_ && age < longest)
	{
		piecesPending_ = false;
		ParrySlabs::Shape shape;
		ApplyShape(shape);
		ParrySlabs::GetInstance().Play(feet_, direction_, shape);
	}
	if (age >= longest && !cracked)
	{
		return;
	}
	SuccessLook::Trial& trial = look.trial;
	trial.look = playing_;
	trial.age = age - inkEnd;
	trial.lead = inkEnd;
	trial.size = size;
	trial.early = !perfect_;
	trial.seed = seed_;
	trial.outline = perfect_ ? 1.0f - Smooth(trial.age / (std::max)(tuning_.outlineSec * size, kEpsilon)) : 0.0f;
	trial.body = cracked ? tuning_.bodyGlow : 0.0f;
	trial.reach = (playing_ == kLookCyber ? tuning_.traceReach : tuning_.circleRadius) * size;
	trial.sec = (playing_ == kLookCyber ? tuning_.traceSec : tuning_.circleSec) * (0.4f + 0.6f * size);
	look.burst = contact_;
}

void ParryLookTrial::DrawLabel(HudCanvas& canvas) const
{
	const int lines = practicing_ ? 2 : 1;
	canvas.Rect(kLabelX - kLabelPad, kLabelY - kLabelPad * 0.5f, kLabelWidth, kLabelPitch * static_cast<float>(lines) + kLabelPad * 0.5f, kLabelBack);
	canvas.Text(kLookLabels[look_], kLabelX, kLabelY, kLabelSize, UiTheme::kBone);
	if (practicing_)
	{
		canvas.Text(kPracticeLabels[static_cast<int>(practice_)], kLabelX, kLabelY + kLabelPitch, kLabelSize, UiTheme::kBoneDim);
	}
}

// ------------------------------------------------------------
// 案だけの形。ParrySlabPass の頂点に積む
// ------------------------------------------------------------
void ParrySlabPass::BuildTrial(const ParrySlabs& slabs, const Vector3& camera)
{
	if (slabs.shape_.look == kLookCyber)
	{
		if (slabs.shape_.plates)
		{
			PushTrialTiles(slabs, camera);
			PushChunks(slabs);
		}
		PushTrialData(slabs);
		return;
	}
	if (slabs.shape_.plates)
	{
		PushPit(slabs);
		PushSlabs(slabs, camera);
		PushChunks(slabs);
	}
	PushTrialCrystals(slabs, camera);
}

void ParrySlabPass::PushTrialTiles(const ParrySlabs& slabs, const Vector3& camera)
{
	const ParrySlabs::Shape& shape = slabs.shape_;
	const Vector3 forward = Forward(slabs.direction_);
	const Vector3 right = { forward.z, 0.0f, -forward.x };
	const Vector3 above = { 0.0f, 1.0f, 0.0f };
	const Vector3 toCamera = Forward(camera - slabs.feet_);
	const float end = shape.radius * kWaveSecPerMeter + kRiseSec + shape.holdSec + shape.fallSec;
	const float pitAlpha = 1.0f - Smooth((slabs.age_ - (end - kPitOutSec)) / kPitOutSec);
	unsigned int number = 0;

	// 1枚。x0〜x1、z0〜z1 は、弾いた向きを奥にした升目の座標（m）
	const auto tile = [&](float x0, float z0, float x1, float z1)
	{
		const unsigned int id = number++;
		const auto random = [&](unsigned int salt) { return Hash01(slabs.seed_, id, salt); };
		const float cx = (x0 + x1) * 0.5f;
		const float cz = (z0 + z1) * 0.5f;
		const float away = std::sqrt(cx * cx + cz * cz);
		const float nearX = std::clamp(0.0f, x0, x1);
		const float nearZ = std::clamp(0.0f, z0, z1);
		if (away > shape.radius || nearX * nearX + nearZ * nearZ < kFootRadius * kFootRadius)
		{
			return;
		}
		const auto floorAt = [&](float x, float z) { return slabs.feet_ + right * x + forward * z; };
		for (const Vector3& corner : { floorAt(x0, z0), floorAt(x1, z0), floorAt(x0, z1), floorAt(x1, z1) })
		{
			// 燭台や柱のある外側までは割らない
			if (!ParrySlabs::IsOnStage(corner))
			{
				return;
			}
		}
		const float t = slabs.age_ - away * kWaveSecPerMeter;
		const float fall = std::clamp((t - kRiseSec - shape.holdSec) / (std::max)(shape.fallSec, kEpsilon), 0.0f, 1.0f);
		const float up = t <= 0.0f ? 0.0f : EaseOutBack(t / kRiseSec) * (1.0f - fall * fall);
		if (up <= 0.0f)
		{
			return;
		}
		const Vector3 radial = Forward(right * cx + forward * cz);
		const float cameraSide = Smooth((Dot(radial, toCamera) - kCameraDotIn) / (kCameraDotOut - kCameraDotIn));
		const float lane = Smooth((Dot(radial, forward) - kLaneDotIn) / (kLaneDotOut - kLaneDotIn));
		const float calm = (std::min)(1.0f - (1.0f - kCameraLift) * cameraSide, 1.0f - (1.0f - kLaneLift) * lane);
		// 外ほど高く。隣どうしの段差をはっきり付ける
		const float outer = 0.35f + 0.65f * Smooth(away / (shape.radius * 0.7f));
		const float height = shape.lift * outer * (kLiftMin + (1.0f - kLiftMin) * random(1)) * calm * up;
		const float tiltOut = kTilt * random(2) * calm * up;
		const float tiltSide = kTilt * (random(3) * 2.0f - 1.0f) * calm * up;
		const Vector3 tangent = { -radial.z, 0.0f, radial.x };
		const Vector3 pivot = floorAt(cx, cz);
		const Vector3 shift = radial * (kPushOut * calm * up) + above * (kRestLift + height);
		const auto turn = [&](const Vector3& v) { return Rotate(Rotate(v, tangent, -tiltOut), radial, tiltSide); };
		const float glow = shape.glow * (std::min)(up, 1.0f);

		// 板が抜けた穴の底。回路が見える
		const auto pit = [&](float x, float z)
		{
			const Vector3 p = floorAt(x, z) + above * kPitLift;
			return Vertex{ p, p, above, { kKindPit, 0.0f, shape.glow, pitAlpha * (std::min)(up * 4.0f, 1.0f) } };
		};
		PushQuad(pit(x0, z0), pit(x1, z0), pit(x1, z1), pit(x0, z1));

		const float sx[2] = { x0 + kGap, x1 - kGap };
		const float sz[2] = { z0 + kGap, z1 - kGap };
		const auto top = [&](int i, int k)
		{
			const Vector3 rest = floorAt(sx[i], sz[k]);
			return Vertex{ pivot + turn(rest - pivot) + shift, rest, turn(above), { kKindTop, 0.0f, glow, 1.0f } };
		};
		PushQuad(top(0, 0), top(1, 0), top(1, 1), top(0, 1));
		// 側面。rest には、縁に沿った長さと深さ（m）と板の番号を入れる
		const auto side = [&](int i0, int k0, int i1, int k1, const Vector3& normal)
		{
			const float length = i0 != i1 ? sx[1] - sx[0] : sz[1] - sz[0];
			const auto at = [&](int i, int k, float along, float depth)
			{
				const Vector3 local = floorAt(sx[i], sz[k]) - pivot - above * depth;
				return Vertex{ pivot + turn(local) + shift, { along, depth, static_cast<float>(id) }, turn(normal), { kKindTileSide, depth / kThickness, glow, 1.0f } };
			};
			PushQuad(at(i0, k0, 0.0f, 0.0f), at(i0, k0, 0.0f, kThickness), at(i1, k1, length, kThickness), at(i1, k1, length, 0.0f));
		};
		side(0, 0, 1, 0, forward * -1.0f);
		side(0, 1, 1, 1, forward);
		side(0, 0, 0, 1, right * -1.0f);
		side(1, 0, 1, 1, right);
	};

	const int reach = static_cast<int>(std::ceil(shape.radius / kCell));
	for (int ix = -reach; ix <= reach; ++ix)
	{
		for (int iz = -reach; iz <= reach; ++iz)
		{
			const float x0 = (static_cast<float>(ix) - 0.5f) * kCell;
			const float z0 = (static_cast<float>(iz) - 0.5f) * kCell;
			const float x1 = x0 + kCell;
			const float z1 = z0 + kCell;
			const float split = Hash01(slabs.seed_, static_cast<unsigned int>((ix + reach) * 64 + iz + reach), 40);
			const float mx = Lerp(x0, x1, split < kSplitHalf ? 0.62f : 0.5f);
			const float mz = (z0 + z1) * 0.5f;
			if (split < kSplitHalf)
			{
				tile(x0, z0, mx, z1);
				tile(mx, z0, x1, z1);
			}
			else if (split < kSplitQuarter)
			{
				tile(x0, z0, mx, mz);
				tile(mx, z0, x1, mz);
				tile(x0, mz, mx, z1);
				tile(mx, mz, x1, z1);
			}
			else
			{
				tile(x0, z0, x1, z1);
			}
		}
	}
}

void ParrySlabPass::PushTrialData(const ParrySlabs& slabs)
{
	const ParrySlabs::Shape& shape = slabs.shape_;
	const Vector3 forward = Forward(slabs.direction_);
	const Vector3 right = { forward.z, 0.0f, -forward.x };
	for (int i = 0; i < shape.pieces; ++i)
	{
		const auto random = [&](unsigned int salt) { return Hash01(slabs.seed_, static_cast<unsigned int>(i) + 900u, salt); };
		const float life = Lerp(kDataLifeMin, kDataLifeMax, random(1)) * (0.5f + 0.5f * shape.size);
		if (slabs.age_ >= life)
		{
			continue;
		}
		const float t = slabs.age_;
		// 敵の側へ、扇の形に吹き飛ばす
		const float across = random(2) * 2.0f - 1.0f;
		const float rise = random(3) * 1.5f - 0.35f;
		const Vector3 way = Unit(forward + right * (across * 0.95f) + Vector3{ 0.0f, rise * 0.62f, 0.0f });
		const float speed = Lerp(kDataSpeedMin, kDataSpeedMax, random(4) * random(4)) * (0.45f + 0.55f * shape.size);
		const Vector3 start = shape.burst + (right * across + Vector3{ 0.0f, rise, 0.0f }) * (kDataSpread * shape.size);
		Vector3 center = start + way * (speed * (1.0f - std::exp(-kDataDrag * t)) / kDataDrag);
		center.y = (std::max)(center.y - kDataGravity * t * t, kRestLift);
		const float remain = 1.0f - std::pow(t / life, 3.0f);
		const float size = Lerp(kDataSizeMin, kDataSizeMax, random(5) * random(5)) * remain * (0.6f + 0.4f * shape.size);
		const Vector3 axis = Unit({ random(6) - 0.5f, random(7) - 0.5f, random(8) - 0.5f });
		const float spin = kDataSpin * (random(9) - 0.5f) * t + random(10) * kTwoPi;
		const Vector3 axes[3] = { Rotate({ 1.0f, 0.0f, 0.0f }, axis, spin), Rotate({ 0.0f, 1.0f, 0.0f }, axis, spin), Rotate({ 0.0f, 0.0f, 1.0f }, axis, spin) };
		const float half[3] = { size, size, size * kDataThin };
		const float cyan = i % kCyanEvery == 0 ? 1.0f : 0.0f;
		for (size_t face = 0; face < 6; ++face)
		{
			const float sign = face < 3 ? 1.0f : -1.0f;
			const size_t n = face % 3;
			const Vector3 u = axes[(n + 1) % 3] * half[(n + 1) % 3];
			const Vector3 v = axes[(n + 2) % 3] * half[(n + 2) % 3];
			const auto at = [&](float a, float b)
			{
				return Vertex{ center + axes[n] * (half[n] * sign) + u * a + v * b, { a, b, n == 2 ? 1.0f : 0.0f }, axes[n] * sign, { kKindData, cyan, shape.glow, remain } };
			};
			PushQuad(at(-1.0f, -1.0f), at(1.0f, -1.0f), at(1.0f, 1.0f), at(-1.0f, 1.0f));
		}
	}
}

void ParrySlabPass::PushTrialCrystals(const ParrySlabs& slabs, const Vector3& camera)
{
	const ParrySlabs::Shape& shape = slabs.shape_;
	// 両端のとがった四角柱。waist は、根元から見た太い所の割合
	const auto crystal = [&](const Vector3& root, const Vector3& along, float length, float width, float waist, float turn, float cyan, float glow)
	{
		const Vector3 side = Unit(Cross(along, std::abs(along.y) < 0.9f ? Vector3{ 0.0f, 1.0f, 0.0f } : Vector3{ 1.0f, 0.0f, 0.0f }));
		const Vector3 other = Cross(along, side);
		const Vector3 tip = root + along * length;
		const Vector3 middle = root + along * (length * waist);
		const auto corner = [&](int i)
		{
			const float angle = turn + kTwoPi * static_cast<float>(i) / static_cast<float>(kCrystalSides);
			return middle + (side * std::cos(angle) + other * std::sin(angle)) * width;
		};
		for (int i = 0; i < kCrystalSides; ++i)
		{
			const Vector3 a = corner(i);
			const Vector3 b = corner(i + 1);
			for (const Vector3& end : { tip, root })
			{
				Vector3 normal = Unit(Cross(b - a, end - a));
				normal = Dot(normal, a - middle) < 0.0f ? normal * -1.0f : normal;
				const auto at = [&](const Vector3& p, float x, float y) { return Vertex{ p, { x, y, 0.0f }, normal, { kKindCrystal, cyan, glow, 1.0f } }; };
				const Vertex point = at(end, 0.5f, 1.0f);
				PushQuad(at(a, 0.0f, 0.0f), at(b, 1.0f, 0.0f), point, point);
			}
		}
	};

	const float t = slabs.age_;
	const Vector3 forward = Forward(slabs.direction_);
	for (int i = 0; i < shape.pieces; ++i)
	{
		const auto random = [&](unsigned int salt) { return Hash01(slabs.seed_, static_cast<unsigned int>(i) + 1300u, salt); };
		const float life = Lerp(kDataLifeMin, kDataLifeMax, random(1)) * (0.5f + 0.5f * shape.size);
		if (t >= life)
		{
			continue;
		}
		// 花が開くように、全部の向きへ
		const float angle = kTwoPi * random(2);
		const Vector3 way = Unit({ std::cos(angle), Lerp(-0.1f, 1.1f, random(3)), std::sin(angle) });
		const float speed = Lerp(kCrystalSpeedMin, kCrystalSpeedMax, random(4) * random(4)) * (0.45f + 0.55f * shape.size);
		Vector3 center = shape.burst + way * (speed * (1.0f - std::exp(-kDataDrag * t)) / kDataDrag);
		center.y = (std::max)(center.y - kDataGravity * t * t, kRestLift);
		const float remain = 1.0f - std::pow(t / life, 3.0f);
		const float width = Lerp(kCrystalSizeMin, kCrystalSizeMax, random(5) * random(5)) * remain * (0.6f + 0.4f * shape.size);
		const Vector3 along = Rotate(way, Unit({ random(6) - 0.5f, random(7) - 0.5f, random(8) - 0.5f }), kDataSpin * (random(9) - 0.5f) * t);
		const float length = width * kCrystalLong * 2.0f;
		crystal(center - along * (length * 0.5f), along, length, width, 0.5f, random(10) * kTwoPi, i % kCyanEvery == 0 ? 1.0f : 0.0f, shape.glow);
	}
	if (!shape.plates)
	{
		return;
	}
	// 魔法陣の上に、結晶が一気に生える
	const Vector3 toCamera = Forward(camera - slabs.feet_);
	for (int i = 0; i < kSpikes; ++i)
	{
		const auto random = [&](unsigned int salt) { return Hash01(slabs.seed_, static_cast<unsigned int>(i) + 1700u, salt); };
		const float angle = kTwoPi * (static_cast<float>(i) + 0.7f * random(1)) / static_cast<float>(kSpikes);
		const Vector3 radial = { std::cos(angle), 0.0f, std::sin(angle) };
		const float radius = Lerp(kSpikeRadiusMin, kSpikeRadiusMax, random(2));
		const Vector3 root = slabs.feet_ + radial * radius;
		// 手前と、敵が飛んでいく道には生やさない
		if (Dot(radial, toCamera) > 0.55f || Dot(radial, forward) > 0.86f || !ParrySlabs::IsOnStage(root))
		{
			continue;
		}
		const float local = t - radius * kWaveSecPerMeter;
		const float fall = std::clamp((local - kRiseSec - shape.holdSec) / (std::max)(shape.fallSec, kEpsilon), 0.0f, 1.0f);
		const float grown = local <= 0.0f ? 0.0f : EaseOutBack(local / kRiseSec) * (1.0f - fall * fall);
		if (grown <= 0.0f)
		{
			continue;
		}
		const float height = Lerp(kSpikeHeightMin, kSpikeHeightMax, random(3));
		const Vector3 along = Unit(radial * (kSpikeLean * (0.5f + random(4))) + Vector3{ 0.0f, 1.0f, 0.0f });
		crystal(root, along, height * grown, kSpikeWidth * (0.6f + height * 0.3f) * (std::min)(grown, 1.0f), 0.62f, random(5) * kTwoPi, i % kCyanEvery == 4 ? 1.0f : 0.0f, shape.glow);
	}
}
