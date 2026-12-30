#pragma once
#include <array>
#include <string>

#include "ui/ResultScreen.h"
#include "base/ShakeProfile.h"
#include "math/Vector3.h"
#include "scene/interface/BaseScene.h"
#include "ArenaEntrance.h"
#include "BoundaryWall.h"
#include "ArenaFlow.h"
#include "StageLessons.h"
#include "DefeatShow.h"
#include "WaveTelegraph.h"
#include "ui/RiftPassage.h"
#include "ArenaTuning.h"
#include "ClearShow.h"
#include "StageField.h"
#include "WorldCorruption.h"
#include "audio/CombatAudio.h"
#include "camera/FollowCameraController.h"
#include "cinematic/CinematicDirector.h"
#include "combat/FinalFrameShow.h"
#include "combat/UnionStrike.h"
#include "combat/PlayerSkills.h"
#include "combat/BodySeparation.h"
#include "combat/BossEncounter.h"
#include "combat/ComboTuning.h"
#include "combat/Companion.h"
#include "combat/DodgeTuning.h"
#include "combat/JustDodgeEffect.h"
#include "combat/MeleePacer.h"
#include "combat/NoiseSoldier.h"
#include "combat/ParryTuning.h"
#include "combat/PlayerCombat.h"
#include "combat/PlayerDodge.h"
#include "combat/PlayerModel.h"
#include "combat/PlayerParry.h"
#include "combat/RushEnemy.h"
#include "combat/ShooterEnemy.h"
#include "editor/AttackEditor.h"
#include "feedback/AttackCue.h"
#include "feedback/EnemyAttackFx.h"
#include "feedback/HitFeedbackPlayer.h"
#include "feedback/HitFeedbackProfile.h"
#include "feedback/SuccessFeedback.h"
#include "feedback/SwordLight.h"
#include "ui/GameHud.h"
#include "ui/MenuOverlay.h"

namespace KCE
{
class Camera;
class GameObject;
namespace GameObjectComponent
{
class PhysicsComponent;
class StatusComponent;
}
} // namespace KCE

/**
 * @brief 電脳空間のアリーナ。移動と三人称カメラの手触りを確かめる場所。
 *
 * - 床はグリッド線、プレイヤーは仮のキューブ。端は見えない壁ではなく、速度を絞って範囲から出さない
 * - 移動・カメラの調整値は JSON（Resources/json/arena/）。Settings の「ゲーム」区画から遊びながら変えられる
 * - デバッグ用に、数字キー 1〜3 でカメラシェイク（弱・中・強）を出せる
 * - 的（動かないキューブ）に、数字キー 4〜6 でヒット演出（弱・中・強）を一括で撃てる
 * - J / マウス左 / パッド X で近接コンボ（3段）。当たり判定は自前の球の重なりで、当たったら HitFeedbackPlayer を呼ぶ
 * - ノイズ兵（敵）が追ってきて殴る。B / N でスポーン、K で全消し、H でプレイヤー全回復
 * - スペース / 左シフト / パッド A で回避（無敵つき）。敵の攻撃が当たる直前に無敵が重なるとジャスト回避（敵だけスロー＋反撃の窓）
 * - V で突進型の敵、M で射撃型の敵をスポーン
 * - K / マウス右 / パッド B・LB でパリィ。敵の攻撃の窓に構えが重なると成立（敵が崩れて、反撃の窓が開く）
 * - G でボス（バグの親玉）をスポーン。攻撃の表は JSON、崩しゲージでダウン、体力半分でフェーズ2、撃破で砕ける演出
 * - お供（光の精霊）。構えると一緒にガードし、パリィ成立で連携の反撃を入れる。Q / パッド Y で支援スキル
 */
