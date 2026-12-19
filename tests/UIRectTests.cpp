#include "ui/UIRect.h"
#include <cassert>
#include <cmath>

using namespace KCE;

namespace
{
constexpr float kEpsilon = 0.001f;

bool Near(float a, float b) { return std::fabs(a - b) < kEpsilon; }

bool Same(const UIRectArea& area, float x, float y, float width, float height)
{
	return Near(area.x, x) && Near(area.y, y) && Near(area.width, width) && Near(area.height, height);
}
} // namespace

int main()
{
	const UIRectArea screen{ 0.0f, 0.0f, 1920.0f, 1080.0f };

	// 左上から (10, 20) に、100x50。親の左上がアンカー
	{
		const UIRect rect = UIRect::Anchored({ 0.0f, 0.0f }, { 0.0f, 0.0f }, { 10.0f, 20.0f }, { 100.0f, 50.0f });
		assert(Same(ResolveUIRect(rect, screen), 10.0f, 20.0f, 100.0f, 50.0f));
	}

	// 右下に、右下の角を合わせて置く。余白は 8。親が広がっても、角から 8 離れたまま
	{
		const UIRect rect = UIRect::Anchored({ 1.0f, 1.0f }, { 1.0f, 1.0f }, { -8.0f, -8.0f }, { 32.0f, 32.0f });
		assert(Same(ResolveUIRect(rect, screen), 1920.0f - 8.0f - 32.0f, 1080.0f - 8.0f - 32.0f, 32.0f, 32.0f));
		const UIRectArea small{ 100.0f, 100.0f, 200.0f, 100.0f };
		assert(Same(ResolveUIRect(rect, small), 100.0f + 200.0f - 8.0f - 32.0f, 100.0f + 100.0f - 8.0f - 32.0f, 32.0f, 32.0f));
	}

	// 中心に、中心を合わせる。親の位置が変わっても中心に居る
	{
		const UIRect rect = UIRect::Anchored({ 0.5f, 0.5f }, { 0.5f, 0.5f }, { 0.0f, 0.0f }, { 24.0f, 24.0f });
		const UIRectArea parent{ 50.0f, 60.0f, 200.0f, 100.0f };
		assert(Same(ResolveUIRect(rect, parent), 50.0f + 100.0f - 12.0f, 60.0f + 50.0f - 12.0f, 24.0f, 24.0f));
	}

	// 四辺に余白を残して広げる。親が変わると、大きさも変わる
	{
		const UIRect rect = UIRect::Stretch(10.0f, 20.0f, 30.0f, 40.0f);
		assert(Same(ResolveUIRect(rect, screen), 10.0f, 20.0f, 1920.0f - 40.0f, 1080.0f - 60.0f));
		const UIRectArea parent{ 100.0f, 100.0f, 200.0f, 200.0f };
		assert(Same(ResolveUIRect(rect, parent), 110.0f, 120.0f, 160.0f, 140.0f));
	}

	// 横だけ広げて、縦は下に固定（下の帯）
	{
		UIRect bar;
		bar.anchorMin = { 0.0f, 1.0f };
		bar.anchorMax = { 1.0f, 1.0f };
		bar.offsetMin = { 48.0f, -24.0f };
		bar.offsetMax = { -48.0f, -8.0f };
		const UIRectArea parent{ 100.0f, 100.0f, 400.0f, 300.0f };
		assert(Same(ResolveUIRect(bar, parent), 148.0f, 100.0f + 300.0f - 24.0f, 400.0f - 96.0f, 16.0f));
	}

	// 余白が親より大きいときは、大きさ 0（負にならない）
	{
		const UIRect rect = UIRect::Stretch(200.0f, 200.0f, 200.0f, 200.0f);
		const UIRectArea parent{ 0.0f, 0.0f, 100.0f, 100.0f };
		const UIRectArea area = ResolveUIRect(rect, parent);
		assert(Near(area.width, 0.0f) && Near(area.height, 0.0f));
	}

	// 親子。子は親の長方形の中で決まる。親が動くと子も動く
	{
		UILayoutNode panel;
		panel.SetRect(UIRect::Anchored({ 0.0f, 0.0f }, { 0.0f, 0.0f }, { 100.0f, 100.0f }, { 400.0f, 300.0f }));
		UILayoutNode child;
		child.SetParent(&panel);
		child.SetRect(UIRect::Anchored({ 1.0f, 0.0f }, { 1.0f, 0.0f }, { -10.0f, 10.0f }, { 50.0f, 50.0f }));
		assert(Same(child.Resolve(screen), 100.0f + 400.0f - 10.0f - 50.0f, 100.0f + 10.0f, 50.0f, 50.0f));
		panel.SetRect(UIRect::Anchored({ 0.0f, 0.0f }, { 0.0f, 0.0f }, { 200.0f, 100.0f }, { 600.0f, 300.0f }));
		assert(Same(child.Resolve(screen), 200.0f + 600.0f - 10.0f - 50.0f, 100.0f + 10.0f, 50.0f, 50.0f));

		// 孫まで
		UILayoutNode grandChild;
		grandChild.SetParent(&child);
		grandChild.SetRect(UIRect::Stretch(5.0f, 5.0f, 5.0f, 5.0f));
		assert(Same(grandChild.Resolve(screen), 200.0f + 600.0f - 10.0f - 50.0f + 5.0f, 100.0f + 10.0f + 5.0f, 40.0f, 40.0f));
	}

	// 親の循環は、無限に回らず画面を返す
	{
		UILayoutNode a;
		UILayoutNode b;
		a.SetParent(&b);
		b.SetParent(&a);
		(void)a.Resolve(screen);
	}
	return 0;
}
