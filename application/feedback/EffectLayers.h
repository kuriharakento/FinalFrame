#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <d3d12.h>
#include <memory>
#include <wrl.h>

#include "graphics/pipeline/IRenderPass.h"
#include "math/MatrixFunc.h"
#include "math/Vector2.h"
#include "math/Vector3.h"

namespace KCE
{
class DirectXCommon;
class RenderTexture;
} // namespace KCE

/**
 * @brief 役割の違う層（芯・斬り口・破片・もや・床の跡・空気のゆがみ）を、時間をずらして重ねる演出。
 *
 * - 芯・斬り口・ゆがみは実時間、破片・もやは敵の時計で進む。ヒットストップが明けた瞬間に、はじけて見える
 * - 毎フレームの確保はしない。枠が足りなければ、いちばん古いものを使い回す
 * - メインスレッドからだけ使う
 */
class EffectLayers
{
public:
	// 剣の弧を割る数
	static constexpr size_t kArcSteps = 40;

	/** @brief 剣の弧。[0] が古い側、[kArcSteps] が今の剣 */
	struct Arc
	{
		std::array<KCE::Vector3, kArcSteps + 1> inner{};
		std::array<KCE::Vector3, kArcSteps + 1> outer{};
		// 0 で濃い、1 で消えきる
		float dissolve = 0.0f;
		// 0 が軽い段、1 が締め
		float weight = 0.0f;
	};

	// 重なった時の強さの順。後ろほど強い。予告 < 当たり・撃破 < 成功 < 反撃 < 必殺技
	enum class Tier : int
	{
		Warning = 0,
		Hit,
		Success,
		Counter,
		Final,
	};

	static EffectLayers& GetInstance();

	/**
	 * @brief 強い演出が出ている場所を sec 秒（実時間）だけ覚える。その中の弱い演出は薄くする。
	 *
	 * 重なりの決まりはここと GetStrength だけ。同じ段どうしと、単独で出た時は弱めない。
	 * 下の段はまわりを埋める層を薄くし、芯まで薄くするのは敵の攻撃（予告）だけ。
	 */
	void Hold(const KCE::Vector3& center, float radius, Tier tier, float sec);
	/**
	 * @brief その場所に、この段の演出を出す時の濃さ（1 がそのまま）。
	 * @param filler もや・破片・床の跡のような、まわりを埋める層なら true。芯より大きく引く
	 */
	float GetStrength(const KCE::Vector3& position, Tier tier, bool filler) const;

	/**
	 * @brief 自機の周りを空ける。回避してから反撃が終わるまで、毎フレーム呼ぶ。
	 * @param feet 自機の足元
	 * @param amount 0 で空けない、1 でいちばん空ける
	 */
	void SetClear(const KCE::Vector3& feet, float amount) { clearFeet_ = feet; clearAmount_ = amount; }

	/** @brief 空けている所にある破片や煙に掛ける濃さ */
	float GetClear(const KCE::Vector3& position) const;

	/** @brief 層を重ねた演出を使うか。切ると前の演出に戻る（ImGui で見比べる用） */
	bool IsEnabled() const { return enabled_; }
	void SetEnabled(bool enabled);

