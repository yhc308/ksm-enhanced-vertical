#include "Graphics/GameRenderContext.hpp"
#include "KeyBeamGraphics.hpp"
#include "Common/SkinPreset.hpp"
#include "Vertical/VerticalLaneGeometry.hpp"
#include "MusicGame/Graphics/GraphicsDefines.hpp"
#include "MusicGame/Camera/CameraMath.hpp"

namespace MusicGame::Graphics
{
	namespace
	{
		constexpr StringView kKeyBeamTextureFilename = U"judge.gif";
		constexpr StringView kKeyBeamWipeMaskTextureFilename = U"judge_wipe_mask.gif";

		constexpr Size kBTKeyBeamTextureSize = { 40, 300 };
		constexpr Size kFXKeyBeamTextureSize = { 82, 300 };

		constexpr double kKeyBeamFullWidthSec = 0.075;
		constexpr double kKeyBeamEndSec = 0.155;
		constexpr Vec2 kKeyBeamPositionOffset = kLanePositionOffset + Vec2{ 0.0, kHighwayTextureSize.y - 300.0 };

		Texture CreateWipeMaskTexture(StringView filename)
		{
			const FilePath filePath = SkinPreset::ResolveMask(filename, kBTKeyBeamTextureSize);
			return !filePath.isEmpty() ? Texture{ filePath } : Texture{};
		}
	}

	KeyBeamGraphics::KeyBeamGraphics()
		: m_beamTexture(TextureAsset(kKeyBeamTextureFilename))
		, m_perfectBeamTexture(TextureAsset(U"judge_p.gif"))
		, m_beamWipeMaskTexture(CreateWipeMaskTexture(kKeyBeamWipeMaskTextureFilename))
	{
	}

	void KeyBeamGraphics::draw(const GameStatus& gameStatus, const ViewStatus& viewStatus, const HighwayRenderTexture& target) const
	{
		const auto& settings = SkinPreset::Current();
		if (settings.keyBeamOpacityPercent == 0)
			return;
		const double lengthScale = settings.keyBeamLengthPercent / 100.0;
		const Transformer2D layout{ Mat3x2::Scale(GameRender::VerticalEnabled() ? Vertical::kButtonWidthScale : 1.0, 1.0, Vec2{ static_cast<double>(kHighwayTextureWideCenterX), 0 }) };
		const ScopedRenderStates2D renderState(BlendState::Additive);

		// レーン消失の範囲ではビームの背面が暗くならないため、invMultiply側へマスクを描画
		const HighwayWipeRegion wipeRegion = CalcHighwayWipeRegion(viewStatus.camStatus.highwayWipe);
		const int32 numPasses = (wipeRegion.wipeHeight > 0 && !m_beamWipeMaskTexture.isEmpty()) ? 2 : 1;

		// レンダーターゲットの切り替えはレーン単位で行うと描画バッチが分断されるため、パス単位でまとめる
		for (int32 pass = 0; pass < numPasses; ++pass)
		{
			const bool isWipeMask = pass == 1;
			const ScopedRenderTarget2D renderTarget(isWipeMask ? target.invMultiplyTexture() : target.additiveTexture());

			for (std::size_t i = 0; i < kson::kNumBTLanesSZ + kson::kNumFXLanesSZ; ++i)
			{
				const bool isBT = (i < kson::kNumBTLanesSZ);
				const std::size_t numLanes = isBT ? kson::kNumBTLanesSZ : kson::kNumFXLanesSZ;
				const std::size_t laneIdx = isBT ? i : (i - kson::kNumBTLanesSZ);
				const double centerSplitShiftX = Camera::CenterSplitShiftX(viewStatus.camStatus.centerSplit) * ((laneIdx >= numLanes / 2) ? 1 : -1);
				const ButtonLaneStatus& laneStatus = isBT ? gameStatus.btLaneStatus[laneIdx] : gameStatus.fxLaneStatus[laneIdx];

				const double sec = gameStatus.currentTimeSec - laneStatus.keyBeamTimeSec;
				if (sec < 0.0 || kKeyBeamEndSec < sec)
				{
					continue;
				}

				double widthRate = 1.0;
				double alpha = 1.0;
				if (sec < kKeyBeamFullWidthSec)
				{
					widthRate = sec / kKeyBeamFullWidthSec;
				}
				else
				{
					alpha = 1.0 - (sec - kKeyBeamFullWidthSec) / (kKeyBeamEndSec - kKeyBeamFullWidthSec);
				}

				const auto displayType = SkinPreset::DisplayBeam(laneStatus.keyBeamType, settings.keyBeamMode);
				if (!displayType)
					continue;
				const bool perfect = *displayType == Judgment::KeyBeamType::kPerfectCritical;
				// The wipe mask has one column, including P-CRITICAL display modes.
				const int32 textureColumn = (isWipeMask || perfect) ? 0 : static_cast<int32>(*displayType);
				const Texture& texture = isWipeMask ? m_beamWipeMaskTexture : perfect ? m_perfectBeamTexture : m_beamTexture;
				const TextureRegion beamTextureRegion = texture(
					kBTKeyBeamTextureSize.x * (static_cast<double>(textureColumn) + 0.5 - widthRate / 2),
					0,
					kBTKeyBeamTextureSize.x * widthRate,
					kBTKeyBeamTextureSize.y);

				const double dLaneIdx = static_cast<double>(laneIdx);

				TextureRegion region = isBT ? beamTextureRegion : beamTextureRegion.resized(kFXKeyBeamTextureSize.x * widthRate, kFXKeyBeamTextureSize.y);
				Vec2 position = isBT
					? kKeyBeamPositionOffset + Vec2::Right(centerSplitShiftX) + kBTLanePositionDiff * (dLaneIdx + 0.5 - widthRate / 2)
					: kKeyBeamPositionOffset + Vec2::Right(centerSplitShiftX) + kFXLanePositionDiff * dLaneIdx + kFXKeyBeamTextureSize * (0.5 - widthRate / 2);
				// Scale in lane-texture coordinates before clipping, so the authored wipe
				// boundary stays fixed even when the beam length changes.
				const auto span = ScaleKeyBeamSpan(position.y, region.size.y, lengthScale);
				position.y = span.y;
				region = region.resized(region.size.x, span.height);
				alpha *= settings.keyBeamOpacityPercent / 100.0;
				if (isWipeMask)
				{
					DrawInHighwayWipeRegion(region, position, wipeRegion, ColorF{ 1.0, alpha });
				}
				else
				{
					region.draw(position, ColorF{ 1.0, alpha });
				}
			}
		}
	}
}