class ArenaScene : public KCE::BaseScene
{
public:
	void Initialize() override;
	void CommonUpdate() override;
	void Draw3D() override;
	void DrawTransparent(KCE::CameraManager* camera) override;
	void Draw2D() override;

protected:
	void OnFinalize() override;

private:
	/** @brief スキルの入力と進行。必殺の時間停止もここで掛ける */
	void UpdatePlayerSkills(float dt);
	/** @brief 受け止められる攻撃があるかを調べて、敵を少し遅くする（タイミングを取りやすくする） */
	void UpdateDefendAssist();
	/** @brief パリィかジャスト回避の成功をお供に伝える。呼べるようになったら鳴いて、初回だけ案内を出す */
	void NotifyCompanionSuccess();
	/** @brief 設定の難しさが変わっていたら、パリィの調整値を読み直す。毎フレーム呼んでよい */
	void ApplyDifficulty();
	/** @brief 結果画面を開く */
	void OpenResult(bool cleared);
	// クリア・敗北の画面と、そこに出す戦績
	ResultScreen resultScreen_;
	int parryCount_ = 0;
	int justDodgeCount_ = 0;
	int damageTaken_ = 0;
	int hitsTaken_ = 0;
	// 合図の大きさ・初回のスロー・ボス戦の案内
	StageLessons lessons_;
	// いま読んでいる調整値が「やさしい」か
	bool easyMode_ = false;
	// 途中で一度でも「やさしい」にしたか（戦績に出す）
	bool usedEasyMode_ = false;
	const char* reachedLabel_ = "";
	// いま受け止められる攻撃があるか、そのために敵を遅くしているか
	DefendCue defendCue_ = DefendCue::None;
	// 最後に受けた攻撃が赤か（負けた画面の一言に使う）
	bool lastHitRed_ = false;
	bool assistSlowing_ = false;
	/**
	 * @brief 球の中の敵（ボスも）にダメージを与える。
	 * @param once true なら突進の当たりの記録を見て、1体に1回だけ当てる
	 */
	void DamageSphere(const KCE::Vector3& center, float radius, int damage, bool once);

	// プレイヤーのスキルと調整値
	SkillTuning skillTuning_;
	PlayerSkills skills_;
	// 必殺の見せ場（カメラ・斬れる画面・音）
	FinalFrameShow finalShow_;
	// 核を砕いた瞬間の合体攻撃
	UnionStrike union_;
	/** @brief 合体攻撃を進める。核が砕けていたら始める。ボスとお供を更新した後、見た目を決める前に呼ぶ */
	void UpdateUnion(float realDt);
	/**
	 * @brief 必殺を始める。向きとカメラの側を決めて、見せ場を出す。
	 * @return 届く所に敵がいなければ false（ゲージは減らない）
	 */
	bool StartFinalFrame();

	/** @brief ボスの登場の間の更新。戦闘は進めず、見た目と飾りだけ動かす */
	void UpdateBossIntro();
	/** @brief ボスのフェーズ2の色味をステージへ渡す */
	void ApplyBossMood();
	/** @brief 世界の壊れ具合とステージを1フレーム進める */
	void UpdateWorldLook();
	/** @brief 剣の振りと当たりを見て、剣の光を進める */
	void UpdateSwordLight();
	/** @brief 壊れ具合に合わせて空を切り替える。先に欠けを埋めて、次に色を直す */
	void UpdateSky();
	/**
	 * @brief ポーズと結果のメニューを進める。
	 * @return メニューが開いていて、このフレームはゲームを進めないなら true
	 */
	bool UpdateMenu();

	/** @brief 本編の進行。敵を出して、決着がついたら結果を出す */
	void UpdateFlow(float dt);
	/** @brief 体力が尽きた瞬間の後始末。敵と操作の指示を止めて、負けの演出を始める */
	void StartDefeat();
	/** @brief 負けの演出の1フレーム。普段の更新の代わりに呼ぶ */
	void UpdateDefeat();
	/** @brief 自機の周りの敵を外へずらして、体の動きが見えるようにする */
	void GiveEnemiesRoom(float radius, float step);
	/** @brief 入場の演出の間、自機とお供を動かす */
	void UpdateEntrance();

	/** @brief ゲームの時計を止めてメニューを開く */
	void OpenPause();

	/** @brief プレイヤーの速度を入力から決める。アリーナの外に出る分は削る */
	void UpdatePlayerMove(float dt);

	/** @brief 三人称カメラをプレイヤーに追従させる */
	void UpdateFollowCamera(float dt);

	/** @brief 数字キーでシェイクを出す */
	void UpdateShakeDebug();

	/** @brief 数字キー 4〜6 でヒット演出を的に撃つ */
	void UpdateHitDebug();

	/** @brief ヒット演出を的に撃つ。プレイヤーから的への向きで飛ぶ */
	void TriggerHit(size_t index);

	/** @brief 的を初期位置に戻す */
	void ResetTarget();

	/** @brief コンボの状態を進める。攻撃中は向きをコンボ側が決める */
	void UpdatePlayerCombat(float dt);

	/** @brief 攻撃の状態に合わせて、プレイヤーの体を伸ばす・縮める・光らせる */
	void ApplyPlayerPose();

	/** @brief 今の技で、刃が通る向き（ワールドの単位ベクトル） */
	KCE::Vector3 GetSlashDirection() const;

