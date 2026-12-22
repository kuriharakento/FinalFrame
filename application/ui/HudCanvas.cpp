#include "HudCanvas.h"

#include <algorithm>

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
// 太く見せるための重ねのずれ（px）
constexpr float kBoldOffset = 1.0f;
constexpr float kHalf = 0.5f;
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

void HudCanvas::Begin()
{
	rectCount_ = 0;
	textCount_ = 0;
	alpha_ = 1.0f;
}

void HudCanvas::Rect(float x, float y, float width, float height, const KCE::Vector4& color)
{
	if (!ready_ || rectCount_ >= kMaxRects || width <= 0.0f || height <= 0.0f)
	{
		return;
	}
	RectCommand& command = rects_[rectCount_++];
	command.x = x;
	command.y = y;
	command.width = width;
	command.height = height;
	command.color = { color.x, color.y, color.z, color.w * alpha_ };
}

bool HudCanvas::PutText(const char* utf8, float x, float y, float fontSize, const KCE::Vector4& color, KCE::TextAlign align, float maxWidth)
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
	slot.sprite.SetMaxWidth(maxWidth);
	slot.sprite.SetPosition({ x, y });
	slot.sprite.SetColor({ color.x, color.y, color.z, color.w * alpha_ });
	return true;
}

void HudCanvas::Text(const char* utf8, float x, float y, float fontSize, const KCE::Vector4& color, KCE::TextAlign align, bool shadow, float maxWidth, bool bold)
{
	if (!ready_ || !utf8 || utf8[0] == '\0' || alpha_ <= 0.0f)
	{
		return;
	}
	if (shadow)
	{
		PutText(utf8, x + kShadowOffset, y + kShadowOffset, fontSize, { 0.0f, 0.0f, 0.0f, kShadowAlpha * color.w }, align, maxWidth);
	}
	PutText(utf8, x, y, fontSize, color, align, maxWidth);
	if (bold)
	{
		PutText(utf8, x + kBoldOffset, y, fontSize, color, align, maxWidth);
	}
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
	for (size_t i = 0; i < textCount_; ++i)
	{
		texts_[i]->sprite.Draw();
	}
	if (textCount_ > 0)
	{
		// 文字用の設定のままにしないで、あとの Sprite 描画のために戻す
		spriteCommon_->CommonRenderingSetting();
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
