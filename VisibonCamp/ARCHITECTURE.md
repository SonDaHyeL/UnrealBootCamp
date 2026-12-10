# Visibon Camp 코드 구조

화면 아래쪽에 투명한 띠로 떠 있는 방치형 게임이에요. C++20, SDL3 (창 · 그림 · 소리), Dear ImGui (패널 UI), nlohmann-json (데이터 · 세이브)으로 만들고, 라이브러리는 vcpkg로 받아요.

이 문서는 "어떤 코드가 어디에 있고, 무엇이 무엇을 알아도 되는가"만 적어요. 게임 내용은 기획서를 보세요.

## 계층

위 계층은 아래 계층을 써도 되지만, 아래 계층은 위 계층을 몰라요.

```
App           Game · SaveLoad · SettingsFile      전부를 묶어 돌린다
  │
Presentation  Scene · Ui · Sound                  그리기 · 입력 · 소리 (SDL · ImGui)
Platform      StripWindow · TrayIcon · Audio      OS · SDL을 감싼다
Data          DataLoader · SoundLoader            assets/data/*.json → 정의 데이터
  │
Simulation    Camp · GameData · Events …          게임 규칙과 상태 (순수 C++)
Core          Paths · SaveFile                    JSON 파일 읽기 · 쓰기, 경로 (순수 C++)
```

| 폴더 | 하는 일 | 알아도 되는 것 |
|---|---|---|
| `Core/` | JSON 파일 읽기 · 원자적 쓰기, UTF-8 경로 | 표준 라이브러리, nlohmann-json |
| `Simulation/` | 캠프 · 모험가 · 원정 · 아이템 · 관계 · 세이브 형식. 시각은 유닉스 초라 게임을 꺼도 흐른다 | Core, nlohmann-json (세이브 형식) |
| `Data/` | json 파일을 읽어 `GameData` · `ArtDefs` · `SoundDefs`를 채운다 | Core, Simulation, Presentation의 정의 헤더 두 개 (아래 참고) |
| `Platform/` | 투명 띠 창, 트레이 아이콘, SDL3_mixer 소리, 세이브 · 설정 · assets 경로, 중복 실행 막기 | SDL, Win32, Core |
| `Presentation/` | 장면 그리기, HUD · 패널 UI, 앰비언트 · 배경음악 | Simulation (읽기), Platform, Core |
| `App/` | 초기화 · 메인 루프 · 정리, 세이브 불러오기, 설정 파일 | 전부 |

`main.cpp`는 `app::Game`을 만들어 `Init` · `Run`만 불러요. 정리는 `Game`의 소멸자가 해요.

### 지켜야 하는 규칙

- **Core와 Simulation은 SDL을 모른다.** include에 SDL · ImGui · Win32가 없어야 해요 (nlohmann-json만 써요). 그래서 시뮬레이션은 화면 없이도 돌고, 테스트하기 쉬워요.
- **Simulation은 화면을 모른다.** 그림 파일 · 색 · 배치 같은 "어떻게 보여 줄지"는 `Presentation/ArtDefs.h`에 따로 둬요. `GameData`의 목록과 번호(직업 · 시설 · 장비 · 전리품)만 맞춰요.
- **Data가 Presentation에서 include해도 되는 건 정의 헤더 두 개뿐이다:** `Presentation/ArtDefs.h`, `Presentation/Sound/SoundDefs.h`. 둘 다 SDL 없는 구조체만 담고 있어요. 이 밖의 Presentation 헤더는 include하지 않아요.
- **Data는 SDL을 쓰지 않는다.** 그래서 로그도 직접 남기지 않고, 경고를 목록이나 오류 문자열로 돌려주면 App이 `SDL_Log`로 남겨요.
- **Presentation의 하위 폴더(Scene · Ui · Sound)는 서로 include하지 않는다.** 공통으로 필요한 건 `Presentation/` 바로 아래(`RenderConstants.h`, `DisplaySettings.h`, `ArtDefs.h`)에 둬요. 서로 이어 주는 건 App(`Game`)이 해요.
- **모험가를 프레임 너머까지 기억할 땐 id로.** `Camp`의 목록 번호는 누가 빠지면(용병이 떠남 · 작별) 당겨져요. 그래서 패널 상태 · 쪽지 번호 · 누르고 있는 사람은 `AdventurerId`로 들고 있다가 `Camp::FindAdventurer`로 번호를 구해요. 장면은 `StripScene::SyncAdventurers`가 매 프레임 id로 그림 목록을 맞춰요. 그 프레임 안에서 바로 쓰고 버리는 것(`PanelAction`, `Camp` 함수 인자)은 번호 그대로예요.
- **아이템은 칸 아이템 번호 하나로.** 장비 = 장비 번호, 전리품 = `kLootItemBase` + 전리품 번호 (`Simulation/Item.h`). 창고 · 가방 칸, 전리품 재료(`EquipmentDef::itemCost`), 주울 거리(`LootDrop`)가 모두 이 번호예요. 전리품 번호로 바꾸는 건 `GameData`(`GetLootItem` · `FindLootItem`)만 해요. 세이브와 아이콘 표(`Ui/ItemIcons`)는 문자열 id로 찾아요.
- **화면은 캠프를 직접 바꾸지 않는다.** 패널에서 누른 것은 `PanelAction`으로 돌려주고, `Game`이 프레임을 다 그린 뒤에 `Camp`에 적용해요 (아래 "한 프레임").