	/** @brief 自機から敵への向き（水平の単位ベクトル）。重なっていたら攻撃の向き */
	KCE::Vector3 GetPushDirection(const KCE::Vector3& enemyPosition) const;

	/** @brief 判定が出ているとき、ノイズ兵に当たったか調べて、当たったらダメージとヒット演出を出す */
	void ProcessPlayerAttackHits();

	/** @brief ノイズ兵の殴りがプレイヤーに届いたとき、ダメージとヒット演出を出す */
	void ProcessEnemyAttackHits();

	/** @brief 回避の入力・状態を進める。向きと攻撃キャンセルもここで決める */
	void UpdatePlayerDodge(float dt);

	/** @brief 残像（ゴースト）を進める。回避中は一定間隔で足す */
	void UpdateGhosts(float dt);

	/** @brief 残像を1つ、今のプレイヤーの位置に置く（固定数を使い回す） */
	void SpawnGhost();

	/** @brief 無敵の最中に、敵の攻撃の窓が重なっていたらジャスト回避にする */
	void ProcessJustDodge();

	/**
	 * @brief ジャスト回避が成立した。スロー・ズーム・ヒット演出・反撃の窓を始める。
	 * @param target 攻撃をかわした敵（いちばん近いもの）
	 */
	void TriggerJustDodge(const SuccessFeedback::Target& target);

	/** @brief ジャスト回避の窓の可視化と、成立の演出（輪）を線で描く */
	void DrawJustDodgeLines() const;

	/** @brief パリィの入力・状態を進める。構えの開始と、攻撃を始められるかの制限もここで決める */
	void UpdatePlayerParry(float dt);
	/** @brief 攻撃の合図を出す時刻。光・音・ボタン表示で共用 */
	AttackCueLead GetCueLead() const;

	/** @brief 構えの最中に、敵の攻撃の窓が重なっていたらパリィ成立にする */
	void ProcessParry();

	/** @brief パリィした相手の近くの近接の敵を、短くよろけさせる */
	void FlinchNeighbors(const KCE::Vector3& center);

	/** @brief すぐ次に弾ける攻撃が来るか。来るなら、今のパリィは連続の途中として短く見せる */
	bool HasFollowingParry() const;

	/**
	 * @brief パリィが成立した。後隙・反撃の窓・ヒット演出を始める。
	 * @param target 受け止めた敵。object が nullptr なら敵への演出（フラッシュ・ヒットストップ・ノックバック）なし
	 * @param direction プレイヤーから敵への向き（水平）。ゼロなら向きなし
	 * @param perfect ぎりぎりで受けたか。早めの構えなら false で、報酬も演出も小さい
	 * @param contactPosition 受け止めた場所。弾のように、敵の体から離れた所で受けたときに渡す（target.object は nullptr にする）
	 */
	void TriggerParrySuccess(const SuccessFeedback::Target& target, const KCE::Vector3& direction, bool perfect, const KCE::Vector3* contactPosition = nullptr);

	/** @brief 撃ち返した弾が射撃型に当たっていたら、ダメージとヒット演出を出す */
	void ProcessReflectedBolts();

	/** @brief 回避直後の突きを、入力の向きに近い敵へ向ける */
	void AimThrust(const KCE::Vector3& wish);

	/** @brief 薙ぎ払いを出せる合図と、薙ぎ払い・突きの斬り跡を線で描く */
	void DrawComboBranchLines() const;

	/** @brief パリィの窓の可視化と、構え・成立の演出（輪）を線で描く */
	void DrawParryLines() const;

	/** @brief ジャスト回避かパリィの反撃の窓が開いているか */
	bool IsCounterActive() const;
	/** @brief 反撃の窓の間のダメージ倍率。ジャスト回避とパリィの強いほう。窓の外なら 1 */
	float GetCounterMultiplier() const;
	/** @brief 反撃の窓の残り秒。長いほう */
	float GetCounterRemainingSec() const;
	/** @brief 反撃の窓の残り（0〜1。表示用）。大きいほう */
	float GetCounterRatio() const;

	/** @brief お供に状況を渡して進める。支援の入力もここで受ける。攻撃の知らせが出ていれば当てる */
	void UpdateCompanion(float dt);

	/**
	 * @brief お供の攻撃を、範囲内の敵に当てる（ダメージとヒット演出）。反撃の窓の倍率は掛けない。
	 * @param strike お供が出した攻撃の知らせ
	 */
	void ProcessCompanionStrike(const CompanionStrike& strike);

