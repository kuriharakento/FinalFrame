#pragma once
#include <array>
#include <string>

#include "math/Vector3.h"
#include "math/Vector4.h"
#include "scene/interface/BaseScene.h"
#include "scene/play/arena/ArenaTuning.h"
#include "camera/FollowCameraController.h"
#include "TutorialDirector.h"
#include "TutorialRoom.h"
#include "ui/RiftPassage.h"
#include "TutorialTuning.h"
#include "audio/CombatAudio.h"
#include "combat/BodySeparation.h"
#include "combat/BossEncounter.h"
#include "combat/ComboTuning.h"
#include "combat/Companion.h"
#include "combat/CompanionTuning.h"
#include "combat/DodgeTuning.h"
#include "combat/FinalFrameShow.h"
#include "combat/UnionStrike.h"
#include "combat/JustDodgeEffect.h"
#include "combat/NoiseSoldier.h"
#include "combat/ParryTuning.h"
#include "combat/PlayerCombat.h"
#include "combat/PlayerDodge.h"
#include "combat/PlayerModel.h"
#include "combat/PlayerParry.h"
#include "combat/PlayerSkills.h"
#include "combat/RushEnemy.h"
#include "feedback/AttackCue.h"
#include "feedback/EnemyAttackFx.h"
#include "feedback/HitFeedbackPlayer.h"
#include "feedback/HitFeedbackProfile.h"
#include "feedback/SpaceRift.h"
#include "feedback/SuccessFeedback.h"
#include "ui/GameHud.h"
#include "ui/HudCanvas.h"
#include "ui/MenuOverlay.h"

namespace KCE
{
class Camera;
class GameObject;
namespace GameObjectComponent
{
class PhysicsComponent;
class StatusComponent;
} // namespace GameObjectComponent
} // namespace KCE

/**
 * @brief チュートリアル（ステージ0）。アリーナより小さな部屋で、移動・攻撃・突進・回避・反撃・パリィを1つずつ教えて、最後に弱めたボスで「弾く → 縛る → 核を斬る → 必殺技」を通しでやらせる。
 *
 * - 手順は TutorialDirector（JSON の表）が持つ。このシーンは「起きたこと」を Notify するだけで、手順の中身は知らない
 * - 戦闘の部品（PlayerCombat / PlayerDodge / PlayerParry / JustDodgeEffect / NoiseSoldierField / HitFeedbackPlayer）は
 *   アリーナと同じものを使う。判定の接続部分だけ、チュートリアルに要る分を ArenaScene から写している（ArenaScene は触らない）
 * - 訓練用の値（敵の予兆の長さ・攻撃の弱さ・窓の甘さ）は TutorialTuning から毎フレーム上書きする
 * - ボス戦の練習は、本物の BossEncounter を弱めて使う。縛れるかどうかはお供に聞くだけなので、本編の条件が変わってもここは変えなくていい
 * - 続けて失敗したら、予兆を長くする → 押す瞬間に敵を止めて待つ、の順に助ける
 * - プレイヤーは倒れない（HP が減ったら回復する）
 * - 練習が終わると空間のゆがみが開き、入ると吸い込まれて kNextSceneName のシーンへ移る。Tab / Start の長押しで出口まで飛べる
 */
