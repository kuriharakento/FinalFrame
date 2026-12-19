#include "ui/UIRectEdit.h"
#include <cassert>
#include <cmath>

using namespace KCE;

namespace
{
constexpr float kEpsilon = 0.001f;
bool Near(float a, float b) { return std::fabs(a - b) < kEpsilon; }
bool Same(const UIRectArea& a, float x, float y, float w, float h)
{
	return Near(a.x, x) && Near(a.y, y) && Near(a.width, w) && Near(a.height, h);
}
} // namespace

int main()
{
	const UIRectArea box{ 100.0f, 100.0f, 200.0f, 100.0f };
	constexpr float kRadius = 6.0f;

	// ハンドルの当たり判定。四隅、四辺の中点、中身、外
	assert(HitTestUIHandle(box, { 100.0f, 100.0f }, kRadius) == UIHandle::TopLeft);
	assert(HitTestUIHandle(box, { 300.0f, 100.0f }, kRadius) == UIHandle::TopRight);
	assert(HitTestUIHandle(box, { 300.0f, 200.0f }, kRadius) == UIHandle::BottomRight);
	assert(HitTestUIHandle(box, { 100.0f, 200.0f }, kRadius) == UIHandle::BottomLeft);
	assert(HitTestUIHandle(box, { 200.0f, 100.0f }, kRadius) == UIHandle::Top);
	assert(HitTestUIHandle(box, { 300.0f, 150.0f }, kRadius) == UIHandle::Right);
	assert(HitTestUIHandle(box, { 200.0f, 200.0f }, kRadius) == UIHandle::Bottom);
	assert(HitTestUIHandle(box, { 100.0f, 150.0f }, kRadius) == UIHandle::Left);
	assert(HitTestUIHandle(box, { 200.0f, 150.0f }, kRadius) == UIHandle::Move);
	assert(HitTestUIHandle(box, { 400.0f, 400.0f }, kRadius) == UIHandle::None);
	// ハンドルは縁の少し外でも掴める
	assert(HitTestUIHandle(box, { 95.0f, 95.0f }, kRadius) == UIHandle::TopLeft);

	// 小さい長方形では、四隅が先（辺の中点と重なっても四隅）
	{
		const UIRectArea tiny{ 0.0f, 0.0f, 8.0f, 8.0f };
		assert(HitTestUIHandle(tiny, { 0.0f, 0.0f }, kRadius) == UIHandle::TopLeft);
	}

	UIDragOptions options;
	// 移動
	assert(Same(ApplyUIHandleDrag(UIHandle::Move, box, { 10.0f, -20.0f }, options), 110.0f, 80.0f, 200.0f, 100.0f));
	// 辺のドラッグ。動かす辺だけが動く
	assert(Same(ApplyUIHandleDrag(UIHandle::Right, box, { 50.0f, 999.0f }, options), 100.0f, 100.0f, 250.0f, 100.0f));
	assert(Same(ApplyUIHandleDrag(UIHandle::Left, box, { -30.0f, 0.0f }, options), 70.0f, 100.0f, 230.0f, 100.0f));
	assert(Same(ApplyUIHandleDrag(UIHandle::Top, box, { 0.0f, -40.0f }, options), 100.0f, 60.0f, 200.0f, 140.0f));
	assert(Same(ApplyUIHandleDrag(UIHandle::Bottom, box, { 0.0f, 25.0f }, options), 100.0f, 100.0f, 200.0f, 125.0f));
	// 隅のドラッグ。反対の隅が動かない
	assert(Same(ApplyUIHandleDrag(UIHandle::BottomRight, box, { 20.0f, 10.0f }, options), 100.0f, 100.0f, 220.0f, 110.0f));
	assert(Same(ApplyUIHandleDrag(UIHandle::TopLeft, box, { 20.0f, 10.0f }, options), 120.0f, 110.0f, 180.0f, 90.0f));

	// 最小の大きさで止まる（反転しない）。左を右へ引きすぎても、右端は動かない
	{
		UIDragOptions minOptions;
		minOptions.minSize = 10.0f;
		const UIRectArea result = ApplyUIHandleDrag(UIHandle::Left, box, { 500.0f, 0.0f }, minOptions);
		assert(Near(result.width, 10.0f) && Near(result.x + result.width, 300.0f));
	}

	// 比を保つ（四隅だけ）。200x100 の比 2:1 のまま、右下を横に 40 引くと 240x120
	{
		UIDragOptions aspect;
		aspect.keepAspect = true;
		assert(Same(ApplyUIHandleDrag(UIHandle::BottomRight, box, { 40.0f, 0.0f }, aspect), 100.0f, 100.0f, 240.0f, 120.0f));
		// 辺のドラッグでは効かない
		assert(Same(ApplyUIHandleDrag(UIHandle::Right, box, { 40.0f, 0.0f }, aspect), 100.0f, 100.0f, 240.0f, 100.0f));
	}

	// 中心から広げる。右へ 20 引くと、左も 20 広がって、中心は動かない
	{
		UIDragOptions center;
		center.fromCenter = true;
		assert(Same(ApplyUIHandleDrag(UIHandle::Right, box, { 20.0f, 0.0f }, center), 80.0f, 100.0f, 240.0f, 100.0f));
		assert(Same(ApplyUIHandleDrag(UIHandle::BottomRight, box, { 20.0f, 10.0f }, center), 80.0f, 90.0f, 240.0f, 120.0f));
	}

	// RectFromArea。求めた UIRect を ResolveUIRect で戻すと、元の長方形になる（アンカーが固定・伸縮のどちらでも）
	{
		const UIRectArea parent{ 50.0f, 60.0f, 800.0f, 600.0f };
		const UIRectArea target{ 120.0f, 140.0f, 333.0f, 77.0f };
		const UIRect fixed = UIRect::Anchored({ 1.0f, 0.0f }, { 1.0f, 0.0f }, { -10.0f, 10.0f }, { 100.0f, 50.0f });
		assert(Same(ResolveUIRect(RectFromArea(fixed, parent, target), parent), target.x, target.y, target.width, target.height));
		const UIRect stretch = UIRect::Stretch(10.0f, 10.0f, 10.0f, 10.0f);
		assert(Same(ResolveUIRect(RectFromArea(stretch, parent, target), parent), target.x, target.y, target.width, target.height));
		// 親が変わったとき、アンカーが右上固定なら、右端からの距離は保たれる
		const UIRect moved = RectFromArea(fixed, parent, target);
		const UIRectArea wider{ 50.0f, 60.0f, 1000.0f, 600.0f };
		const UIRectArea after = ResolveUIRect(moved, wider);
		assert(Near(after.width, target.width) && Near(after.x + after.width, wider.x + wider.width + moved.offsetMax.x));
	}

	// 格子
	assert(Near(SnapToGrid(13.0f, 8.0f), 16.0f));
	assert(Near(SnapToGrid(11.0f, 8.0f), 8.0f));
	assert(Near(SnapToGrid(13.0f, 0.0f), 13.0f));
	assert(Near(SnapToGrid(-13.0f, 8.0f), -16.0f));

	// 線に合わせる
	{
		const float lines[3] = { 0.0f, 960.0f, 1920.0f };
		float snapped = -1.0f;
		assert(SnapValueToLines(955.0f, lines, 3, 8.0f, snapped) && Near(snapped, 960.0f));
		assert(!SnapValueToLines(900.0f, lines, 3, 8.0f, snapped));

		// 長方形の中央が画面の中央に近ければ、中央が合うように動かす
		float offset = 0.0f;
		float hit = 0.0f;
		assert(SnapSpanToLines(860.0f, 1060.0f, lines, 3, 8.0f, offset, hit) && Near(offset, 0.0f) && Near(hit, 960.0f));
		assert(SnapSpanToLines(863.0f, 1063.0f, lines, 3, 8.0f, offset, hit) && Near(offset, -3.0f));
		// 右端が画面の右端に近ければ、右端が合う
		assert(SnapSpanToLines(1700.0f, 1915.0f, lines, 3, 8.0f, offset, hit) && Near(offset, 5.0f) && Near(hit, 1920.0f));
		// 遠ければ合わせない
		assert(!SnapSpanToLines(300.0f, 500.0f, lines, 3, 8.0f, offset, hit));
		// 左端と中央の両方が近いとき、より近いほうに合う
		assert(SnapSpanToLines(-2.0f, 200.0f, lines, 3, 8.0f, offset, hit) && Near(offset, 2.0f) && Near(hit, 0.0f));
	}
	return 0;
}
