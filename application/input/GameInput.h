#pragma once
#include <array>
#include <cstdint>
#include <memory>
#include <vector>
#include "math/Vector2.h"

namespace KCE
{
/**
 * @brief ゲーム側で使う操作の一覧。
 *
 * - デバイスに依存しない名前にしておく。実際のキーやボタンは GameInput のバインド表で決める
 * - 増やすときは Count の前に足す
 */
enum class GameAction
{
	Primary,   // メインの操作（決定・攻撃など。ゲームごとに意味を決める）
	Secondary, // サブの操作
	Pause,
	Select,
	MoveForward, // 移動。スティックのアナログ入力は GetMoveVector で取る
	MoveBack,
	MoveLeft,
	MoveRight,
	Attack, // 近接攻撃（コンボ）
	Dodge,  // 回避（ステップ）
	Parry,  // パリィ（構え）
	Assist, // お供の支援スキル
	Skip,   // チュートリアルのスキップ（長押しで使う）
	Count
};

/**
 * @brief 入力をロックする理由。
 *
 * 理由ごとに別々にロックを持つので、どれか1つでも残っていればロック中になる。
 * 増やすときは Count の前に足す。
 */
enum class InputLockReason
{
	Intro, // スタート演出
	Pause, // ポーズメニュー
	DebugCamera, // デバッグカメラで飛び回っている間
	Count
};

/**
 * @brief アクションに割り当てる1つの入力。
 */
struct InputBinding
{
	enum class Device
	{
		Keyboard,           // code は DIK_*
		Gamepad,            // code は XINPUT_GAMEPAD_*
		Mouse,              // code はボタン番号（0:左、1:中、2:右）
		GamepadStickPlus,   // code は GamepadAxis。スティックがプラス方向へ倒された時に押下扱い
		GamepadStickMinus,  // code は GamepadAxis。スティックがマイナス方向へ倒された時に押下扱い
		Sensor              // code は使わない。sensorName の値が threshold 以上の時に押下扱い（KCE::SensorInput）
	};

	// GamepadStickPlus/Minus で使うスティック軸
	enum class GamepadAxis : uint32_t
	{
		LeftStickX,
		LeftStickY,
		RightStickX,
		RightStickY
	};

	Device device;
	uint32_t code = 0;

	// Sensor で使う。名前は FinalFrame::SensorName の定数を渡す（文字列の中身は持たないので、寿命の長いものに限る）
	const char* sensorName = nullptr;
	// Sensor で使う。この値以上で押下扱い。0 / 1 のスイッチなら 0.5 のままでよい
	float threshold = 0.5f;

	/**
	 * @brief センサー用の割り当てを作る。
	 * @param name センサーの名前（FinalFrame::SensorName の定数）
	 * @param threshold この値以上で押下扱い
	 * @return 割り当て
	 */
	static InputBinding FromSensor(const char* name, float threshold = 0.5f)
	{
		InputBinding binding{ Device::Sensor };
		binding.sensorName = name;
		binding.threshold = threshold;
		return binding;
	}
};

/**
 * @brief ゲームのアクションを実際のキーやボタンに変換する（シングルトン）。
 *
 * - デバイスの読み取りは KCE::Input に任せる。KCE::Input::Update の後に Update を1回呼ぶ前提
 * - 1つのアクションに複数の入力を割り当てられる。どれか押されていれば押している扱い
 * - ロック中はアクションが全部「押されていない」になる。ロックを無視するアクションだけは通す
 * - ゲームパッドは、つながっている最初の1台だけを見る（使っている台が抜けたら、残っている先頭の台に移る）
 */
class GameInput
{
public:
	/**
	 * @brief インスタンスを取得する。
	 * @return GameInput のポインタ（所有しない）
	 */
	static GameInput* GetInstance();

	/**
	 * @brief 既定のバインドを設定して、状態をリセットする。
	 */
	void Initialize();

	/**
	 * @brief 終了処理。デバッグ表示の登録を外す。
	 */
	void Finalize();

	/**
	 * @brief アクションの状態を1フレーム分更新する。
	 */
	void Update();