	/**
	 * @brief プレイヤーに最も近い、生きている敵を探す。
	 * @param outPosition 見つかった敵の位置
	 * @param facing 探す向き（水平の単位ベクトル）。minDot と一緒に使う
	 * @param minDot facing との角度の余弦がこれ以上の敵だけを探す。-1 なら全方向
	 * @return 見つかれば true
	 */
	bool FindNearestEnemy(KCE::Vector3& outPosition, const KCE::Vector3& facing = { 0.0f, 0.0f, 0.0f }, float minDot = -1.0f) const;
	/** @brief カメラに収める相手を選ぶ。ボスが最優先。雑魚は、少し近いだけでは乗り換えない */
	void UpdateCameraFocus();

	/** @brief 移動入力をカメラ基準のワールド方向にする（長さは入力の大きさ） */
	KCE::Vector3 ComputeMoveWish() const;

	/** @brief B / N / C / H / V / M のデバッグ操作 */
	void UpdateEnemyDebug();

	/** @brief プレイヤーを中心にした遠めの輪の上へ、突進型を1体出す */
	void SpawnRusher();

	/** @brief プレイヤーを中心にした遠めの輪の上へ、射撃型を1体出す */
	void SpawnShooter();
	/** @brief 次のウェーブの出る場所を決めて、予告を出す */
	void PlanWave(const ArenaWave& wave);
	/** @brief 敵を出す場所。予告があればその場所、無ければ自機のまわり */
	KCE::Vector3 NextSpawnPosition(float radius);

	/** @brief プレイヤーを中心にした輪の上へ、ノイズ兵を count 体出す */
	void SpawnSoldiers(int count);

	/** @brief 設定の武器に持ち替える。攻撃の数値と見た目を読み直す */
	void ApplyWeapon();

	/** @brief 今の攻撃に吹き飛びがあれば、当てたザコを飛ばす。lethal なら倒れた体がそのまま飛ぶ */
	template <class Enemy>
	void LaunchEnemy(Enemy& enemy, const KCE::Vector3& pushDirection, bool lethal);

	/** @brief 振り下ろした所の床を割る。衝撃の輪・土煙・割れた跡・揺れ */
	void PlayGroundImpact(const struct ComboStepTuning& step);

	/**
	 * @brief プロファイル名（weak / medium / strong）を hitProfiles_ の番号にする。
	 * @return 見つからなければ 0（弱）
	 */
	size_t ResolveHitProfile(const std::string& name) const;

	/** @brief 攻撃の判定範囲と、頭上の HP バーを線で描く */
	void DrawCombatLines() const;
	void DrawAttackCues();

	/** @brief 床のグリッドと外周を線で描く */
	void DrawArenaLines() const;

	/** @brief シェイクの JSON を読み直して出す。読めなければ前の値のまま */
	void TriggerShake(size_t index);

	/** @brief HUD（体力・ボス・支援・コンボ）に今の状態を渡す */
	void UpdateHud();

	/** @brief Settings の「ゲーム」区画に出す内容 */
	void DrawDebugImGui();

	// プレイヤー。所有は GameObjectManager（シーンの切り替えで片付く）。このシーンの間は生きている
	KCE::GameObject* player_ = nullptr;
	// プレイヤーの物理。所有は player_。同じく寿命はシーンの間
	KCE::GameObjectComponent::PhysicsComponent* physics_ = nullptr;
	// 描画に使うカメラ。所有は CameraManager。シーンより長く生きる
	KCE::Camera* camera_ = nullptr;

	// プレイヤーの HP。所有は player_。同じく寿命はシーンの間
	KCE::GameObjectComponent::StatusComponent* playerStatus_ = nullptr;
	// HP が 0 になったことをログに出したか（毎フレーム出さないため）
	bool playerDownLogged_ = false;

	// 近接コンボ。調整値は JSON、状態機械は PlayerCombat
	ComboTuning comboTuning_;
	PlayerCombat combat_;
	// 色を切り替えるために、前フレームの攻撃段階を覚えておく
	AttackPhase lastPhase_ = AttackPhase::Idle;
	// 近接ザコで共有する、振りかぶりの順番待ち
	MeleePacer meleePacer_;
	// 体力が尽きた後の演出
	DefeatShow defeat_;
	// 倒れる所を隠さないように、カメラを横へ回す角度（ラジアン）
	float defeatOrbit_ = 0.0f;
	// お供が寄る側（画面の右が 1、左が -1）
	float defeatSide_ = 1.0f;
	// 被弾の後、敵との間を空ける残り秒
	float hurtRoomSec_ = 0.0f;
	// ノイズ兵と破片の置き場
	NoiseSoldierField soldiers_;
	// 突進型の置き場
	RushEnemyField rushers_;
	// 射撃型とその弾の置き場
	ShooterEnemyField shooters_;
	// ボス（バグの親玉）。1体だけ。本体・演出・HUD・ImGui は BossEncounter が持つ（G でスポーン）
	BossEncounter boss_;
	// 敵とプレイヤーの体の重なりを離す
	BodySeparation separation_;

