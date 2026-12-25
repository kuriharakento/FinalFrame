#include "HudCanvas.h"

#include <algorithm>
#include <cmath>

#include "graphics/2d/SpriteCommon.h"
#include "manager/graphics/TextureManager.h"
#include "scene/manager/SceneManager.h"

namespace
{
// 矩形に使う 1x1 の白い画像
constexpr const char* kWhiteTexture = "textures/white1x1.png";
// 文字の影のずれ（px）と濃さ
constexpr float kShadowOffset = 2.0f;
constexpr float kShadowAlpha = 0.75f;
// 縁取りを重ねる向き。8方向
constexpr float kDiagonal = 0.7071f;
constexpr KCE::Vector2 kOutlineDirections[] = { { 1.0f, 0.0f }, { kDiagonal, kDiagonal }, { 0.0f, 1.0f }, { -kDiagonal, kDiagonal }, { -1.0f, 0.0f }, { -kDiagonal, -kDiagonal }, { 0.0f, -1.0f }, { kDiagonal, -kDiagonal } };
// これより太い縁取りは、内側にもう1周重ねる。明朝の細い横線との間に隙間ができるのを防ぐ
constexpr float kOutlineRingStep = 3.0f;
constexpr float kHalf = 0.5f;
// 斜めの面は、これだけずれるごとに横帯を1段に分ける（px）
constexpr float kSlantStep = 2.0f;
// 段数の上限
constexpr int kMaxSlantRows = 16;
// 段のつなぎ目の隙間を消すための重なり（px）。不透明のときだけ
constexpr float kRowOverlap = 0.5f;
constexpr float kOpaqueAlpha = 0.99f;
} // namespace

HudCanvas::HudCanvas() = default;
HudCanvas::~HudCanvas() = default;

bool HudCanvas::Initialize(KCE::SceneManager* sceneManager)
{
	ready_ = false;
	if (!sceneManager || !sceneManager->GetSpriteCommon())
	{
		return false;
	}
	spriteCommon_ = sceneManager->GetSpriteCommon();
	// Fade が読み込み済みのはず。無ければここで読む（読み込み済みなら何もしない）
	KCE::TextureManager::GetInstance()->LoadTexture(kWhiteTexture, KCE::ResourceLifetime::Resident);

	for (auto& sprite : sprites_)
	{
		sprite = std::make_unique<KCE::Sprite>();
		sprite->Initialize(spriteCommon_, kWhiteTexture);
		sprite->SetAnchorPoint({ 0.0f, 0.0f });
	}
	coverSprite_ = std::make_unique<KCE::Sprite>();
	coverSprite_->Initialize(spriteCommon_, kWhiteTexture);
	coverSprite_->SetAnchorPoint({ 0.0f, 0.0f });
	for (const InputIconInfo& info : kInputIcons)
	{
		KCE::TextureManager::GetInstance()->LoadTexture(info.path, KCE::ResourceLifetime::Resident);
	}
	for (IconSlot& slot : iconSlots_)
	{
		slot.sprite = std::make_unique<KCE::Sprite>();
		slot.sprite->Initialize(spriteCommon_, kWhiteTexture);
		slot.sprite->SetAnchorPoint({ 0.0f, 0.0f });
		slot.icon = InputIcon::Count;
	}
	glyphAtlas_ = sceneManager->GetGlyphAtlas();
	// 文字は、アトラスとパイプラインがあるときだけ。無ければ矩形だけ出す
	if (sceneManager->GetGlyphAtlas() && sceneManager->GetTextSpritePipeline())
	{
		for (auto& slot : texts_)
		{
			slot = std::make_unique<TextSlot>();
			slot->sprite.Initialize(sceneManager->GetTextSpritePipeline(), sceneManager->GetGlyphAtlas());
		}
	}
	ready_ = true;
	return true;
}

bool HudCanvas::EnableShapes()
{
	return ready_ && shapes_.Initialize(spriteCommon_->GetDXCommon());
}

void HudCanvas::Begin()
{
	shapes_.Begin();
	rectCount_ = 0;
	iconCount_ = 0;
	textCount_ = 0;
	alpha_ = 1.0f;
	offsetX_ = 0.0f;
	offsetY_ = 0.0f;
	cover_.w = 0.0f;
}

void HudCanvas::Cover(const KCE::Vector4& color, float alpha)
{
	cover_ = { color.x, color.y, color.z, std::clamp(alpha, 0.0f, 1.0f) };
}

