#pragma once
#include <array>
#include <cstddef>
#include <memory>

#include "math/Vector3.h"

namespace KCE
{
class Camera;
class GameObject;
class GameObjectManager;
class LightManager;
class Object3d;
class Object3dCommon;
} // namespace KCE
class BossTuning;

/**
 * @brief 核を斬りきった瞬間の合体攻撃。巨大になったお供と自機が、ボスの前で交差して斬る。
 *
 * - 流れ: 構え（左右に分かれて寄る。敵は止まっている）→ 交差して斬る → 花が咲く → 操作を返して元のカメラへ
 * - 自機とお供をどこに置くかはここが決めて、動かすのはシーンがやる。敵の時計と操作を止めるのもシーン
 * - 時間は全部実時間。長さは BossTuning の union〜。追従カメラには触らず、最後に上書きするだけ
 * - 必殺技の暗転と、パリィの金は使わない。色はお供の白と若草色
 * - 毎フレームの確保はしない（面と花は Initialize で作った枠を使い回す）
 */
class UnionStrike
{
public:
	UnionStrike();
	~UnionStrike();

	/**
	 * @brief 面・花・明かりを用意する（シーンの初期化で1回）。
	 * @param manager 花の所有者
	 * @param common 所有しない（エンジンが持つ）
	 * @param lights 所有しない。シーンより長く生きる
	 * @param tuning 所有しない。BossEncounter が持つ。このクラスと同じシーンのメンバ
	 */
	void Initialize(KCE::GameObjectManager* manager, KCE::Object3dCommon* common, KCE::LightManager* lights, const BossTuning* tuning);
	/** @brief 演出をやめて、参照を手放す（シーンの終了時） */
	void Finalize();

	/**
	 * @brief 始める。
	 * @param player 自機の位置（体の中心）
	 * @param companion お供の位置
	 * @param boss ボスの位置（体の中心）
	 * @param cameraYaw 今のカメラの向き（ラジアン）。なるべく近い側から撮る
	 * @param stageHalfSize 動ける範囲の端（中心から。m）。カメラもこの中に置く
	 */
	void Start(const KCE::Vector3& player, const KCE::Vector3& companion, const KCE::Vector3& boss, float cameraYaw, float stageHalfSize);
	/** @brief 全部やめて、すぐ元に戻す */
	void Stop();

	/**
	 * @brief 進める。使っていなければ何もしない。
	 * @param boss ボスの位置。斬ったあとは吹き飛ぶので、花と光が追う
	 */
	void Update(float realDt, const KCE::Vector3& boss);

	/** @brief 追従カメラが決まった後に呼ぶ。演出中だけ位置・向き・画角を上書きする */
	void ApplyCamera(KCE::Camera* camera) const;
	/** @brief 面を並べる。シーンの Draw3D で呼ぶ */
	void BuildSurfaces();
	/** @brief 並べた面を描く。シーンの DrawTransparent で呼ぶ */
	void DrawSurfaces() const;

	bool IsActive() const { return stage_ != Stage::None; }
	/** @brief 自機をこちらが動かしている間か。普段の操作は受け付けない */
	bool IsLocking() const { return stage_ == Stage::Ready || stage_ == Stage::Cut; }
	/** @brief 敵を止めておく間か（斬る瞬間まで） */
	bool IsFreezing() const { return stage_ == Stage::Ready; }
	/** @brief 斬った瞬間か。1回読んだら消える */
	bool ConsumeImpact();

