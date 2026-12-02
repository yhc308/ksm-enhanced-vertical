#include "MovieUtils.hpp"
#include "Vertical/VerticalCameraProfile.hpp"
#include "MusicGame/Graphics/Highway/HighwayArrival.hpp"
#include <cmath>

#ifdef _WIN32
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <wrl/client.h>
#pragma comment(lib, "mfplat.lib")
#pragma comment(lib, "mfreadwrite.lib")
#pragma comment(lib, "mfuuid.lib")
#endif

namespace MusicGame::Graphics::MovieUtils
{
	namespace
	{
#ifdef _WIN32
		// Media Foundationを直接叩いてフレームのプレゼンテーション時刻から平均フレームレートを取得
		Optional<double> MeasureFrameRateFromPTS(const FilePath& path)
		{
			using Microsoft::WRL::ComPtr;

			if (FAILED(MFStartup(MF_VERSION)))
			{
				return none;
			}

			ComPtr<IMFSourceReader> pReader;
			const std::wstring wpath = path.toWstr();
			if (FAILED(MFCreateSourceReaderFromURL(wpath.c_str(), nullptr, &pReader)) || !pReader)
			{
				return none;
			}

			Array<int64> framePts;
			constexpr int32 kSampleFrameCount = 300;
			for (int32 i = 0; i < kSampleFrameCount; ++i)
			{
				DWORD streamIndex = 0;
				DWORD flags = 0;
				LONGLONG pts = 0;
				ComPtr<IMFSample> pSample;

				const HRESULT hr = pReader->ReadSample(
					static_cast<DWORD>(MF_SOURCE_READER_FIRST_VIDEO_STREAM),
					0,
					&streamIndex,
					&flags,
					&pts,
					&pSample);
				if (FAILED(hr) || (flags & MF_SOURCE_READERF_ENDOFSTREAM))
				{
					break;
				}
				framePts.push_back(static_cast<int64>(pts));
			}

			if (framePts.size() < 2)
			{
				return none;
			}
			framePts.sort();

			const int64 totalDelta = framePts.back() - framePts.front();
			const int64 intervalCount = static_cast<int64>(framePts.size()) - 1;
			if (totalDelta <= 0 || intervalCount <= 0)
			{
				return none;
			}
			const double avgDeltaSec = static_cast<double>(totalDelta) / 10000000.0 / static_cast<double>(intervalCount);
			if (avgDeltaSec <= 0.0)
			{
				return none;
			}
			return 1.0 / avgDeltaSec;
		}
#endif
	}

	ScreenLayout LaneReferenceLayout(Size outputSize)
	{
		if (outputSize.x <= 0 || outputSize.y <= 0 || outputSize.y <= outputSize.x)
		{
			return {};
		}

		// 同じ画面サイズの標準横画面と標準縦画面を比較する。
		// 無変形レーンの奥側の左右端だけを使い、動く視点・判定線には依存しない。
		const Vec3 eye = HighwayArrival::kUpstreamCameraEye;
		const BasicCamera3D sourceCamera{ outputSize, 45_deg, eye,
			eye + Vec3{ 0.0, -25.88190451, 96.59258263 } };
		const BasicCamera3D targetCamera = Vertical::MakeCamera(outputSize, {});
		const Float3 farCenter = Vertical::NeutralFarAnchor();
		const float halfWidth = static_cast<float>(kHighwayPlaneSize.x / (2 * Vertical::kHighwayUVScaleX));
		const Float3 farLeft = farCenter + Float3{ -halfWidth, 0.0f, 0.0f };
		const Float3 farRight = farCenter + Float3{ halfWidth, 0.0f, 0.0f };
		const Vec2 sourceLeft = sourceCamera.worldToScreenPoint(farLeft).xy();
		const Vec2 sourceRight = sourceCamera.worldToScreenPoint(farRight).xy();
		const Vec2 targetLeft = targetCamera.worldToScreenPoint(farLeft).xy();
		const Vec2 targetRight = targetCamera.worldToScreenPoint(farRight).xy();
		const double sourceWidth = sourceRight.x - sourceLeft.x;
		const double targetWidth = targetRight.x - targetLeft.x;
		if (!std::isfinite(sourceWidth) || !std::isfinite(targetWidth) || sourceWidth <= 0.0 || targetWidth <= 0.0)
		{
			return {};
		}

		const double scale = targetWidth / sourceWidth;
		const Vec2 center{ outputSize.x / 2.0, outputSize.y / 2.0 };
		const Vec2 sourceAnchor = (sourceLeft + sourceRight) / 2.0;
		const Vec2 targetAnchor = (targetLeft + targetRight) / 2.0;
		const Vec2 offset = (targetAnchor + (center - sourceAnchor) * scale - center) / outputSize.y;
		if (!std::isfinite(scale) || !std::isfinite(offset.x) || !std::isfinite(offset.y))
		{
			return {};
		}
		return ScreenLayout{ scale, offset };
	}