	/**
	 * @brief Settings の「デバッグ > ゲーム入力」に出す確認用の表示。
	 */
	void DrawImGui();

	/**
	 * @brief アクションに入力を追加で割り当てる。
	 * @param action 割り当て先
	 * @param binding 追加する入力
	 */
	void AddBinding(GameAction action, const InputBinding& binding);

	/**
	 * @brief アクションの割り当てを全部外す。付け直すときに使う。
	 * @param action 外すアクション
	 */
	void ClearBindings(GameAction action);

	/**
	 * @brief アクションがロックを無視するか設定する。ポーズなど、ロック中も受け付けたい操作用。
	 * @param action 対象のアクション
	 * @param ignore 無視するなら true
	 */
	void SetIgnoreLock(GameAction action, bool ignore);

	/**
	 * @brief 押しているか。
	 * @param action 調べるアクション
	 * @return 押しているなら true
	 */
	bool IsPressed(GameAction action) const;

	/**
	 * @brief 押した瞬間か。
	 * @param action 調べるアクション
	 * @return 押した瞬間なら true
	 */
	bool IsTriggered(GameAction action) const;

	/**
	 * @brief 離した瞬間か。ロックが掛かった瞬間も、押していたなら離した扱いになる。
	 * @param action 調べるアクション
	 * @return 離した瞬間なら true
	 */
	bool IsReleased(GameAction action) const;

	/**
	 * @brief 指定の理由でロックする。同じ理由で何回呼んでも1回分の扱い。
	 * @param reason ロックする理由
	 */
	void Lock(InputLockReason reason);

	/**
	 * @brief 指定の理由のロックを外す。他の理由が残っていればロックは続く。
	 * @param reason 外す理由
	 */
	void Unlock(InputLockReason reason);

	/**
	 * @brief 移動方向をアナログで取得する。
	 *
	 * 左スティックの入力をそのまま返し、スティックが無入力（デッドゾーン内）のときは
	 * MoveForward/Back/Left/Right のデジタル入力から (-1,0,1) の値を組み立てて返す。
	 * ロック中は (0,0) になる。
	 * @return x: 右方向プラス、y: 前方向プラス。斜め入力は正規化される
	 */
	KCE::Vector2 GetMoveVector() const;

	/**
	 * @brief カメラを横に回す入力をアナログで取得する。
	 *
	 * 右スティックの左右。スティックが無入力（デッドゾーン内）のときは、キーボードの Q（左）と E（右）で
	 * -1 / 0 / 1 を返す。ロック中は 0。
	 * @return -1〜1。右へ回すのがプラス
	 */
	float GetCameraTurn() const;

	/**
	 * @brief マウスを動かした横の量（ピクセル）を、カメラを回す入力として取得する。
	 * @details マウス視点が有効（SetMouseLook(true)）で、ロック中・ImGui がマウスを使っている間・
	 *          マウス入力を切っている間でなければ値を返す。それ以外は 0
	 * @return 前フレームからの横の移動量。右へ動かすのがプラス
	 */
	float GetCameraMouseDelta() const;

	/**
	 * @brief マウス視点を有効／無効にする。有効の間はカーソルを隠して画面の中央に固定し、移動量だけを読む。
	 * @details エンジンのマウス固定を使う。固定中だけマウスの移動量が取れるため。
	 *          デバッグ用の解除は 3 つ: F1（切り替え）、左 Alt の押しっぱなし（一時解除）、ImGui のチェックボックス。
	 *          シーンの開始で true、終了で必ず false にする（カーソルを隠したままにしない）
	 * @param enabled 有効にするなら true
	 */
	void SetMouseLook(bool enabled);
	bool IsMouseLook() const { return mouseLookWanted_; }

	/**
	 * @brief マウス視点の状態を、ポーズ・F1 に合わせてエンジンへ反映する。カメラを回す側が毎フレーム呼ぶ。
	 * @details ポーズ中はカーソルを出す。F1 で固定が切り替わったら、こちらの希望も同じに揃える
	 */
	void UpdateMouseLook();

	/**
	 * @brief 今使っているゲームパッドの番号（XInput の 0〜3）。どの台もつながっていなければ 0。
	 * @return 番号。振動を出す・止める側もこの番号を使う
	 */
	uint32_t GetGamepadIndex() const { return gamepadIndex_; }

