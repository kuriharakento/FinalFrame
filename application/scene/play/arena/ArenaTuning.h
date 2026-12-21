#pragma once
#include <string>
#include "jsonEditor/JsonEditableBase.h"

/**
 * @brief アリーナの調整値の入れ物。JSON の読み書きと ImGui の編集を持つ。
 *
 * - JsonEditableBase の LoadJson / SaveJson は "Resources/json/" をカレントからの相対で開く。
 *   このアプリは作業フォルダがソリューション直下なので届かない。だから Serialize / Deserialize だけ借りて、
 *   読み書きは PathManager で解決したパスで自前で行う
 * - 派生クラスはコンストラクタで Register する
 */
class ArenaTuningBase : public KCE::JsonEditableBase
{
public:
	/**
	 * @brief JSON から値を読む。ファイルが無いときは今の値のまま。
	 * @param relativePath application/Resources からの相対パス（例: "json/arena/player_move.json"）
	 * @return 読めたら true
	 */
	bool Load(const std::string& relativePath);

	/**
	 * @brief 今の値を JSON に書く。Load / 前回の Save のパスに書く。
	 * @return 書けたら true
	 */
	bool Save() const;

	/**
	 * @brief ImGui に編集 UI と Save / Load ボタンを描く。
	 */
	void DrawTuningImGui();

private:
	// 保存先（application/Resources からの相対）
	std::string path_;
};

/**
 * @brief プレイヤーの移動の調整値。
 */
class PlayerMoveTuning : public ArenaTuningBase
{
public:
	PlayerMoveTuning();

	// 最高速度（m/s）
	float maxSpeed = 7.0f;
	// 入力しているときの加速（m/s^2）。大きいほどすぐ最高速になる
	float acceleration = 40.0f;
	// 入力を離したときの減速（m/s^2）。大きいほどピタッと止まる
	float deceleration = 55.0f;
	// 向きを変える速さ（度/秒）
	float turnSpeedDegPerSec = 900.0f;
	// 切り返しのときの加速の倍率。1 で通常、大きいほど急に向きを変えられる
	float reverseAccelerationScale = 1.5f;
};

/**
 * @brief 三人称カメラの調整値。
 */
class FollowCameraTuning : public ArenaTuningBase
{
public:
	FollowCameraTuning();

	// プレイヤーの後ろ側への距離（m）
	float distance = 9.0f;
	// プレイヤーの足元からのカメラの高さ（m）
	float height = 6.0f;
	// 注視点の高さ（プレイヤーの足元から。m）
	float lookAtHeight = 1.0f;
	// 追従の速さ。大きいほどすぐ追いつく（lag が小さい）。0 以下は追いかけない
	float followSharpness = 6.0f;
	// カメラの向き（度）の初期値。0 で +Z 向き。移動はこの向きが「前」になる。
	// 遊んでいる間は入力で回るので、ここは開始時の向きになる
	float yawDegrees = 0.0f;
	// 縦の視野角（度）。小さいと望遠になって映る範囲が狭い。大きいと広く映るが端が歪む
	float fovDegrees = 50.0f;
	// 右スティック・Q/E でカメラを回す速さ（度/秒）。スティックを倒しきったときの値
	float turnSpeedDegPerSec = 150.0f;
	// マウスを動かしたとき、1 ピクセルあたり回る角度（度）
	float mouseDegPerPixel = 0.15f;
	// true なら回す向きを逆にする（スティックを右に倒すとカメラが左へ回る）
	bool invertTurn = false;
};

/**
 * @brief 入力に合わせてカメラの向き（ヨー）を進める。
 * @param tuning 回す速さの調整値
 * @param yawRadians 今の向き（ラジアン）
 * @param dt 実時間の経過秒。ヒットストップ中も回せるように、プレイヤーの時計ではなく実時間を渡す
 * @return 新しい向き（ラジアン）。-π〜π に丸める
 */
float AdvanceCameraYaw(const FollowCameraTuning& tuning, float yawRadians, float dt);
