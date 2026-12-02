#pragma once
#include <Siv3D.hpp>
#include "kson/ChartData.hpp"

namespace MusicGame::Graphics::MovieUtils
{
	// 画面の高さを単位とする、動画だけの一様拡大と平行移動。
	// デフォルト値は原作の全画面配置を変更しない。
	struct ScreenLayout
	{
		double scale = 1.0;
		Vec2 offset{ 0.0, 0.0 };
	};

	/// @brief 標準カメラ・無変形レーンの奥側の辺を基準にした縦画面の動画配置
	/// @remark 現在の視点変更・レーン設定・判定線位置を追従しない
	[[nodiscard]]
	ScreenLayout LaneReferenceLayout(Size outputSize);

	// 定数部分は生成時に計算し、描画時は原作の回転角度だけを適用する。
	class LaneMovieTransform
	{
	private:
		Mat4x4 m_nativeBillboard = Mat4x4::Identity();
		Mat4x4 m_nativeToTarget = Mat4x4::Identity();
		Float3 m_nativePivot{ 0.0f, 0.0f, 0.0f };
		bool m_valid = false;

	public:
		LaneMovieTransform() = default;
		LaneMovieTransform(const Mat4x4& nativeBillboard, const Mat4x4& nativeToTarget, Float3 nativePivot);

		[[nodiscard]]
		Mat4x4 rotated(double radians) const;
	};

	/// @brief 原作の動画と回転を画面上の一様拡大・平行移動で縦画面へ写す
	/// @remark 原作のワールドZ軸・回転中心・遠近を保ち、レーンや背景レイヤーは変更しない
	[[nodiscard]]
	LaneMovieTransform LaneReferenceMovieTransform(const BasicCamera3D& camera, const kson::KshMovieInfo& movieInfo, Size movieSize, const Float3& layerPosition);

	/// @brief 画面の高さを基準に、動画の縦横比と譜面の位置・倍率を保つ
	[[nodiscard]]
	Mat4x4 FullScreenTransform(const BasicCamera3D& camera, const kson::KshMovieInfo& movieInfo, Size movieSize, const Float3& layerPosition, const ScreenLayout& layout = {});

	/// @brief 譜面の不透明度を保持し、ユーザー指定の動画不透明度を重ねる
	[[nodiscard]]
	double ApplyUserOpacity(double authoredOpacity, int32 userOpacityPercent);

	/// @brief 動画ファイルの読み込み
	/// @param moviePath 動画ファイルのパス
	/// @param fnLoad パスを受け取って読み込みを行い、成功したかを返す関数
	/// @return 読み込みに成功したファイルのパス(失敗した場合はnone)
	/// @remark 失敗した場合や存在しない場合、拡張子が.mp4でなければ.mp4に変えて再試行する
	[[nodiscard]]
	Optional<FilePath> LoadWithFallback(const FilePath& moviePath, const std::function<bool(const FilePath&)>& fnLoad);

	/// @brief 実際のフレームレートが報告値の何倍かを取得
	/// @remark OpenSiv3DのVideoReaderがwmvを本来と異なる30fpsとして報告する場合があるため、その場合の補正用
	[[nodiscard]]
	double FpsScale(const FilePath& loadedPath, double reportedFps);
}