## 폴더 안내

```
src/
  main.cpp
  App/            Game (흐름) · SaveLoad (세이브 불러오기 · 백업) · SettingsFile (settings.json)
  Core/           Paths · SaveFile (ReadJson · WriteJsonAtomic)
  Data/           DataLoader (게임 데이터 + 그림 정의) · SoundLoader (sounds.json)
  Platform/       StripWindow · TrayIcon · Audio · AppPaths · SingleInstance
  Simulation/     Camp (+ CampSave · CampRelations) · GameData · Adventurer · Expedition · Events
                  Inventory · Item · GameTime · Random · KoreanText
  Presentation/
    ArtDefs.h          그림 정의 (Data가 채운다)
    DisplaySettings.h  보기 설정 (settings.json에 저장)
    RenderConstants.h  그림 크기 상수 · 이번 프레임의 띠 배치 (StripLayout)
    Scene/        StripScene (띠 장면: 모닥불 · 시설 · 모험가 · 클릭 판정) · BackgroundLayer · SkyLayer
                  SceneEffects · Lighting · SpriteSheet · Walker
    Ui/           Hud (오른쪽 위 버튼 · 탭 · 열린 창 상태) · ImGuiLayer · ResourceTab
      Panel/      CampPanel (큰 책) · BookPages · PanelNotes (쪽지) · PanelWindows (설정 · 일지 · 만남 창)
                  PanelWidgets (공용 위젯) · PanelCommon.h (내부 헤더)
    Sound/        SoundDefs.h (소리 정의) · SoundScape (앰비언트) · MusicPlayer (배경음악)
```

### 패널 (Ui/Panel)

패널 파일 여러 개가 바깥에 보여 주는 건 `CampPanel.h` 하나예요. `Game`과 `Hud`는 이 헤더만 include해요.

- 여러 패널 파일이 함께 쓰는 도우미는 `vc::presentation::panel` 이름공간에 두고 `PanelCommon.h`에 선언해요. 이 헤더는 `Ui/Panel/` 밖에서 include하지 않아요.
- 한 파일에서만 쓰는 도우미는 그 파일의 익명 이름공간에 둬요.

## 한 프레임 (Game::Run)

