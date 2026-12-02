#include "Graphics/GameRenderContext.hpp"
#include "MusicGame/Graphics/ViewportGeometry.hpp"
#include "HighwayRenderTexture.hpp"
#include "MusicGame/Graphics/GraphicsDefines.hpp"
#include "Vertical/VerticalLaneGeometry.hpp"
#include "MusicGame/Camera/CameraMath.hpp"
#include <cmath>

namespace MusicGame::Graphics
{
	namespace
	{
		constexpr StringView kBaseTextureFilename = U"base.gif";
		constexpr StringView kBaseWipeTextureFilename = U"base_wipe.gif";

		RenderTexture CreateBaseTexture(StringView filename, int32 column, const Color& clearColor)
		{
			const Texture textureAsset = TextureAsset(filename);

			RenderTexture texture(kHighwayTextureSizeWide);
			texture.clear(clearColor);

			// 中央へ描画
			{
				const ScopedRenderTarget2D renderTarget(texture);
				const ScopedRenderStates2D samplerState(SamplerState::ClampNearest);
				if (!GameRender::VerticalEnabled())
				{
					textureAsset(kHighwayTextureSize.x * column, 0, kHighwayTextureSize).draw(kHighwayTextureOffsetX, 0);
				}
				else
				{
					const std::array<double, 4> from{ 0, 44, 212, 256 };
					const double rail = 256 * Vertical::kLaserRailWidthRatio;
					const std::array<double, 4> to{ 0, rail, 256 - rail, 256 };
					for (int i = 0; i < 3; ++i)
						textureAsset(column * 256 + from[i], 0, from[i + 1] - from[i], 1024)
							.resized(to[i + 1] - to[i], 1024)
							.draw(kHighwayTextureOffsetX + to[i], 0);
				}
			}

			return texture;
		}

		// 指定した高さの範囲を左右別々に描画
		void DrawBaseTextureRegion(const RenderTexture& baseTexture, int32 y, int32 height, double centerSplitShiftX)
		{
			if (height <= 0)
			{
				return;
			}

			if (MathUtils::AlmostEquals(ViewportGeometry::RailScale(), 1.0))
			{
				constexpr double halfWidth = kHighwayTextureSize.x / 2;
				baseTexture(kHighwayTextureOffsetX, y, halfWidth, height).draw(kHighwayTextureOffsetX - centerSplitShiftX, y);
				baseTexture(kHighwayTextureOffsetX + halfWidth, y, halfWidth, height).draw(kHighwayTextureOffsetX + halfWidth + centerSplitShiftX, y);
				return;
			}
			// Keep the button core fixed and stretch only the configured laser rails.
			// Both normal and wiped regions use the same horizontal mapping.
			const auto drawPart = [&](double from, double to, double split)
			{
				const double left = ViewportGeometry::RailX(from), right = ViewportGeometry::RailX(to);
				baseTexture(kHighwayTextureOffsetX + from, y, to - from, height)
					.resized(right - left, height)
					.draw(kHighwayTextureOffsetX + left + split, y);
			};
			const double left = ViewportGeometry::CoreLeft(), right = kHighwayTextureSize.x - left;
			drawPart(0, left, -centerSplitShiftX);
			drawPart(left, kHighwayTextureSize.x / 2, -centerSplitShiftX);
			drawPart(kHighwayTextureSize.x / 2, right, centerSplitShiftX);
			drawPart(right, kHighwayTextureSize.x, centerSplitShiftX);
		}
	}

	HighwayWipeRegion CalcHighwayWipeRegion(double highwayWipe)
	{
		// highway_wipeが正の場合は手前、負の場合は奥がレーン消失の範囲
		const int32 wipeHeight = static_cast<int32>(Math::Round(kHighwayTextureSize.y * Camera::HighwayWipeRate(highwayWipe)));
		const int32 baseHeight = kHighwayTextureSize.y - wipeHeight;
		return HighwayWipeRegion{
			.baseY = (highwayWipe < 0.0) ? wipeHeight : 0,
			.baseHeight = baseHeight,
			.wipeY = (highwayWipe < 0.0) ? 0 : baseHeight,
			.wipeHeight = wipeHeight,
		};
	}

