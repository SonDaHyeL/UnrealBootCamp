#pragma once

// 설정 (게임 상태가 아니라 "어떻게 보여 줄지"). 패널의 "설정" 탭에서 바꾼다.
// settings.json에 따로 저장된다 (세이브를 지우거나 전설로 남겨도 설정은 그대로) → App/SettingsFile

#include <string>
#include <vector>

namespace vc::presentation {
	constexpr float kMinOpacity = 0.5f;   // 기획서: 투명도 50~100%

	// 내 음악 폴더 하나 (설정 창의 음악 목록에서 고른다)
	struct MusicFolder {
		std::string name;   // 별명 (목록에 보이는 이름)
		std::string path;   // 폴더 경로 (UTF-8)
		bool operator==(const MusicFolder&) const = default;
	};

	// 게임 크기 (띠 · 캐릭터 · 건물을 통째로 키우거나 줄인다. 1.0 = 도트 하나 3px). 큰 책 · 버튼 · 글자는 그대로
	constexpr float kGameScales[] = { 0.5f, 0.75f, 1.0f, 1.25f, 1.5f, 1.75f, 2.0f };

	// 목록에 없는 값(손으로 고친 파일 등)은 가장 가까운 칸으로
	inline float SnapGameScale(float value)
	{
		float best = 1.0f;
		for (float s : kGameScales)
		{
			const float d = value > s ? value - s : s - value;
			const float bestD = value > best ? value - best : best - value;
			if (d < bestD) best = s;
		}
		return best;
	}

	struct DisplaySettings {
		// ── 배경 ──
		// (땅 · 별 · 해와 달 · 새는 설정이 아니라 늘 켜짐: 땅이 없으면 캐릭터가 공중을 걷고, 나머지는 머리 공간과 한 묶음)
		bool lighting = true; //시간대 별 조명. 이미 존재하는 물체들에만 적용. tint로 적용된다. 기본:true
		bool sky = true;  //화면을 가리는 백그라운드 하늘. 기본:true
		bool farView = true;      // 원경: 멀리 보이는 성 (변두리 성 단계부터)
		bool headroom = true;     // 머리 공간: 띠 위 48px (높은 지붕 · 해 · 새). 끄면 띠만

		bool useRealTime = true; //실제 시간을 사용해서 적용할 것인지의 여부. 기본:true
		float previewHour = 12.0f; //실제 시간을 사용하지 않을 경우 사용하는 미리보기 시간 값

		// ── 창 ──
		bool alwaysOnTop = true;         // 항상 위 (트레이 메뉴와 같은 값)
		bool clickThrough = true;        // 빈 곳 클릭은 바탕화면으로. 끄면 띠 전체가 클릭을 받는다
		float opacity = 1.0f;            // 창 전체 불투명도 kMinOpacity ~ 1.0
		bool autoHideFullscreen = true;  // 전체화면 앱(게임 · 영상 · 발표)이 앞에 있으면 숨긴다
		float gameScale = 1.0f;          // 게임 크기 (kGameScales 중 하나)

		// ── 소리 (0~1). 기획서: 기본값은 낮게 ──
		bool muted = false;
		float masterVolume = 0.6f;
		float sfxVolume = 0.7f;
		float ambientVolume = 0.6f;
		float musicVolume = 0.4f;
		bool musicRepeat = false;   // 음악 플레이어 [반복]: 한 곡 반복 (멈춤은 저장하지 않는다: 다시 켜면 나온다)
		std::vector<MusicFolder> musicFolders;   // 내 음악 폴더들
		int musicFolder = -1;                    // 지금 트는 목록: -1 = 기본 (캠프 음악), 그 밖 = musicFolders 번호

		bool operator==(const DisplaySettings&) const = default;   // 바뀌었는지 비교 (저장할 때)
	};
}
