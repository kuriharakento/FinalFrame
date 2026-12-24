#pragma once
#include <array>
#include <memory>

#include "engine/gameobject/component/base/Component.h"
#include "engine/gameobject/component/base/IRenderableComponent.h"
#include "math/Vector3.h"
#include "math/Vector4.h"
#include "math/MatrixFunc.h"

namespace KCE
{
class GameObject;
class Object3d;
namespace GameObjectComponent
{
class SkinnedModelRendererComponent;
}
} // namespace KCE

/** @brief マフラーの揺れ方。PlayerModelTuning が JSON から読んで渡す */
struct PlayerScarfTuning
{
	// 下へ引く強さと、背中から離す強さ（m/s^2）
	float gravity = 7.0f;
	float backPush = 3.2f;
	// 空気の重さ（1/秒）。大きいほど、動いたときに後ろへ長くなびく
	float drag = 3.0f;
	// 勝手にゆらぐ強さ（m/s^2）
	float sway = 1.6f;
};

/**
 * @brief 骨に付いて動くパーツ1つ。描く物を持つだけで、位置は PlayerGear が決める。
 */
class PlayerGearPart : public KCE::GameObjectComponent::Component, public KCE::GameObjectComponent::IRenderableComponent
{
public:
	PlayerGearPart();
	~PlayerGearPart() override;

	/** @brief 描く物を用意する */
	void Awake() override;

	/**
	 * @brief モデルを決める。
	 * @param path models からの相対名（読み込み済みのもの）
	 * @param lit ライトを受けるか。光る部分は受けない
	 */
	void SetModel(const char* path, bool lit);
	void SetColor(const KCE::Vector4& color);
	void SetWorld(const KCE::Matrix4x4& world) { world_ = world; }

	KCE::IRenderable3d* GetRenderable3d() const override;
	void UpdateRenderTransform() override;
	bool GetCastShadow() const override { return castShadow_; }

private:
	std::unique_ptr<KCE::Object3d> object_;
	KCE::Matrix4x4 world_ = KCE::MakeIdentity4x4();
	bool castShadow_ = true;
};

/**
 * @brief 主人公に付ける自作パーツ（バイザー・装甲・マフラー）をまとめて動かす。
 *
 * - モデルは tools/blender/make_player_gear.py が作る。基本姿勢の位置で作ってあるので、骨の動きをそのまま掛ける
 * - 骨の行列は人型の UpdateRenderTransform で決まる。人型のコンポーネントより後に足すこと
 * - 自分では何も描かない。描くのは同じ GameObject に足した PlayerGearPart
 */
class PlayerGear : public KCE::GameObjectComponent::Component, public KCE::GameObjectComponent::IRenderableComponent
{
public:
	/**
	 * @brief パーツを作る。人型の GameObject に足した直後に1回呼ぶ。
	 * @param body 人型。所有しない（同じ GameObject が持つので、寿命は同じ）
	 * @return 付ける骨があれば true。仮の人型（player_dummy）には付かない
	 */
	bool Build(KCE::GameObjectComponent::SkinnedModelRendererComponent* body);

	void SetScarfTuning(const PlayerScarfTuning& tuning) { scarf_ = tuning; }
	/** @brief 次に位置を決めるとき、マフラーを背中に垂らし直す。画が切り替わって急に向きを変えたときに使う */
	void ResetScarf() { needsReset_ = true; }
	/** @brief 人型と同じ色を掛ける（被弾の光やパリィの色も一緒に出す） */
	void SetColor(const KCE::Vector4& color);

	/** @brief 揺れに使う時間をためる */
	void Update() override;

	KCE::IRenderable3d* GetRenderable3d() const override { return nullptr; }
	/** @brief 骨の行列が決まった後に、全部のパーツの位置を決める */
	void UpdateRenderTransform() override;
	bool GetCastShadow() const override { return false; }

private:
	static constexpr size_t kMaxRigidParts = 24;
	static constexpr size_t kTailCount = 2;
	static constexpr size_t kSegmentCount = 8;
	static constexpr size_t kPointCount = kSegmentCount + 1;

	struct RigidPart
	{
		// 所有は同じ GameObject。寿命は同じ
		PlayerGearPart* part = nullptr;
		int boneIndex = 0;
		bool glow = false;
	};

	struct Tail
	{
		std::array<KCE::Vector3, kPointCount> points{};
		std::array<KCE::Vector3, kPointCount> previous{};
		// 所有は同じ GameObject。寿命は同じ
		std::array<PlayerGearPart*, kSegmentCount> parts{};
	};

	void UpdateScarf(const KCE::Matrix4x4& chest, const KCE::Matrix4x4& hips, float feetY, float scale);

	// 所有は同じ GameObject。寿命は同じ
	KCE::GameObjectComponent::SkinnedModelRendererComponent* body_ = nullptr;
	std::array<RigidPart, kMaxRigidParts> rigid_{};
	size_t rigidCount_ = 0;
	std::array<Tail, kTailCount> tails_{};
	int chestBone_ = -1;
	int hipsBone_ = -1;

	PlayerScarfTuning scarf_;
	// 次の UpdateRenderTransform で進める秒と、ゆらぎの時計
	float pendingDelta_ = 0.0f;
	float swayClock_ = 0.0f;
	// 前のコマの秒。長さの違うコマでも速さが変わらないようにする
	float lastStep_ = 0.0f;
	// まだ一度も置いていないか
	bool needsReset_ = true;
};