	// 回避とジャスト回避。調整値は JSON（dodge.json）、状態機械は PlayerDodge / JustDodgeEffect
	DodgeTuning dodgeTuning_;
	PlayerDodge dodge_;
	JustDodgeEffect justDodge_;
	// ジャスト回避の演出（振動・軽いシェイク）。JSON は hit/just_dodge.json
	HitFeedbackProfile justDodgeProfile_;
	static constexpr size_t kJustDodgePathLength = 128;
	std::array<char, kJustDodgePathLength> justDodgePath_{};
	// 無敵の色を切り替えるために、前フレームの無敵状態を覚えておく
	bool lastDodgeInvincible_ = false;

	// パリィ。調整値は JSON（parry.json）、状態機械は PlayerParry
	ParryTuning parryTuning_;
	PlayerParry parry_;
	// プレイヤーの人型の見た目
	PlayerModel playerModel_;
	// パリィの演出（強めのヒットストップ・白いフラッシュ・シェイク・振動）。JSON は hit/parry.json
	HitFeedbackProfile parryProfile_;
	static constexpr size_t kParryPathLength = 128;
	std::array<char, kParryPathLength> parryPath_{};
	// 早めに受けたときの、軽い演出。JSON は hit/parry_early.json
	HitFeedbackProfile parryEarlyProfile_;
	// 成功した瞬間の演出（世界の色・カメラ・残像・反撃の1発目）
	SuccessFeedback success_;
	// 回避を始めた位置と向き。ジャスト回避の残像を置く
	KCE::Vector3 dodgeFrom_ = { 0.0f, 0.0f, 0.0f };
	float dodgeFromYaw_ = 0.0f;
	// 色を切り替えるために、前フレームのパリィの段階を覚えておく
	ParryPhase lastParryPhase_ = ParryPhase::Idle;
	// 前フレームの後隙が空振りのものだったか（色の切り替え用）
	bool lastParryWhiff_ = false;

	// お供。調整値は JSON（companion.json）、状態機械は Companion。ダメージを当てるのはこのシーン
	CompanionTuning companionTuning_;
	Companion companion_;
	// 連携の反撃の演出。JSON は hit/companion.json
	HitFeedbackProfile companionProfile_;
	static constexpr size_t kCompanionPathLength = 128;
	std::array<char, kCompanionPathLength> companionPath_{};

	// 残像。固定数を使い回す（毎フレームの確保をしない）
	static constexpr size_t kGhostCount = 50;
	struct Ghost
	{
		bool active = false;
		// 所有は GameObjectManager。シーンの間は生きている（枠を使い回すので Destroy しない）
		KCE::GameObject* object = nullptr;
		float life = 0.0f;
		KCE::Vector3 baseScale = { 1.0f, 1.0f, 1.0f };
	};
	std::array<Ghost, kGhostCount> ghosts_{};
	// 次に使う残像の枠（輪になって上書きする）
	size_t nextGhost_ = 0;
	// 次の残像を出せるまでの残り秒（プレイヤーの時計）
	float ghostTimer_ = 0.0f;
	// 前に残像を置いた位置と、そこからの経過秒。筋をつなぐのに使う
	KCE::Vector3 ghostFrom_ = { 0.0f, 0.0f, 0.0f };
	float ghostGapSec_ = 0.0f;
	// スポーン位置を散らすための連番
	int spawnCounter_ = 0;

	// 的。所有は GameObjectManager。このシーンの間は生きている
	KCE::GameObject* target_ = nullptr;
	// 的の物理。所有は target_。同じく寿命はシーンの間
	KCE::GameObjectComponent::PhysicsComponent* targetPhysics_ = nullptr;

