#pragma once
#include <string>

#include "gameobject/base/GameObject.h"
#include "manager/graphics/ModelManager.h"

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

/**
 * @brief 敵の立方体を、Resources/models/enemy/<name> のモデルに差し替える。
 *
 * - モデルは立方体と同じ ±1 の枠で作ってあるので、大きさや色の演出はそのまま効く
 * - 読めなければ立方体のまま動く
 * @param object 差し替える相手
 * @param name モデル名（noise_soldier / rush_enemy / boss）
 */
inline void ApplyEnemyModel(KCE::GameObject& object, const std::string& name)
{
	ApplyModel(object, "enemy/" + name);
}