void HudCanvas::Rect(float x, float y, float width, float height, const KCE::Vector4& color)
{
	if (!ready_ || rectCount_ >= kMaxRects || width <= 0.0f || height <= 0.0f)
	{
		return;
	}
	RectCommand& command = rects_[rectCount_++];
	command.x = x + offsetX_;
	command.y = y + offsetY_;
	command.width = width;
	command.height = height;
	command.color = { color.x, color.y, color.z, color.w * alpha_ };
}

float HudCanvas::Icon(InputIcon icon, float x, float y, float height, float alpha)
{
	const float width = InputIconWidth(icon, height);
	if (ready_ && iconCount_ < kMaxIcons && alpha_ * alpha > 0.0f)
	{
		icons_[iconCount_++] = { icon, x + offsetX_, y + offsetY_, height, alpha * alpha_ };
	}
	return width;
}

bool HudCanvas::PutText(const char* utf8, float x, float y, float fontSize, const KCE::Vector4& color, KCE::TextAlign align, float maxWidth, KCE::GlyphRole role)
{
	if (textCount_ >= kMaxTexts || !texts_[textCount_])
	{
		return false;
	}
	TextSlot& slot = *texts_[textCount_++];
	if (slot.text != utf8)
	{
		slot.text = utf8;
		slot.sprite.SetText(slot.text);
	}
	slot.sprite.SetFontSize(fontSize);
	slot.sprite.SetAlign(align);
	slot.sprite.SetRole(role);
	slot.sprite.SetMaxWidth(maxWidth);
	slot.sprite.SetPosition({ x + offsetX_, y + offsetY_ });
	slot.sprite.SetColor({ color.x, color.y, color.z, color.w * alpha_ });
	return true;
}

void HudCanvas::Text(const char* utf8, float x, float y, float fontSize, const KCE::Vector4& color, KCE::TextAlign align, bool shadow, float maxWidth, KCE::GlyphRole role, float outline)
{
	if (!ready_ || !utf8 || utf8[0] == '\0' || alpha_ <= 0.0f)
	{
		return;
	}
	if (outline > 0.0f)
	{
		const KCE::Vector4 ink = { 0.0f, 0.0f, 0.0f, color.w };
		const int rings = static_cast<int>(std::ceil(outline / kOutlineRingStep));
		for (int ring = 1; ring <= rings; ++ring)
		{
			const float reach = outline * static_cast<float>(ring) / static_cast<float>(rings);
			for (const KCE::Vector2& direction : kOutlineDirections)
			{
				PutText(utf8, x + direction.x * reach, y + direction.y * reach, fontSize, ink, align, maxWidth, role);
			}
		}
	}
	else if (shadow)
	{
		PutText(utf8, x + kShadowOffset, y + kShadowOffset, fontSize, { 0.0f, 0.0f, 0.0f, kShadowAlpha * color.w }, align, maxWidth, role);
	}
	PutText(utf8, x, y, fontSize, color, align, maxWidth, role);
}

float HudCanvas::MeasureText(const char* utf8, float fontSize, KCE::GlyphRole role) const
{
	return glyphAtlas_ && utf8 ? glyphAtlas_->MeasureWidth(utf8, fontSize, role) : 0.0f;
}

KCE::GlyphRole HudCanvas::DisplayRole(const char* utf8)
{
	constexpr unsigned char kAsciiEnd = 0x80;
	for (const char* c = utf8; *c != '\0'; ++c)
	{
		if (static_cast<unsigned char>(*c) >= kAsciiEnd)
		{
			return KCE::GlyphRole::Heading;
		}
	}
	return KCE::GlyphRole::Number;
}

void HudCanvas::Draw()
{
	if (!ready_)
	{
		return;
	}
	if (rectCount_ > 0)
	{
		// ほかの描画で設定が変わっていても、Sprite 用に戻してから描く
		spriteCommon_->CommonRenderingSetting();
		for (size_t i = 0; i < rectCount_; ++i)
		{
			const RectCommand& command = rects_[i];
			KCE::Sprite& sprite = *sprites_[i];
			sprite.SetPosition({ command.x, command.y });
			sprite.SetSize({ command.width, command.height });
			sprite.SetColor(command.color);
			sprite.Update();
			sprite.Draw();
		}
	}
	shapes_.Draw();
	if (iconCount_ > 0)
	{
		spriteCommon_->CommonRenderingSetting();
		for (size_t i = 0; i < iconCount_; ++i)
		{
			const IconCommand& command = icons_[i];
			IconSlot& slot = iconSlots_[i];
			if (slot.icon != command.icon)
			{
				slot.icon = command.icon;
				slot.sprite->SetTexture(kInputIcons[static_cast<size_t>(command.icon)].path);
			}
			slot.sprite->SetPosition({ command.x, command.y });
			slot.sprite->SetSize({ InputIconWidth(command.icon, command.height), command.height });
			slot.sprite->SetColor({ 1.0f, 1.0f, 1.0f, command.alpha });
			slot.sprite->Update();
			slot.sprite->Draw();
		}
	}
	for (size_t i = 0; i < textCount_; ++i)
	{
		texts_[i]->sprite.Draw();
	}
	// 斜めの形や文字の設定のままにしないで、あとの Sprite 描画のために戻す
	spriteCommon_->CommonRenderingSetting();
	if (cover_.w > 0.0f)
	{
		spriteCommon_->CommonRenderingSetting();
		coverSprite_->SetPosition({ 0.0f, 0.0f });
		coverSprite_->SetSize({ kScreenWidth, kScreenHeight });
		coverSprite_->SetColor(cover_);
		coverSprite_->Update();
		coverSprite_->Draw();
	}
}