	// ヒット演出の実行側
	HitFeedbackPlayer hitPlayer_;
	// ヒット演出の調整値（弱・中・強）と、読み書きするパス（ImGui で書き換えて Before/After を切り替えられる）
	static constexpr size_t kHitProfileCount = 6;
	static constexpr size_t kHitPathLength = 128;
	std::array<HitFeedbackProfile, kHitProfileCount> hitProfiles_{};
	std::array<std::array<char, kHitPathLength>, kHitProfileCount> hitPaths_{};
	// 撃つときの強さ（0〜1）
	float hitIntensity_ = 1.0f;

	PlayerMoveTuning moveTuning_;
	FollowCameraTuning cameraTuning_;

	// ステージのフィールド（石畳・魔法陣・周囲の飾り・ライト・霧）。調整値は json/arena/stage/stage1.json
	StageField stageField_;
	// 世界の壊れ具合（1 が壊れた世界、0 が直った世界）。SetAmount で動かす
	WorldCorruption corruption_;
	// 空の欠けを埋め終わって、色を直す段に入ったか
	bool skyHolesFilled_ = false;
	// 戦える範囲の端。近づいた時だけ見える
	BoundaryWall boundaryWall_;
	// 剣を振ったときの光と、前のフレームの当たりの印（増えたら新しく当たった）
	SwordLight swordLight_;
	unsigned int lastHitMask_ = 0;

	// 画面の HUD（アリーナとチュートリアルで共通）
	GameHud hud_;
	// ポーズ・結果のメニュー
	MenuOverlay menu_;
	// メニューが今どれか
	enum class MenuKind
	{
		None,
		Pause,
		Result,
	};
	MenuKind menuKind_ = MenuKind::None;
	// 本編の進行（確認用のアリーナでは使わない）
	ArenaFlowTuning flowTuning_;
	ArenaFlow flow_;
	bool sandbox_ = false;
	// 導入・ウェーブの合間・クリアの演出
	CinematicDirector cinematics_;
	// 本編に入ったときの、空間のゆがみから飛び出す演出
	ArenaEntrance entrance_;
	// 次の敵の予告と、波の間の台詞
	WaveTelegraph telegraph_;
	// 場面の切り替えの絵
	RiftPassage passage_;
	/** @brief クリアの演出を始める。画を切り替える */
	void StartEnding();
	/** @brief 画が切り替わったフレームで、自機とお供をカメラへ向けて、破片を並べる */
	void PoseEnding();
	// 時刻からカメラ・光・向きを決める段取り
	ClearShow clearShow_;
	// 切り替わりを待っているか。演出のカメラの向き（ラジアン）
	bool endingPosePending_ = false;
	float endingYaw_ = 0.0f;
	// 演出を始めた位置。演出の間、自機はここから動かさない
	KCE::Vector3 endingPosition_{};
	/** @brief クリアの演出を進める。破片の吸い込み・お供の光・世界の直り具合・カメラを、経過秒から決める */
	void UpdateEnding(float dt);

	// ボスを倒した。ここから結果画面まで HUD を出さない
	bool bossDefeated_ = false;
	// 撃破の見せ場が終わるのを待って、クリアの演出を始める
	bool endingPending_ = false;
	// クリアの演出が始まってからの秒。負なら、まだ始まっていない
	float endingSec_ = -1.0f;
	// クリアの演出が終わったら結果を出す
	bool clearResultPending_ = false;
	// 本編の経過秒と、結果画面に出す文字
	float playSec_ = 0.0f;
	std::array<char, 64> clearTimeText_{};
	// 敵の攻撃の合図・縮む輪・足元の範囲（アリーナとチュートリアルで共通）
	AttackCue attackCue_;
	// 敵の攻撃そのもののエフェクト（溜め・斬撃・衝撃波・火花）
	EnemyAttackFx attackFx_;
	// 攻撃エディタ（コンボ・ボス・雑魚・突進の攻撃を時間軸で編集する。閉じているあいだは何もしない）
	AttackEditor attackEditor_;
	// 今持っている武器（kWeapons の番号）
	int weapon_ = 0;
	// 戦闘の状態を見て音を鳴らす（アリーナとチュートリアルで共通）
	CombatAudio combatAudio_;
	// カメラの操作と追従。向き（yaw）は移動の「前」にも使う
	FollowCameraController cameraController_;
	// カメラが今見ている相手（位置だけ覚えて、次のコマで近くにいる敵を同じ相手とみなす）
	CameraFocus cameraFocus_;
	// プレイヤーの今の向き（Y 回転、ラジアン）
	float playerYaw_ = 0.0f;

	// 直近に読んだシェイクの調整値（ImGui 表示用）
	std::array<KCE::ShakeProfile, 3> shakeProfiles_{};
};
