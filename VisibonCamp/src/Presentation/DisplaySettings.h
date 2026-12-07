#pragma once

// 보기 설정 (게임 상태가 아니라 "어떻게 보여 줄지"). 패널의 "보기" 탭에서 바꾼다.
// 지금은 메모리에만 있다 → 나중에 설정 파일로 저장할 것

namespace vc::presentation {
	struct DisplaySettings {
		bool lighting = true; //시간대 별 조명. 이미 존재하는 물체들에만 적용. tint로 적용된다. 기본:true
		bool ground = true; //캠프 아랭의 땅. 기본:true
		bool sky = true;  //화면을 가리는 백그라운드 하늘. 기본:true 
		bool farView = true;      // 원경: 멀리 보이는 성 (변두리 성 단계부터)
		bool headroom = true;     // 머리 공간: 띠 위 48px (높은 지붕 · 해 · 새). 끄면 띠만

		bool useRealTime = true; //실제 시간을 사용해서 적용할 것인지의 여부. 기본:true
		float previewHour = 12.0f; //실제 시간을 사용하지 않을 경우 사용하는 미리보기 시간 값

		bool skyBodies = true;    // 해 · 달: 머리 공간을 시각에 따라 가로지른다
		bool birds = true;        // 새: 낮에 가끔 머리 공간을 날아간다
		bool stars = true;        // 별: 밤에 하늘에 은은하게 반짝인다
	};
}