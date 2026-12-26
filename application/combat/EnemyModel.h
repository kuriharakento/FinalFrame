#pragma once
#include <string>

#include "gameobject/base/GameObject.h"
#include "manager/graphics/ModelManager.h"

// 敵の体の輪郭線。暗い床に体が溶けないように引く。色と太さは MyGame で決める
inline constexpr float kEnemyOutlineStrength = 1.0f;

/**
 * @brief 立方体を Resources/models/<path> のモデルに差し替える。読めなければ立方体のまま。
 * @param object 差し替える相手
 * @param path models からの相対名（例: companion/spirit）
 */
inline void ApplyModel(KCE::GameObject& object, const std::string& path)
{
	KCE::ModelManager* models = KCE::ModelManager::GetInstance();
	models->LoadModel(path, ".obj");
	if (models->FindModel(path))
	{
		object.SetModel(path);
	}
}

/** @brief ポーズ違いのモデル名の組。当たり判定は動かさず、体を引く・踏み込むを見せる */
struct EnemyPoses
{
	const char* base;
	const char* windup;
	const char* strike;
	const char* recover;
};

inline constexpr EnemyPoses kNoiseSoldierPoses = { "enemy/noise_soldier", "enemy/noise_soldier_windup", "enemy/noise_soldier_strike", "enemy/noise_soldier_recover" };
inline constexpr EnemyPoses kRushEnemyPoses = { "enemy/rush_enemy", "enemy/rush_enemy_windup", "enemy/rush_enemy_strike", "enemy/rush_enemy_recover" };
inline constexpr EnemyPoses kShooterEnemyPoses = { "enemy/noise_shooter", "enemy/noise_shooter_windup", "enemy/noise_shooter_strike", "enemy/noise_shooter_recover" };

/** @brief ボスの技ごとのポーズ。体は enemy/boss_<名前>、口は enemy/boss_maw_<名前>、固まった体は enemy/boss_<名前>_hard */
inline constexpr const char* kBossPoseNames[] = { "rush", "slam", "combo", "wave", "strike" };

/** @brief 明るい輪郭線を付ける。モデルを差し替えると素材が作り直されるので、そのたびに呼ぶ */
inline void ApplyEnemyOutline(KCE::GameObject& object)
{
	if (auto* renderable = object.GetRenderable3d())
	{
		renderable->SetOutlineStrength(kEnemyOutlineStrength);
	}
}

/**
 * @brief 違うモデルのときだけ差し替える。色はモデル側が持つので引き継ぐ。
 * @param object 差し替える相手
 * @param path models からの相対名。読めていなければ何もしない
 */
inline void SwapEnemyPose(KCE::GameObject& object, const char* path)
{
	const auto* object3d = object.GetObject3d();
	// 立方体のまま（モデル無し）のときは触らない
	if (!object3d || object3d->GetModelName().empty() || object3d->GetModelName() == path)
	{
		return;
	}
	const std::string name = path;
	if (!KCE::ModelManager::GetInstance()->FindModel(name))
	{
		return;
	}
	const auto color = object.GetColor();
	object.SetModel(name);
	object.SetColor(color);
	// ボスは見た目を別に作ってあるので、雑魚だけ
	if (name.rfind("enemy/boss", 0) != 0)
	{
		ApplyEnemyOutline(object);
	}
}

/**
 * @brief 敵の立方体を、Resources/models/enemy/<name> のモデルに差し替える。
 *
 * - モデルは立方体と同じ ±1 の枠で作ってあるので、大きさや色の演出はそのまま効く
 * - 読めなければ立方体のまま動く
 * @param object 差し替える相手
 * @param name モデル名（noise_soldier / rush_enemy / noise_shooter / noise_bolt / boss）
 */
inline void ApplyEnemyModel(KCE::GameObject& object, const std::string& name)
{
	ApplyModel(object, "enemy/" + name);
	if (name != "boss" && name != "boss_maw")
	{
		ApplyEnemyOutline(object);
	}
	// 戦闘中に読み込みが走らないよう、ポーズも先に読んでおく
	if (name == "boss" || name == "boss_maw")
	{
		for (const char* pose : kBossPoseNames)
		{
			KCE::ModelManager::GetInstance()->LoadModel("enemy/" + name + "_" + pose, ".obj");
			if (name == "boss")
			{
				KCE::ModelManager::GetInstance()->LoadModel(std::string("enemy/boss_") + pose + "_hard", ".obj");
			}
		}
		if (name == "boss")
		{
			KCE::ModelManager::GetInstance()->LoadModel("enemy/boss_hard", ".obj");
		}
	}
	for (const EnemyPoses& poses : { kNoiseSoldierPoses, kRushEnemyPoses, kShooterEnemyPoses })
	{
		if (poses.base == "enemy/" + name)
		{
			for (const char* pose : { poses.windup, poses.strike, poses.recover })
			{
				KCE::ModelManager::GetInstance()->LoadModel(pose, ".obj");
			}
		}
	}
}
