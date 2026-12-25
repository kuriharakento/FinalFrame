#pragma once
#include "graphics/atmosphere/BeamRenderer.h"
#include "graphics/atmosphere/FogRenderer.h"
#include "light/DirectionalLight.h"
#include "math/Vector3.h"

namespace KCE
{
class LightManager;
} // namespace KCE

/**
 * @brief 練習の部屋の見た目。インターネットの片隅のような暗がりに、スポットライトが1つ落ちている。
 *
 * - 空は黒い霧で塗りつぶす。霧と平行光源は共有なので、Finalize で元に戻す
 * - まわりのデータの光は線で描く。位置は番号と時間から決まるので、確保も状態も要らない
 */
class TutorialRoom
{
public:
	/**
	 * @brief ライトと霧を、暗い部屋の設定にする。
	 * @param lights 所有しない。シーンより長生き
	 * @param halfSize 床の1辺の半分（m）
	 */
	void Initialize(KCE::LightManager* lights, float halfSize);

	/** @brief 共有のライトと霧を元に戻す */
	void Finalize();

	/**
	 * @brief 光の流れを進める。
	 * @param dt 実時間の経過秒
	 * @param viewPosition カメラの位置。光の筋の中に入ったら、画面が白くならないように筋を薄くする
	 * @param player 自機の位置。真ん中の明かりは、自機と敵の間に付いていく
	 * @param subject 照らす相手（いちばん近い敵。いなければ自機）。どこにいても形が見えるようにする
	 */
	void Update(float dt, const KCE::Vector3& viewPosition, const KCE::Vector3& player, const KCE::Vector3& subject);

	/** @brief 床の線と、遠くを流れるデータを描く */
	void DrawLines() const;

private:
	void DrawFloor() const;
	void DrawFarNet() const;
	void DrawPackets() const;
	/** @brief 遠くの折れた柱・門・浮いた石を線で描く。戦闘の遺跡の設計図に見せる */
	void DrawRuins() const;

	// 所有しない（Framework の持ち物。シーンより長生き）
	KCE::LightManager* lights_ = nullptr;
	float halfSize_ = 0.0f;
	float time_ = 0.0f;
	// 敵を追う明かりの位置。急に飛ばないように、なめらかに追う
	KCE::Vector3 subject_ = { 0.0f, 0.0f, 0.0f };
	// 明かり全体の中心。戦っている所にゆっくり付いていく
	KCE::Vector3 center_ = { 0.0f, 0.0f, 0.0f };
	// 触る前の設定
	KCE::DirectionalLight prevDirectional_{};
	KCE::FogRenderer::Settings prevFog_{};
	KCE::BeamRenderer::Settings prevBeam_{};
};