	/**
	 * @brief 斬りが当たった瞬間。
	 * @param position 当たった点
	 * @param push 押した向き（水平）
	 * @param slash 刃が通った向き
	 * @param weight 0 が軽い段、1 が締め
	 * @param scale 相手の体に合わせた大きさ（雑魚を 1 とする）
	 */
	void PlayHit(const KCE::Vector3& position, const KCE::Vector3& push, const KCE::Vector3& slash, float weight, float scale = 1.0f);
	/** @brief 倒れる直前の溜め。粒が体へ吸い込まれる */
	void PlayGather(const KCE::Vector3& position, const KCE::Vector3& color);
	/** @brief 体がはじける。color は敵の体の色、scale は体の大きさ（雑魚を 1 とする） */
	void PlayDeath(const KCE::Vector3& position, const KCE::Vector3& color, float scale = 1.0f);
	/** @brief 敵の重い一撃が床を割る。土ぼこりは radius（m）で止まるので、判定より広く見えない */
	void PlaySlam(const KCE::Vector3& center, float radius, const KCE::Vector3& color);
	/** @brief 床に残る細長い傷。direction は水平、length は端から端（m） */
	void PlayScar(const KCE::Vector3& center, const KCE::Vector3& direction, float length, const KCE::Vector3& color);
	/** @brief 床をこすって上がる土ぼこり。direction は進む向き */
	void PlaySkid(const KCE::Vector3& position, const KCE::Vector3& direction, float halfWidth, int count);
	/** @brief 自機の抜刀突進。通り道に跡が走る。sec は走りきるまで */
	void PlayDash(const KCE::Vector3& origin, const KCE::Vector3& direction, float distance, float sec);
	/** @brief 必殺技の一太刀が当たった瞬間。床が裂けて、もやが噴き出す */
	void PlayUltimate(const KCE::Vector3& target, const KCE::Vector3& forward);
	/** @brief 合体攻撃が交差した瞬間。色はお供の白と若草 */
	void PlayUnion(const KCE::Vector3& center, const KCE::Vector3& forward);
	/** @brief 完璧に弾いた瞬間の圧と、金の余韻。size は 1 が全部見せる時 */
	void PlayParry(const KCE::Vector3& contact, const KCE::Vector3& feet, float size);
	/** @brief ジャスト回避で抜けた跡。toward は敵への向き（水平） */
	void PlayDodge(const KCE::Vector3& from, const KCE::Vector3& toward);
	/** @brief 今のフレームの剣の弧。描くとき毎フレーム渡す */
	void SetArc(const Arc& arc);

	/** @brief 倒れてからはじけるまでの秒。使わない間は元の秒のまま */
	float GetDeathSec(float original) const;

	/** @brief 1フレーム進める。毎フレーム1回 */
	void Update(float realDt, float enemyDt);
	/** @brief 全部消す */
	void Clear();

private:
	friend class EffectLayersPass;
	EffectLayers() = default;

	// EffectLayers.PS.hlsl の種類と同じ番号
	enum class Kind : int
	{
		Shock = 0,
		Ground,
		Smoke,
		Shard,
		Arc,
		Cut,
		Flash,
		Mote,
	};
	struct Item
	{
		Kind kind = Kind::Mote;
		KCE::Vector3 position{};
		KCE::Vector3 velocity{};
		// 斬り口の向き、破片と床の跡の回る軸
		KCE::Vector3 axis{};
		KCE::Vector3 color{};
		// 始めと終わりの大きさ（半径。m）
		float sizeFrom = 0.0f;
		float sizeTo = 0.0f;
		// 細さ（短い側 / 長い側）
		float ratio = 1.0f;
		float spin = 0.0f;
		float gravity = 0.0f;
		float drag = 0.0f;
		// 体に埋もれないよう、カメラ側へずらす距離（m）
		float lift = 0.0f;
		float seed = 0.0f;
		// 負の間はまだ出さない
		float age = 0.0f;
		float life = 0.0f;
		bool active = false;
		Tier tier = Tier::Hit;
		// 床の跡が上限を超えて、早く消している間の秒。負なら消し始めていない
		float quit = -1.0f;
		// 重なって引いた濃さ。一度引いたら戻さない（後から急に濃くならないように）
		float dim = 1.0f;
	};
	static constexpr size_t kMaxItems = 760;

	/** @brief 強い演出が出ている場所 */
	struct Focus
	{
		KCE::Vector3 center{};
		float radius = 0.0f;
		Tier tier = Tier::Warning;
		// 残りの秒。0 以下は空き
		float left = 0.0f;
	};
	static constexpr size_t kMaxFocuses = 6;

	/** @brief 床の跡を上限までにする。超えた分と、新しい跡に埋もれる古い跡を早く消す */
	void LimitGround(const Item& latest);
	/** @brief 重なりを引いた、今の濃さ */
	float GetItemStrength(const Item& item) const;