	Mat4x4 FullScreenTransform(const BasicCamera3D& camera, const kson::KshMovieInfo& movieInfo, Size movieSize, const Float3& layerPosition, const ScreenLayout& layout)
	{
		if (movieSize.x <= 0 || movieSize.y <= 0)
		{
			return Mat4x4::Identity();
		}

		// レイヤーアニメーションと同じ奥行きでの画面の高さ
		const Vec3 eyePosition = camera.getEyePosition();
		const Vec3 forward = (camera.getFocusPosition() - eyePosition).normalized();
		const Vec3 right = Vec3::Up().cross(forward).normalized();
		const Vec3 up = forward.cross(right);
		const double distance = (Vec3{ layerPosition } - eyePosition).dot(forward);
		const double screenHeight = 2.0 * distance * Math::Tan(camera.getVerticalFOV() / 2);

		const bool validLayout = std::isfinite(layout.scale) && layout.scale > 0.0 &&
			std::isfinite(layout.offset.x) && std::isfinite(layout.offset.y);
		const ScreenLayout effectiveLayout = validLayout ? layout : ScreenLayout{};
		const Vec2 positionInScreenHeights = Vec2{ movieInfo.x, movieInfo.y } * effectiveLayout.scale + effectiveLayout.offset;
		const Vec3 position = eyePosition + forward * distance + right * (positionInScreenHeights.x * screenHeight) - up * (positionInScreenHeights.y * screenHeight);
		const double height = screenHeight * movieInfo.scale * effectiveLayout.scale;
		const double width = height * movieSize.x / movieSize.y;
		return camera.billboard(Float3{ position }, Float2{ static_cast<float>(width), static_cast<float>(height) });
	}

	LaneMovieTransform::LaneMovieTransform(const Mat4x4& nativeBillboard, const Mat4x4& nativeToTarget, Float3 nativePivot)
		: m_nativeBillboard(nativeBillboard)
		, m_nativeToTarget(nativeToTarget)
		, m_nativePivot(nativePivot)
		, m_valid(true)
	{
	}

	Mat4x4 LaneMovieTransform::rotated(double radians) const
	{
		if (!m_valid)
		{
			return Mat4x4::Identity();
		}
		const double angle = std::isfinite(radians) ? radians : 0.0;
		return m_nativeBillboard * TiltTransformMatrix(angle, m_nativePivot) * m_nativeToTarget;
	}

	LaneMovieTransform LaneReferenceMovieTransform(const BasicCamera3D& camera, const kson::KshMovieInfo& movieInfo, Size movieSize, const Float3& layerPosition)
	{
		const Size outputSize = camera.getSceneSize();
		const double targetFov = camera.getVerticalFOV();
		if (outputSize.x <= 0 || outputSize.y <= 0 || movieSize.x <= 0 || movieSize.y <= 0 ||
			!std::isfinite(targetFov) || targetFov <= 0.0 || targetFov >= Math::Pi ||
			!std::isfinite(movieInfo.x) || !std::isfinite(movieInfo.y) || !std::isfinite(movieInfo.scale))
		{
			return {};
		}
		const ScreenLayout layout = LaneReferenceLayout(outputSize);
		const Vec3 eye = HighwayArrival::kUpstreamCameraEye;
		const BasicCamera3D sourceCamera{ outputSize, 45_deg, eye,
			eye + Vec3{ 0.0, -25.88190451, 96.59258263 } };
		const Mat4x4 nativeBillboard = FullScreenTransform(sourceCamera, movieInfo, movieSize, layerPosition);

		// カメラ座標の奥行きを保持するせん断・拡大で、画面座標の相似変換を表す。
		// x'=a*x+b*z, y'=a*y+c*z, z'=z。投影行列の逆行列を毎フレーム計算しない。
		const double tangent = Math::Tan(targetFov / 2.0);
		const float a = static_cast<float>(layout.scale * tangent / Math::Tan(45_deg / 2.0));
		const float b = static_cast<float>(2.0 * tangent * layout.offset.x);
		const float c = static_cast<float>(-2.0 * tangent * layout.offset.y);
		if (!std::isfinite(a) || !std::isfinite(b) || !std::isfinite(c))
		{
			return {};
		}
		const Mat4x4 cameraMapping{
			a, 0, 0, 0,
			0, a, 0, 0,
			b, c, 1, 0,
			0, 0, 0, 1,
		};
		const Mat4x4 nativeToTarget = sourceCamera.getView() * cameraMapping * camera.getInvView();
		return LaneMovieTransform{ nativeBillboard, nativeToTarget, layerPosition };
	}

	double ApplyUserOpacity(double authoredOpacity, int32 userOpacityPercent)
	{
		const double chartAlpha = std::isfinite(authoredOpacity) ? Clamp(authoredOpacity, 0.0, 1.0) : 0.0;
		return chartAlpha * Clamp(userOpacityPercent, 0, 100) / 100.0;
	}

	Optional<FilePath> LoadWithFallback(const FilePath& moviePath, const std::function<bool(const FilePath&)>& fnLoad)
	{
		if (FileSystem::Exists(moviePath) && fnLoad(moviePath))
		{
			return moviePath;
		}

		if (FileSystem::Extension(moviePath) != U"mp4")
		{
			const FilePath mp4Path = FileSystem::PathAppend(FileSystem::ParentPath(moviePath), FileSystem::BaseName(moviePath) + U".mp4");
			if (FileSystem::Exists(mp4Path))
			{
				Logger << U"[ksm info] Trying alternative movie file: {}"_fmt(mp4Path);
				if (fnLoad(mp4Path))
				{
					return mp4Path;
				}
			}
		}

		Logger << U"[ksm warning] Failed to load movie file: {}"_fmt(moviePath);
		return none;
	}

	double FpsScale([[maybe_unused]] const FilePath& loadedPath, [[maybe_unused]] double reportedFps)
	{
#ifdef _WIN32
		if (FileSystem::Extension(loadedPath) == U"wmv")
		{
			if (const auto actualFps = MeasureFrameRateFromPTS(loadedPath); actualFps && *actualFps > 0.0 && reportedFps > 0.0)
			{
				if (Abs(*actualFps - reportedFps) > 0.001)
				{
					const double scale = *actualFps / reportedFps;
					if (scale > 0.001 && scale < 1000.0)
					{
						return scale;
					}
				}
			}
		}
#endif
		return 1.0;
	}
}