1. **이벤트** — 클릭 · 휠 · 키 · 트레이 메뉴 (`HandleEvents`)
2. **창 상태** — 패널 높이 · 보기 설정 적용 · 전체화면 앱이 있으면 숨기기. 숨어 있으면 여기서 쉬고 다음 프레임으로
3. **시뮬레이션** — `Camp::Update(지금 시각)` → 장면 · 패널을 모험가 id로 Camp에 맞추고 (`SyncPresentation`), 돌아온 파티를 장면에 알린다
4. **연출 갱신** — 장면 · 하늘 · 앰비언트 · 배경음악 · 모닥불 대화 · 쪽지 자리
5. **입력 판정** — 모험가 누르기 · 끌기, HUD 갱신, 말풍선, 클릭 통과(마우스가 UI 밖이면 클릭이 바탕화면으로 간다)
6. **그리기** (`Render`) — 배경 → 하늘 → 장면 → (UI가 열려 있을 때만) ImGui 패널 · 쪽지 → HUD 버튼 → 말풍선
7. **누른 것 적용** (`ApplyHudResult`) — 패널이 돌려준 `PanelAction`을 `Camp`에 적용하고 효과음. 그림까지 다시 만드는 "전설로 남기기"가 있어서 그리기가 끝난 뒤에 해요. 작별로 누가 빠지면 같은 프레임의 남은 행동은 버리고, 끝나면 다시 `SyncPresentation`
8. **저장** — 이번 프레임에 캠프가 바뀌었으면 (`ConsumeDirty`) 저장
9. **프레임 제한** — 평소 15fps, 패널이 열려 있으면 30fps (vsync 대신, 저전력)

## 시작과 끝 (Game::Init / Shutdown)

- **시작:** SDL → assets 위치 정하기 → 게임 데이터 (틀리면 알림 창 띄우고 종료) → 설정 → 창 → 캠프 · 세이브 불러오기 → 트레이 → 소리 (실패해도 계속) → ImGui → 장면 · 그림
- **끝:** 저장 · 설정 저장 → 소리 → 텍스처 (패널 그림 → 장면 → 배경 → ImGui) → 트레이 → 창 → SDL. 다 준비되지 않았으면 저장하지 않아요 (빈 캠프로 세이브를 덮어쓰지 않게)

## 파일과 데이터

| 무엇 | 어디 | 누가 |
|---|---|---|
| 게임 정의 (직업 · 지역 · 이벤트 · 시설 · 장비 …) | `assets/data/*.json` | `data::LoadGameData` → `GameData` + `ArtDefs`. 틀리면 게임을 시작하지 않는다 |
| 소리 목록 | `assets/data/sounds.json` | `data::LoadSoundDefs` → `SoundDefs`. 틀린 항목만 빼고 계속 |
| 그림 · 소리 · 글꼴 | `assets/sprites` · `sounds` · `fonts` | exe 옆에 `assets`가 있으면 그것, 없으면 프로젝트 원본 (`ResolveAssetRoot`) |
| 세이브 | `%APPDATA%\Visibon\VisibonCamp\save.json` (Debug 빌드는 45배속이라 `save.debug.json`으로 따로) | `Camp::ToJson` · `LoadFromJson` (`CampSave.cpp`), 불러오기는 `app::LoadCampOrBackup` |
| 설정 | `%APPDATA%\Visibon\VisibonCamp\settings.json` | `app::LoadSettings` · `SaveSettings` |

### 세이브

- 쓰기는 임시 파일에 다 쓴 뒤 바꿔치기 (`core::WriteJsonAtomic`): 쓰는 도중 꺼져도 세이브가 깨지지 않아요.
- 잘 읽히면 `save.json.bak`에 복사해 둬요. 못 읽으면 깨진 파일을 `save.json.broken-<시각>`으로 보관하고 `.bak`으로 다시 시도해요.
- 형식이 바뀌면 `CampSave.cpp`의 `kSaveVersion`을 올려요. 옛 형식은 옮겨 읽지 않고, `kMinSaveVersion`보다 옛 세이브는 알림과 함께 지우고 새로 시작해요.

## 소스 파일 규칙

- 다른 폴더의 헤더는 `src` 기준 전체 경로로 include: `#include "Presentation/Scene/StripScene.h"` (같은 폴더 안은 `"Camp.h"`처럼 짧게 쓴 곳도 있어요)
- 이름공간은 계층 이름: `vc::core` · `vc::sim` · `vc::data` · `vc::platform` · `vc::presentation` · `vc::app`. 하위 폴더는 이름공간을 따로 만들지 않아요 (예외: 패널 내부 `vc::presentation::panel`)
- 새 파일은 `VisibonCamp.vcxproj`와 `.filters`(폴더와 같은 필터)에 함께 추가
- 소스 파일은 UTF-8 (BOM) · CRLF
- 에셋 파일 이름은 소문자로 시작