	/** @brief 自機の位置と向き（Y 回転、ラジアン） */
	const KCE::Vector3& GetPlayerPosition() const { return player_; }
	float GetPlayerYaw() const { return playerYaw_; }
	/** @brief 斬り抜けて止まる場所。ボスはここから斬れる所へ落とす */
	const KCE::Vector3& GetPlayerEnd() const { return playerEnd_; }
	/** @brief PlayerModel::PoseFinal に渡す進み（0〜1 が構え、1〜2 が振り抜き） */
	float GetPlayerMotion() const;
	/** @brief お供の位置・向き・大きさ（ふだんを 1 とした倍率） */
	const KCE::Vector3& GetCompanionPosition() const { return companion_; }
	float GetCompanionYaw() const { return companionYaw_; }
	float GetCompanionScale() const { return companionScale_; }
	/** @brief 構えの進み（0〜1）。斬り始めたら負 */
	float GetCompanionCharge() const;

private:
	enum class Stage
	{
		None,
		Ready,  // 左右に分かれて構える
		Cut,    // 交差して斬って、振り切った形を見せる
		Return, // 操作を返して、カメラを戻す
	};
	enum class Shape
	{
		Slash, // 太い斬撃
		Core,  // 斬撃の白い芯
		Count,
	};
	struct Flower
	{
		// 所有は GameObjectManager。シーンの間は生きている
		KCE::GameObject* object = nullptr;
		KCE::Vector3 position{};
		float size = 1.0f;
		float delay = 0.0f;
	};
	struct Petal
	{
		// 所有は GameObjectManager。シーンの間は生きている
		KCE::GameObject* object = nullptr;
		KCE::Vector3 position{};
		KCE::Vector3 velocity{};
		KCE::Vector3 rotation{};
	};
	static constexpr size_t kFlowerCount = 22;
	static constexpr size_t kPetalCount = 28;
	// 自機の1本と、お供の爪の3本。それぞれ太い光と芯
	static constexpr size_t kSlashCount = 4;
	// お供が持つ刃（光と芯）
	static constexpr size_t kBladeSlots = 2;

	void EnterCut();
	/** @brief カメラを置く向きを選ぶ。ボスから見た、カメラへの水平の向き */
	KCE::Vector3 PickCameraSide(const KCE::Vector3& toPlayer, float cameraYaw) const;
	KCE::Vector3 ClampToStage(const KCE::Vector3& position, float margin) const;
	void UpdateActors();
	float CompanionYaw() const;
	/** @brief お供が持つ光の刃を並べる */
	void BuildBlade();
	void UpdateBloom(float realDt);
	void UpdateLight() const;
	float Rand01();

	// 所有しない。BossEncounter のメンバ
	const BossTuning* tuning_ = nullptr;
	KCE::LightManager* lights_ = nullptr;
	Stage stage_ = Stage::None;
	// 今の区切りに入ってからの秒と、斬ってからの秒（どちらも実時間）
	float time_ = 0.0f;
	float sinceCut_ = 1000.0f;
	bool impact_ = false;
	float stageHalfSize_ = 0.0f;

	KCE::Vector3 boss_{};
	// 斬った瞬間のボスの足元。花はここに咲く
	KCE::Vector3 bloomCenter_{};
	// カメラからボスへの水平の向きと、画面の右
	KCE::Vector3 view_ = { 0.0f, 0.0f, 1.0f };
	KCE::Vector3 right_ = { 1.0f, 0.0f, 0.0f };
	KCE::Vector3 cameraFocus_{};

	KCE::Vector3 player_{};
	KCE::Vector3 playerFrom_{};
	KCE::Vector3 playerReady_{};
	KCE::Vector3 playerEnd_{};
	float playerYaw_ = 0.0f;
	KCE::Vector3 companion_{};
	KCE::Vector3 companionFrom_{};
	KCE::Vector3 companionReady_{};
	KCE::Vector3 companionEnd_{};
	float companionYaw_ = 0.0f;
	float companionScale_ = 1.0f;

	std::array<Flower, kFlowerCount> flowers_{};
	std::array<Petal, kPetalCount> petals_{};
	bool blooming_ = false;
	std::array<std::unique_ptr<KCE::Object3d>, kSlashCount * static_cast<size_t>(Shape::Count) + kBladeSlots> slashes_;
	size_t slashUsed_ = 0;
	unsigned int seed_ = 1;
};
