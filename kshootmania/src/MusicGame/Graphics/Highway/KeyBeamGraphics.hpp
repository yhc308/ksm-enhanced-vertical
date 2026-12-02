#pragma once
#include "MusicGame/GameStatus.hpp"
#include "MusicGame/ViewStatus.hpp"
#include "MusicGame/Graphics/Highway/HighwayRenderTexture.hpp"

namespace MusicGame::Graphics
{
	struct KeyBeamSpan
	{
		double y = 0.0;
		double height = 0.0;
	};

	// Preserve the current animated foot, including the original FX offset.
	inline KeyBeamSpan ScaleKeyBeamSpan(double y, double height, double lengthScale)
	{
		const double scaledHeight = height * lengthScale;
		return { y + height - scaledHeight, scaledHeight };
	}

	class KeyBeamGraphics
	{
	private:
		const Texture m_beamTexture;
		const Texture m_perfectBeamTexture;

		// レーン消失の範囲で使用するマスク(画像が無い場合は空)
		const Texture m_beamWipeMaskTexture;

	public:
		KeyBeamGraphics();

		void draw(const GameStatus& gameStatus, const ViewStatus& viewStatus, const HighwayRenderTexture& target) const;
	};
}