class TutorialScene : public KCE::BaseScene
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
	/** @brief 入力から速度を決める。部屋の外に出る分は削る */
	void UpdatePlayerMove(float dt);
	/** @brief 三人称カメラをプレイヤーに追従させる */
	void UpdateFollowCamera(float dt);
	/** @brief コンボの状態を進める */
	void UpdatePlayerCombat(float dt);
	/** @brief 攻撃・回避・パリィの状態に合わせて、体の形と色を変える */
	void ApplyPlayerPose();
	/** @brief 判定が出ているとき、ノイズ兵（的を含む）に当たったか調べる。当たれば AttackHit / CounterHit を知らせる */
	void ProcessPlayerAttackHits();
	/** @brief 敵の殴りがプレイヤーに届いたとき、ダメージとヒット演出を出す */
	void ProcessEnemyAttackHits();
	/** @brief 回避の入力・状態を進める */
	void UpdatePlayerDodge(float dt);
	/** @brief 回避で攻撃をやり過ごしたか見て、Dodge を知らせる */
	void TrackDodge();
	/** @brief 攻撃を回避でやり過ごした。赤なら成功、金の練習中なら間違いとして知らせる */
	void NotifyDodged();
	/**
	 * @brief 攻撃を受けたとき、何を間違えたかを短い文で出す。
	 * @param red 赤い攻撃（突進型）か
	 */
	void ShowHurtHint(bool red);
	/** @brief 無敵の最中に敵の攻撃の窓が重なっていたらジャスト回避にする */
	void ProcessJustDodge();
	/** @brief ジャスト回避が成立した。スロー・ズーム・演出・反撃の窓を始めて、JustDodge を知らせる。target はかわした敵 */
	void TriggerJustDodge(const SuccessFeedback::Target& target);
	/** @brief パリィの入力・状態を進める */
	void UpdatePlayerParry(float dt);
	/** @brief 攻撃の合図を出す時刻。光・音・ボタン表示で共用 */
	AttackCueLead GetCueLead() const;
	/** @brief 構えの最中に敵の攻撃の窓が重なっていたらパリィ成立にする */
	void ProcessParry();
	/**
	 * @brief パリィが成立した。後隙・反撃の窓・演出を始めて、Parry を知らせる。
	 * @param target 受け止めた敵
	 * @param direction プレイヤーから敵への向き（水平）
	 * @param perfect ぎりぎりで受けたか。ここでは見た目だけ変えて、成功の数え方は同じにする
	 */
	void TriggerParrySuccess(const SuccessFeedback::Target& target, const KCE::Vector3& direction, bool perfect);

	/** @brief 反撃の窓（ジャスト回避かパリィ）が開いているか */
	bool IsCounterActive() const;
	/** @brief 反撃の窓の間のダメージ倍率。窓の外なら 1 */
	float GetCounterMultiplier() const;
	/** @brief 反撃の窓の残り（0〜1。表示用） */
	float GetCounterRatio() const;
	/** @brief 反撃の窓の残り秒（表示用） */
	float GetCounterRemainingSec() const;

	/** @brief 訓練用の値を、敵・回避・パリィの調整値へ上書きする（毎フレーム） */
	void ApplyTrainingTuning();
	/** @brief 手順の切り替えで敵を入れ替え、敵が足りなければ補充する */
	void UpdateEnemies(float realDt);
	/** @brief 今出す敵の種類。混ざる手順では、防いだ回数から次の色を決める */
	TutorialEnemyKind GetWantedEnemyKind() const;
	/** @brief 今の種類の敵を1体、プレイヤーからほどよい距離の候補の位置へ出す */
	void SpawnEnemy();
	/** @brief 敵を全部消す */
	void ClearEnemies();
	/** @brief 金の光をパリィで防ぐ手順か（回避では進まない） */
	bool IsParryTraining() const;
	/** @brief HP が減ったら全回復する（チュートリアルでは倒れない） */
	void HealPlayer();
	/** @brief 光る床と出口への到達を調べて、出来事を知らせる */
	void UpdateStageEvents();
	/** @brief 手順を進め、スキップを見て、成功の演出と出口への遷移を行う */
	void UpdateProgress(float realDt);

	/**
	 * @brief ポーズのメニューを進める。
	 * @return メニューが開いていて、このフレームは練習を進めないなら true
	 */
	bool UpdateMenu();
	/** @brief 成功の演出（輪）を始める。文字は HUD が出す */
	void PlaySuccessEffect(const TutorialStepDef& step);
	/** @brief キーボードとパッドのどちらを使っているか見る（ボタン表示の切り替え用） */
	void UpdateInputDevice();
	/** @brief 近くに、攻撃の最中の敵がいるか */
	bool IsEnemyThreatNear() const;

	/** @brief 突進と必殺技の入力・進行を進める。本編と同じ流れ */
	void UpdatePlayerSkills(float dt);
	/** @brief いちばん近い敵へ突進する */
	void StartDash();
	/** @brief 必殺技の見せ場を始める */
	void StartFinal();
	/** @brief スキルの当たり。球の中の敵にダメージを入れて、出来事を知らせる */
	void DamageBySkill(float radius, int damage, bool dash);
	/** @brief お供を動かして、ボスを縛る知らせを受け取る。小さな敵の練習では付いてくるだけ */
	void UpdateCompanion(float dt);
	/** @brief 縛りの始まりと終わり、必殺技のあとの片付けを見る */
	void UpdateBossLesson(float realDt);
	/** @brief 今防ぐべき攻撃と、敵を止めて待つかを決める。敵の時計もここで掛ける */
	void UpdateDefendCue();
	/** @brief いちばん近い、生きている敵の位置。いなければ false */
	bool FindNearestEnemy(KCE::Vector3& outPosition) const;
	/** @brief 今の手順の中で、どの指示を出すか（0 なら最初の指示。1 からは TutorialStepDef::phases） */
	int GetStepPhase() const;
	/** @brief 今の手順を失敗した。数えて、理由を短く出す */
	void FailStep(const char* hint);

	/** @brief 出口の手順に入ったら、カメラの前に空間のゆがみを開く */
	void OpenRift();
	/** @brief 吸い込まれている間の、自機とカメラを動かす。終わったら本編へ移る */
	void UpdateSuction(float realDt);
	/** @brief 吸い込みが始まっているか。始まったら操作は受け付けない */
	bool IsSucked() const { return suctionAge_ >= 0.0f; }

	/** @brief 光る床と、空間のゆがみへの道しるべを線で描く */
	void DrawGoalLines() const;
	/** @brief 攻撃の判定・敵の予兆・頭上の HP バーを線で描く */
	void DrawCombatLines() const;
	/** @brief ジャスト回避の輪と、反撃の窓を線で描く */
	void DrawJustDodgeLines() const;
	/** @brief パリィの輪を線で描く */
	void DrawParryLines() const;
	/** @brief 成功の演出の輪を線で描く */
	void DrawBurstLines() const;

	/** @brief 指示・進み具合・スキップのゲージ・成功の文字を ImGui の前景に描く */
	void DrawTutorialHud() const;
	/** @brief HUD（体力・コンボ・指示パネル）に今の状態を渡す */
	void UpdateHud();
	/** @brief Settings の「ゲーム」区画に出す内容 */
	void DrawDebugImGui();

	// プレイヤー。所有は GameObjectManager（シーンの切り替えで片付く）。このシーンの間は生きている
	KCE::GameObject* player_ = nullptr;
	// プレイヤーの物理。所有は player_。同じく寿命はシーンの間
	KCE::GameObjectComponent::PhysicsComponent* physics_ = nullptr;
	// プレイヤーの HP。所有は player_。同じく寿命はシーンの間
	KCE::GameObjectComponent::StatusComponent* playerStatus_ = nullptr;
	// 描画に使うカメラ。所有は CameraManager。シーンより長く生きる
	KCE::Camera* camera_ = nullptr;

	// 手順と調整値
	TutorialDirector director_;
	TutorialTuning tuning_;

	// 戦闘。調整値はアリーナと同じ JSON を読む（窓・敵の値はこのシーンが上書きする）
	ComboTuning comboTuning_;
	PlayerCombat combat_;
	// プレイヤーの人型の見た目
	PlayerModel playerModel_;
	DodgeTuning dodgeTuning_;
	PlayerDodge dodge_;
	JustDodgeEffect justDodge_;
	ParryTuning parryTuning_;
	// 本編の受付の長さ（最後の1回に使う）
	ParryTuning stageParryTuning_;
	PlayerParry parry_;
	// 敵（的を含む）の置き場
	NoiseSoldierField soldiers_;
	// 突進型の置き場。赤い攻撃の練習に使う
	RushEnemyField rushers_;
	// 弱めたボスと、練習に使う攻撃の表の行
	BossEncounter boss_;
	int bossAttack_ = -1;
	// お供とスキル。調整値はアリーナと同じ JSON を読む
	CompanionTuning companionTuning_;
	Companion companion_;
	// ボスの練習でだけ戻す、光の弾の間隔（秒）
	float companionBoltSec_ = 0.0f;
	SkillTuning skillTuning_;
	PlayerSkills skills_;
	FinalFrameShow finalShow_;
	// 核を砕いた瞬間の合体攻撃
	UnionStrike union_;
	/** @brief 合体攻撃を進める。核が砕けていたら始める。ボスとお供を更新した後、見た目を決める前に呼ぶ */
	void UpdateUnion(float realDt);
	// 敵の攻撃に付くエフェクト（アリーナと共通の部品）
	EnemyAttackFx attackFx_;
	// 前フレームに縛れたか・縛っていたか。間に合わなかったかを見る
	bool wasBindReady_ = false;
	bool wasBound_ = false;
	// 必殺技で砕けた練習用のボスが消えるまでの残り秒（実時間）。負なら何もしない
	float bossVanishSec_ = -1.0f;
	// 敵とプレイヤーの体の重なりを離す
	BodySeparation separation_;
	// ヒット演出の実行側と、弱・中・強のプロファイル
	HitFeedbackPlayer hitPlayer_;
	static constexpr size_t kHitProfileCount = 3;
	std::array<HitFeedbackProfile, kHitProfileCount> hitProfiles_{};
	HitFeedbackProfile justDodgeProfile_;
	HitFeedbackProfile parryProfile_;
	HitFeedbackProfile parryEarlyProfile_;
	// 成功した瞬間の演出。本編と同じもの
	SuccessFeedback success_;
	// 回避を始めた位置と向き。ジャスト回避の残像を置く
	KCE::Vector3 dodgeFrom_ = { 0.0f, 0.0f, 0.0f };
	float dodgeFromYaw_ = 0.0f;

	PlayerMoveTuning moveTuning_;
	FollowCameraTuning cameraTuning_;

	// 画面の HUD（アリーナと共通）
	GameHud hud_;
	// ポーズのメニュー
	MenuOverlay menu_;
	// 敵の攻撃の合図・縮む輪・足元の範囲（アリーナと共通の部品）
	AttackCue attackCue_;
	// 戦闘の状態を見て音を鳴らす（アリーナと共通の部品）
	CombatAudio combatAudio_;
	// カメラの操作と追従。向き（yaw）は移動の「前」にも使う
	FollowCameraController cameraController_;
	float playerYaw_ = 0.0f;

	// 色を切り替えるために、前フレームの状態を覚えておく
	AttackPhase lastPhase_ = AttackPhase::Idle;
	bool lastDodgeInvincible_ = false;
	ParryPhase lastParryPhase_ = ParryPhase::Idle;
	bool lastParryWhiff_ = false;

	// 回避の成否の見張り。回避を始めたときに敵の攻撃が近くにあったか／回避の間に被弾したか／前フレームの段階
	bool dodgeThreat_ = false;
	bool dodgeHurt_ = false;
	// 見張っている攻撃が赤か。回避を始めたときに決める
	bool dodgeThreatRed_ = false;
	// 最後に回避・パリィを押してからの秒（実時間）。何を間違えたかの判断に使う
	float sinceDodgeInput_ = 1000.0f;
	float sinceParryInput_ = 1000.0f;

	// 今場に出している敵の種類（手順が変わって種類が違えば入れ替える）
	TutorialEnemyKind spawnedKind_ = TutorialEnemyKind::None;
	// 敵がいなくなってからの経過（補充のタイマー。実時間）
	float respawnTimer_ = 0.0f;
	// 混ざる手順で、次の色の敵に替えるまでの経過（実時間）
	float mixedSwapTimer_ = 0.0f;
	// 次の手順に入ったとき、種類が同じでも敵を入れ替えるか（ImGui で手順を飛んだとき）
	bool forceEnemyClear_ = false;

	// 成功の演出の輪。固定数を使い回す
	struct Burst
	{
		bool active = false;
		KCE::Vector3 center = { 0.0f, 0.0f, 0.0f };
		float age = 0.0f;
		float duration = 0.5f;
		float maxRadius = 3.0f;
		KCE::Vector4 color = { 1.0f, 1.0f, 1.0f, 1.0f };
	};
	static constexpr size_t kBurstCount = 6;
	std::array<Burst, kBurstCount> bursts_{};
	size_t nextBurst_ = 0;
	// 間違えた理由の短い文（文字列リテラル）と、出してからの秒（実時間）
	const char* hint_ = "";
	float hintAge_ = 1000.0f;
	// 今防ぐべき攻撃（「今！」の表示）と、押すまで敵を止めて待っているか
	DefendCue defendCue_ = DefendCue::None;
	bool waiting_ = false;
	// 敵の時計を止めているか。戻し忘れを防ぐ
	bool enemyStopped_ = false;
	// 前フレームに反撃できたか。逃したかを見る
	bool wasCounter_ = false;
	// 出口を見上げるカメラへ移った割合と、ふだんの注視点の高さ（m）
	float riftView_ = 0.0f;
	float baseLookAtHeight_ = 0.0f;
	// 敵を正面に入れ始める角度の、ふだんの値（度）
	float baseFocusAngle_ = 0.0f;
	// 光る床が光った（floor_glow）あとの経過（実時間）
	float goalFlashAge_ = 1000.0f;
	// 光る床の脈動などに使う、シーン開始からの経過（実時間）
	float sceneTime_ = 0.0f;

	// 暗い部屋の見た目と、出口になる空間のゆがみ
	TutorialRoom room_;
	SpaceRift rift_;
	// 吸い込まれ始めてからの秒（実時間）。負ならまだ
	float suctionAge_ = -1.0f;
	// 吸い込まれ始めたときの自機とカメラの位置
	KCE::Vector3 suctionFrom_ = { 0.0f, 0.0f, 0.0f };
	KCE::Vector3 suctionCameraFrom_ = { 0.0f, 0.0f, 0.0f };
	// 場面の切り替えの絵。吸い込まれた先もここで描く
	RiftPassage passage_;

	// 出口から次のシーンへ移る指示を出したか
	bool leaving_ = false;
	// ボタン表示を出し分ける（true ならパッド）
	bool usingGamepad_ = false;

	// 判定の線（攻撃判定・窓の可視化）を出すか。ImGui で切り替える
	bool showDebugLines_ = false;
	// 敵の元の調整値。的（動かない敵）にするとき上書きして、訓練用のノイズ兵へ戻すときに使う
	float baseDetectRange_ = 40.0f;
	float baseAttackRange_ = 2.2f;
};