namespace
{
int SlantRows(float slant)
{
	return std::clamp(static_cast<int>(std::ceil(std::fabs(slant) / kSlantStep)), 1, kMaxSlantRows);
}
} // namespace

void HudCanvas::Parallelogram(float x, float y, float width, float height, float slant, const KCE::Vector4& color)
{
	const int rows = SlantRows(slant);
	const float rowHeight = height / static_cast<float>(rows);
	const float overlap = color.w * alpha_ >= kOpaqueAlpha ? kRowOverlap : 0.0f;
	for (int i = 0; i < rows; ++i)
	{
		// 上の段ほど右へずれる（slant が正のとき）
		const float shift = slant * (1.0f - (static_cast<float>(i) + kHalf) / static_cast<float>(rows));
		Rect(x + shift, y + rowHeight * static_cast<float>(i), width, rowHeight + overlap, color);
	}
}

void HudCanvas::ParallelogramGradient(float x, float y, float fullWidth, float height, float slant, float fillWidth, const KCE::Vector4& left, const KCE::Vector4& right)
{
	if (fillWidth <= 0.0f)
	{
		return;
	}
	const int rows = SlantRows(slant);
	const float rowHeight = height / static_cast<float>(rows);
	const float columnWidth = fullWidth / static_cast<float>(kGradientColumns);
	for (int i = 0; i < rows; ++i)
	{
		const float shift = slant * (1.0f - (static_cast<float>(i) + kHalf) / static_cast<float>(rows));
		for (int j = 0; j < kGradientColumns; ++j)
		{
			const float start = columnWidth * static_cast<float>(j);
			if (start >= fillWidth)
			{
				break;
			}
			const float t = (static_cast<float>(j) + kHalf) / static_cast<float>(kGradientColumns);
			const KCE::Vector4 color = { left.x + (right.x - left.x) * t, left.y + (right.y - left.y) * t, left.z + (right.z - left.z) * t, left.w + (right.w - left.w) * t };
			// 列のつなぎ目の隙間を消すため、1px 重ねる（最後の列と塗りの右端は重ねない）
			const float w = (std::min)(columnWidth, fillWidth - start) + (start + columnWidth < fillWidth ? 1.0f : 0.0f);
			Rect(x + shift + start, y + rowHeight * static_cast<float>(i), w, rowHeight + kRowOverlap, color);
		}
	}
}

KCE::Vector2 HudCanvas::Resolve(HudAnchor anchor, float offsetX, float offsetY)
{
	float x = 0.0f;
	float y = 0.0f;
	switch (anchor)
	{
	case HudAnchor::TopLeft:      x = 0.0f;                    y = 0.0f;                     break;
	case HudAnchor::TopCenter:    x = kScreenWidth * kHalf;    y = 0.0f;                     break;
	case HudAnchor::TopRight:     x = kScreenWidth;            y = 0.0f;                     break;
	case HudAnchor::CenterLeft:   x = 0.0f;                    y = kScreenHeight * kHalf;    break;
	case HudAnchor::Center:       x = kScreenWidth * kHalf;    y = kScreenHeight * kHalf;    break;
	case HudAnchor::CenterRight:  x = kScreenWidth;            y = kScreenHeight * kHalf;    break;
	case HudAnchor::BottomLeft:   x = 0.0f;                    y = kScreenHeight;            break;
	case HudAnchor::BottomCenter: x = kScreenWidth * kHalf;    y = kScreenHeight;            break;
	case HudAnchor::BottomRight:  x = kScreenWidth;            y = kScreenHeight;            break;
	}
	return { x + offsetX, y + offsetY };
}