	/**
	 * @brief ゲームパッドの振動を設定する。
	 * @param leftMotor 低周波（左）モーターの強さ（0〜65535）
	 * @param rightMotor 高周波（右）モーターの強さ（0〜65535）
	 */
	void SetVibration(uint16_t leftMotor, uint16_t rightMotor);

	/**
	 * @brief ゲームパッドの振動を止める。
	 */
	void StopVibration();

	/**
	 * @brief どれかの理由でロックされているか。
	 * @return ロック中なら true
	 */
	bool IsLocked() const { return lockMask_ != 0; }

	/**
	 * @brief 指定の理由でロックされているか。
	 * @param reason 調べる理由
	 * @return その理由でロック中なら true
	 */
	bool IsLockedBy(InputLockReason reason) const;

	/**
	 * @brief マウスのボタンをアクションの入力として受けるか。既定は受ける
	 * @details タイトルのように「スペースキー・自作コントローラーで遊ぶ」と説明している画面で、
	 *          クリック（エディタの画面を触ったときも含む）で操作が進まないように切る。割り当て自体は消さない
	 * @param enabled 受けるなら true
	 */
	void SetMouseEnabled(bool enabled) { mouseEnabled_ = enabled; }
	bool IsMouseEnabled() const { return mouseEnabled_; }

private:
	// マウス視点を使いたいか。実際にエンジンへ反映しているかは mouseLookApplied_
	bool mouseLookWanted_ = false;
	bool mouseLookApplied_ = false;
	/** @brief エンジンのマウス固定と、カーソルの表示を切り替える */
	void ApplyMouseLook(bool active);
	// 偽の間は、マウスのボタンの割り当てを押されていない扱いにする
	bool mouseEnabled_ = true;
	friend std::unique_ptr<GameInput> std::make_unique<GameInput>();
	GameInput() = default;

	// コピーと代入を禁止
	GameInput(const GameInput&) = delete;
	GameInput& operator=(const GameInput&) = delete;

public:
	~GameInput();

private:
	static constexpr size_t kActionCount = static_cast<size_t>(GameAction::Count);
	static_assert(static_cast<size_t>(InputLockReason::Count) <= 32, "lockMask_ に入りきらない");

	/** @brief 見るゲームパッドを決め直す。今の台がつながっていれば変えず、抜けていたら先頭のつながっている台にする */
	void ResolveGamepad();

	/** @brief 既定のキーとボタンを割り当てる */
	void SetDefaultBindings();

	/** @brief センサーのしきい値をファイルから読む。ファイルや項目が無ければ既定値のまま */
	void LoadThresholds();

	/** @brief 今のセンサーのしきい値をファイルに書く。書けたら true */
	bool SaveThresholds() const;

	/** @brief 割り当てた入力のどれかが押されているか。ロックは見ない */
	bool ReadRawPressed(GameAction action) const;

	/** @brief このアクションが今ロックで止められているか */
	bool IsBlocked(GameAction action) const;

	static std::unique_ptr<GameInput> instance_;

	// アクションごとの割り当て。増えるのは初期化時だけ
	std::array<std::vector<InputBinding>, kActionCount> bindings_{};
	// ロックを無視するアクション
	std::array<bool, kActionCount> ignoreLock_{};

	// ロック込みの今回と前回の状態
	std::array<bool, kActionCount> current_{};
	std::array<bool, kActionCount> previous_{};
	// 前フレームにロックで止められていたか。解除した瞬間の誤判定を防ぐのに使う
	std::array<bool, kActionCount> wasBlocked_{};

	// 見ているゲームパッドの番号。Update で、つながっている台に合わせる
	uint32_t gamepadIndex_ = 0;

	// InputLockReason ごとのビット
	uint32_t lockMask_ = 0;

	// デバッグ表示用。Triggered / Released は1フレームしか立たないので回数で見る
	std::array<int, kActionCount> debugTriggerCounts_{};
	std::array<int, kActionCount> debugReleaseCounts_{};
};
} // namespace KCE
