# Visibon Camp

> **📦 이 프로젝트는 [SonDaHyeL/Visibon](https://github.com/SonDaHyeL/Visibon) 저장소로 이전했어요.**
> 이 폴더는 2026-12-11 기준으로 멈춘 기록이고, 이후 개발과 배포는 새 저장소에서 이어져요.

화면 아래 띠 위의 작은 모닥불 캠프에 모험가들이 모여 쉬다가, 스스로 모험을 떠나고, 전리품과 이야기를 들고 돌아오는 데스크탑 상주형 방치 게임이에요.

작업 표시줄 위에 투명한 가로 띠로 떠 있어서, 일하는 동안 곁눈질로 볼 수 있어요. 시간은 실제 시각으로 흐르기 때문에 게임을 꺼 둔 동안에도 원정은 계속돼요.

- 플랫폼: Windows 10/11 x64
- 언어: C++20
- 라이브러리: SDL3 (창 · 그림 · 소리), SDL3_image, SDL3_mixer, Dear ImGui, nlohmann-json

## 빌드

### 준비

- **Visual Studio 2026**, "C++를 사용한 데스크톱 개발" 워크로드 (도구 집합 v145)
- **vcpkg**: Visual Studio에 함께 설치되는 vcpkg를 써요. 따로 설치할 필요는 없어요.

### 빌드하기

1. `VisibonCamp.slnx`를 Visual Studio로 열어요.
2. 구성을 `Debug | x64` 또는 `Release | x64`로 골라 빌드해요.

처음 빌드할 때 vcpkg가 `vcpkg.json`에 적힌 라이브러리를 받아 `vcpkg_installed/`에 설치해요. 시간이 조금 걸려요. 필요한 DLL은 빌드할 때 exe 옆에 자동으로 복사돼요.

명령줄에서 빌드하려면:

```powershell
& "C:\Program Files\Microsoft Visual Studio\18\Community\MSBuild\Current\Bin\MSBuild.exe" VisibonCamp.vcxproj /p:Configuration=Debug /p:Platform=x64 /m
```

### 에셋 위치

- **개발 중:** 빌드할 때 프로젝트의 `assets/` 경로가 exe에 들어가서, 원본을 바로 읽어요. json이나 그림을 고친 뒤 게임만 다시 켜면 돼요.
- **배포:** exe 옆에 `assets/` 폴더가 있으면 그쪽을 먼저 읽어요.

## 실행과 조작

- 실행하면 작업 표시줄 바로 위에 띠가 떠요. 콘솔 창에는 로그가 찍혀요.
- **모닥불을 누르면** 큰 책(캠프 패널)이 열려요. 책갈피로 원정 · 제작 · 건설 · 창고 쪽을 넘겨요.
- **건물이나 모험가를 누르면** 쪽지가 떠요. 원정에서 돌아온 모험가를 누르면 가져온 전리품을 정리해요.
- **모험가를 끌어서** 건물 위에 놓을 수 있어요.
- **휠**로 캠프를 좌우로 스크롤해요. 패널 위에서는 패널이 스크롤돼요.
- **오른쪽 위 버튼**: 원정 탭 · 일지 · 재화 · 메뉴 · 설정(톱니바퀴)
- **트레이 아이콘**: 캠프 보이기 · 항상 위 · 종료
- **ESC**: 종료 (자동 저장돼요)

전체화면 앱(게임 · 발표 등)이 켜져 있으면 띠가 잠시 숨고 소리도 멈춰요. 설정에서 끌 수 있어요.

## 저장 위치

| 파일 | 위치 |
|---|---|
| 세이브 | `%APPDATA%\Visibon\VisibonCamp\save.json` (+ 백업 `save.json.bak`) |
| 설정 | `%APPDATA%\Visibon\VisibonCamp\settings.json` |

캠프가 바뀔 때마다 자동으로 저장돼요. 세이브 형식이 바뀐 버전으로 올리면 옛 세이브는 알림과 함께 지우고 새로 시작해요.

## 폴더

```
VisibonCamp/
  src/            소스 (계층별 폴더: App · Core · Data · Platform · Presentation · Simulation)
  assets/
    data/         게임 정의 json (직업 · 지역 · 이벤트 · 시설 · 장비 · 소리 목록 …)
    sprites/      그림
    sounds/       효과음 · 앰비언트 · 배경음악
    fonts/        글꼴
  prompts/        스프라이트 생성용 프롬프트 메모
  vcpkg.json      라이브러리 목록
```

게임 수치나 내용은 대부분 `assets/data/*.json`에서 바꿀 수 있어요. 코드를 다시 빌드할 필요가 없어요.

## 문서

- [ARCHITECTURE.md](ARCHITECTURE.md): 코드 구조. 계층 규칙, 폴더 안내, 한 프레임의 흐름, 세이브
- [기획서](<Visibon Camp — 데스크탑 상주형 판타지 방치 게임 기획서.md>): 게임 기획, 레퍼런스 분석