	Optional<HighwayWipeSlice> CalcHighwayWipeSlice(double y, double height, const HighwayWipeRegion& wipeRegion)
	{
		if (!std::isfinite(y) || !std::isfinite(height) || height <= 0.0 || wipeRegion.wipeHeight <= 0)
			return none;
		const double clippedTop = Max<double>(y, wipeRegion.wipeY);
		const double clippedBottom = Min<double>(y + height, wipeRegion.wipeY + wipeRegion.wipeHeight);
		if (clippedTop >= clippedBottom)
			return none;
		return HighwayWipeSlice{ clippedTop, clippedBottom - clippedTop, (clippedTop - y) / height, (clippedBottom - y) / height };
	}

	void DrawInHighwayWipeRegion(const TextureRegion& region, const Vec2& position, const HighwayWipeRegion& wipeRegion, const ColorF& color)
	{
		const auto slice = CalcHighwayWipeSlice(position.y, region.size.y, wipeRegion);
		if (!slice)
			return;
		const double uvHeight = region.uvRect.bottom - region.uvRect.top;
		TextureRegion clippedRegion = region;
		clippedRegion.uvRect.top = static_cast<float>(region.uvRect.top + uvHeight * slice->sourceTopRate);
		clippedRegion.uvRect.bottom = static_cast<float>(region.uvRect.top + uvHeight * slice->sourceBottomRate);
		clippedRegion.size.y = static_cast<float>(slice->height);
		clippedRegion.draw(Vec2{ position.x, slice->y }, color);
	}

	HighwayRenderTexture::HighwayRenderTexture()
		: m_additiveTexture(kHighwayTextureSizeWide)
		, m_invMultiplyTexture(kHighwayTextureSizeWide)
		, m_additiveBaseTexture(CreateBaseTexture(kBaseTextureFilename, kTextureColumnMain, Palette::Black))
		, m_invMultiplyBaseTexture(CreateBaseTexture(kBaseTextureFilename, kTextureColumnSub, Palette::Black))
		, m_additiveBaseWipeTexture(CreateBaseTexture(kBaseWipeTextureFilename, kTextureColumnMain, Palette::Black))
		, m_invMultiplyBaseWipeTexture(CreateBaseTexture(kBaseWipeTextureFilename, kTextureColumnSub, Palette::Black))
	{
	}

	void HighwayRenderTexture::draw3D(const DynamicMesh& mesh) const
	{
		{
			const ScopedRenderStates3D renderState(kInvMultiply);
			mesh.draw(m_invMultiplyTexture);
		}

		{
			const ScopedRenderStates3D renderState(BlendState::Additive);
			mesh.draw(m_additiveTexture);
		}
	}

	const RenderTexture& HighwayRenderTexture::additiveTexture() const
	{
		return m_additiveTexture;
	}

	const RenderTexture& HighwayRenderTexture::invMultiplyTexture() const
	{
		return m_invMultiplyTexture;
	}

	void HighwayRenderTexture::drawBaseTexture(double centerSplit, double highwayWipe) const
	{
		const HighwayWipeRegion region = CalcHighwayWipeRegion(highwayWipe);

		if (MathUtils::AlmostEquals(centerSplit, 0.0) && MathUtils::AlmostEquals(ViewportGeometry::RailScale(), 1.0) && region.wipeHeight == 0) [[likely]]
		{
			// center_splitとhighway_wipeが0の場合は一発で描画
			Shader::Copy(m_additiveBaseTexture, m_additiveTexture);
			Shader::Copy(m_invMultiplyBaseTexture, m_invMultiplyTexture);
			return;
		}

		const double centerSplitShiftX = Camera::CenterSplitShiftX(centerSplit);

		const ScopedRenderStates2D samplerState{ SamplerState::ClampNearest };

		m_additiveTexture.clear(Palette::Black);
		{
			const ScopedRenderTarget2D renderTarget(m_additiveTexture);
			DrawBaseTextureRegion(m_additiveBaseTexture, region.baseY, region.baseHeight, centerSplitShiftX);
			DrawBaseTextureRegion(m_additiveBaseWipeTexture, region.wipeY, region.wipeHeight, centerSplitShiftX);
		}

		m_invMultiplyTexture.clear(Palette::Black);
		{
			const ScopedRenderTarget2D renderTarget(m_invMultiplyTexture);
			DrawBaseTextureRegion(m_invMultiplyBaseTexture, region.baseY, region.baseHeight, centerSplitShiftX);
			DrawBaseTextureRegion(m_invMultiplyBaseWipeTexture, region.wipeY, region.wipeHeight, centerSplitShiftX);
		}
	}
}