	/** @brief 空いている枠に入れる。無ければ、いちばん古いもの */
	Item& Add(const Item& item);
	void AddShock(const KCE::Vector3& position, const KCE::Vector3& color, float sizeTo, float life);
	void AddGround(const KCE::Vector3& position, const KCE::Vector3& axis, const KCE::Vector3& color, float size, float ratio, float life);
	/** @brief 外へ広がる土ぼこりの輪。reach（m）あたりで止まる */
	void AddDustRing(const KCE::Vector3& center, float reach, int count, const KCE::Vector3& color);
	/** @brief 上へ噴き出すもや */
	void AddPlume(const KCE::Vector3& position, float radius, float speed, float size, int count, const KCE::Vector3& color, const KCE::Vector3& accent);
	/** @brief 砕けて飛ぶ破片。push は全部に足す速さ */
	void AddDebris(const KCE::Vector3& position, float radius, float speed, float size, int count, const KCE::Vector3& color, const KCE::Vector3& push);
	/** @brief ゆっくり空へ昇る粒 */
	void AddRising(const KCE::Vector3& position, float radius, int count, const KCE::Vector3& color, const KCE::Vector3& accent);
	float Random(float low, float high);
	KCE::Vector3 RandomDirection();

	std::array<Item, kMaxItems> items_{};
	Arc arc_{};
	bool hasArc_ = false;
	std::array<Focus, kMaxFocuses> focuses_{};
	// 今から足す粒の段
	Tier tier_ = Tier::Hit;
	// 反撃の直後の当たりは、反撃の強さで出す（残り秒）
	float counterHit_ = 0.0f;
	KCE::Vector3 clearFeet_{};
	float clearAmount_ = 0.0f;
	unsigned int seed_ = 1;
	bool enabled_ = true;
};

/**
 * @brief EffectLayers を描くパス。被写界深度のあと、ブルームの前に差し込む。
 *
 * - 奥行きを読んで、体や床に触れる所をぼかす
 * - 所有は RenderPipeline。MyGame の初期化で1回だけ差し込む
 */
class EffectLayersPass : public KCE::IRenderPass
{
public:
	const char* GetName() const override { return "EffectLayers"; }
	bool ShouldExecute(const KCE::RenderPassContext& ctx) const override;
	void Execute(const KCE::RenderPassContext& ctx) override;
	~EffectLayersPass() override;

private:
	/** @brief EffectLayers.VS.hlsl の入力と同じ並び */
	struct Vertex
	{
		KCE::Vector3 position;
		KCE::Vector2 uv;
		KCE::Vector3 color;
		// 種類・進み（0〜1）・ばらつきの種・種類ごとの値
		float data[4];
		// 重なりで薄くする濃さ（1 がそのまま）
		float fade = 1.0f;
	};
	static constexpr size_t kMaxVertices = 16384;

	/** @brief シェーダーとバッファを作る。最初の1回だけ */
	bool Create(const KCE::RenderPassContext& ctx);
	void BuildVertices(const EffectLayers& layers, const KCE::Matrix4x4& cameraWorld);
	void PushArc(const EffectLayers::Arc& arc);
	void PushShard(const EffectLayers::Item& item, const KCE::Vector3& camera);
	/** @brief 中心と2本の半径で四角を積む */
	void PushQuad(const EffectLayers::Item& item, const KCE::Vector3& center, const KCE::Vector3& right, const KCE::Vector3& up, float extra);
	/** @brief 大きさもシェーダーへ渡す四角。模様の細かさや輪の太さを、大きさに合わせる物に使う */
	void PushSized(const EffectLayers::Item& item, float size, const KCE::Vector3& right, const KCE::Vector3& up, float extra);
	void PushTriangle(const Vertex& a, const Vertex& b, const Vertex& c);

	// 所有しない（Framework が持つ。パイプラインより長く生きる）
	KCE::DirectXCommon* dxCommon_ = nullptr;
	std::unique_ptr<KCE::RenderTexture> frame_;
	uint32_t width_ = 0;
	uint32_t height_ = 0;
	Microsoft::WRL::ComPtr<ID3D12RootSignature> rootSignature_;
	Microsoft::WRL::ComPtr<ID3D12PipelineState> pipeline_;
	// GPU は毎フレーム待ってから次へ進むので、1つずつを使い回せる
	Microsoft::WRL::ComPtr<ID3D12Resource> vertexBuffer_;
	Microsoft::WRL::ComPtr<ID3D12Resource> constantBuffer_;
	// どちらも Map したままの中身。元のバッファと同じだけ生きる
	Vertex* vertices_ = nullptr;
	void* mappedConstants_ = nullptr;
	size_t vertexCount_ = 0;
	// 今積んでいる粒の濃さ
	float fade_ = 1.0f;
	bool created_ = false;
};
