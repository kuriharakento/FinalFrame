#include "ui/UIElement.h"
#include <cassert>
#include <cmath>
#include <memory>

using namespace KCE;

namespace
{
constexpr float kEpsilon = 0.001f;
bool Near(float a, float b) { return std::fabs(a - b) < kEpsilon; }
} // namespace

int main()
{
	// 動き無しなら、長方形は変わらない
	{
		const UIRectArea area{ 100.0f, 200.0f, 300.0f, 100.0f };
		const UIRectArea result = ApplyUIAnimationToArea(area, UIAnimation{});
		assert(Near(result.x, 100.0f) && Near(result.y, 200.0f));
		assert(Near(result.width, 300.0f) && Near(result.height, 100.0f));
	}

	// 拡大は中心を基準にする。ずれは、そのあとに足す
	{
		UIAnimation animation;
		animation.scale = { 2.0f, 0.5f };
		animation.offset = { 10.0f, -20.0f };
		const UIRectArea result = ApplyUIAnimationToArea({ 100.0f, 200.0f, 300.0f, 100.0f }, animation);
		// 中心 (250, 250) + (10, -20) = (260, 230)。幅 600、高さ 50
		assert(Near(result.width, 600.0f) && Near(result.height, 50.0f));
		assert(Near(result.x, 260.0f - 300.0f) && Near(result.y, 230.0f - 25.0f));
	}

	// 負の拡大率でも、幅・高さは 0 以上
	{
		UIAnimation animation;
		animation.scale = { -1.0f, -1.0f };
		const UIRectArea result = ApplyUIAnimationToArea({ 0.0f, 0.0f, 100.0f, 100.0f }, animation);
		assert(result.width == 0.0f && result.height == 0.0f);
	}

	// 親の動きは子へ伝わる（位置のずれ、色の乗算）。レイアウトの値は変わらない
	{
		UIElement root;
		UIElement* parent = root.AddChild(std::make_unique<UIElement>());
		UIElement* child = parent->AddChild(std::make_unique<UIElement>());
		parent->SetRect(UIRect::Anchored({ 0.0f, 0.0f }, { 0.0f, 0.0f }, { 100.0f, 100.0f }, { 200.0f, 200.0f }));
		child->SetRect(UIRect::Anchored({ 0.0f, 0.0f }, { 0.0f, 0.0f }, { 10.0f, 10.0f }, { 50.0f, 50.0f }));

		UIAnimation animation;
		animation.offset = { 30.0f, 40.0f };
		animation.tint = { 1.0f, 1.0f, 1.0f, 0.5f };
		parent->SetAnimation(animation);
		root.Layout({ 0.0f, 0.0f, 1920.0f, 1080.0f });

		assert(Near(parent->GetArea().x, 130.0f) && Near(parent->GetArea().y, 140.0f));
		assert(Near(child->GetArea().x, 140.0f) && Near(child->GetArea().y, 150.0f));
		assert(Near(child->GetEffectiveTint().w, 0.5f));
		assert(Near(parent->GetRect().offsetMin.x, 100.0f));

		// 戻せば元の位置
		parent->ResetAnimation();
		root.Layout({ 0.0f, 0.0f, 1920.0f, 1080.0f });
		assert(Near(child->GetArea().x, 110.0f) && Near(child->GetEffectiveTint().w, 1.0f));
	}
	return 0;
}
