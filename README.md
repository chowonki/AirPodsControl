# AirPods Control (Windows)

윈도우 10/11용 AirPods 트레이 앱입니다.

## 기능

| 기능 | 방식 | 드라이버 |
|---|---|---|
| 왼쪽·오른쪽·케이스 배터리, 충전 여부 | BLE 광고 수신 | 필요 없음 |
| 착용 감지 → 빼면 재생 멈춤, 다시 끼면 이어서 재생 | BLE 광고 + 윈도우 미디어 세션 | 필요 없음 |
| 배터리 부족 알림 (20% 이하) | 트레이 알림 | 필요 없음 |
| 노이즈 제어 전환 (끔 / 노이즈 캔슬링 / 주변음 / 적응형) | AAP 제어 채널 | **MagicAAP 드라이버 필요** |
| 1% 단위 정확한 배터리 | AAP 제어 채널 | **MagicAAP 드라이버 필요** |
| `Ctrl+Alt+N` 으로 노이즈 모드 순환 | 전역 단축키 | 위와 같음 |
| 마이크 방향 (자동 / 항상 왼쪽 / 항상 오른쪽) — WinUI 3 판 | AAP 제어 채널 | **MagicAAP 드라이버 필요** |
| 두 번 탭 동작, 좌우 따로 (1·2세대) — WinUI 3 판, 값 배치는 추정 | AAP 제어 채널 | **MagicAAP 드라이버 필요** |
| 그 밖의 기기 설정 (대화 인지, 개인 맞춤형 음량, 누르기 속도, 통화 종료 방식 등) — WinUI 3 판 | AAP 제어 채널 | **MagicAAP 드라이버 필요** |
| AirPods가 연결되면 배터리 창을 잠깐 표시 — WinUI 3 판 | 연결 상태 감시 | 필요 없음 |

트레이 아이콘의 숫자는 양쪽 중 낮은 쪽 배터리입니다. 아이콘을 누르면 상세 창이 뜹니다.
WinUI 3 판은 귀에 꽂은 채로 케이스 뚜껑을 닫으면 착용한 유닛의 배터리만 보여 줍니다.

두 번 탭 설정의 식별자(0x04)는 공개된 패킷 예시 하나에서 가져온 것이고 값과 좌우 순서는 추정입니다. 2세대는 현재 값을 알려 주지 않아, 앱이 마지막으로 보낸 값을 기억해 표시합니다.
주고받은 설정 패킷은 `%AppData%\AirPodsControl\aap-log.txt` 에 남습니다(실행할 때마다 새로 씀).

### 노이즈 제어와 드라이버

AirPods의 제어 채널은 블루투스 L2CAP(PSM 0x1001)인데, 윈도우는 일반 앱이 이 채널을 직접 여는 것을 허용하지 않습니다.
그래서 노이즈 제어에는 채널을 대신 열어 주는 커널 드라이버(MagicAAP, MagicPods 앱에 들어 있는 것)가 설치돼 있어야 합니다.
드라이버가 없으면 노이즈 제어 버튼만 꺼지고 나머지 기능은 그대로 동작합니다.
같은 채널을 쓰는 다른 앱(MagicPods 등)이 켜져 있으면 한쪽만 값을 받으므로 함께 쓰지 마세요.

## C++ / WinUI 3 판 (`cpp-winui/`)

같은 기능을 C++/WinRT와 WinUI 3(Windows App SDK, XAML 파일 없이 코드로 화면 구성)로 다시 만든 것입니다.
Visual Studio의 "C++ 데스크톱 개발" 구성 요소가 필요합니다.

```powershell
cd cpp-winui
./build.ps1
```

결과는 `cpp-winui\build\Release\AirPodsControl.exe` 이고, 런타임이 함께 들어 있는 `build\Release` 폴더 전체가 배포 단위입니다.

그 밖의 기기 설정은 모델마다 다르므로, AirPods가 연결될 때 현재 값을 알려 준 설정만 상세 창에 나타납니다.

### 설치 프로그램

[Inno Setup 6](https://jrsoftware.org/isinfo.php)이 필요합니다(`winget install JRSoftware.InnoSetup`).

```powershell
cd cpp-winui
./build.ps1 -Installer
```

결과는 `cpp-winui\build\installer\AirPodsControl-Setup.exe` 입니다. 관리자 권한 없이 현재 사용자에게만 설치하고, 시작 메뉴 바로 가기와 제거 항목을 만듭니다.
MagicAAP 드라이버는 들어 있지 않습니다.

앱 아이콘(`cpp-winui/src/app.ico`)은 `python3 cpp-winui/tools/make_icon.py` 로 다시 만들 수 있습니다.

```
cpp-winui/src/Core.h          광고 해석, 모델 표, AAP 패킷, 착용 판단 (표준 C++만 사용)
cpp-winui/src/Services.*      BLE 스캔, 드라이버 통신, 미디어 제어, 설정
cpp-winui/src/Tray.*          트레이 아이콘, 메뉴, 전역 단축키
cpp-winui/src/PopupWindow.*   WinUI 3 상세 창
cpp-winui/src/main.cpp        앱 진입점과 본체
cpp-winui/tests/core_tests.cpp  Core.h 단위 테스트
```

## C# / WPF 판 빌드 (`src/`)

.NET 10 SDK가 필요합니다(SDK 11로도 빌드됩니다).

```powershell
dotnet test tests/AirPodsControl.Tests
dotnet publish src/AirPodsControl -c Release -r win-x64 --self-contained true -p:PublishSingleFile=true -p:IncludeNativeLibrariesForSelfExtract=true -p:EnableCompressionInSingleFile=true -o publish
```

`publish\AirPodsControl.exe` 하나만 실행하면 됩니다(런타임 설치 불필요).

## 구조

```
src/AirPodsControl/Core      광고 해석, AAP 패킷, 착용 판단 (순수 로직, 테스트 대상)
src/AirPodsControl/Services  BLE 스캔, 드라이버 통신, 미디어 제어, 설정
src/AirPodsControl/UI        트레이 아이콘, 상세 창
tests/                       Core 단위 테스트
```

설정은 `%AppData%\AirPodsControl\settings.json` 에 저장됩니다.

## 참고

광고 형식과 AAP 패킷 배치는 공개된 분석 자료(LibrePods, MagicPodsCore, Earlo, Pods 문서)를 참고해 직접 구현했습니다.
